#pragma once
#include <QAudioDevice>
#include <QAudioOutput>
#include <QElapsedTimer>
#include <QMediaPlayer>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QVideoSink>
#include "action.pb.h"

// Media and Audio layers. Video frames are fanned out to every registered sink (preview + all outputs), so they stay
// in sync without decoding twice. The Media layer has two decoders ("channels"): the next cue starts on the idle one
// while the previous keeps playing, which is what lets video cross-fade (or any transition) into video.
class MediaEngine : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // The media on air: {} or the cue (mediacue::toMap) + {id, channel, source}. Changes when its first frame is ready.
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)   // per channel: 0..1 fade in/out of the video
    Q_PROPERTY(QVariantList blacks READ blacks NOTIFY levelsChanged)   // per channel: the fade goes to black, not to clear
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

    // Puts a media cue on the Media layer with its inspector settings. App.triggerMedia(file) does it with defaults.
    void playCue(const rv::data::Action &a);
    // Properties of the live cue edited in the inspector apply at once (volume, rate, in/out, scaling...).
    void refreshCue(const rv::data::Action &a);
    // The transition of the current change: the cue's own, else the global media transition.
    Q_INVOKABLE QVariantMap transitionFor(const QVariant &next) const;

    // The sink shows `channel` (0/1), or nothing (-1).
    Q_INVOKABLE void attach(QVideoSink *sink, int channel);
    Q_INVOKABLE void detach(QVideoSink *sink) { attach(sink, -1); }
    // layer: "media" (video layer) or "audio"
    Q_INVOKABLE void togglePlay(const QString &layer = "media");
    Q_INVOKABLE void seek(const QString &layer, qint64 ms);
    Q_INVOKABLE void skip(const QString &layer, qint64 deltaMs);
    Q_INVOKABLE void toEnd(const QString &layer, qint64 offsetMs = 0);

    QVariantMap current() const { return m_current; }
    QVariantList levels() const { return {m_ch[0].level, m_ch[1].level}; }
    QVariantList blacks() const { return {m_ch[0].black, m_ch[1].black}; }
    bool playing() const { return live().player.playbackState() == QMediaPlayer::PlayingState && hasVideo(); }
    qint64 position() const { return hasVideo() ? live().player.position() : 0; }
    qint64 duration() const { return hasVideo() ? live().player.duration() : 0; }
    bool audioPlaying() const { return m_audio.playbackState() == QMediaPlayer::PlayingState; }
    qint64 audioPosition() const { return m_audio.position(); }
    qint64 audioDuration() const { return m_audio.duration(); }
    qreal volume() const { return m_volume; }
    void setVolume(qreal v) { m_volume = std::clamp(v, 0.0, 1.0); mix(); emit stateChanged(); }
    qreal audioVolume() const { return m_audioOut.volume(); }
    void setAudioDevice(const QAudioDevice &d) { m_ch[0].out.setDevice(d); m_ch[1].out.setDevice(d); m_audioOut.setDevice(d); emit stateChanged(); }
    QAudioDevice audioDevice() const { return m_audioOut.device(); }
    void setAudioVolume(qreal v) { m_audioOut.setVolume(v); emit stateChanged(); }

    // Fade level of a video at `pos` seconds (SPEC §3.6 Fade in/out, End Behavior). Pure, for the tests.
    static qreal fadeLevel(const QVariantMap &cue, double pos, double end, bool firstPass, bool lastPass);

    // Everything audible now, for Capture. The volume of the output is the level it is heard at.
    QList<QPair<QMediaPlayer *, QAudioOutput *>> audioSources() { return {{&m_ch[0].player, &m_ch[0].out}, {&m_ch[1].player, &m_ch[1].out}, {&m_audio, &m_audioOut}}; }

signals:
    void currentChanged();
    void levelsChanged();
    void stateChanged();
    void positionChanged();
    void audioEnded();   // Audio-layer track reached its end (audio bin next/loop)
    void mediaEnded();   // the live video reached its end and does not loop

private:
    struct Channel {
        QMediaPlayer player;
        QAudioOutput out;
        QVideoSink primary;
        QList<QPointer<QVideoSink>> sinks;
        QVariantMap cue;
        qreal gain = 0, gainFrom = 0, gainTo = 0;   // audio cross-fade
        qreal level = 1;
        bool black = false, active = false, begun = false, ended = false, native = false;
        int loopsLeft = 0, pass = 0;
        double seen = -1;                           // position up to which playback markers have fired
        QElapsedTimer clock;                        // since the cue started (Loop for Time)
    };
    explicit MediaEngine(QObject *parent = nullptr);
    void sync();
    void load(int ch, const QVariantMap &cue);
    void begin(int ch);              // media is loaded: apply in point, rate, loops and play
    void reveal();                   // the pending channel has a picture: make it the live one
    void release(int ch);
    void tick();
    void atEnd(int ch);
    void markers(Channel &c, double pos);   // runs the actions of the markers just passed
    void finish(int ch);
    void configure(Channel &c);
    void mix();
    double outPoint(const Channel &c) const;
    Channel &live() { return m_ch[m_channel]; }
    const Channel &live() const { return m_ch[m_channel]; }
    bool hasVideo() const { return m_current.value("video").toBool(); }
    QMediaPlayer *player(const QString &layer) { return layer == "audio" ? &m_audio : &live().player; }

    Channel m_ch[2];
    int m_channel = 0, m_pending = -1;   // live channel; channel loading the next cue
    int m_serial = 0;
    QVariantMap m_current, m_next;       // on air; cue handed over by playCue() for the next sync()
    QString m_src, m_audioSrc;
    bool m_softRestart = false;
    qreal m_volume = 1;
    QMediaPlayer m_audio;
    QAudioOutput m_audioOut;
    QTimer m_tick, m_revealTimeout;
    QElapsedTimer m_fadeClock;
    int m_fadeMs = 0;
};
