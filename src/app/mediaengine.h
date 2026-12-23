#pragma once
#include <QAudioBufferOutput>
#include <QAudioDevice>
#include <QAudioOutput>
#include <QElapsedTimer>
#include <QMediaPlayer>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QVideoSink>
#include <memory>
#include "action.pb.h"

// Media and Audio layers. Video frames are fanned out to every registered sink (preview + all outputs), so they stay
// in sync without decoding twice. The Media layer has two decoders ("channels"): the next cue starts on the idle one
// while the previous keeps playing, which is what lets video cross-fade (or any transition) into video.
// The media of announcement slides has two more of its own (channels 2 and 3), drawn inside the Announcements layer.
// Sounds (the Audio layer and the sound effects over it) are channels too, with the same in/out, rate, loops and fades.
class MediaEngine : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // The media on air: {} or the cue (mediacue::toMap) + {id, channel, source}. Changes when its first frame is ready.
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QVariantMap announcement READ announcement NOTIFY announcementChanged)   // the same for the announcements
    Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)   // per channel: 0..1 fade in/out of the video
    Q_PROPERTY(QVariantList blacks READ blacks NOTIFY levelsChanged)   // per channel: the fade goes to black, not to clear
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY stateChanged)
    Q_PROPERTY(bool announcementPlaying READ announcementPlaying NOTIFY stateChanged)
    Q_PROPERTY(qint64 announcementPosition READ announcementPosition NOTIFY positionChanged)
    Q_PROPERTY(qint64 announcementDuration READ announcementDuration NOTIFY stateChanged)
    Q_PROPERTY(bool audioPlaying READ audioPlaying NOTIFY stateChanged)
    Q_PROPERTY(qint64 audioPosition READ audioPosition NOTIFY positionChanged)
    Q_PROPERTY(qint64 audioDuration READ audioDuration NOTIFY stateChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY stateChanged)
    Q_PROPERTY(qreal audioVolume READ audioVolume WRITE setAudioVolume NOTIFY stateChanged)
    // Peaks of the Audio layer as heard (after volume and fades): [left, right], 0..1. Only while somebody shows them.
    Q_PROPERTY(bool metering READ metering WRITE setMetering NOTIFY meteringChanged)
    Q_PROPERTY(QVariantList audioPeaks READ audioPeaks NOTIFY audioPeaksChanged)
