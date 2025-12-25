#ifndef AUDIOMANAGER_H
#define AUDIOMANAGER_H

#include <QObject>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QJsonObject>
#include <QJsonDocument>
#include <QFile>
#include <QQueue>
#include <QStringList>
#include "fsm.h"

class AudioManager : public QObject
{
    Q_OBJECT

public:
    explicit AudioManager(FSM *fsm, QObject *parent = nullptr);
    ~AudioManager();

    bool loadContent(const QString& contentPath = "content.json");
    void playClip(const QString& clipId);

signals:
    void clipStarted(const QString& clipId, const QString& cnText, const QString& enText, int durationMs);
    void clipEnded(const QString& clipId);

private slots:
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void onPlaybackStateChanged(QMediaPlayer::PlaybackState state);

private:
    void playNextAudio();
    bool isPlayingAllowed() const;

    FSM *m_fsm;
    QMediaPlayer *m_player;
    QAudioOutput *m_audioOutput;
    QJsonObject m_content;
    
    struct ClipInfo {
        QString clipId;
        QString cnText;
        QString enText;
        int durationMs;
        QStringList audioFiles; // [cn, en]
        int currentIndex;
    };
    
    ClipInfo m_currentClip;
    bool m_isPlaying;
};

#endif // AUDIOMANAGER_H

