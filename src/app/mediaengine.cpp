#include "mediaengine.h"
#include "actions.h"
#include "appcontroller.h"
#include "mediacue.h"
#include "transitions.h"
#include <QAudioBuffer>
#include <QVideoFrame>

using Behavior = rv::data::Action::MediaType;

MediaEngine *MediaEngine::instance()
{
    static MediaEngine *s = new MediaEngine;
    return s;
}

MediaEngine::MediaEngine(QObject *parent) : QObject(parent)
{
    m_ann.first = 2;
    for (VideoLayer *l : {&m_media, &m_ann}) {
        for (int i = 0; i < 2; ++i) {
            Channel &c = l->ch[i];
            c.layer = l;
            c.player.setVideoSink(&c.primary);
            c.player.setAudioOutput(&c.out);
            c.out.setVolume(0);
            connect(&c.primary, &QVideoSink::videoFrameChanged, this, [this, l, i](const QVideoFrame &f) {
                if (!f.isValid()) return; // stopping sends an empty frame: "Stop" holds the last picture
                for (const auto &s : std::as_const(l->ch[i].sinks)) if (s) s->setVideoFrame(f);
                if (i == l->pending && l->ch[i].begun) reveal(*l);
            });
            connect(&c.player, &QMediaPlayer::mediaStatusChanged, this, [this, l, i](QMediaPlayer::MediaStatus st) {
                Channel &c = l->ch[i];
                if (!c.active) return;
                if (st == QMediaPlayer::LoadedMedia && !c.begun) begin(c);
                else if (st == QMediaPlayer::EndOfMedia && !c.ended) c.native ? finish(c) : atEnd(c);
                else if (st == QMediaPlayer::InvalidMedia && i == l->pending) reveal(*l); // shows nothing rather than keeping the old cue
            });
            connect(&c.player, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::stateChanged);
            connect(&c.player, &QMediaPlayer::durationChanged, this, &MediaEngine::stateChanged);
            connect(&c.player, &QMediaPlayer::positionChanged, this, &MediaEngine::positionChanged);
        }
        l->revealTimeout.setSingleShot(true);
        l->revealTimeout.setInterval(1500);
        connect(&l->revealTimeout, &QTimer::timeout, this, [this, l] { reveal(*l); });
    }
    for (Channel &c : m_snd) {
        c.player.setAudioOutput(&c.out);
        connect(&c.player, &QMediaPlayer::mediaStatusChanged, this, [this, &c](QMediaPlayer::MediaStatus st) {
            if (!c.active) return;
            if (st == QMediaPlayer::LoadedMedia && !c.begun) begin(c);
            else if (st == QMediaPlayer::EndOfMedia && !c.ended) c.native ? finish(c) : atEnd(c);
        });
        connect(&c.player, &QMediaPlayer::playbackStateChanged, this, [this, &c](QMediaPlayer::PlaybackState s) { if (s == QMediaPlayer::PlayingState && c.active) m_tick.start(); });
    }
    connect(&m_snd[0].player, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::stateChanged);
    connect(&m_snd[0].player, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::refreshTap);
    connect(&m_snd[0].player, &QMediaPlayer::durationChanged, this, &MediaEngine::stateChanged);
    connect(&m_snd[0].player, &QMediaPlayer::positionChanged, this, &MediaEngine::positionChanged);
    connect(&m_snd[1].player, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::effectChanged);
    m_meterTimer.setInterval(40);
    connect(&m_meterTimer, &QTimer::timeout, this, &MediaEngine::meter);
    m_tick.setInterval(15);
    m_tick.setTimerType(Qt::PreciseTimer);
    connect(&m_tick, &QTimer::timeout, this, &MediaEngine::tick);
    connect(AppController::instance(), &AppController::layersChanged, this, &MediaEngine::sync);
}

