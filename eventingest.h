#ifndef EVENTINGEST_H
#define EVENTINGEST_H

#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonObject>
#include <QJsonDocument>
#include <QByteArray>
#include <QHash>

class EventIngest : public QObject
{
    Q_OBJECT

public:
    explicit EventIngest(QObject *parent = nullptr);
    ~EventIngest();

    bool startListening(quint16 port = 17860);
    void stopListening();

signals:
    void eventReceived(const QJsonObject& obj);

private slots:
    void onNewConnection();
    void onSocketReadyRead();
    void onSocketDisconnected();

private:
    void handleRequest(QTcpSocket *socket, const QByteArray &headerData, const QHash<QString, QString> &headers, const QByteArray &bodyBytes);
    void sendResponse(QTcpSocket *socket, int statusCode, const QByteArray &body, const QByteArray &contentType = "application/json");

    QTcpServer *m_server;
    QList<QTcpSocket*> m_clients;
    QHash<QTcpSocket*, QByteArray> m_socketBuffers;
};

#endif // EVENTINGEST_H

