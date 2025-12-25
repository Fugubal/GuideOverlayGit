#include "eventingest.h"
#include <QDebug>
#include <QHostAddress>

EventIngest::EventIngest(QObject *parent)
    : QObject(parent)
    , m_server(nullptr)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &EventIngest::onNewConnection);
}

EventIngest::~EventIngest()
{
    stopListening();
}

bool EventIngest::startListening(quint16 port)
{
    if (m_server->isListening()) {
        return true;
    }

    bool success = m_server->listen(QHostAddress::LocalHost, port);
    if (success) {
        qDebug() << "EventIngest: Listening on 127.0.0.1:" << port;
    } else {
        qDebug() << "EventIngest: Failed to start listening:" << m_server->errorString();
    }
    return success;
}

void EventIngest::stopListening()
{
    if (m_server && m_server->isListening()) {
        m_server->close();
    }
    for (QTcpSocket *socket : m_clients) {
        socket->close();
        socket->deleteLater();
    }
    m_clients.clear();
}

void EventIngest::onNewConnection()
{
    QTcpSocket *socket = m_server->nextPendingConnection();
    if (socket) {
        m_clients.append(socket);
        m_socketBuffers[socket] = QByteArray();
        connect(socket, &QTcpSocket::readyRead, this, &EventIngest::onSocketReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &EventIngest::onSocketDisconnected);
    }
}

void EventIngest::onSocketReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) {
        return;
    }

    // Accumulate socket data in buffer
    m_socketBuffers[socket].append(socket->readAll());
    QByteArray &buffer = m_socketBuffers[socket];
    
    // Step 1: Wait until headers are complete (\r\n\r\n)
    int headerEnd = buffer.indexOf("\r\n\r\n");
    if (headerEnd == -1) {
        headerEnd = buffer.indexOf("\n\n");
    }
    
    if (headerEnd == -1) {
        // Headers not complete yet, wait for more data
        return;
    }

    // Step 2: Parse headers to get Content-Length
    QByteArray headerData = buffer.left(headerEnd);
    QHash<QString, QString> headers;
    
    // Parse request line
    int firstLineEnd = headerData.indexOf("\r\n");
    if (firstLineEnd == -1) {
        firstLineEnd = headerData.indexOf("\n");
    }
    
    // Parse header lines
    if (firstLineEnd > 0) {
        QByteArray headerLines = headerData.mid(firstLineEnd + (headerData[firstLineEnd + 1] == '\n' ? 2 : 1));
        QList<QByteArray> lines = headerLines.split('\n');
        
        for (const QByteArray &line : lines) {
            QByteArray cleanLine = line;
            if (cleanLine.endsWith('\r')) {
                cleanLine.chop(1);
            }
            cleanLine = cleanLine.trimmed();
            
            if (cleanLine.isEmpty()) {
                continue;
            }
            
            int colonPos = cleanLine.indexOf(':');
            if (colonPos > 0) {
                QString key = QString::fromLatin1(cleanLine.left(colonPos)).trimmed().toLower();
                QString value = QString::fromLatin1(cleanLine.mid(colonPos + 1)).trimmed();
                headers[key] = value;
            }
        }
    }

    // Step 3: Calculate header/body separator size
    int separatorSize;
    if (buffer.mid(headerEnd, 4) == "\r\n\r\n") {
        separatorSize = 4;  // "\r\n\r\n"
    } else {
        separatorSize = 2;  // "\n\n"
    }
    
    int bodyStart = headerEnd + separatorSize;
    
    // Step 4: Get Content-Length and wait until buffer has exactly that many body bytes
    int expectedBodySize = 0;
    if (headers.contains("content-length")) {
        bool ok;
        expectedBodySize = headers["content-length"].toInt(&ok);
        if (!ok || expectedBodySize < 0) {
            expectedBodySize = 0;
        }
    }
    
    int totalExpectedSize = bodyStart + expectedBodySize;
    
    if (buffer.size() < totalExpectedSize) {
        // Body not complete yet, wait for more data
        return;
    }

    // Step 5: We have complete request - extract body bytes exactly
    QByteArray bodyBytes = buffer.mid(bodyStart, expectedBodySize);
    
    // Remove processed data from buffer
    buffer.remove(0, totalExpectedSize);
    
    // Process the complete request
    handleRequest(socket, headerData, headers, bodyBytes);
}

void EventIngest::onSocketDisconnected()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (socket) {
        m_clients.removeAll(socket);
        m_socketBuffers.remove(socket);
        socket->deleteLater();
    }
}

