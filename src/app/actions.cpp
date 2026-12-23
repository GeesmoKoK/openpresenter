#include "actions.h"
#include <QScopedValueRollback>
#include <QScopeGuard>
#include "appcontroller.h"
#include "audiobin.h"
#include "cleargroups.h"
#include "docstore.h"
#include "macros.h"
#include "mediaengine.h"
#include "messages.h"
#include "notifications.h"
#include "midi.h"
#include "prodoc.h"
#include "props.h"
#include "screens.h"
#include "schedule.h"
#include "timers.h"
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>

using rv::data::Action;
using AT = rv::data::Action;

static QString qs(const std::string &s) { return QString::fromStdString(s); }

static void putTarget(QVariantMap &m, const rv::data::CollectionElementType &id)
{
    m["target"] = pro::uuid(id.parameter_uuid());
    m["targetName"] = qs(id.parameter_name());
}

static void getTarget(const QVariantMap &m, rv::data::CollectionElementType *id)
{
    if (!m.contains("target")) return;
    QString u = m.value("target").toString();
    if (u.isEmpty()) id->clear_parameter_uuid(); else id->mutable_parameter_uuid()->set_string(u.toStdString());
    id->set_parameter_name(m.value("targetName").toString().toStdString());
}

QVariantMap Actions::toMap(const Action &a)
{
    std::string raw;
    a.SerializeToString(&raw);
    QVariantMap m{{"uuid", pro::uuid(a.uuid())}, {"name", qs(a.name())}, {"enabled", a.isenabled()}, {"delay", a.delay_time()},
                  {"raw", QString::fromLatin1(QByteArray::fromStdString(raw).toBase64())}};
    switch (a.ActionTypeData_case()) {
    case Action::kMedia: {
        const auto &md = a.media();
        m["file"] = pro::resolveUrl(md.element().url(), DocStore::instance()->mediaDirs());
        if (m["file"].toString().isEmpty()) m["file"] = qs(md.element().url().absolute_string());
        if (md.has_audio()) {
            m["type"] = "audio";
            m["sound"] = md.audio().audio_type() == AT::MediaType::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND;
            m["loop"] = md.audio().playback_behavior() == AT::MediaType::PLAYBACK_BEHAVIOR_LOOP;
        } else if (md.has_live_video()) {
            m["type"] = "videoInput";
            const auto &lv = md.element().live_video().live_video();
            m["inputDevice"] = qs(lv.video_device().unique_id());
            m["inputName"] = a.name().empty() ? qs(lv.video_device().name()) : qs(a.name());
            m["inputIndex"] = lv.live_video_index();
        }
        else {
            m["type"] = "media";
            m["foreground"] = md.layer_type() == AT::LAYER_TYPE_FOREGROUND;
            m["loop"] = md.video().playback_behavior() == AT::MediaType::PLAYBACK_BEHAVIOR_LOOP;
        }
        break;
    }
    case Action::kTimer:
        m["type"] = "timer";
        putTarget(m, a.timer().timer_identification());
        m["op"] = int(a.timer().action_type());
        m["increment"] = a.timer().increment_amount();
        m["setConfig"] = a.timer().has_timer_configuration();
        m["duration"] = timermath::formatHms(a.timer().timer_configuration().countdown().duration());
        break;
    case Action::kClear:
        m["type"] = "clear";
        m["layer"] = int(a.clear().target_layer());
        m["announcements"] = a.clear().content_destination() == AT::CONTENT_DESTINATION_ANNOUNCEMENTS;
        break;
    case Action::kClearGroup: m["type"] = "clearGroup"; putTarget(m, a.clear_group().identification()); break;
    case Action::kProp:
        m["type"] = "prop";
        putTarget(m, a.prop().identification());
        m["clear"] = a.prop().has_clear();
        m["autoClear"] = a.prop().trigger().auto_clear_enabled();
        m["followsDuration"] = a.prop().trigger().auto_clear_follows_prop_duration();
        m["autoClearSeconds"] = a.prop().trigger().auto_clear_duration();
        break;
    case Action::kMessage: {
        m["type"] = "message";
        putTarget(m, a.message().message_identificaton());
        QVariantMap tokens;
        for (const auto &v : a.message().content()) if (v.has_text()) tokens[qs(v.token_name())] = qs(v.text().value());
        m["tokens"] = tokens;
        break;
    }
    case Action::kMacro: m["type"] = "macro"; putTarget(m, a.macro().identification()); break;
    case Action::kAudienceLook: m["type"] = "look"; putTarget(m, a.audience_look().identification()); break;
    case Action::kMask: m["type"] = "mask"; putTarget(m, a.mask().identification()); break;
    case Action::kStage: {
        m["type"] = "stageLayout"; m["slideTarget"] = int(a.stage().slide_target());
        QVariantList l;
        for (const auto &s : a.stage().stage_screen_assignments()) {
            QVariantMap scr, lay;
            putTarget(scr, s.screen()); putTarget(lay, s.layout());
            l << QVariantMap{{"screen", scr}, {"layout", lay}};
        }
        m["assignments"] = l;
        break;
    }
    case Action::kSlideDestination: m["type"] = "slideDestination"; m["slideTarget"] = int(a.slide_destination().slide_target()); break;
    case Action::kPlaylistItem:
        m["type"] = a.type() == AT::ACTION_TYPE_AUDIO_BIN_PLAYLIST ? "audioBinPlaylist" : a.type() == AT::ACTION_TYPE_MEDIA_BIN_PLAYLIST ? "mediaBinPlaylist" : "libraryPlaylist";
        m["playlist"] = pro::uuid(a.playlist_item().playlist_uuid());
        m["playlistName"] = qs(a.playlist_item().playlist_name());
        m["item"] = pro::uuid(a.playlist_item().item_uuid());
        m["itemName"] = qs(a.playlist_item().item_name());
        m["selectPlaylist"] = a.playlist_item().select_playlist();
        break;
    case Action::kPresentationDocument:
        m["type"] = "presentation";
        putTarget(m, a.presentation_document().identification());
        m["announcements"] = a.presentation_document().content_destination() == AT::CONTENT_DESTINATION_ANNOUNCEMENTS;
        break;
    case Action::kTransportControl:
        m["type"] = "transport";
        m["command"] = a.transport_control().has_play() ? "play" : a.transport_control().has_pause() ? "pause" : "jump";
        m["time"] = a.transport_control().jumptotime().time();
        break;
    case Action::kCommunication: {
        const auto &c = a.communication();
        m["type"] = "communication";
        putTarget(m, c.device_identification());
        m["noteOn"] = c.midi_command().state() == AT::CommunicationType::MIDICommand::STATE_ON;
        m["channel"] = c.midi_command().channel();
        m["note"] = c.midi_command().note();
        m["velocity"] = c.midi_command().intensity();
        break;
    }
    case Action::kCapture: m["type"] = "capture"; m["start"] = a.capture().has_start(); break;
    case Action::kAudioInput: m["type"] = "audioInput"; m["index"] = a.audio_input().index(); break;
    case Action::kSlide: m["type"] = a.slide().has_prop() ? "propSlide" : "slide"; break;
    case Action::kBackground: m["type"] = "background"; break;
    case Action::kExternalPresentation: m["type"] = "externalPresentation"; break;
    case Action::kMultiScreen: m["type"] = "multiScreen"; break;
    default: m["type"] = "unknown"; break;
    }
    return m;
}

