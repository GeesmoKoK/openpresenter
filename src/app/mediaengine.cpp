#include "mediaengine.h"
#include "appcontroller.h"
#include <QVideoFrame>

MediaEngine *MediaEngine::instance()
{
    static MediaEngine *s = new MediaEngine;
    return s;
}

MediaEngine::MediaEngine(QObject *parent) : QObject(parent)
{
    m_video.setVideoSink(&m_primary);
    m_video.setAudioOutput(&m_videoOut);
    m_audio.setAudioOutput(&m_audioOut);
    connect(&m_primary, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &f) {
        for (const auto &s : std::as_const(m_sinks))
            if (s) s->setVideoFrame(f);
    });
    for (QMediaPlayer *p : {&m_video, &m_audio}) {
        connect(p, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::stateChanged);
        connect(p, &QMediaPlayer::durationChanged, this, &MediaEngine::stateChanged);
        connect(p, &QMediaPlayer::positionChanged, this, &MediaEngine::positionChanged);
    }
    connect(&m_audio, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus st) { if (st == QMediaPlayer::EndOfMedia) emit audioEnded(); });
    connect(AppController::instance(), &AppController::layersChanged, this, &MediaEngine::sync);
}

void MediaEngine::sync()
{
    auto *app = AppController::instance();
    QString v = app->mediaIsVideo() ? app->mediaSource() : QString();
    if (v != m_videoSrc) {
        m_videoSrc = v;
        m_video.setSource(QUrl(v));
        m_video.setLoops(app->mediaLoop() ? QMediaPlayer::Infinite : 1);
        if (!v.isEmpty()) m_video.play();
        else for (const auto &s : std::as_const(m_sinks)) if (s) s->setVideoFrame({});
    }
    if (app->audioSource() != m_audioSrc) {
        m_audioSrc = app->audioSource();
        m_audio.setSource(QUrl(m_audioSrc));
        if (!m_audioSrc.isEmpty()) m_audio.play();
    }
}

void MediaEngine::addSink(QVideoSink *sink)
{
    if (sink && !m_sinks.contains(sink)) m_sinks << sink;
}

void MediaEngine::removeSink(QVideoSink *sink)
{
    m_sinks.removeAll(sink);
}

void MediaEngine::togglePlay(const QString &layer)
{
    auto *p = player(layer);
    if (p->playbackState() == QMediaPlayer::PlayingState) p->pause();
    else p->play();
}

void MediaEngine::seek(const QString &layer, qint64 ms) { player(layer)->setPosition(std::max<qint64>(0, ms)); }

void MediaEngine::skip(const QString &layer, qint64 d)
{
    auto *p = player(layer);
    p->setPosition(std::clamp<qint64>(p->position() + d, 0, std::max<qint64>(0, p->duration())));
}

void MediaEngine::toEnd(const QString &layer, qint64 offsetMs)
{
    auto *p = player(layer);
    p->setPosition(std::max<qint64>(0, p->duration() - offsetMs));
}
