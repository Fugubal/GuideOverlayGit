#include "fsm.h"
#include <QDebug>

FSM::FSM(int greetCooldownMs, int tutorialDurationMs, QObject *parent)
    : QObject(parent)
    , m_currentState(State::HOME_IDLE)
    , m_tutorialTimer(nullptr)
    , m_greetCooldownMs(greetCooldownMs)
    , m_tutorialDurationMs(tutorialDurationMs)
{
    m_tutorialTimer = new QTimer(this);
    m_tutorialTimer->setSingleShot(true);
    connect(m_tutorialTimer, &QTimer::timeout, this, &FSM::onTutorialTimeout);
}

FSM::~FSM()
{
}

void FSM::handleEvent(const QJsonObject& event)
{
    if (!event.contains("type") || !event["type"].isString()) {
        return;
    }

    QString eventType = event["type"].toString();
    qDebug() << "FSM: Handling event" << eventType << "in state" << static_cast<int>(m_currentState);

    // Handle PersonInterested
    if (eventType == "PersonInterested") {
        if (m_currentState == State::HOME_IDLE) {
            if (canTriggerGreet()) {
                transitionTo(State::PASSERBY);
                recordGreetTrigger();
                emit speakRequested("greet_invite");
            }
        }
        // Hard constraint: ignore PersonInterested while in PLAYING_SILENT
        // (no action needed, just return)
        return;
    }

    // Handle SeatStartPressed
    if (eventType == "SeatStartPressed") {
        if (m_currentState == State::PASSERBY) {
            transitionTo(State::TUTORIAL);
            emit speakRequested("tutorial_start");
            // Start timer to auto-transition to PLAYING_SILENT after 6 seconds
            m_tutorialTimer->start(m_tutorialDurationMs);
        }
        return;
    }

    // Handle SessionStarted - transition from any state
    if (eventType == "SessionStarted") {
        m_tutorialTimer->stop(); // Stop tutorial timer if running
        transitionTo(State::PLAYING_SILENT);
        return;
    }

    // Handle SessionEnded
    if (eventType == "SessionEnded") {
        if (m_currentState == State::PLAYING_SILENT) {
            m_tutorialTimer->stop(); // Stop tutorial timer if running
            transitionTo(State::HOME_IDLE);
        }
        return;
    }

    // Handle HostStateChanged
    if (eventType == "HostStateChanged") {
        if (event.contains("state") && event["state"].isString()) {
            QString stateValue = event["state"].toString();
            
            if (stateValue == "PLAYING") {
                m_tutorialTimer->stop(); // Stop tutorial timer if running
                transitionTo(State::PLAYING_SILENT);
            } else if (stateValue == "HOME") {
                if (m_currentState == State::PLAYING_SILENT) {
                    m_tutorialTimer->stop(); // Stop tutorial timer if running
                    transitionTo(State::HOME_IDLE);
                }
            }
        }
        return;
    }
}

void FSM::transitionTo(State newState)
{
    if (m_currentState != newState) {
        State oldState = m_currentState;
        m_currentState = newState;
        qDebug() << "FSM: State transition" << static_cast<int>(oldState) << "->" << static_cast<int>(newState);
        emit stateChanged(newState);
    }
}

bool FSM::canTriggerGreet() const
{
    if (m_lastGreetTime.isNull()) {
        return true;
    }
    
    qint64 elapsedMs = m_lastGreetTime.msecsTo(QDateTime::currentDateTime());
    return elapsedMs >= m_greetCooldownMs;
}

void FSM::recordGreetTrigger()
{
    m_lastGreetTime = QDateTime::currentDateTime();
}

void FSM::onTutorialTimeout()
{
    qDebug() << "FSM: Tutorial timeout, transitioning to PLAYING_SILENT";
    transitionTo(State::PLAYING_SILENT);
}