Action Actions::fromMap(const QVariantMap &m)
{
    Action a;
    const QByteArray raw = QByteArray::fromBase64(m.value("raw").toString().toLatin1());
    if (!raw.isEmpty()) a.ParseFromArray(raw.constData(), int(raw.size()));
    if (!a.has_uuid()) pro::newUuid(a.mutable_uuid());
    if (m.contains("name")) a.set_name(m["name"].toString().toStdString());
    a.set_isenabled(m.value("enabled", true).toBool());
    a.set_delay_time(m.value("delay", 0).toDouble());
    const QString t = m.value("type").toString();
    if (t == "media" || t == "audio") {
        a.set_type(AT::ACTION_TYPE_MEDIA);
        auto *md = a.mutable_media();
        QString f = AppController::toLocalFile(m.value("file").toString());
        if (!f.isEmpty() && pro::resolveUrl(md->element().url(), DocStore::instance()->mediaDirs()) != f) {
            pro::setFileUrl(md->mutable_element()->mutable_url(), f);
            if (!md->element().has_uuid()) pro::newUuid(md->mutable_element()->mutable_uuid());
        }
        const auto beh = m.value("loop").toBool() ? AT::MediaType::PLAYBACK_BEHAVIOR_LOOP : AT::MediaType::PLAYBACK_BEHAVIOR_STOP;
        if (t == "audio") {
            md->mutable_audio()->set_audio_type(m.value("sound").toBool() ? AT::MediaType::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND : AT::MediaType::Audio::MEDIA_ACTION_AUDIO_TYPE_TUNE);
            if (m.value("loop").toBool() != (md->audio().playback_behavior() == AT::MediaType::PLAYBACK_BEHAVIOR_LOOP)) md->mutable_audio()->set_playback_behavior(beh);
        } else {
            md->set_layer_type(m.value("foreground").toBool() ? AT::LAYER_TYPE_FOREGROUND : AT::LAYER_TYPE_BACKGROUND);
            // "loop" is a tick box here: leave Loop for Count / Time (Media Inspector) alone unless it changed
            if (AppController::isVideoFile(f)) { if (!md->has_video() || m.value("loop").toBool() != (md->video().playback_behavior() == AT::MediaType::PLAYBACK_BEHAVIOR_LOOP)) md->mutable_video()->set_playback_behavior(beh); }
            else if (!md->has_video()) md->mutable_image();
        }
    } else if (t == "timer") {
        a.set_type(AT::ACTION_TYPE_TIMER);
        auto *tm = a.mutable_timer();
        getTarget(m, tm->mutable_timer_identification());
        tm->set_action_type(AT::TimerType::TimerAction(m.value("op").toInt()));
        tm->set_increment_amount(m.value("increment").toDouble());
        if (m.value("setConfig").toBool()) {
            auto *c = tm->mutable_timer_configuration();
            if (const auto *timer = Timers::instance()->find(m.value("target").toString()); timer && !tm->has_timer_configuration()) *c = timer->configuration();
            if (!c->has_countdown_to_time() && !c->has_elapsed_time()) c->mutable_countdown()->set_duration(timermath::parseDuration(m.value("duration").toString()));
        } else tm->clear_timer_configuration();
    } else if (t == "clear") {
        a.set_type(AT::ACTION_TYPE_CLEAR);
        a.mutable_clear()->set_target_layer(AT::ClearType::ClearTargetLayer(m.value("layer").toInt()));
        a.mutable_clear()->set_content_destination(m.value("announcements").toBool() ? AT::CONTENT_DESTINATION_ANNOUNCEMENTS : AT::CONTENT_DESTINATION_GLOBAL);
    } else if (t == "clearGroup") { a.set_type(AT::ACTION_TYPE_CLEAR_GROUP); getTarget(m, a.mutable_clear_group()->mutable_identification()); }
    else if (t == "prop") {
        a.set_type(AT::ACTION_TYPE_PROP);
        getTarget(m, a.mutable_prop()->mutable_identification());
        if (m.value("clear").toBool()) a.mutable_prop()->mutable_clear();
        else {
            auto *tr = a.mutable_prop()->mutable_trigger();
            tr->set_auto_clear_enabled(m.value("autoClear").toBool());
            tr->set_auto_clear_follows_prop_duration(m.value("followsDuration").toBool());
            tr->set_auto_clear_duration(m.value("autoClearSeconds").toDouble());
        }
    } else if (t == "message") {
        a.set_type(AT::ACTION_TYPE_MESSAGE);
        auto *mt = a.mutable_message();
        getTarget(m, mt->mutable_message_identificaton());
        const QVariantMap tokens = m.value("tokens").toMap();
        for (auto it = tokens.begin(); it != tokens.end(); ++it) {
            rv::data::Message::TokenValue *v = nullptr;
            for (auto &x : *mt->mutable_content()) if (qs(x.token_name()) == it.key()) v = &x;
            if (!v) { v = mt->add_content(); v->set_token_name(it.key().toStdString()); }
            v->mutable_text()->set_value(it.value().toString().toStdString());
        }
    } else if (t == "macro") { a.set_type(AT::ACTION_TYPE_MACRO); getTarget(m, a.mutable_macro()->mutable_identification()); }
    else if (t == "look") { a.set_type(AT::ACTION_TYPE_AUDIENCE_LOOK); getTarget(m, a.mutable_audience_look()->mutable_identification()); }
    else if (t == "mask") { a.set_type(AT::ACTION_TYPE_MASK); getTarget(m, a.mutable_mask()->mutable_identification()); }
    else if (t == "stageLayout") {
        a.set_type(AT::ACTION_TYPE_STAGE_LAYOUT);
        a.mutable_stage()->set_slide_target(AT::StageLayoutType::SlideTarget(m.value("slideTarget").toInt()));
        a.mutable_stage()->clear_stage_screen_assignments();
        for (const auto &v : m.value("assignments").toList()) {
            auto *s = a.mutable_stage()->add_stage_screen_assignments();
            getTarget(v.toMap().value("screen").toMap(), s->mutable_screen());
            getTarget(v.toMap().value("layout").toMap(), s->mutable_layout());
        }
    }
    else if (t == "slideDestination") { a.set_type(AT::ACTION_TYPE_SLIDE_DESTINATION); a.mutable_slide_destination()->set_slide_target(AT::StageLayoutType::SlideTarget(m.value("slideTarget").toInt())); }
    else if (t == "audioBinPlaylist" || t == "mediaBinPlaylist" || t == "libraryPlaylist") {
        a.set_type(t == "audioBinPlaylist" ? AT::ACTION_TYPE_AUDIO_BIN_PLAYLIST : t == "mediaBinPlaylist" ? AT::ACTION_TYPE_MEDIA_BIN_PLAYLIST : AT::ACTION_TYPE_LIBRARY_PLAYLIST);
        auto *p = a.mutable_playlist_item();
        auto setU = [](rv::data::UUID *u, const QString &s) { if (s.isEmpty()) u->Clear(); else u->set_string(s.toStdString()); };
        setU(p->mutable_playlist_uuid(), m.value("playlist").toString());
        setU(p->mutable_item_uuid(), m.value("item").toString());
        p->set_playlist_name(m.value("playlistName").toString().toStdString());
        p->set_item_name(m.value("itemName").toString().toStdString());
        p->set_select_playlist(m.value("selectPlaylist").toBool());
    } else if (t == "presentation") {
        a.set_type(AT::ACTION_TYPE_PRESENTATION_DOCUMENT);
        getTarget(m, a.mutable_presentation_document()->mutable_identification());
        a.mutable_presentation_document()->set_content_destination(m.value("announcements").toBool() ? AT::CONTENT_DESTINATION_ANNOUNCEMENTS : AT::CONTENT_DESTINATION_GLOBAL);
    } else if (t == "transport") {
        auto *tc = a.mutable_transport_control();
        const QString c = m.value("command").toString();
        if (c == "play") tc->mutable_play(); else if (c == "pause") tc->mutable_pause(); else tc->mutable_jumptotime()->set_time(m.value("time").toDouble());
    } else if (t == "communication") {
        a.set_type(AT::ACTION_TYPE_COMMUNICATION);
        auto *c = a.mutable_communication();
        getTarget(m, c->mutable_device_identification());
        auto *midi = c->mutable_midi_command();
        midi->set_state(m.value("noteOn", true).toBool() ? AT::CommunicationType::MIDICommand::STATE_ON : AT::CommunicationType::MIDICommand::STATE_OFF);
        midi->set_channel(m.value("channel").toUInt());
        midi->set_note(m.value("note").toUInt());
        midi->set_intensity(m.value("velocity").toUInt());
    } else if (t == "capture") {
        a.set_type(AT::ACTION_TYPE_CAPTURE);
        if (m.value("start").toBool()) a.mutable_capture()->mutable_start(); else a.mutable_capture()->mutable_stop();
    } else if (t == "audioInput") { a.set_type(AT::ACTION_TYPE_AUDIO_INPUT); a.mutable_audio_input()->set_index(m.value("index").toInt()); }
    else if (t == "videoInput") {
        a.set_type(AT::ACTION_TYPE_MEDIA);
        a.mutable_media()->mutable_live_video();
        a.mutable_media()->set_layer_type(AT::LAYER_TYPE_INPUT);
        auto *lv = a.mutable_media()->mutable_element()->mutable_live_video()->mutable_live_video();
        if (m.contains("inputDevice") && qs(lv->video_device().unique_id()) != m["inputDevice"].toString()) {
            lv->mutable_video_device()->set_unique_id(m["inputDevice"].toString().toStdString());
            lv->mutable_video_device()->set_name(m["inputName"].toString().toStdString());
            a.set_name(m["inputName"].toString().toStdString());
        }
        if (m.contains("inputIndex")) lv->set_live_video_index(m["inputIndex"].toInt());
    }
    return a;
}