void MediaEngine::show(VideoLayer &l, const QString &src, QVariantMap cue)
{
    l.src = src;
    if (src.isEmpty()) {
        if (l.pending >= 0) { release(l.ch[l.pending]); l.pending = -1; l.revealTimeout.stop(); }
        if (l.current.isEmpty()) return;
        const int gone = l.channel;
        l.fadeMs = int(transitionFor({}).value("duration").toDouble() * 1000);
        l.current.clear();
        l.channel = 1 - gone;
        l.ch[gone].gainFrom = l.ch[gone].gain; l.ch[gone].gainTo = 0;
        l.fadeClock.start();
        m_tick.start();
        changed(l);
        emit stateChanged();
        emit positionChanged();
        return;
    }
    cue["source"] = src;
    cue["video"] = AppController::isVideoFile(src);
    const int ch = l.current.isEmpty() ? l.channel : 1 - l.channel; // after a clear the other one may still be fading out
    if (l.pending >= 0 && l.pending != ch) release(l.ch[l.pending]);
    l.pending = ch;
    load(l, ch, cue);
}

void MediaEngine::sync()
{
    auto *app = AppController::instance();
    if (const QString src = app->mediaSource(); src != m_media.src || !m_next.isEmpty()) {
        QVariantMap cue = std::exchange(m_next, {});
        if (cue.isEmpty() && !src.isEmpty()) {
            auto a = mediacue::make(AppController::toLocalFile(src), !app->mediaLoop());
            a.mutable_media()->set_layer_type(rv::data::Action::LAYER_TYPE_BACKGROUND);
            cue = mediacue::toMap(a);
        }
        show(m_media, src, cue);
    }
    if (app->audioSource() != m_audioSrc || !m_nextSound.isEmpty()) {
        m_audioSrc = app->audioSource();
        const QVariantMap cue = std::exchange(m_nextSound, {});
        if (m_audioSrc.isEmpty()) { release(m_snd[0]); m_snd[0].player.setSource({}); }
        else loadSound(m_snd[0], cue.isEmpty() ? QVariantMap{{"rate", 1.0}} : cue, QUrl(m_audioSrc));
    }
}

void MediaEngine::playSound(const rv::data::Action &a, bool effect)
{
    const QVariantMap cue = mediacue::toMap(a);
    const QString file = cue["file"].toString();
    if (file.isEmpty()) return;
    if (effect) { loadSound(m_snd[1], cue, QUrl::fromLocalFile(file)); return; }
    m_nextSound = cue;
    AppController::instance()->triggerAudio(file);
}

void MediaEngine::loadSound(Channel &c, const QVariantMap &cue, const QUrl &src)
{
    release(c);
    c.cue = cue;
    c.active = true;
    c.gain = 1;
    if (c.player.source() != src) c.player.setSource(src);
    else if (const auto st = c.player.mediaStatus(); st == QMediaPlayer::InvalidMedia) { c.player.setSource({}); c.player.setSource(src); }
    else if (st != QMediaPlayer::LoadingMedia) begin(c);
}

void MediaEngine::playCue(const rv::data::Action &a, bool announcement)
{
    const QVariantMap cue = mediacue::toMap(a);
    const QString file = cue["file"].toString();
    if (file.isEmpty()) return;
    VideoLayer &l = announcement ? m_ann : m_media;
    const QString src = QUrl::fromLocalFile(file).toString();
    // the same cue is already on air: re-trigger setting decides
    if (l.src == src && !l.current.isEmpty() && l.current.value("uuid") == cue["uuid"]
        && !(cue["video"].toBool() && mediacue::retriggers(cue))) return;
    l.softRestart = false;
    if (announcement) { show(l, src, cue); return; }
    m_next = cue;
    AppController::instance()->triggerMedia(file, cue["behavior"].toInt() != Behavior::PLAYBACK_BEHAVIOR_STOP);
}

void MediaEngine::refreshCue(const rv::data::Action &a)
{
    const QString id = pro::uuid(a.uuid());
    for (Channel &c : m_snd) {
        if (!c.active || c.cue["uuid"].toString() != id) continue;
        c.cue = mediacue::toMap(a);
        if (!c.begun) continue;
        c.loopsLeft = c.cue["loopCount"].toInt() - 1 - c.pass;
        configure(c);
        mix();
        m_tick.start();
    }
    for (VideoLayer *l : {&m_media, &m_ann}) {
        if (l->current.isEmpty() || l->current["uuid"].toString() != id) continue;
        QVariantMap cue = mediacue::toMap(a);
        for (const char *k : {"id", "channel", "source", "video"}) cue[k] = l->current[k];
        l->current = cue;
        l->live().cue = cue;
        if (l->hasVideo()) { configure(l->live()); mix(); }
        changed(*l);
    }
}