public:
    static MediaEngine *instance();
    static MediaEngine *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    // Puts a media cue on the Media layer with its inspector settings. App.triggerMedia(file) does it with defaults.
    // `announcement`: under the live announcement instead; the Media layer is not touched.
    void playCue(const rv::data::Action &a, bool announcement = false);
    // The Media layer shows (or is loading) a Foreground cue.
    bool foreground() const { return !m_media.src.isEmpty() && (m_media.pending >= 0 ? m_media.ch[m_media.pending].cue : m_media.current).value("foreground").toBool(); }
    void clearAnnouncement() { if (!m_ann.src.isEmpty()) show(m_ann, {}, {}); }
    // An audio cue on the Audio layer (its file becomes App.audioSource), or on the effects player over it. Always from the start.
    void playSound(const rv::data::Action &a, bool effect);
    void stopEffect() { release(m_snd[1]); }
    bool effectPlaying() const { return m_snd[1].player.playbackState() == QMediaPlayer::PlayingState; }
    // `seconds` after the start of the audio cue, counted as it is heard (in point and play rate)
    void seekAudioCue(double seconds) { seek("audio", qint64((m_snd[0].cue["in"].toDouble() + seconds * m_snd[0].cue.value("rate", 1.0).toDouble()) * 1000)); }
    // ms left until the end or the out point
    qint64 remaining(const QString &layer) const;
    // Properties of the live cue edited in the inspector apply at once (volume, rate, in/out, scaling...).
    void refreshCue(const rv::data::Action &a);
    // The transition of the current change: the cue's own, else the global media transition.
    Q_INVOKABLE QVariantMap transitionFor(const QVariant &next, bool announcement = false) const;

    // The sink shows `channel` (0..3), or nothing (-1).
    Q_INVOKABLE void attach(QVideoSink *sink, int channel);
    Q_INVOKABLE void detach(QVideoSink *sink) { attach(sink, -1); }
    // layer: "media" (video layer), "announcements" or "audio"
    Q_INVOKABLE void togglePlay(const QString &layer = "media");
    Q_INVOKABLE void seek(const QString &layer, qint64 ms);
    Q_INVOKABLE void skip(const QString &layer, qint64 deltaMs);
    Q_INVOKABLE qint64 endOf(const QString &layer) const { return qint64(outPoint(const_cast<MediaEngine *>(this)->channel(layer)) * 1000); }   // its out point, or the end of the file
    Q_INVOKABLE void toEnd(const QString &layer, qint64 offsetMs = 0);

    QVariantMap current() const { return m_media.current; }
    QVariantMap announcement() const { return m_ann.current; }
    QVariantList levels() const { return {m_media.ch[0].level, m_media.ch[1].level, m_ann.ch[0].level, m_ann.ch[1].level}; }
    QVariantList blacks() const { return {m_media.ch[0].black, m_media.ch[1].black, m_ann.ch[0].black, m_ann.ch[1].black}; }
    bool playing() const { return m_media.playing(); }
    qint64 position() const { return m_media.position(); }
    qint64 duration() const { return m_media.duration(); }
    bool announcementPlaying() const { return m_ann.playing(); }
    qint64 announcementPosition() const { return m_ann.position(); }
    qint64 announcementDuration() const { return m_ann.duration(); }
    bool audioPlaying() const { return m_snd[0].player.playbackState() == QMediaPlayer::PlayingState; }
    qint64 audioPosition() const { return m_snd[0].player.position(); }
    qint64 audioDuration() const { return m_snd[0].player.duration(); }
    qreal volume() const { return m_volume; }
    void setVolume(qreal v) { m_volume = std::clamp(v, 0.0, 1.0); mix(); emit stateChanged(); }
    qreal audioVolume() const { return m_audioVolume; }
    void setAudioDevice(const QAudioDevice &d) { for (VideoLayer *l : {&m_media, &m_ann}) for (Channel &c : l->ch) c.out.setDevice(d); for (Channel &c : m_snd) c.out.setDevice(d); emit stateChanged(); }
    QAudioDevice audioDevice() const { return m_snd[0].out.device(); }
    void setAudioVolume(qreal v) { m_audioVolume = std::clamp(v, 0.0, 1.0); mix(); emit stateChanged(); }
    bool metering() const { return m_metering; }
    void setMetering(bool on);
    QVariantList audioPeaks() const { return {m_peak[0], m_peak[1]}; }

    // Fade level of a video at `pos` seconds (SPEC §3.6 Fade in/out, End Behavior). Pure, for the tests.
    static qreal fadeLevel(const QVariantMap &cue, double pos, double end, bool firstPass, bool lastPass);

    // Everything audible now, for Capture. The volume of the output is the level it is heard at.
    QList<QPair<QMediaPlayer *, QAudioOutput *>> audioSources() { return {{&m_media.ch[0].player, &m_media.ch[0].out}, {&m_media.ch[1].player, &m_media.ch[1].out}, {&m_snd[0].player, &m_snd[0].out},
                                                                         {&m_ann.ch[0].player, &m_ann.ch[0].out}, {&m_ann.ch[1].player, &m_ann.ch[1].out}}; }
    // The decoded sound of audioSources()[i], 48 kHz stereo float, before its volume. A player has room for one tap, so the
    // meters and Capture share it: connect to it, and hold it (one bit each) while listening. Its signal comes from another thread.
    enum Listener { Meter = 1, Recorder = 2 };
    QAudioBufferOutput *tap(int source);
    void hold(int source, Listener who, bool on);
    static QAudioFormat tapFormat();