QVariantList Actions::actionTypes()
{
    auto e = [](const char *t, const QString &n, const QString &c) { return QVariantMap{{"type", t}, {"name", n}, {"category", c}}; };
    return {e("media", tr("Media"), tr("Media")), e("audio", tr("Audio"), tr("Media")), e("videoInput", tr("Video Input"), tr("Media")),
            e("audioBinPlaylist", tr("Audio Bin Playlist"), tr("Media")), e("mediaBinPlaylist", tr("Media Bin Playlist"), tr("Media")),
            e("transport", tr("Transport Control"), tr("Media")),
            e("presentation", tr("Presentation"), tr("Presentation")), e("libraryPlaylist", tr("Library Playlist"), tr("Presentation")),
            e("slideDestination", tr("Slide Destination"), tr("Presentation")),
            e("clear", tr("Clear"), tr("Layers")), e("clearGroup", tr("Clear Group"), tr("Layers")), e("prop", tr("Prop"), tr("Layers")),
            e("message", tr("Message"), tr("Layers")), e("mask", tr("Mask"), tr("Layers")), e("look", tr("Audience Look"), tr("Screens")),
            e("stageLayout", tr("Stage Layout"), tr("Screens")), e("timer", tr("Timer"), tr("Control")), e("macro", tr("Macro"), tr("Control")),
            e("communication", tr("Communication (MIDI)"), tr("Control")),
            e("capture", tr("Capture"), tr("Control"))};
}

