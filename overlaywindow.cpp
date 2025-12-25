#include "overlaywindow.h"
#include <QDebug>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QFile>
#include <QDir>
#include <QPixmap>
#include <QKeyEvent>
#include <QScreen>
#include <QApplication>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QWindow>
#include <QGuiApplication>
#include <QCoreApplication>

OverlayWindow::OverlayWindow(int screenIndex, QWidget *parent)
    : QMainWindow(parent)
    , m_debugLabel(nullptr)
    , m_eventIngest(nullptr)
    , m_fsm(nullptr)
    , m_audioManager(nullptr)
    , m_subtitleView(nullptr)
    , m_clickThrough(true)
    , m_hotkeyRegistered(false)
    , m_avatarLabel(nullptr)
{
    loadConfig();

    // Set window properties for true overlay
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground); // Fully transparent background

    // Setup full-screen positioning
    setupFullScreen(screenIndex);

    // Enable click-through by default
    applyClickThrough();

    // Create debug label in top-left with padding
    m_debugLabel = new QLabel("STATE: HOME_IDLE | LAST: -", this);
    m_debugLabel->setStyleSheet(
        "QLabel { "
        "background-color: rgba(0, 0, 0, 180); "
        "color: white; "
        "padding: 8px; "
        "border-radius: 4px; "
        "font-size: 12px; "
        "}"
    );
    m_debugLabel->setGeometry(10, 10, 350, 35); // Add padding from edges
    m_debugLabel->show();

    // Create FSM
    m_fsm = new FSM(m_config.greetCooldownMs, m_config.tutorialDurationMs, this);
    connect(m_fsm, &FSM::stateChanged, this, &OverlayWindow::onStateChanged);
    connect(m_fsm, &FSM::speakRequested, this, &OverlayWindow::onSpeakRequested);

    // Create AudioManager (needs FSM reference for safety check)
    m_audioManager = new AudioManager(m_fsm, this);
    if (!m_audioManager->loadContent("content.json")) {
        qWarning() << "Failed to load content.json - audio/subtitles may not work";
    }
    connect(m_audioManager, &AudioManager::clipStarted, this, &OverlayWindow::onClipStarted);
    connect(m_audioManager, &AudioManager::clipEnded, this, &OverlayWindow::onClipEnded);

    // Create SubtitleView (will position relative to this full-screen overlay)
    m_subtitleView = new SubtitleView(this);
    m_subtitleView->configureAppearance(m_config.subtitleFontPx > 0 ? m_config.subtitleFontPx : 16,
                                        m_config.subtitleMarginPx > 0 ? m_config.subtitleMarginPx : 50);

    // Create and start EventIngest
    m_eventIngest = new EventIngest(this);
    connect(m_eventIngest, &EventIngest::eventReceived, m_fsm, &FSM::handleEvent);
    connect(m_eventIngest, &EventIngest::eventReceived, this, &OverlayWindow::onEventReceived);
    
    if (!m_eventIngest->startListening(17860)) {
        qDebug() << "Failed to start EventIngest server";
    }

    // Register global hotkey (F10) for click-through toggle
    registerGlobalHotkey();

    // Apply initial config-dependent visibility
    applyConfig();
}

OverlayWindow::~OverlayWindow()
{
#ifdef Q_OS_WIN
    unregisterGlobalHotkey();
#endif
    if (m_eventIngest) {
        m_eventIngest->stopListening();
    }
    // QLabel will be automatically deleted as child widget
}

void OverlayWindow::onEventReceived(const QJsonObject& obj)
{
    // Log the event
    qDebug() << "Event received:" << QJsonDocument(obj).toJson(QJsonDocument::Compact);

    // Extract event type
    if (obj.contains("type") && obj["type"].isString()) {
        m_lastEventType = obj["type"].toString();
        updateDebugLabel();
    }
}

void OverlayWindow::onStateChanged(State newState)
{
    qDebug() << "State changed to:" << static_cast<int>(newState);
    updateDebugLabel();
}

void OverlayWindow::onSpeakRequested(const QString& clipId)
{
    qDebug() << "speakRequested:" << clipId;
    // Wire FSM speakRequested to AudioManager
    if (m_audioManager) {
        m_audioManager->playClip(clipId);
    }
}