void EventIngest::handleRequest(QTcpSocket *socket, const QByteArray &headerData, const QHash<QString, QString> &headers, const QByteArray &bodyBytes)
{
    // Parse method and path from request line
    QString method;
    QString path;
    
    int firstLineEnd = headerData.indexOf("\r\n");
    if (firstLineEnd == -1) {
        firstLineEnd = headerData.indexOf("\n");
    }
    
    if (firstLineEnd > 0) {
        QByteArray requestLine = headerData.left(firstLineEnd);
        QList<QByteArray> parts = requestLine.split(' ');
        if (parts.size() >= 2) {
            method = QString::fromLatin1(parts[0]);
            path = QString::fromLatin1(parts[1]);
        }
    }

    // Check if it's POST /event
    if (method != "POST" || path != "/event") {
        QJsonObject errorObj;
        errorObj["error"] = "Not Found";
        QJsonDocument doc(errorObj);
        sendResponse(socket, 404, doc.toJson());
        socket->close();
        return;
    }

    // Check Content-Type (case-insensitive, allow variations)
    QString contentType = headers.value("content-type", "").toLower();
    if (contentType.isEmpty() || !contentType.contains("application/json")) {
        QJsonObject errorObj;
        errorObj["error"] = "Invalid Content-Type";
        errorObj["received"] = headers.value("content-type", "NOT SET");
        QJsonDocument doc(errorObj);
        sendResponse(socket, 400, doc.toJson());
        socket->close();
        return;
    }

    // Parse JSON from raw body bytes (not treating as C-string)
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(bodyBytes, &parseError);
    
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        // Log raw body bytes as hex for debugging
        QString hexBody = bodyBytes.toHex(' ').toUpper();
        qDebug() << "JSON parse failed. Body size:" << bodyBytes.size();
        qDebug() << "Body bytes (hex):" << hexBody;
        qDebug() << "Parse error:" << parseError.errorString() << "at offset" << parseError.offset;
        
        QJsonObject errorObj;
        errorObj["error"] = "Invalid JSON";
        errorObj["parseError"] = parseError.errorString();
        errorObj["parseOffset"] = parseError.offset;
        errorObj["bodySize"] = bodyBytes.size();
        errorObj["bodyHex"] = hexBody;
        QJsonDocument errorDoc(errorObj);
        sendResponse(socket, 400, errorDoc.toJson());
        socket->close();
        return;
    }

    QJsonObject eventObj = doc.object();

    // Extract required fields
    if (!eventObj.contains("type") || !eventObj["type"].isString()) {
        QJsonObject errorObj;
        errorObj["error"] = "Missing or invalid 'type' field";
        QJsonDocument errorDoc(errorObj);
        sendResponse(socket, 400, errorDoc.toJson());
        socket->close();
        return;
    }

    QString eventType = eventObj["type"].toString();
    
    // Validate event type
    QStringList validTypes = {
        "HostStateChanged",
        "SeatStartPressed",
        "SessionStarted",
        "SessionEnded",
        "PersonInterested"
    };

    if (!validTypes.contains(eventType)) {
        QJsonObject errorObj;
        errorObj["error"] = "Invalid event type";
        QJsonDocument errorDoc(errorObj);
        sendResponse(socket, 400, errorDoc.toJson());
        socket->close();
        return;
    }

    // Success - emit signal and send response
    emit eventReceived(eventObj);

    QJsonObject responseObj;
    responseObj["ok"] = true;
    QJsonDocument responseDoc(responseObj);
    sendResponse(socket, 200, responseDoc.toJson());
    socket->close();
}

void EventIngest::sendResponse(QTcpSocket *socket, int statusCode, const QByteArray &body, const QByteArray &contentType)
{
    if (!socket || !socket->isOpen()) {
        return;
    }

    QByteArray response;
    response.append("HTTP/1.1 ");
    response.append(QString::number(statusCode).toUtf8());
    
    if (statusCode == 200) {
        response.append(" OK\r\n");
    } else if (statusCode == 400) {
        response.append(" Bad Request\r\n");
    } else if (statusCode == 404) {
        response.append(" Not Found\r\n");
    } else {
        response.append(" \r\n");
    }

    response.append("Content-Type: ");
    response.append(contentType);
    response.append("\r\n");
    response.append("Content-Length: ");
    response.append(QString::number(body.size()).toUtf8());
    response.append("\r\n");
    response.append("Connection: close\r\n");
    response.append("\r\n");
    response.append(body);

    socket->write(response);
    socket->flush();
}