QVariantMap Actions::newAction(const QString &type)
{
    QVariantMap m{{"type", type}, {"enabled", true}, {"delay", 0}};
    for (const auto &v : actionTypes()) if (v.toMap()["type"] == type) m["name"] = v.toMap()["name"];
    if (type == "timer") m["duration"] = "00:05:00";
    if (type == "capture") m["start"] = true;
    if (type == "transport") m["command"] = "play";
    if (type == "communication") { m["noteOn"] = true; m["velocity"] = 127; m["channel"] = 1; }
    return toMap(fromMap(m));
}

void Actions::notFound(const QVariantMap &action) { Notifications::instance()->post("media", tr("Not found, nothing was started: %1").arg(describe(action))); }

QString Actions::describe(const QVariantMap &m)
{
    const QString t = m.value("type").toString();
    const QString target = m.value("targetName").toString();
    // kept in the file, but OpenPresenter cannot run them
    static const QHash<QString, QString> foreign = {{"audioInput", tr("Audio Input")}, {"background", tr("Background")}, {"multiScreen", tr("Multi Screen")},
                                                    {"externalPresentation", tr("External Presentation")}, {"unknown", tr("Unknown Action")}};
    if (foreign.contains(t)) return tr("%1 (not supported)").arg(foreign[t]);
    QString typeName = t;
    for (const auto &v : actionTypes()) if (v.toMap()["type"] == t) typeName = v.toMap()["name"].toString();
    static const QStringList timerOps = {tr("Start"), tr("Stop"), tr("Reset"), tr("Reset and Start"), tr("Stop and Reset"), tr("Increment")};
    static const QStringList layers = {tr("All"), tr("Audio"), tr("Media"), tr("Live Video"), tr("Props"), tr("Slide"), tr("Logo"), tr("Messages"), tr("Audio Effects")};
    QString detail;
    if (t == "media" || t == "audio") detail = QFileInfo(m.value("file").toString()).completeBaseName();
    else if (t == "timer") detail = timerOps.value(m.value("op").toInt()) + (target.isEmpty() ? QString() : " " + target);
    else if (t == "clear") detail = layers.value(m.value("layer").toInt());
    else if (t == "prop") detail = (m.value("clear").toBool() ? tr("Clear ") : QString()) + target;
    else if (t.endsWith("Playlist")) detail = QStringList{m.value("playlistName").toString(), m.value("itemName").toString()}.filter(QRegularExpression(".")).join(" ▸ ");
    else if (t == "transport") detail = m.value("command").toString();
    else if (t == "stageLayout") {
        QStringList names;
        for (const auto &v : m.value("assignments").toList())
            if (const QString n = v.toMap()["layout"].toMap()["targetName"].toString(); !n.isEmpty() && !names.contains(n)) names << n;
        detail = names.join(", ");
    }
    else if (t == "capture") detail = m.value("start").toBool() ? tr("Start") : tr("Stop");
    else detail = target;
    return detail.isEmpty() ? typeName : typeName + ": " + detail;
}