QVariantMap MediaEngine::transitionFor(const QVariant &next, bool announcement) const
{
    const QVariantMap n = next.toMap();
    if ((announcement ? m_ann : m_media).softRestart && !n.isEmpty()) return Transitions::make("dissolve", n["softLoopDuration"].toDouble());
    const QVariantMap own = n["transition"].toMap();
    return own.isEmpty() ? Transitions::instance()->media() : own;
}

void MediaEngine::load(VideoLayer &l, int ch, const QVariantMap &cue)
{
    Channel &c = l.ch[ch];
    release(c);
    c.cue = cue;
    c.active = true;
    c.level = cue["fadeIn"].toBool() && !l.softRestart ? 0 : 1;
    c.black = false;
    if (!cue["video"].toBool()) { reveal(l); return; }
    l.revealTimeout.start();
    const QUrl url(cue["source"].toString());
    if (c.player.source() == url && c.player.mediaStatus() != QMediaPlayer::InvalidMedia) begin(c); // setSource would be a no-op
    else c.player.setSource(url);
}

// Loops the decoder can do by itself are gapless; anything trimmed or faded is looped by tick().
void MediaEngine::configure(Channel &c)
{
    const QVariantMap &q = c.cue;
    const int beh = q["behavior"].toInt();
    const bool soft = q["softLoop"].toBool() && q["softLoopDuration"].toDouble() > 0;
    c.native = q["in"].toDouble() <= 0 && q["out"].toDouble() <= 0 && !soft && !q["fadeOut"].toBool() && !q["fadeIn"].toBool()
            && (!isSound(c) || beh == Behavior::PLAYBACK_BEHAVIOR_LOOP);   // the passes of a sound are counted here
    c.player.setPlaybackRate(q["rate"].toDouble());
    const int loops = !c.native || beh == Behavior::PLAYBACK_BEHAVIOR_STOP ? 1
                    : beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT ? q["loopCount"].toInt() : int(QMediaPlayer::Infinite);
    if (c.player.loops() != loops) c.player.setLoops(loops);
}

void MediaEngine::begin(Channel &c)
{
    const bool soft = c.layer && c.layer->softRestart;
    c.begun = true;
    c.ended = false;
    c.seen = -1;
    c.pass = soft ? 1 : 0;
    if (!soft) { c.loopsLeft = c.cue["loopCount"].toInt() - 1; c.clock.start(); }
    configure(c);
    if (isSound(c)) { c.level = fadeLevel(c.cue, c.cue["in"].toDouble(), 0, true, false); mix(); }   // no loud first moment
    c.player.setPosition(c.from >= 0 ? std::exchange(c.from, -1) : qint64(c.cue["in"].toDouble() * 1000));
    c.player.play();
    m_tick.start();
}

void MediaEngine::reveal(VideoLayer &l)
{
    if (l.pending < 0) return;
    l.revealTimeout.stop();
    const int ch = l.pending, old = 1 - ch;
    l.pending = -1;
    l.channel = ch;
    l.ch[ch].begun = true;
    l.current = l.ch[ch].cue;
    l.current["id"] = ++m_serial;
    l.current["channel"] = l.first + ch;
    l.fadeMs = int(transitionFor(l.current, &l == &m_ann).value("duration").toDouble() * 1000);
    l.ch[old].gainFrom = l.ch[old].gain; l.ch[old].gainTo = 0;
    l.ch[ch].gainFrom = 0; l.ch[ch].gainTo = 1;
    l.fadeClock.start();
    m_tick.start();
    emit levelsChanged();
    changed(l);
    l.softRestart = false;
    emit stateChanged();
    emit positionChanged();
}

void MediaEngine::release(Channel &c)
{
    c.active = c.begun = c.ended = false;
    c.from = -1;
    c.gain = c.gainFrom = c.gainTo = 0;
    c.out.setVolume(0);
    c.player.stop();
    for (const auto &s : std::as_const(c.sinks)) if (s) s->setVideoFrame({});
}

double MediaEngine::outPoint(const Channel &c) const
{
    const double d = c.player.duration() / 1000.0, o = c.cue["out"].toDouble();
    return o > c.cue["in"].toDouble() && (o < d || d <= 0) ? o : d;
}

