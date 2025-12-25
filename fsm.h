#ifndef FSM_H
#define FSM_H

#include <QObject>
#include <QJsonObject>
#include <QTimer>
#include <QDateTime>

enum class State {
    HOME_IDLE,
    PASSERBY,
    SEATED_WAIT,
    TUTORIAL,
    PLAYING_SILENT
};

class FSM : public QObject
{
    Q_OBJECT

public:
    explicit FSM(int greetCooldownMs, int tutorialDurationMs, QObject *parent = nullptr);
    ~FSM();

    void handleEvent(const QJsonObject& event);
    State currentState() const { return m_currentState; }

signals:
    void stateChanged(State newState);
    void speakRequested(const QString& clipId);

private slots:
    void onTutorialTimeout();

private:
    void transitionTo(State newState);
    bool canTriggerGreet() const;
    void recordGreetTrigger();

    State m_currentState;
    QTimer *m_tutorialTimer;
    QDateTime m_lastGreetTime;
    int m_greetCooldownMs;
    int m_tutorialDurationMs;
};

#endif // FSM_H