QVariantMap Actions::startOf(const QVariantMap &m)
{
    auto *app = AppController::instance();
    if (m["type"] == "presentation") {
        const QString path = app->findPresentation(m["targetName"].toString(), m["target"].toString());
        return path.isEmpty() ? QVariantMap() : QVariantMap{{"path", path}};
    }
    // by uuid, else by name: a file from another computer
    auto find = [](const QVariantList &l, const QString &id, const QString &name) {
        for (int i = 0; i < l.size(); ++i) if (!id.isEmpty() && l[i].toMap()["uuid"] == id) return i;
        for (int i = 0; i < l.size(); ++i) if (!name.isEmpty() && l[i].toMap()["name"] == name) return i;
        return -1;
    };
    QVariantList lists;
    for (const auto &p : app->playlists()) if (!p.toMap()["folder"].toBool()) lists << p;
    const int at = find(lists, m["playlist"].toString(), m["playlistName"].toString());
    if (at < 0) return {};
    QVariantMap out{{"playlist", lists[at].toMap()["uuid"]}};
    const QVariantList items = app->itemsOf(out["playlist"].toString());
    const QString id = m["item"].toString(), name = m["itemName"].toString();
    int i = -1;
    if (!id.isEmpty() || !name.isEmpty()) i = find(items, id, name);
    else for (int k = 0; k < items.size() && i < 0; ++k)
        if (const QVariantMap it = items[k].toMap(); (it["kind"] == "presentation" || it["kind"] == "cue") && !it["missing"].toBool()) i = k;
    if (i >= 0) { out["index"] = i; out["item"] = items[i].toMap()["uuid"]; out["kind"] = items[i].toMap()["kind"]; }
    return out;
}

// ---------------------------------------------------------------- runtime

Actions *Actions::instance()
{
    static Actions *s = new Actions;
    return s;
}

Actions::Actions(QObject *parent) : QObject(parent)
{
    auto *app = AppController::instance();
    connect(app, &AppController::cueTriggered, this, [this](const QString &path, int cue) {
        const bool announced = AppController::instance()->announced();   // its actions may trigger others
        runCue(path, cue, announced);
        if (!announced) scheduleAdvance(path, cue);   // the announcements layer runs its own timer
    });
    connect(app, &AppController::clearRequested, this, [this](const QString &l) {
        if (!m_acting) { m_mediaCleared += l == "media"; m_audioCleared += l == "audio"; }
        if (l != "all" && l != "slide") return;
        cancelAutoAdvance();
        if (l == "all") cancelWaiting();
        else if (!m_acting) ++m_slideCleared;
    });
    connect(DocStore::instance(), &DocStore::documentRenamed, this, [this](const QString &from, const QString &to) { if (m_advancePath == from) m_advancePath = to; });
    m_advance.setSingleShot(true);
    connect(&m_advance, &QTimer::timeout, this, &Actions::advance);
    connect(MediaEngine::instance(), &MediaEngine::mediaEnded, this, [this](const QString &file) { onMediaEnded(file, false); });
    auto announcement = [](const QString &file, bool audio) {
        if (auto *s = Screens::instance(); waitsFor(s->announcementPath(), s->announcementSlide(), file, audio)) s->advanceAnnouncement();
    };
    connect(MediaEngine::instance(), &MediaEngine::announcementEnded, this, [announcement](const QString &file) { announcement(file, false); });
    connect(MediaEngine::instance(), &MediaEngine::audioEnded, this, [this, app, announcement] {
        const QString file = AppController::toLocalFile(app->audioSource());
        onMediaEnded(file, true);
        announcement(file, true);
    });
    m_advanceTick.setInterval(100);
    connect(&m_advanceTick, &QTimer::timeout, this, &Actions::autoAdvanceChanged);
    // make sure every show-controls module is alive (they listen to clears, startup macros, calendar)
    Timers::instance(); Messages::instance(); Props::instance(); Macros::instance(); ClearGroups::instance(); AudioPlaylists::instance(); CalendarSchedule::instance();
}

void Actions::advance()
{
    auto *app = AppController::instance();
    const bool still = app->livePath() == m_advancePath && app->liveSlide() == m_advanceSlide;
    cancelAutoAdvance();
    if (!still) return;
    if (const auto [cue, row] = advanceTarget(app->live()); cue >= 0) app->triggerLive(cue, row);
}

std::pair<int, int> Actions::advanceTarget(const OnAir &live)
{
    using C = rv::data::Cue;
    auto *doc = DocStore::instance()->get(live.path);
    const auto *cue = DocStore::instance()->cue(live.path, live.id());   // also of a slide that was deleted while on air
    if (!doc || !cue) return {-1, -1};
    const auto type = cue->completion_target_type() == C::COMPLETION_TARGET_TYPE_NONE ? C::COMPLETION_TARGET_TYPE_NEXT : cue->completion_target_type();
    const QVector<int> order = live.order();
    if (type == C::COMPLETION_TARGET_TYPE_NEXT) { const int row = live.step(1); return {order.value(row, -1), row}; }   // a slide may be in the order twice
    QVector<bool> enabled;
    for (int i : order) enabled << doc->cues(i).isenabled();
    int target = -1;
    for (int i = 0; i < doc->cues_size(); ++i) if (pro::uuid(doc->cues(i).uuid()) == pro::uuid(cue->completion_target_uuid())) target = i;
    return {autoAdvanceTarget(order, enabled, live.cue(), type, target), -1};
}

