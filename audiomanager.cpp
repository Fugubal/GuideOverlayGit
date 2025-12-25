#include "audiomanager.h"
#include <QDebug>
#include <QUrl>
#include <QDir>
#include <QTimer>
#include <QFile>

AudioManager::AudioManager(FSM *fsm, QObject *parent)
    : QObject(parent)
    , m_fsm(fsm)
    , m_player(nullptr)
    , m_audioOutput(nullptr)
    , m_isPlaying(false)
{
    m_audioOutput = new QAudioOutput(this);
    m_player = new QMediaPlayer(this);
    m_player->setAudioOutput(m_audioOutput);
    
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, &AudioManager::onMediaStatusChanged);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, &AudioManager::onPlaybackStateChanged);
}

AudioManager::~AudioManager()
{
    if (m_player) {
        m_player->stop();
    }
}

bool AudioManager::loadContent(const QString& contentPath)
{
    QFile file(contentPath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "AudioManager: Failed to open content file:" << contentPath;
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    
    if (error.error != QJsonParseError::NoError) {
        qWarning() << "AudioManager: Failed to parse content.json:" << error.errorString();
        return false;
    }

    if (!doc.isObject()) {
        qWarning() << "AudioManager: content.json is not an object";
        return false;
    }

    m_content = doc.object();
    qDebug() << "AudioManager: Loaded" << m_content.keys().size() << "clips from content.json";
    return true;
}

void AudioManager::playClip(const QString& clipId)
{
    // Safety check: ignore if in PLAYING_SILENT state
    if (!isPlayingAllowed()) {
        qDebug() << "AudioManager: Ignoring play request for" << clipId << "- in PLAYING_SILENT state";
        return;
    }

    // If already playing, ignore (cooldown handled by FSM)
    if (m_isPlaying) {
        qDebug() << "AudioManager: Already playing, ignoring" << clipId;
        return;
    }

    if (!m_content.contains(clipId)) {
        qWarning() << "AudioManager: Clip not found:" << clipId;
        return;
    }

    QJsonObject clipData = m_content[clipId].toObject();
    
    QString cnText = clipData["subtitle_cn"].toString();
    QString enText = clipData["subtitle_en"].toString();
    int durationMs = clipData["duration_ms"].toInt();
    
    QString audioCn = clipData["audio_cn"].toString();
    QString audioEn = clipData["audio_en"].toString();

    // Prepare clip info
    m_currentClip.clipId = clipId;
    m_currentClip.cnText = cnText;
    m_currentClip.enText = enText;
    m_currentClip.durationMs = durationMs;
    m_currentClip.audioFiles.clear();
    m_currentClip.audioFiles << audioCn << audioEn;
    m_currentClip.currentIndex = 0;

    // Emit clip started signal (show subtitles immediately)
    emit clipStarted(clipId, cnText, enText, durationMs);

    // Start playing (CN then EN)
    m_isPlaying = true;
    playNextAudio();
}

void AudioManager::playNextAudio()
{
    if (m_currentClip.currentIndex >= m_currentClip.audioFiles.size()) {
        // All audio files played
        QString clipId = m_currentClip.clipId;
        m_isPlaying = false;
        emit clipEnded(clipId);
        return;
    }

    QString audioFile = m_currentClip.audioFiles[m_currentClip.currentIndex];
    QUrl url;
    
    // Check if file exists
    if (QFile::exists(audioFile)) {
        url = QUrl::fromLocalFile(QDir::current().absoluteFilePath(audioFile));
    } else {
        qWarning() << "AudioManager: Audio file not found:" << audioFile << "- continuing without audio";
        // Continue to next file or end
        m_currentClip.currentIndex++;
        if (m_currentClip.currentIndex >= m_currentClip.audioFiles.size()) {
            QString clipId = m_currentClip.clipId;
            m_isPlaying = false;
            emit clipEnded(clipId);
        } else {
            // Try next file
            QTimer::singleShot(100, this, &AudioManager::playNextAudio);
        }
        return;
    }

    m_player->setSource(url);
    m_player->play();
}

void AudioManager::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    if (status == QMediaPlayer::EndOfMedia) {
        // Current audio finished, play next
        m_currentClip.currentIndex++;
        playNextAudio();
    }
}

void AudioManager::onPlaybackStateChanged(QMediaPlayer::PlaybackState state)
{
    if (state == QMediaPlayer::StoppedState && m_isPlaying) {
        // If stopped unexpectedly, try next file
        if (m_currentClip.currentIndex < m_currentClip.audioFiles.size()) {
            m_currentClip.currentIndex++;
            playNextAudio();
        }
    }
}

bool AudioManager::isPlayingAllowed() const
{
    if (!m_fsm) {
        return true; // If no FSM reference, allow (shouldn't happen)
    }
    return m_fsm->currentState() != State::PLAYING_SILENT;
}

