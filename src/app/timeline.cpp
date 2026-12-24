#include "timeline.h"
#include "actions.h"
#include "appcontroller.h"
#include "audiobin.h"
#include "docstore.h"
#include "macros.h"
#include "mediaengine.h"
#include "mediaplaylists.h"
#include "messages.h"
#include "prodoc.h"
#include "props.h"
#include "screens.h"
#include <QFileInfo>

using TL = rv::data::Presentation::Timeline;
using rv::data::Action;

static constexpr double kMaxSeconds = 24 * 3600;

Timeline *Timeline::instance()
{
    static Timeline *s = new Timeline;
    return s;
}

Timeline::Timeline(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(20);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Timeline::advance);
    connect(MediaEngine::instance(), &MediaEngine::audioEnded, this, [this] { for (Run &r : m_run) r.audioEnded = r.audio; });

    connect(DocStore::instance(), &DocStore::documentRenamed, this, [this](const QString &from, const QString &to) { for (Run &r : m_run) if (r.path == from) r.path = to; });

    // recording: what the operator triggers, not what slides, macros or this timeline trigger in turn
    auto *app = AppController::instance();
    auto onAir = [this](const QVariantMap &m) { if (!Actions::instance()->busy()) record(Actions::fromMap(m)); };
    connect(app, &AppController::cueTriggered, this, [this](const QString &path, int cue) {
        if (m_firing || Actions::instance()->busy()) return;
        for (Run &r : m_run) if (r.path == path && r.recording && r.playing) { addSlide(path, cue, mark(r)); return; }
    });
    connect(app, &AppController::clearRequested, this, [this, onAir](const QString &l) {
        if (l == "presentationTimeline" || l == "announcementsTimeline") { stop(m_run[l == "announcementsTimeline"].path); return; }
        static const QHash<QString, int> layers = {{"all", 0}, {"audio", 1}, {"media", 2}, {"livevideo", 3}, {"props", 4}, {"slide", 5}, {"messages", 7}};
        if (l == "all" && !m_firing && !Actions::instance()->busy())   // or its next cue would put things back
            for (const Run &r : m_run) if (!r.recording) stop(r.path);
        if (layers.contains(l)) onAir({{"type", "clear"}, {"layer", layers[l]}, {"enabled", true}});
    });
    connect(MediaPlaylists::instance(), &MediaPlaylists::triggered, this, [this](const Action &a) { record(a); });
    connect(AudioPlaylists::instance(), &AudioPlaylists::triggered, this, [this](const Action &a) { record(a); });
    connect(Macros::instance(), &Macros::triggered, this, [onAir](const QString &id) {
        QString name;
        for (const auto &m : Macros::instance()->allMacros()) if (m.toMap()["uuid"] == id) name = m.toMap()["name"].toString();
        onAir({{"type", "macro"}, {"enabled", true}, {"target", id}, {"targetName", name}});
    });
    connect(Props::instance(), &Props::shown, this, [onAir](const QString &id, const QString &name) { onAir({{"type", "prop"}, {"enabled", true}, {"target", id}, {"targetName", name}}); });
    connect(Messages::instance(), &Messages::shown, this, [onAir](const QString &id, const QString &name) { onAir({{"type", "message"}, {"enabled", true}, {"target", id}, {"targetName", name}}); });
}

// ---------------------------------------------------------------- document

const google::protobuf::RepeatedPtrField<TL::Cue> &Timeline::cuesOf(const TL &t) { return t.cues_v2_size() ? t.cues_v2() : t.cues(); }

QList<int> Timeline::due(const TL &t, double from, double to)
{
    QList<int> l;
    const auto &c = cuesOf(t);
    for (int i = 0; i < c.size(); ++i) if (c[i].trigger_time() >= from && c[i].trigger_time() < to) l << i;
    std::stable_sort(l.begin(), l.end(), [&](int a, int b) { return c[a].trigger_time() < c[b].trigger_time(); });
    return l;
}

static int cueIndex(const rv::data::Presentation &p, const TL::Cue &c)
{
    if (c.has_cue_id()) for (int i = 0; i < p.cues_size(); ++i) if (pro::uuid(p.cues(i).uuid()) == pro::uuid(c.cue_id())) return i;
    return -1;
}

void Timeline::edit(const QString &path, const std::function<void(TL &)> &f)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc) return;
    TL *t = doc->mutable_timeline();
    if (!t->cues_v2_size()) *t->mutable_cues_v2() = t->cues();
    f(*t);
    *t->mutable_cues() = t->cues_v2();   // older versions read the first list
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
    changed();
}

