#ifndef OVERLAYWINDOW_H
#define OVERLAYWINDOW_H

#include <QMainWindow>
#include <QLabel>
#include <QAbstractNativeEventFilter>
#include "eventingest.h"
#include "fsm.h"
#include "audiomanager.h"
#include "subtitleview.h"

class OverlayWindow : public QMainWindow, public QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    OverlayWindow(int screenIndex = 0, QWidget *parent = nullptr);
    ~OverlayWindow();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onEventReceived(const QJsonObject& obj);
    void onStateChanged(State newState);
    void onSpeakRequested(const QString& clipId);
    void onClipStarted(const QString& clipId, const QString& cnText, const QString& enText, int durationMs);
    void onClipEnded(const QString& clipId);

private:
    QString stateToString(State state) const;
    void updateDebugLabel();
    void setupFullScreen(int screenIndex);
    void toggleClickThrough();
    void applyClickThrough();
    void setClickThrough(bool on);
    void registerGlobalHotkey();
    void unregisterGlobalHotkey();
    void loadConfig();
    void applyConfig();
    void setupAvatar();

    QLabel *m_debugLabel;
    bool m_clickThrough;
    bool m_hotkeyRegistered;
    QLabel *m_avatarLabel;
    EventIngest *m_eventIngest;
    FSM *m_fsm;
    AudioManager *m_audioManager;
    SubtitleView *m_subtitleView;
    QString m_lastEventType;

    struct AppConfig {
        bool debugEnabled = false;
        int greetCooldownMs = 20000;
        int tutorialDurationMs = 6000;
        int subtitleFontPx = 16;
        int subtitleMarginPx = 50;
        bool avatarEnabled = false;
        QString avatarPath;
    } m_config;
};

#endif // OVERLAYWINDOW_H

