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
    for (int i = 0; i < 2; ++i) {
        Channel &c = m_ch[i];
        c.player.setVideoSink(&c.primary);
        c.player.setAudioOutput(&c.out);
        c.out.setVolume(0);
        connect(&c.primary, &QVideoSink::videoFrameChanged, this, [this, i](const QVideoFrame &f) {
            if (!f.isValid()) return; // stopping sends an empty frame: "Stop" holds the last picture
            for (const auto &s : std::as_const(m_ch[i].sinks)) if (s) s->setVideoFrame(f);
            if (i == m_pending && m_ch[i].begun) reveal();
        });
        connect(&c.player, &QMediaPlayer::mediaStatusChanged, this, [this, i](QMediaPlayer::MediaStatus st) {
            Channel &c = m_ch[i];
            if (!c.active) return;
            if (st == QMediaPlayer::LoadedMedia && !c.begun) begin(c);
            else if (st == QMediaPlayer::EndOfMedia && !c.ended) c.native ? finish(c) : atEnd(c);
            else if (st == QMediaPlayer::InvalidMedia && i == m_pending) reveal(); // shows nothing rather than keeping the old cue
        });
        connect(&c.player, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::stateChanged);
        connect(&c.player, &QMediaPlayer::durationChanged, this, &MediaEngine::stateChanged);
        connect(&c.player, &QMediaPlayer::positionChanged, this, &MediaEngine::positionChanged);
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
    m_revealTimeout.setSingleShot(true);
    m_revealTimeout.setInterval(1500);
    connect(&m_revealTimeout, &QTimer::timeout, this, &MediaEngine::reveal);
    connect(AppController::instance(), &AppController::layersChanged, this, &MediaEngine::sync);
}