signals:
    void currentChanged();
    void announcementChanged();
    void levelsChanged();
    void stateChanged();
    void positionChanged();
    void audioEnded();   // the Audio-layer track reached its end and does not loop
    void mediaEnded(const QString &file);          // the live video reached its end and does not loop
    void announcementEnded(const QString &file);   // the same for the video of the announcements
    void effectChanged();
    void meteringChanged();
    void audioPeaksChanged();

private:
    struct VideoLayer;
    struct Channel {
        VideoLayer *layer = nullptr;                // null: a sound
        QMediaPlayer player;
        QAudioOutput out;
        QVideoSink primary;
        QList<QPointer<QVideoSink>> sinks;
        QVariantMap cue;
        qreal gain = 0, gainFrom = 0, gainTo = 0;   // audio cross-fade
        qreal level = 1;
        bool black = false, active = false, begun = false, ended = false, native = false;
        int loopsLeft = 0, pass = 0;
        qint64 from = -1;                           // seek asked for before the file was loaded
        double seen = -1;                           // position up to which playback markers have fired
        QElapsedTimer clock;                        // since the cue started (Loop for Time)
    };
    // Two channels that take turns: the Media layer, or the media of the announcements.
    struct VideoLayer {
        Channel ch[2];
        int first = 0;                              // number of ch[0] for attach()
        int channel = 0, pending = -1;              // live channel; channel loading the next cue
        QVariantMap current;                        // on air
        QString src;
        bool softRestart = false;
        QTimer revealTimeout;
        QElapsedTimer fadeClock;
        int fadeMs = 0;
        Channel &live() { return ch[channel]; }
        const Channel &live() const { return ch[channel]; }
        bool hasVideo() const { return current.value("video").toBool(); }
        bool playing() const { return live().player.playbackState() == QMediaPlayer::PlayingState && hasVideo(); }
        qint64 position() const { return hasVideo() ? live().player.position() : 0; }
        qint64 duration() const { return hasVideo() ? live().player.duration() : 0; }
    };
    explicit MediaEngine(QObject *parent = nullptr);
    void sync();
    void show(VideoLayer &l, const QString &src, QVariantMap cue);   // src empty: clears it
    void changed(VideoLayer &l) { if (&l == &m_ann) emit announcementChanged(); else emit currentChanged(); }
    void load(VideoLayer &l, int ch, const QVariantMap &cue);
    void loadSound(Channel &c, const QVariantMap &cue, const QUrl &src);
    void begin(Channel &c);          // media is loaded: apply in point, rate, loops and play
    void reveal(VideoLayer &l);      // the pending channel has a picture: make it the live one
    void release(Channel &c);
    void tick();
    bool tickVideo(VideoLayer &l);   // false: nothing to follow
    bool tickSound(Channel &c);      // false: nothing to follow
    void atEnd(Channel &c);
    void markers(Channel &c, double pos);   // runs the actions of the markers just passed
    void finish(Channel &c);
    void meter();
    void refreshTap();
    bool isSound(const Channel &c) const { return !c.layer; }
    void configure(Channel &c);
    void mix();
    double outPoint(const Channel &c) const;
    QMediaPlayer *player(const QString &layer) { return &channel(layer).player; }
    Channel &channel(const QString &layer) { return layer == "audio" ? m_snd[0] : layer == "announcements" ? m_ann.live() : m_media.live(); }

    VideoLayer m_media, m_ann;
    Channel m_snd[2];                    // Audio layer, sound effects
    int m_serial = 0;
    QVariantMap m_next, m_nextSound;     // cues handed over by playCue() and playSound() for the next sync()
    QString m_audioSrc;
    qreal m_volume = 1, m_audioVolume = 1;
    std::unique_ptr<QAudioBufferOutput> m_taps[5];
    int m_held[5] = {};
    bool m_metering = false;
    qreal m_peak[2] = {}, m_heard[2] = {};   // shown; loudest since the last time they were shown
    QTimer m_meterTimer;
    QTimer m_tick;
};
