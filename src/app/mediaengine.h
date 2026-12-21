#pragma once
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QVideoSink>

// One decoder per layer; video frames are fanned out to every registered sink
// (preview + all outputs) so they stay in sync without decoding twice.
class MediaEngine : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY stateChanged)
    Q_PROPERTY(bool audioPlaying READ audioPlaying NOTIFY stateChanged)
    Q_PROPERTY(qint64 audioPosition READ audioPosition NOTIFY positionChanged)
    Q_PROPERTY(qint64 audioDuration READ audioDuration NOTIFY stateChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY stateChanged)
    Q_PROPERTY(qreal audioVolume READ audioVolume WRITE setAudioVolume NOTIFY stateChanged)
public:
    static MediaEngine *instance();
    static MediaEngine *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    Q_INVOKABLE void addSink(QVideoSink *sink);
    Q_INVOKABLE void removeSink(QVideoSink *sink);
    // layer: "media" (video layer) or "audio"
    Q_INVOKABLE void togglePlay(const QString &layer = "media");
    Q_INVOKABLE void seek(const QString &layer, qint64 ms);
    Q_INVOKABLE void skip(const QString &layer, qint64 deltaMs);
    Q_INVOKABLE void toEnd(const QString &layer, qint64 offsetMs = 0);

    bool playing() const { return m_video.playbackState() == QMediaPlayer::PlayingState; }
    qint64 position() const { return m_video.position(); }
    qint64 duration() const { return m_video.duration(); }
    bool audioPlaying() const { return m_audio.playbackState() == QMediaPlayer::PlayingState; }
    qint64 audioPosition() const { return m_audio.position(); }
    qint64 audioDuration() const { return m_audio.duration(); }
    qreal volume() const { return m_videoOut.volume(); }
    void setVolume(qreal v) { m_videoOut.setVolume(v); emit stateChanged(); }
    qreal audioVolume() const { return m_audioOut.volume(); }
    void setAudioVolume(qreal v) { m_audioOut.setVolume(v); emit stateChanged(); }

signals:
    void stateChanged();
    void positionChanged();
    void audioEnded();   // Audio-layer track reached its end (audio bin next/loop)

private:
    explicit MediaEngine(QObject *parent = nullptr);
    void sync();
    QMediaPlayer *player(const QString &layer) { return layer == "audio" ? &m_audio : &m_video; }
    QMediaPlayer m_video, m_audio;
    QAudioOutput m_videoOut, m_audioOut;
    QVideoSink m_primary;
    QList<QPointer<QVideoSink>> m_sinks;
    QString m_videoSrc, m_audioSrc;
};