// Cues that go on "after action": the end of the slide's own video or audio, whichever the cue names (or the first one).
bool Actions::waitsFor(const QString &path, int at, const QString &file, bool audio)
{
    const auto *c = DocStore::instance()->cue(path, at);
    if (!c) return false;
    const auto &cue = *c;
    using C = rv::data::Cue;
    if (cue.completion_target_type() == C::COMPLETION_TARGET_TYPE_NONE || cue.completion_action_type() != C::COMPLETION_ACTION_TYPE_AFTER_ACTION) return false;
    const QString playing = QFileInfo(file).fileName();
    for (const auto &a : cue.actions()) {
        if (!a.has_media() || !a.isenabled() || a.media().has_audio() != audio) continue;
        if (cue.has_completion_action_uuid() && !cue.completion_action_uuid().string().empty() && pro::uuid(a.uuid()) != pro::uuid(cue.completion_action_uuid())) continue;
        if (QFileInfo(pro::resolveUrl(a.media().element().url(), DocStore::instance()->mediaDirs())).fileName() != playing) continue; // something else was playing
        return true;
    }
    return false;
}

void Actions::onMediaEnded(const QString &file, bool audio)
{
    auto *app = AppController::instance();
    if (!waitsFor(app->livePath(), app->liveSlide(), file, audio)) return;
    m_advancePath = app->livePath();
    m_advanceSlide = app->liveSlide();
    advance();
}

double Actions::autoAdvanceSeconds(const rv::data::Cue &cue, double slideShowDuration)
{
    if (cue.completion_target_type() != rv::data::Cue::COMPLETION_TARGET_TYPE_NONE
        && cue.completion_action_type() == rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_TIME && cue.completion_time() > 0)
        return cue.completion_time();
    return slideShowDuration > 0 ? slideShowDuration : 0;
}

int Actions::autoAdvanceTarget(const QVector<int> &order, const QVector<bool> &enabled, int current, rv::data::Cue::CompletionTargetType type, int explicitCue)
{
    auto ok = [&](int i) { return i < enabled.size() ? enabled[i] : true; };
    int pos = order.indexOf(current);
    switch (type) {
    case rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT:
        for (int i = pos + 1; i < order.size(); ++i) if (ok(i)) return order[i];
        return -1;
    case rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST:
        for (int i = 0; i < order.size(); ++i) if (ok(i)) return order[i];
        return -1;
    case rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM: {
        QVector<int> c;
        for (int i = 0; i < order.size(); ++i) if (ok(i) && i != pos) c << order[i];
        return c.isEmpty() ? -1 : c[QRandomGenerator::global()->bounded(int(c.size()))];
    }
    case rv::data::Cue::COMPLETION_TARGET_TYPE_CUE: return explicitCue;
    default: return -1;
    }
}

void Actions::scheduleAdvance(const QString &path, int cue)
{
    auto *app = AppController::instance();
    if (app->livePath() != path || app->liveCue() != cue) return;   // an action of the slide has started another one
    cancelAutoAdvance();
    auto *doc = DocStore::instance()->get(path);
    if (!doc || cue < 0 || cue >= doc->cues_size()) return;
    double s = autoAdvanceSeconds(doc->cues(cue), doc->slide_show_duration());
    if (s <= 0) return;
    m_advancePath = path;
    m_advanceSlide = app->liveSlide();
    m_advanceTotal = s;
    m_advanceClock.start();
    m_advance.start(int(s * 1000));
    m_advanceTick.start();
    emit autoAdvanceChanged();
}

void Actions::cancelAutoAdvance()
{
    bool was = m_advance.isActive() || m_advanceTotal > 0;
    m_advance.stop();
    m_advanceTick.stop();
    m_advanceTotal = 0;
    if (was) emit autoAdvanceChanged();
}

double Actions::autoAdvanceRemaining() const
{
    return m_advance.isActive() ? std::max(0.0, m_advanceTotal - m_advanceClock.elapsed() / 1000.0) : -1;
}

void Actions::runCue(const QString &path, int cue, bool ann)
{
    auto *doc = DocStore::instance()->get(path);
    const QScopedValueRollback of(m_ofSlide, true);
    if (doc && cue >= 0 && cue < doc->cues_size()) runList(doc->cues(cue).actions(), true, ann);
}

void Actions::runList(const google::protobuf::RepeatedPtrField<Action> &list, bool skipSlides, bool ann)
{
    for (const auto &a : list) {
        if (skipSlides && a.has_slide()) continue;
        if (a.isenabled()) run(a, ann);
    }
}

void Actions::runMaps(const QVariantList &list, bool ann)
{
    for (const auto &v : list) if (v.toMap().value("enabled", true).toBool()) run(fromMap(v.toMap()), ann);
}

void Actions::run(const Action &a, bool ann)
{
    // of a sound or a picture also the clearing of its own layer counts
    static int never = 0;
    const QString type = a.delay_time() > 0 && !ann ? toMap(a)["type"].toString() : QString();
    int &layer = type == "media" ? m_mediaCleared : type == "audio" ? m_audioCleared : never;
    if (a.delay_time() > 0) QTimer::singleShot(int(a.delay_time() * 1000), this, [this, a, ann, slide = m_ofSlide, all = m_cleared, own = m_slideCleared, &layer, was = layer] {
        if (layer != was || all != m_cleared || (slide && !ann && own != m_slideCleared)) return;
        const QScopedValueRollback of(m_ofSlide, slide); runNow(a, ann);
    });
    else runNow(a, ann);
}