void OverlayWindow::onClipStarted(const QString& clipId, const QString& cnText, const QString& enText, int durationMs)
{
    qDebug() << "Clip started:" << clipId << "CN:" << cnText << "EN:" << enText << "Duration:" << durationMs;
    if (m_subtitleView) {
        m_subtitleView->showSubtitles(cnText, enText, durationMs);
        // Make subtitles respect click-through setting
        m_subtitleView->setAttribute(Qt::WA_TransparentForMouseEvents, m_clickThrough);
    }
}

void OverlayWindow::onClipEnded(const QString& clipId)
{
    qDebug() << "Clip ended:" << clipId;
    // Subtitles auto-hide via timer, but we can also hide here if needed
}

QString OverlayWindow::stateToString(State state) const
{
    switch (state) {
        case State::HOME_IDLE:
            return "HOME_IDLE";
        case State::PASSERBY:
            return "PASSERBY";
        case State::SEATED_WAIT:
            return "SEATED_WAIT";
        case State::TUTORIAL:
            return "TUTORIAL";
        case State::PLAYING_SILENT:
            return "PLAYING_SILENT";
        default:
            return "UNKNOWN";
    }
}

void OverlayWindow::updateDebugLabel()
{
    if (!m_config.debugEnabled) {
        m_debugLabel->hide();
        return;
    }

    QString stateStr = stateToString(m_fsm->currentState());
    QString eventStr = m_lastEventType.isEmpty() ? "-" : m_lastEventType;
    QString clickThroughStatus = m_clickThrough ? " [Click-Through ON]" : " [Click-Through OFF]";
    m_debugLabel->setText("STATE: " + stateStr + " | LAST: " + eventStr + clickThroughStatus);
    m_debugLabel->show();
}

void OverlayWindow::setupFullScreen(int screenIndex)
{
    QList<QScreen*> screens = QApplication::screens();
    
    if (screenIndex < 0 || screenIndex >= screens.size()) {
        qWarning() << "Invalid screen index" << screenIndex << ", using primary screen";
        screenIndex = 0;
    }
    
    QScreen *targetScreen = screens[screenIndex];
    QRect screenGeometry = targetScreen->geometry();
    
    // Set window to full screen size
    setGeometry(screenGeometry);
    move(screenGeometry.topLeft());
    
    qDebug() << "OverlayWindow: Positioned on screen" << screenIndex 
             << "at" << screenGeometry.x() << screenGeometry.y()
             << "size" << screenGeometry.width() << "x" << screenGeometry.height();
}

void OverlayWindow::toggleClickThrough()
{
    m_clickThrough = !m_clickThrough;
    applyClickThrough();
    updateDebugLabel(); // Update label to show status

    qDebug() << "Click-through" << (m_clickThrough ? "ENABLED" : "DISABLED");
}

void OverlayWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F10) {
        toggleClickThrough();
        event->accept();
        return;
    }
    
    QMainWindow::keyPressEvent(event);
}

void OverlayWindow::applyClickThrough()
{
    // Mouse click-through
    setAttribute(Qt::WA_TransparentForMouseEvents, m_clickThrough);

    // Ensure child overlays respect click-through
    if (m_debugLabel) {
        m_debugLabel->setAttribute(Qt::WA_TransparentForMouseEvents, m_clickThrough);
    }
    if (m_subtitleView) {
        m_subtitleView->setAttribute(Qt::WA_TransparentForMouseEvents, m_clickThrough);
    }

    // Apply native click-through for Windows
    setClickThrough(m_clickThrough);

    // Apply the updated window flags immediately
    show();
}

bool OverlayWindow::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        MSG *msg = static_cast<MSG*>(message);
        if (msg->message == WM_HOTKEY) {
            const int HOTKEY_ID = 0x8888;
            if (static_cast<int>(msg->wParam) == HOTKEY_ID) {
                toggleClickThrough();
                if (result) {
                    *result = 0;
                }
                return true;
            }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
    Q_UNUSED(result);
#endif
    return false;
}

void OverlayWindow::registerGlobalHotkey()
{
#ifdef Q_OS_WIN
    const int HOTKEY_ID = 0x8888;
    // Register F10 with no modifiers
    if (RegisterHotKey(nullptr, HOTKEY_ID, 0, VK_F10)) {
        qDebug() << "Registered global hotkey F10 for click-through toggle";
        m_hotkeyRegistered = true;
        qApp->installNativeEventFilter(this);
    } else {
        qWarning() << "Failed to register global hotkey F10";
    }
#endif
}