qreal MediaEngine::fadeLevel(const QVariantMap &cue, double pos, double end, bool firstPass, bool lastPass)
{
    qreal l = 1;
    const double in = cue["fadeInDuration"].toDouble();
    if (firstPass && cue["fadeIn"].toBool() && in > 0) l = std::min(l, (pos - cue["in"].toDouble()) / in);
    if (lastPass && end > 0) {
        const bool fadeEnd = cue["end"].toInt() >= Behavior::END_BEHAVIOR_FADE_TO_BLACK;
        const double out = cue["fadeOut"].toBool() ? cue["fadeOutDuration"].toDouble() : fadeEnd ? 1.0 : 0.0;
        if (out > 0) l = std::min(l, (end - pos) / out);
    }
    return std::clamp(l, 0.0, 1.0);
}

void MediaEngine::mix()
{
    for (VideoLayer *l : {&m_media, &m_ann}) for (Channel &c : l->ch) {
        const float v = float(m_volume * c.cue.value("volume", 1.0).toDouble() * c.gain * c.level);
        if (!qFuzzyCompare(1 + c.out.volume(), 1 + v)) c.out.setVolume(v);
    }
    for (Channel &c : m_snd) {
        const float v = float((&c == &m_snd[0] ? m_audioVolume : 1) * c.cue.value("volume", 1.0).toDouble() * c.gain * c.level);
        if (!qFuzzyCompare(1 + c.out.volume(), 1 + v)) c.out.setVolume(v);
    }
}

bool MediaEngine::tickSound(Channel &c)
{
    if (!c.active || !c.begun || c.ended) return false;
    const bool cut = c.cue["out"].toDouble() > 0, fades = c.cue["fadeIn"].toBool() || c.cue["fadeOut"].toBool();
    if (!cut && !fades && c.level == 1) return false;
    const double pos = c.player.position() / 1000.0, end = outPoint(c), rate = std::max(0.1, c.cue["rate"].toDouble());
    const int beh = c.cue["behavior"].toInt();
    const bool last = beh == Behavior::PLAYBACK_BEHAVIOR_STOP || (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT && c.loopsLeft <= 0)
                   || (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME && c.clock.elapsed() / 1000.0 + (end - pos) / rate >= c.cue["loopTime"].toDouble());
    c.level = fadeLevel(c.cue, pos, end, c.pass == 0, last);
    if (cut && end > 0 && pos >= end - 0.02) atEnd(c);
    return c.player.playbackState() == QMediaPlayer::PlayingState;
}

bool MediaEngine::tickVideo(VideoLayer &l)
{
    const qreal t = l.fadeMs > 0 ? std::min(1.0, qreal(l.fadeClock.elapsed()) / l.fadeMs) : 1.0;
    bool busy = false, levelled = false;
    for (int i = 0; i < 2; ++i) {
        Channel &c = l.ch[i];
        if (!c.active) continue;
        const bool isLive = i == l.channel && !l.current.isEmpty();
        if (i != l.pending) c.gain = c.gainFrom + (c.gainTo - c.gainFrom) * t;
        // the outgoing one stops once its transition is over (a little later: the picture may still be on its last frames)
        if (!isLive && i != l.pending && (l.fadeMs == 0 || l.fadeClock.elapsed() > l.fadeMs + 100)) { release(c); continue; }
        busy = true;
        if (!c.cue["video"].toBool() || !c.begun || c.ended) continue;
        const double pos = c.player.position() / 1000.0, end = outPoint(c);
        const int beh = c.cue["behavior"].toInt();
        const bool again = beh == Behavior::PLAYBACK_BEHAVIOR_LOOP || (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT && (c.native || c.loopsLeft > 0))
                        || beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME;
        const double lastFor = beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME ? c.cue["loopTime"].toDouble() - c.clock.elapsed() / 1000.0 : 0;
        // Loop for Time ends by the clock, wherever the video is
        const qreal level = beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME ? fadeLevel(c.cue, pos, pos + lastFor, c.pass == 0, true)
                                                                            : fadeLevel(c.cue, pos, end, c.pass == 0, !again);
        const bool black = c.cue["end"].toInt() == Behavior::END_BEHAVIOR_FADE_TO_BLACK && !(c.pass == 0 && c.cue["fadeIn"].toBool() && pos - c.cue["in"].toDouble() < c.cue["fadeInDuration"].toDouble());
        if (level != c.level || black != c.black) { c.level = level; c.black = black; levelled = true; }
        if (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME && lastFor <= 0) { finish(c); continue; }
        const double soft = c.cue["softLoop"].toBool() ? std::min(c.cue["softLoopDuration"].toDouble(), (end - c.cue["in"].toDouble()) / 2) : 0;
        if (soft > 0 && again && isLive && l.pending < 0 && end > 0 && pos >= end - soft - 0.1) { // 0.1: time to open the other decoder
            l.softRestart = true;
            const int next = 1 - i;
            l.pending = next;
            l.ch[next].loopsLeft = c.loopsLeft - 1;
            l.ch[next].clock = c.clock;
            load(l, next, c.cue);
            continue;
        }
        if (isLive) markers(c, pos);
        if (!c.native && end > 0 && pos >= end - 0.02 && !c.ended) atEnd(c);
    }
    if (levelled) emit levelsChanged();
    return busy;
}