void Actions::clearTarget(int target, bool ann)
{
    auto *app = AppController::instance();
    switch (target) {
    case AT::ClearType::CLEAR_TARGET_LAYER_ALL: if (ann) emit app->clearRequested("announcements"); else app->clearAll(); break;
    case AT::ClearType::CLEAR_TARGET_LAYER_AUDIO: app->clearAudio(); break;
    case AT::ClearType::CLEAR_TARGET_LAYER_BACKGROUND: if (ann) MediaEngine::instance()->clearAnnouncement(); else app->clearMedia(); break;
    case AT::ClearType::CLEAR_TARGET_LAYER_LIVE_VIDEO: emit app->clearRequested("livevideo"); break;
    case AT::ClearType::CLEAR_TARGET_LAYER_PROP: Props::instance()->clearAll(); break;
    case AT::ClearType::CLEAR_TARGET_LAYER_SLIDE: if (ann) emit app->clearRequested("announcements"); else app->clearSlide(); break;
    case AT::ClearType::CLEAR_TARGET_LAYER_MESSAGES: Messages::instance()->clearAll(); break;
    case AT::ClearType::CLEAR_TARGET_LAYER_AUDIO_EFFECTS: AudioPlaylists::instance()->stopEffects(); break;
    default: break; // logo: removed in v22
    }
}

void Actions::runNow(const Action &a, bool ann)
{
    const QScopedValueRollback acting(m_acting, true);
    QVariantMap m = toMap(a);
    const QString t = m["type"].toString();
    const int nested = t == "macro" || t == "libraryPlaylist" || t == "presentation";
    if (nested && m_depth > 8) return; // it starts itself
    ++m_busy;
    m_depth += nested;
    const auto done = qScopeGuard([this, nested] { --m_busy; m_depth -= nested; });
    auto notFound = [&m] { Actions::notFound(m); };
    auto found = [&notFound](const QString &id) { if (id.isEmpty()) notFound(); return !id.isEmpty(); };
    emit actionRun(m);
    auto *app = AppController::instance();
    if (t == "audio") AudioPlaylists::instance()->playAction(a);
    else if (t == "media") {
        if (QFileInfo::exists(m["file"].toString())) {
            // a Foreground takes the place of the slide, unless it came with one
            if (!ann && !m_ofSlide && m["foreground"].toBool() && app->liveSlide() >= 0) app->clearSlide();
            MediaEngine::instance()->playCue(a, ann);
        }
    } else if (t == "timer") {
        auto *timers = Timers::instance();
        const QString id = timers->resolve(a.timer().timer_identification());
        if (!found(id)) return;
        if (a.timer().has_timer_configuration()) timers->setConfiguration(id, a.timer().timer_configuration());
        switch (a.timer().action_type()) {
        case AT::TimerType::ACTION_START: timers->start(id); break;
        case AT::TimerType::ACTION_STOP: timers->stop(id); break;
        case AT::TimerType::ACTION_RESET: timers->reset(id); break;
        case AT::TimerType::ACTION_RESET_AND_START: timers->resetAndStart(id); break;
        case AT::TimerType::ACTION_STOP_AND_RESET: timers->stopAndReset(id); break;
        case AT::TimerType::ACTION_INCREMENT: timers->increment(id, a.timer().increment_amount()); break;
        default: break;
        }
    } else if (t == "clear") clearTarget(a.clear().target_layer(), ann || m["announcements"].toBool());
    else if (t == "clearGroup") { if (const QString id = ClearGroups::instance()->resolve(a.clear_group().identification()); found(id)) ClearGroups::instance()->trigger(id); }
    else if (t == "prop") {
        auto *props = Props::instance();
        const QString id = props->resolve(a.prop().identification());
        if (!found(id)) return;
        if (a.prop().has_clear()) props->hide(id);
        else {
            const auto &tr = a.prop().trigger();
            props->show(id, !tr.auto_clear_enabled() ? Props::OwnAutoClear : tr.auto_clear_follows_prop_duration() ? Props::VideoLength : tr.auto_clear_duration());
        }
    } else if (t == "message") { if (const QString id = Messages::instance()->resolve(a.message().message_identificaton()); found(id)) Messages::instance()->show(id, a.message().content()); }
    else if (t == "macro") { if (const QString id = Macros::instance()->resolve(a.macro().identification()); found(id)) Macros::instance()->trigger(id); }
    else if (t == "audioBinPlaylist") {
        auto *ab = AudioPlaylists::instance();
        QString pl = m["playlist"].toString();
        if (pl.isEmpty())
            for (const auto &p : ab->playlists()) if (p.toMap()["name"] == m["playlistName"]) pl = p.toMap()["uuid"].toString();
        const QVariantList all = ab->playlists();
        if (std::none_of(all.cbegin(), all.cend(), [&](const QVariant &p) { return p.toMap()["uuid"].toString() == pl.toUpper(); })) notFound();
        else ab->playPlaylist(pl, m["item"].toString());
    } else if (t == "libraryPlaylist") {
        const QVariantMap to = startOf(m);
        const QString pl = to["playlist"].toString();
        if (!pl.isEmpty() && (m["selectPlaylist"].toBool() || app->currentPlaylist() != pl)) app->setCurrentPlaylist(pl);
        if (!to.contains("index")) { notFound(); return; }
        app->setSelectedItem(to["index"].toInt());
        if (to["kind"] == "presentation") app->startSelected();
        else app->triggerItem(to["index"].toInt());
    } else if (t == "presentation") {
        const QString path = startOf(m)["path"].toString();
        if (path.isEmpty()) { notFound(); return; }
        if (m["announcements"].toBool()) { m["path"] = path; emit externalAction("announcementsPresentation", m); return; }
        app->setSelectedPath(path);
        app->startSelected();
    } else if (t == "transport") {
        auto *me = MediaEngine::instance();
        const QString layer = ann ? "announcements" : "media";
        const bool playing = ann ? me->announcementPlaying() : me->playing();
        if (m["command"] == "play") { if (!playing) me->togglePlay(layer); }
        else if (m["command"] == "pause") { if (playing) me->togglePlay(layer); }
        else me->seek(layer, qint64(m["time"].toDouble() * 1000));
    } else if (t == "communication") {
        midi::send(m["targetName"].toString(), midi::note(m["noteOn"].toBool(), m["channel"].toInt(), m["note"].toInt(), m["velocity"].toInt()));
    } else if (t == "slide" || t == "propSlide") {
        // the slide itself is shown by AppController
    } else {
        if (ann) m["onAnnouncements"] = true;   // Media Bin Playlist
        emit externalAction(t, m);
    }
}