void OverlayWindow::setClickThrough(bool on)
{
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(winId()); // ensures window is created
    if (!hwnd) {
        qWarning() << "Click-through: hwnd is null";
        return;
    }

    LONG_PTR ex = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if (on) {
        ex |= WS_EX_TRANSPARENT | WS_EX_LAYERED;
    } else {
        ex &= ~WS_EX_TRANSPARENT;
        ex |= WS_EX_LAYERED;
    }
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, ex);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    qDebug() << "Click-through (native) set to" << (on ? "ON" : "OFF");
#else
    Q_UNUSED(on);
#endif
}

void OverlayWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    // Re-apply click-through after the window is shown to ensure hwnd is valid
    applyClickThrough();
    setupAvatar(); // ensure avatar is positioned with final geometry
}

void OverlayWindow::loadConfig()
{
    // Defaults already set in m_config
    QString configPath = QCoreApplication::applicationDirPath() + QLatin1String("/config.json");
    QFile file(configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Config: could not open" << configPath << "- using defaults";
        return;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "Config: invalid JSON -" << parseError.errorString() << "- using defaults";
        return;
    }

    QJsonObject obj = doc.object();

    if (obj.contains("debug_enabled")) m_config.debugEnabled = obj.value("debug_enabled").toBool(m_config.debugEnabled);

    auto readInt = [&](const char* key, int &target) {
        if (obj.contains(key)) {
            QJsonValue v = obj.value(key);
            if (v.isDouble()) {
                int iv = v.toInt();
                if (iv > 0) {
                    target = iv;
                }
            }
        }
    };

    readInt("greet_cooldown_ms", m_config.greetCooldownMs);
    readInt("tutorial_duration_ms", m_config.tutorialDurationMs);
    readInt("subtitle_font_px", m_config.subtitleFontPx);
    readInt("subtitle_margin_px", m_config.subtitleMarginPx);

    if (obj.contains("avatar_enabled")) m_config.avatarEnabled = obj.value("avatar_enabled").toBool(m_config.avatarEnabled);
    if (obj.contains("avatar_path")) m_config.avatarPath = obj.value("avatar_path").toString(m_config.avatarPath);
}

void OverlayWindow::applyConfig()
{
    // Debug label visibility handled in updateDebugLabel
    updateDebugLabel();

    // Subtitle appearance
    if (m_subtitleView) {
        m_subtitleView->configureAppearance(m_config.subtitleFontPx > 0 ? m_config.subtitleFontPx : 16,
                                            m_config.subtitleMarginPx > 0 ? m_config.subtitleMarginPx : 50);
    }

    setupAvatar();
}

void OverlayWindow::setupAvatar()
{
    if (!m_config.avatarEnabled || m_config.avatarPath.isEmpty()) {
        if (m_avatarLabel) m_avatarLabel->hide();
        return;
    }

    QPixmap pix(m_config.avatarPath);
    if (pix.isNull()) {
        qWarning() << "Avatar: failed to load" << m_config.avatarPath;
        if (m_avatarLabel) m_avatarLabel->hide();
        return;
    }

    if (!m_avatarLabel) {
        m_avatarLabel = new QLabel(this);
        m_avatarLabel->setAttribute(Qt::WA_TranslucentBackground);
        m_avatarLabel->setAttribute(Qt::WA_ShowWithoutActivating);
    }

    // Scale avatar to reasonable height
    int targetHeight = 180;
    QPixmap scaled = pix.scaledToHeight(targetHeight, Qt::SmoothTransformation);
    m_avatarLabel->setPixmap(scaled);
    m_avatarLabel->setFixedSize(scaled.size());
    m_avatarLabel->setAttribute(Qt::WA_TransparentForMouseEvents, m_clickThrough);
    m_avatarLabel->show();

    // Position bottom-right with margin
    QRect rect = geometry();
    int margin = m_config.subtitleMarginPx > 0 ? m_config.subtitleMarginPx : 50;
    int x = rect.width() - scaled.width() - margin;
    int y = rect.height() - scaled.height() - margin;
    m_avatarLabel->move(x, y);
}

void OverlayWindow::unregisterGlobalHotkey()
{
#ifdef Q_OS_WIN
    const int HOTKEY_ID = 0x8888;
    if (m_hotkeyRegistered) {
        UnregisterHotKey(nullptr, HOTKEY_ID);
        qApp->removeNativeEventFilter(this);
        m_hotkeyRegistered = false;
    }
#endif
}