void Timeline::insert(const QString &path, TL::Cue c)
{
    c.set_trigger_time(std::clamp(c.trigger_time(), 0.0, kMaxSeconds));
    edit(path, [&](TL &t) {
        if (!(t.duration() > 0)) t.set_duration(60);   // what the panel shows, and what Play takes
        if (t.duration() < c.trigger_time() + 1) t.set_duration(c.trigger_time() + 1);
        *t.add_cues_v2() = c;
    });
}

void Timeline::addSlide(const QString &path, int cue, double time)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc || cue < 0 || cue >= doc->cues_size()) return;
    TL::Cue c;
    c.set_trigger_time(time);
    *c.mutable_cue_id() = doc->cues(cue).uuid();
    insert(path, c);
}

static TL::Cue actionCue(const Action &a, double time)
{
    TL::Cue c;
    c.set_trigger_time(time);
    c.set_name(a.name().empty() ? Actions::describe(Actions::toMap(a)).toStdString() : a.name());
    *c.mutable_action() = a;
    pro::newUuid(c.mutable_action()->mutable_uuid());
    c.mutable_action()->set_isenabled(true);
    return c;
}

void Timeline::addMedia(const QString &path, int binIndex, double time)
{
    if (const auto *a = MediaPlaylists::instance()->action(binIndex)) insert(path, actionCue(*a, time));
}

void Timeline::addAction(const QString &path, const QVariantMap &m, double time) { insert(path, actionCue(Actions::fromMap(m), time)); }

void Timeline::move(const QString &path, int index, double time)
{
    edit(path, [&](TL &t) { if (index >= 0 && index < t.cues_v2_size()) t.mutable_cues_v2(index)->set_trigger_time(std::clamp(time, 0.0, std::max(0.0, t.duration()))); });
}

void Timeline::remove(const QString &path, int index)
{
    edit(path, [&](TL &t) { if (index >= 0 && index < t.cues_v2_size()) t.mutable_cues_v2()->DeleteSubrange(index, 1); });
}

void Timeline::clear(const QString &path) { edit(path, [](TL &t) { t.clear_cues_v2(); t.clear_cues(); }); }

void Timeline::set(const QString &path, const QString &key, const QVariant &v)
{
    edit(path, [&](TL &t) {
        if (key == "duration") t.set_duration(std::clamp(v.toDouble(), 0.0, kMaxSeconds));
        else if (key == "loop") t.set_loop(v.toBool());
        else if (key == "timecode") t.set_timecode_enable(v.toBool());
        else if (key == "offset") t.set_timecode_offset(std::clamp(v.toDouble(), 0.0, kMaxSeconds));
        else if (key == "audio" && v.toString().isEmpty()) t.clear_audio_action();
        else if (key == "audio") *t.mutable_audio_action() = Actions::fromMap({{"type", "audio"}, {"enabled", true}, {"file", AppController::toLocalFile(v.toString())}});
    });
}

QVariantMap Timeline::state(const QString &path) const
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc) return {};
    const Run *r = running(path);
    const auto &t = doc->timeline();
    return {{"position", r ? r->pos : 0.0}, {"playing", r && r->playing}, {"recording", r && r->recording}, {"duration", t.duration()}, {"loop", t.loop()},
            {"timecode", t.timecode_enable()}, {"offset", t.timecode_offset()},
            {"audio", t.has_audio_action() ? QFileInfo(Actions::toMap(t.audio_action())["file"].toString()).fileName() : QString()}};
}

QVariantList Timeline::cues(const QString &path) const
{
    QVariantList out;
    auto *doc = DocStore::instance()->get(path);
    if (!doc) return out;
    const auto &list = cuesOf(doc->timeline());
    const auto refs = pro::slidesInOrder(*doc, AppController::instance()->arrangementOf(path));
    for (int i : due(doc->timeline(), -1, 1e12)) {
        const auto &c = list[i];
        QVariantMap m{{"index", i}, {"time", c.trigger_time()}, {"name", QString::fromStdString(c.name())}, {"cue", cueIndex(*doc, c)}, {"color", QColor(Qt::gray)}};
        if (c.has_action()) {
            const QVariantMap a = Actions::toMap(c.action());
            const QString type = a["type"].toString();
            m["track"] = type == "media" || type == "videoInput" ? 1 : type == "audio" ? 2 : 3;
            if (c.name().empty()) m["name"] = Actions::describe(a);
        } else {
            m["track"] = 0;
            for (int n = 0; n < refs.size(); ++n)
                if (refs[n].cueIndex == m["cue"].toInt()) { m["name"] = QString("%1  %2").arg(n + 1).arg(refs[n].groupName); if (refs[n].groupColor.isValid()) m["color"] = refs[n].groupColor; break; }
            if (m["cue"].toInt() < 0) m["name"] = tr("Missing slide");
        }
        out << m;
    }
    return out;
}

// ---------------------------------------------------------------- transport