static rv::data::Cue *cueAt(const QString &path, int cue)
{
    auto *doc = DocStore::instance()->get(path);
    return doc && cue >= 0 && cue < doc->cues_size() ? doc->mutable_cues(cue) : nullptr;
}

static void saveCue(const QString &path)
{
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
}

QVariantList Actions::slideActions(const QString &path, int cue) const
{
    QVariantList out;
    if (auto *c = cueAt(path, cue)) for (const auto &a : c->actions()) if (!a.has_slide()) out << toMap(a);
    return out;
}

void Actions::setSlideActions(const QString &path, int cue, const QVariantList &list)
{
    auto *c = cueAt(path, cue);
    if (!c) return;
    google::protobuf::RepeatedPtrField<Action> out;
    for (const auto &a : c->actions()) if (a.has_slide()) *out.Add() = a;
    for (const auto &v : list) *out.Add() = fromMap(v.toMap());
    c->mutable_actions()->Swap(&out);
    saveCue(path);
}

void Actions::addToSlide(const QString &path, int cue, const QVariantMap &action)
{
    auto *c = cueAt(path, cue);
    if (!c) return;
    auto *a = c->add_actions();
    *a = fromMap(action);
    pro::newUuid(a->mutable_uuid());
    saveCue(path);
}

void Actions::removeFromSlide(const QString &path, int cue, const QVariantMap &action)
{
    const QVariantList list = slideActions(path, cue);
    const QString id = action["uuid"].toString(), text = describe(action);
    int at = -1;
    for (int i = 0; i < list.size() && at < 0; ++i) if (!id.isEmpty() && list[i].toMap()["uuid"] == id) at = i;
    for (int i = 0; i < list.size() && at < 0; ++i) if (describe(list[i].toMap()) == text) at = i;
    if (at < 0) return;
    auto *acts = cueAt(path, cue)->mutable_actions();
    for (int i = 0, n = -1; i < acts->size(); ++i)
        if (!acts->Get(i).has_slide() && ++n == at) { acts->DeleteSubrange(i, 1); break; }
    saveCue(path);
}

QVariantList Actions::midiDevices() { return midi::devices(); }

QVariantMap Actions::goToNext(const QString &path, int cue) const
{
    auto *c = cueAt(path, cue);
    if (!c) return {};
    const auto t = c->completion_target_type();
    return {{"seconds", autoAdvanceSeconds(*c, 0)}, {"afterMedia", t != rv::data::Cue::COMPLETION_TARGET_TYPE_NONE && c->completion_action_type() == rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_ACTION}, {"target", t == rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST ? "first" : t == rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM ? "random" : "next"}};
}

void Actions::setGoToNext(const QString &path, int cue, double seconds, const QString &target, bool afterMedia)
{
    auto *c = cueAt(path, cue);
    if (!c) return;
    if (seconds > 0 || afterMedia) {
        c->set_completion_target_type(target == "first" ? rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST : target == "random" ? rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM : rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT);
        c->set_completion_action_type(afterMedia ? rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_ACTION : rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_TIME);
        c->clear_completion_action_uuid();
        c->set_completion_time(seconds);
    } else {
        c->set_completion_target_type(rv::data::Cue::COMPLETION_TARGET_TYPE_NONE);
        c->set_completion_action_type(rv::data::Cue::COMPLETION_ACTION_TYPE_LAST);
        c->set_completion_time(0);
    }
    saveCue(path);
}

void Actions::demo()
{
    auto *timers = Timers::instance();
    if (timers->document().timers_size() == 0) {
        QString c = timers->add(tr("Service Countdown"));
        timers->setDuration(c, "5:00");
        QString e = timers->add(tr("Sermon"));
        timers->setType(e, "elapsed");
        QString t = timers->add(tr("Doors Open"));
        timers->setType(t, "countdownToTime");
    }
    QString countdown = pro::uuid(timers->document().timers(0).uuid());
    timers->start(countdown);
    auto *msgs = Messages::instance();
    if (msgs->document().messages_size() == 0) {
        QString m = msgs->add(tr("Service Starts"));
        msgs->setText(m, QString("Service starts in {%1}").arg(QString::fromStdString(timers->document().timers(0).name())));
        QString n = msgs->add(tr("Nursery"));
        msgs->setText(n, tr("Parent of child {Number} please come to the nursery"));
        msgs->setTokenValue(n, "Number", "42");
    }
    msgs->show(pro::uuid(msgs->document().messages(0).uuid()));
    auto *props = Props::instance();
    if (props->document().cues_size() == 0) { props->add(tr("Welcome")); props->add(tr("Logo Bug")); }
    auto *macros = Macros::instance();
    if (macros->document().macros_size() == 0) {
        QString m = macros->add(tr("Pre-Service"));
        macros->addAction(m, newAction("clear"));
        QVariantMap ta = newAction("timer");
        ta["target"] = countdown;
        ta["targetName"] = QString::fromStdString(timers->document().timers(0).name());
        ta["op"] = 3;
        macros->addAction(m, ta);
        macros->add(tr("Walk In"));
        macros->add(tr("Clear All"));
    }
}