void MediaEngine::tick()
{
    bool busy = tickVideo(m_media);
    busy |= tickVideo(m_ann);
    for (Channel &c : m_snd) busy |= tickSound(c);
    mix();
    if (!busy) m_tick.stop();
}

void MediaEngine::markers(Channel &c, double pos)
{
    const double in = c.cue["in"].toDouble(), from = c.seen < 0 || (pos < c.seen && pos - in < 0.5) ? in - 1e-3 : c.seen; // start, or a new pass
    if (pos == c.seen) return;
    c.seen = pos;
    if (pos < from || pos - from > 1) return;   // a jump runs nothing
    QVariantList run;                           // collected first: an action may change the cue
    for (const auto &v : c.cue["markers"].toList()) {
        const QVariantMap m = v.toMap();
        if (const double at = m["time"].toDouble(); at > from && at <= pos) run += m["actions"].toList();
    }
    if (!run.isEmpty()) QTimer::singleShot(0, this, [run, ann = c.layer == &m_ann] { Actions::instance()->runMaps(run, ann); });
}

// end of one pass of a video or sound that the decoder does not loop by itself
void MediaEngine::atEnd(Channel &c)
{
    const int beh = c.cue["behavior"].toInt();
    // a video ends when the time is over (tick()); a sound plays the pass that is running to its end
    const bool again = beh == Behavior::PLAYBACK_BEHAVIOR_LOOP || (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME && (!isSound(c) || c.clock.elapsed() < c.cue["loopTime"].toDouble() * 1000))
                    || (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT && c.loopsLeft-- > 0);
    if (!again) { finish(c); return; }
    ++c.pass;
    c.player.setPosition(qint64(c.cue["in"].toDouble() * 1000));
    if (c.player.playbackState() != QMediaPlayer::PlayingState) c.player.play();
}

void MediaEngine::finish(Channel &c)
{
    c.ended = true;
    if (c.player.playbackState() == QMediaPlayer::PlayingState) c.player.pause();
    if (isSound(c)) { if (&c == &m_snd[0]) emit audioEnded(); return; }
    VideoLayer &l = *c.layer;
    if (&c != &l.live() || l.current.isEmpty()) return;
    const QString file = c.cue["file"].toString();
    switch (c.cue["end"].toInt()) {
    case Behavior::END_BEHAVIOR_STOP_ON_BLACK:
    case Behavior::END_BEHAVIOR_FADE_TO_BLACK: c.level = 0; c.black = true; emit levelsChanged(); break;
    case Behavior::END_BEHAVIOR_STOP_ON_CLEAR:
    case Behavior::END_BEHAVIOR_FADE_TO_CLEAR: if (&l == &m_ann) clearAnnouncement(); else AppController::instance()->clearMedia(true); break;
    default: break; // holds the last frame
    }
    emit stateChanged();
    if (&l == &m_ann) emit announcementEnded(file); else emit mediaEnded(file);
}

void MediaEngine::attach(QVideoSink *sink, int channel)
{
    if (!sink) return;
    for (VideoLayer *l : {&m_media, &m_ann}) for (Channel &c : l->ch) c.sinks.removeAll(sink);
    if (channel < 0 || channel > 3) { sink->setVideoFrame({}); return; }
    Channel &c = (channel < m_ann.first ? m_media : m_ann).ch[channel % 2];
    c.sinks.removeAll(nullptr);
    c.sinks << sink;
    if (const QVideoFrame f = c.primary.videoFrame(); f.isValid()) sink->setVideoFrame(f); // paused or just revealed
}