void MediaEngine::sync()
{
    auto *app = AppController::instance();
    const QString src = app->mediaSource();
    if (src != m_src || !m_next.isEmpty()) {
        m_src = src;
        QVariantMap cue = m_next;
        m_next.clear();
        if (src.isEmpty()) {
            if (m_pending >= 0) { release(m_ch[m_pending]); m_pending = -1; m_revealTimeout.stop(); }
            if (!m_current.isEmpty()) {
                const int gone = m_channel;
                m_fadeMs = int(transitionFor({}).value("duration").toDouble() * 1000);
                m_current.clear();
                m_channel = 1 - gone;
                m_ch[gone].gainFrom = m_ch[gone].gain; m_ch[gone].gainTo = 0;
                m_fadeClock.start();
                m_tick.start();
                emit currentChanged();
                emit stateChanged();
                emit positionChanged();
            }
        } else {
            const QString file = AppController::toLocalFile(src);
            if (cue.isEmpty()) {
                auto a = mediacue::make(file, !app->mediaLoop());
                a.mutable_media()->set_layer_type(rv::data::Action::LAYER_TYPE_BACKGROUND);
                cue = mediacue::toMap(a);
            }
            cue["source"] = src;
            cue["video"] = app->mediaIsVideo();
            const int ch = m_current.isEmpty() ? m_channel : 1 - m_channel; // after a clear the other one may still be fading out
            if (m_pending >= 0 && m_pending != ch) release(m_ch[m_pending]);
            m_pending = ch;
            load(ch, cue);
        }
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

void MediaEngine::playCue(const rv::data::Action &a)
{
    const QVariantMap cue = mediacue::toMap(a);
    const QString file = cue["file"].toString();
    if (file.isEmpty()) return;
    // the same cue is already on air: re-trigger setting decides
    if (m_src == QUrl::fromLocalFile(file).toString() && !m_current.isEmpty() && m_current.value("uuid") == cue["uuid"]
        && !(cue["video"].toBool() && mediacue::retriggers(cue))) return;
    m_next = cue;
    m_softRestart = false;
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
    if (m_current.isEmpty() || m_current["uuid"].toString() != id) return;
    QVariantMap cue = mediacue::toMap(a);
    for (const char *k : {"id", "channel", "source", "video"}) cue[k] = m_current[k];
    m_current = cue;
    Channel &c = live();
    c.cue = cue;
    if (hasVideo()) { configure(c); mix(); }
    emit currentChanged();
}

QVariantMap MediaEngine::transitionFor(const QVariant &next) const
{
    const QVariantMap n = next.toMap();
    if (m_softRestart && !n.isEmpty()) return Transitions::make("dissolve", n["softLoopDuration"].toDouble());
    const QVariantMap own = n["transition"].toMap();
    return own.isEmpty() ? Transitions::instance()->media() : own;
}

void MediaEngine::load(int ch, const QVariantMap &cue)
{
    Channel &c = m_ch[ch];
    release(c);
    c.cue = cue;
    c.active = true;
    c.level = cue["fadeIn"].toBool() && !m_softRestart ? 0 : 1;
    c.black = false;
    if (!cue["video"].toBool()) { reveal(); return; }
    m_revealTimeout.start();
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
    const bool soft = m_softRestart && !isSound(c);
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

void MediaEngine::reveal()
{
    if (m_pending < 0) return;
    m_revealTimeout.stop();
    const int ch = m_pending, old = 1 - ch;
    m_pending = -1;
    m_channel = ch;
    m_ch[ch].begun = true;
    m_current = m_ch[ch].cue;
    m_current["id"] = ++m_serial;
    m_current["channel"] = ch;
    m_fadeMs = int(transitionFor(m_current).value("duration").toDouble() * 1000);
    m_ch[old].gainFrom = m_ch[old].gain; m_ch[old].gainTo = 0;
    m_ch[ch].gainFrom = 0; m_ch[ch].gainTo = 1;
    m_fadeClock.start();
    m_tick.start();
    emit levelsChanged();
    emit currentChanged();
    m_softRestart = false;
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
    for (Channel &c : m_ch) {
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

void MediaEngine::tick()
{
    const qreal t = m_fadeMs > 0 ? std::min(1.0, qreal(m_fadeClock.elapsed()) / m_fadeMs) : 1.0;
    bool busy = false, levelled = false;
    for (int i = 0; i < 2; ++i) {
        Channel &c = m_ch[i];
        if (!c.active) continue;
        const bool isLive = i == m_channel && !m_current.isEmpty();
        if (i != m_pending) c.gain = c.gainFrom + (c.gainTo - c.gainFrom) * t;
        // the outgoing one stops once its transition is over (a little later: the picture may still be on its last frames)
        if (!isLive && i != m_pending && (m_fadeMs == 0 || m_fadeClock.elapsed() > m_fadeMs + 100)) { release(c); continue; }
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
        if (soft > 0 && again && isLive && m_pending < 0 && end > 0 && pos >= end - soft - 0.1) { // 0.1: time to open the other decoder
            m_softRestart = true;
            const int next = 1 - i;
            m_pending = next;
            m_ch[next].loopsLeft = c.loopsLeft - 1;
            m_ch[next].clock = c.clock;
            load(next, c.cue);
            continue;
        }
        if (isLive) markers(c, pos);
        if (!c.native && end > 0 && pos >= end - 0.02 && !c.ended) atEnd(c);
    }
    for (Channel &c : m_snd) busy |= tickSound(c);
    mix();
    if (levelled) emit levelsChanged();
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
    if (!run.isEmpty()) QTimer::singleShot(0, this, [run] { Actions::instance()->runMaps(run); });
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
    if (&c != &live() || m_current.isEmpty()) return;
    switch (c.cue["end"].toInt()) {
    case Behavior::END_BEHAVIOR_STOP_ON_BLACK:
    case Behavior::END_BEHAVIOR_FADE_TO_BLACK: c.level = 0; c.black = true; emit levelsChanged(); break;
    case Behavior::END_BEHAVIOR_STOP_ON_CLEAR:
    case Behavior::END_BEHAVIOR_FADE_TO_CLEAR: AppController::instance()->clearMedia(); break;
    default: break; // holds the last frame
    }
    emit stateChanged();
    emit mediaEnded();
}

void MediaEngine::attach(QVideoSink *sink, int channel)
{
    if (!sink) return;
    for (Channel &c : m_ch) c.sinks.removeAll(sink);
    if (channel < 0 || channel > 1) { sink->setVideoFrame({}); return; }
    m_ch[channel].sinks.removeAll(nullptr);
    m_ch[channel].sinks << sink;
    if (const QVideoFrame f = m_ch[channel].primary.videoFrame(); f.isValid()) sink->setVideoFrame(f); // paused or just revealed
}

void MediaEngine::togglePlay(const QString &layer)
{
    auto *p = player(layer);
    if (p->playbackState() == QMediaPlayer::PlayingState) { p->pause(); return; }
    Channel &c = channel(layer);
    if (isSound(c) ? !c.begun : !hasVideo()) return;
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
    const Channel &c = layer == "audio" ? m_snd[0] : live();
    return (layer == "audio" || hasVideo()) ? std::max<qint64>(0, qint64(outPoint(c) * 1000) - c.player.position()) : 0;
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