const Timeline::Run *Timeline::running(const QString &path) const
{
    for (const Run &r : m_run) if (!path.isEmpty() && r.path == path) return &r;
    return nullptr;
}

Timeline::Run &Timeline::run(const QString &path)
{
    const auto *scr = Screens::instance();
    Run &r = m_run[scr->isAnnouncement(path) || (scr->announcementPath() == path && AppController::instance()->livePath() != path) ? 1 : 0];
    if (r.path != path) { stop(r.path); r = {}; r.path = path; }
    return r;
}

bool Timeline::sounds(const Run &r) { return r.audio && AppController::instance()->audioSource() == r.source; }

void Timeline::toggle(const QString &path)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc) return;
    Run &r = run(path);
    if (r.playing) { stop(path); return; }
    if (!(doc->timeline().duration() > 0)) edit(path, [](TL &t) { t.set_duration(60); });
    if (r.pos >= doc->timeline().duration()) r.pos = 0;
    r.playing = true;
    r.item = AppController::instance()->itemFor(path);   // whatever is selected later
    if (doc->timeline().has_audio_action()) {
        AudioPlaylists::instance()->playAction(doc->timeline().audio_action());
        r.audio = true;
        r.source = AppController::instance()->audioSource();
        r.audioEnded = false;
        if (r.pos > 0) MediaEngine::instance()->seekAudioCue(r.pos);
    }
    if (!m_timer.isActive()) { m_clock.start(); m_timer.start(); }
    changed();
}

void Timeline::stop(const QString &path)
{
    for (Run &r : m_run) {
        if (path.isEmpty() || r.path != path || !r.playing) continue;
        r.playing = r.recording = false;
        const bool own = sounds(r);
        r.audio = false;
        if (own) { m_firing = true; AppController::instance()->clearAudio(); m_firing = false; }
    }
    changed();
}

void Timeline::seek(const QString &path, double seconds)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc) return;
    Run &r = run(path);
    r.pos = std::clamp(seconds, 0.0, std::max(0.0, doc->timeline().duration()));
    if (sounds(r)) MediaEngine::instance()->seekAudioCue(r.pos);
    changed();
}

void Timeline::setRecording(const QString &path, bool on)
{
    if (!DocStore::instance()->get(path)) return;
    run(path).recording = on;
    changed();
}

void Timeline::advance()
{
    const double dt = m_clock.restart() / 1000.0;
    bool any = false;
    for (Run &r : m_run) {
        if (!r.playing) continue;
        auto *doc = DocStore::instance()->get(r.path);
        if (!doc) { r.playing = false; continue; }
        any = true;
        const double from = r.pos, end = doc->timeline().duration();
        r.pos += dt;
        if (r.recording && r.pos >= end) edit(r.path, [&](TL &t) { t.set_duration(std::min(kMaxSeconds, r.pos + 10)); }); // recording goes on past the end
        else if (r.pos >= end) {
            fire(r, from, end + 1e-6);
            if (!r.playing) continue; // a cue stopped it
            if (doc->timeline().loop() && end > 0.1) {
                r.pos = 0;
                if (const bool ended = std::exchange(r.audioEnded, false); r.audio && ended && (sounds(r) || AppController::instance()->audioSource().isEmpty())) { m_firing = true; AudioPlaylists::instance()->playAction(doc->timeline().audio_action()); m_firing = false; }
                else if (sounds(r)) MediaEngine::instance()->seekAudioCue(0);
            } else { stop(r.path); r.pos = end; }
            continue;
        }
        fire(r, from, r.pos);
    }
    if (!any) m_timer.stop();
    changed();
}

void Timeline::fire(Run &r, double from, double to)
{
    const auto *doc = DocStore::instance()->get(r.path);
    if (!doc) return;
    const QString path = r.path;
    QList<TL::Cue> list;                                   // copies: a cue may edit or close the document
    for (int i : due(doc->timeline(), from, to)) list << cuesOf(doc->timeline())[i];
    m_firing = true;
    for (const auto &c : std::as_const(list)) {
        doc = DocStore::instance()->get(path);
        if (!doc || r.path != path || !r.playing) break;
        if (c.has_action()) { if (c.action().isenabled()) Actions::instance()->run(c.action(), &r == &m_run[1]); }
        else if (const int i = cueIndex(*doc, c); i >= 0) {
            if (r.item.first.isEmpty()) AppController::instance()->trigger(path, i);
            else AppController::instance()->triggerAs(path, i, -1, r.item.first, r.item.second);
        }
    }
    m_firing = false;
}

void Timeline::record(const Action &a)
{
    if (m_firing) return;
    for (Run &r : m_run) if (r.recording && r.playing) { insert(r.path, actionCue(a, mark(r))); return; }
}