void MediaEngine::togglePlay(const QString &layer)
{
    auto *p = player(layer);
    if (p->playbackState() == QMediaPlayer::PlayingState) { p->pause(); return; }
    Channel &c = channel(layer);
    if (isSound(c) ? !c.begun : !c.layer->hasVideo()) return;
    if (c.ended) { seek(layer, 0); c.pass = 0; c.loopsLeft = c.cue["loopCount"].toInt() - 1; c.clock.start(); }
    p->play();
}

void MediaEngine::seek(const QString &layer, qint64 ms)
{
    Channel &c = channel(layer);
    ms = std::max(qint64(c.cue["in"].toDouble() * 1000), ms);   // what is before the in point is not part of the cue
    if (isSound(c) && c.active && !c.begun) { c.from = ms; return; }
    c.ended = false;
    m_tick.start();
    c.player.setPosition(ms);
}

void MediaEngine::skip(const QString &layer, qint64 d)
{
    auto *p = player(layer);
    seek(layer, std::clamp<qint64>(p->position() + d, 0, std::max<qint64>(0, p->duration())));
}

void MediaEngine::toEnd(const QString &layer, qint64 offsetMs)
{
    seek(layer, qint64(outPoint(channel(layer)) * 1000) - offsetMs);
}

qint64 MediaEngine::remaining(const QString &layer) const
{
    const Channel &c = const_cast<MediaEngine *>(this)->channel(layer);
    return (isSound(c) || c.layer->hasVideo()) ? std::max<qint64>(0, qint64(outPoint(c) * 1000) - c.player.position()) : 0;
}

// ---------------------------------------------------------------- taps and meters

QAudioFormat MediaEngine::tapFormat()
{
    QAudioFormat f;
    f.setSampleRate(48000);
    f.setChannelConfig(QAudioFormat::ChannelConfigStereo);
    f.setSampleFormat(QAudioFormat::Float);
    return f;
}

QAudioBufferOutput *MediaEngine::tap(int source)
{
    if (!m_taps[source]) m_taps[source] = std::make_unique<QAudioBufferOutput>(tapFormat());
    return m_taps[source].get();
}

void MediaEngine::hold(int source, Listener who, bool on)
{
    const int was = m_held[source];
    m_held[source] = on ? was | who : was & ~who;
    if (!was != !m_held[source]) audioSources()[source].first->setAudioBufferOutput(m_held[source] ? tap(source) : nullptr);
}

void MediaEngine::setMetering(bool on)
{
    if (on == m_metering) return;
    m_metering = on;
    // `this` as context: the buffers arrive on the audio thread and are looked at on this one
    if (on) connect(tap(2), &QAudioBufferOutput::audioBufferReceived, this, [this](const QAudioBuffer &b) {
        if (b.format() != tapFormat()) return;
        const float *d = b.constData<float>();
        for (qsizetype i = 0; i + 1 < b.sampleCount(); i += 2) for (int k : {0, 1}) m_heard[k] = std::max(m_heard[k], qreal(std::abs(d[i + k])));
    });
    else disconnect(tap(2), nullptr, this, nullptr);
    refreshTap();
    emit meteringChanged();
}

// Metered only while it plays; the timer goes on until the bars have fallen.
void MediaEngine::refreshTap()
{
    const bool on = m_metering && audioPlaying();
    hold(2, Meter, on);
    if (on) m_meterTimer.start();
}

void MediaEngine::meter()
{
    const bool on = m_metering && audioPlaying();
    const qreal v = on ? m_snd[0].out.isMuted() ? 0 : m_snd[0].out.volume() : 0;
    const qreal before[2] = {m_peak[0], m_peak[1]};
    for (int k : {0, 1}) {
        const qreal now = std::min(1.0, std::exchange(m_heard[k], 0) * v), falling = m_peak[k] * 0.8;   // up at once, down in about half a second
        m_peak[k] = std::max(now, falling < 0.001 ? 0 : falling);
    }
    if (before[0] != m_peak[0] || before[1] != m_peak[1]) emit audioPeaksChanged();
    if (!on && m_peak[0] == 0 && m_peak[1] == 0) m_meterTimer.stop();
}
