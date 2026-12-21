#include "mediaengine.h"
#include "actions.h"
#include "appcontroller.h"
#include "mediacue.h"
#include "transitions.h"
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
            if (st == QMediaPlayer::LoadedMedia && !c.begun) begin(i);
            else if (st == QMediaPlayer::EndOfMedia && !c.ended) c.native ? finish(i) : atEnd(i);
            else if (st == QMediaPlayer::InvalidMedia && i == m_pending) reveal(); // shows nothing rather than keeping the old cue
        });
        connect(&c.player, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::stateChanged);
        connect(&c.player, &QMediaPlayer::durationChanged, this, &MediaEngine::stateChanged);
        connect(&c.player, &QMediaPlayer::positionChanged, this, &MediaEngine::positionChanged);
    }
    m_audio.setAudioOutput(&m_audioOut);
    connect(&m_audio, &QMediaPlayer::playbackStateChanged, this, &MediaEngine::stateChanged);
    connect(&m_audio, &QMediaPlayer::durationChanged, this, &MediaEngine::stateChanged);
    connect(&m_audio, &QMediaPlayer::positionChanged, this, &MediaEngine::positionChanged);
    connect(&m_audio, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus st) { if (st == QMediaPlayer::EndOfMedia) emit audioEnded(); });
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
            if (m_pending >= 0) { release(m_pending); m_pending = -1; m_revealTimeout.stop(); }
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
            if (m_pending >= 0 && m_pending != ch) release(m_pending);
            m_pending = ch;
            load(ch, cue);
        }
    }
    if (app->audioSource() != m_audioSrc) {
        m_audioSrc = app->audioSource();
        m_audio.setSource(QUrl(m_audioSrc));
        if (!m_audioSrc.isEmpty()) m_audio.play();
    }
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
    if (m_current.isEmpty() || m_current["uuid"].toString() != pro::uuid(a.uuid())) return;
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
    release(ch);
    c.cue = cue;
    c.active = true;
    c.level = cue["fadeIn"].toBool() && !m_softRestart ? 0 : 1;
    c.black = false;
    if (!cue["video"].toBool()) { reveal(); return; }
    m_revealTimeout.start();
    const QUrl url(cue["source"].toString());
    if (c.player.source() == url && c.player.mediaStatus() != QMediaPlayer::InvalidMedia) begin(ch); // setSource would be a no-op
    else c.player.setSource(url);
}

// Loops the decoder can do by itself are gapless; anything trimmed or faded is looped by tick().
void MediaEngine::configure(Channel &c)
{
    const QVariantMap &q = c.cue;
    const int beh = q["behavior"].toInt();
    const bool soft = q["softLoop"].toBool() && q["softLoopDuration"].toDouble() > 0;
    c.native = q["in"].toDouble() <= 0 && q["out"].toDouble() <= 0 && !soft && !q["fadeOut"].toBool();
    c.player.setPlaybackRate(q["rate"].toDouble());
    const int loops = !c.native || beh == Behavior::PLAYBACK_BEHAVIOR_STOP ? 1
                    : beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT ? q["loopCount"].toInt() : int(QMediaPlayer::Infinite);
    if (c.player.loops() != loops) c.player.setLoops(loops);
}

void MediaEngine::begin(int ch)
{
    Channel &c = m_ch[ch];
    c.begun = true;
    c.ended = false;
    c.seen = -1;
    c.pass = m_softRestart ? 1 : 0;
    if (!m_softRestart) { c.loopsLeft = c.cue["loopCount"].toInt() - 1; c.clock.start(); }
    configure(c);
    c.player.setPosition(qint64(c.cue["in"].toDouble() * 1000));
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

void MediaEngine::release(int ch)
{
    Channel &c = m_ch[ch];
    c.active = c.begun = false;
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
        if (!isLive && i != m_pending && (m_fadeMs == 0 || m_fadeClock.elapsed() > m_fadeMs + 100)) { release(i); continue; }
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
        if (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME && lastFor <= 0) { finish(i); continue; }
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
        if (!c.native && end > 0 && pos >= end - 0.02 && !c.ended) atEnd(i);
    }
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

// end of one pass of a video that tick() loops
void MediaEngine::atEnd(int ch)
{
    Channel &c = m_ch[ch];
    const int beh = c.cue["behavior"].toInt();
    const bool again = beh == Behavior::PLAYBACK_BEHAVIOR_LOOP || beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME
                    || (beh == Behavior::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT && c.loopsLeft-- > 0);
    if (!again) { finish(ch); return; }
    ++c.pass;
    c.player.setPosition(qint64(c.cue["in"].toDouble() * 1000));
    if (c.player.playbackState() != QMediaPlayer::PlayingState) c.player.play();
}

void MediaEngine::finish(int ch)
{
    Channel &c = m_ch[ch];
    c.ended = true;
    if (c.player.playbackState() == QMediaPlayer::PlayingState) c.player.pause();
    if (ch != m_channel || m_current.isEmpty()) return;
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
    if (layer != "audio") {
        if (!hasVideo()) return;
        if (live().ended) { seek(layer, qint64(live().cue["in"].toDouble() * 1000)); live().pass = 0; live().loopsLeft = live().cue["loopCount"].toInt() - 1; live().clock.start(); }
    }
    p->play();
}

void MediaEngine::seek(const QString &layer, qint64 ms)
{
    if (layer != "audio") { live().ended = false; m_tick.start(); }
    player(layer)->setPosition(std::max<qint64>(0, ms));
}

void MediaEngine::skip(const QString &layer, qint64 d)
{
    auto *p = player(layer);
    seek(layer, std::clamp<qint64>(p->position() + d, 0, std::max<qint64>(0, p->duration())));
}

void MediaEngine::toEnd(const QString &layer, qint64 offsetMs)
{
    seek(layer, player(layer)->duration() - offsetMs);
}
