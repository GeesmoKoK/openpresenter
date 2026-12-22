#include "mediacue.h"
#include "notifications.h"
#include "actions.h"
#include "appcontroller.h"
#include "docstore.h"
#include "mediaeffects.h"
#include "prodoc.h"
#include "screens.h"
#include "settings.h"
#include "transitions.h"
#include <QFileInfo>
#include <QUrl>
#include <cmath>

using namespace rv::data;
using MT = Action::MediaType;

namespace mediacue {

static const char *const kScaling[] = {"fit", "fill", "stretch", "custom"};

static Media::DrawingProperties *drawing(Media *m)
{
    switch (m->TypeProperties_case()) {
    case Media::kVideo: return m->mutable_video()->mutable_drawing();
    case Media::kLiveVideo: return m->mutable_live_video()->mutable_drawing();
    case Media::kImage: return m->mutable_image()->mutable_drawing();
    default: return nullptr;
    }
}
static const Media::DrawingProperties &drawing(const Media &m)
{
    return m.has_video() ? m.video().drawing() : m.has_live_video() ? m.live_video().drawing() : m.image().drawing();
}

Action plain(const QString &file, bool foreground)
{
    Action a;
    pro::newUuid(a.mutable_uuid());
    a.set_isenabled(true);
    a.set_type(Action::ACTION_TYPE_MEDIA);
    a.set_name(QFileInfo(file).completeBaseName().toStdString());
    auto *m = a.mutable_media();
    m->set_layer_type(foreground ? Action::LAYER_TYPE_FOREGROUND : Action::LAYER_TYPE_BACKGROUND);
    auto *el = m->mutable_element();
    pro::newUuid(el->mutable_uuid());
    pro::setFileUrl(el->mutable_url(), file);
    if (AppController::isVideoFile(file)) {
        // backgrounds loop, foreground clips play once
        const auto beh = foreground ? Media::TransportProperties::PLAYBACK_BEHAVIOR_STOP : Media::TransportProperties::PLAYBACK_BEHAVIOR_LOOP;
        m->mutable_video()->set_playback_behavior(MT::PlaybackBehavior(beh));
        auto *t = el->mutable_video()->mutable_transport();
        t->set_play_rate(1);
        t->set_playback_behavior(beh);
        t->set_retrigger(Media::TransportProperties::RETRIGGER_SETTING_AUTOMATIC);
        el->mutable_video()->mutable_audio()->set_volume(1);
        *el->mutable_video()->mutable_file()->mutable_local_url() = el->url();
    } else {
        m->mutable_image();
        *el->mutable_image()->mutable_file()->mutable_local_url() = el->url();
    }
    return a;
}

Action make(const QString &file, bool foreground)
{
    Action a = plain(file, foreground);
    const QString s = Screens::instance()->mediaScaling(file); // default scaling (Settings) or an older per-file choice
    set(&a, "scaling", s == "blur" ? QString("fit") : s);
    if (s == "blur") set(&a, "blur", true);
    // Settings > Import, when the user chose something there
    auto *prefs = Prefs::instance();
    auto pick = [&](const char *key, const QStringList &options) { return options.indexOf(prefs->value(key).toString()); };
    if (const int i = pick(foreground ? "import/fgScale" : "import/bgScale", {"Scale to Fit", "Scale to Fill", "Stretch to Fill"}); i >= 0)
        set(&a, "scaling", QStringList{"fit", "fill", "stretch"}[i]);
    if (prefs->value("import/blur").toBool()) set(&a, "blur", true);
    if (const int i = pick("import/videoPlayback", {"Stop", "Loop"}); i >= 0) set(&a, "behavior", i);
    if (const int i = pick("import/videoEnd", {"Stop", "Stop on Black", "Stop on Clear", "Fade to Black", "Fade to Clear"}); i >= 0) set(&a, "end", i);
    return a;
}

QVariantMap toMap(const Action &a)
{
    const auto &m = a.media();
    const auto &el = m.element();
    const auto &d = drawing(el);
    const bool audio = m.has_audio();
    const auto &t = audio ? el.audio().transport() : el.video().transport();
    const auto &level = audio ? el.audio().audio() : el.video().audio();
    const QString file = pro::resolveUrl(el.url(), DocStore::instance()->mediaDirs());
    const bool video = m.has_video() || el.has_video();
    if (file.isEmpty())
        Notifications::instance()->post("media", QObject::tr("Missing media: %1 (%2)").arg(QString::fromStdString(a.name()), QString::fromStdString(el.url().absolute_string())));
    QVariantMap r{
        {"uuid", pro::uuid(a.uuid())}, {"name", QString::fromStdString(a.name())}, {"file", file}, {"missing", file.isEmpty()},
        {"url", file.isEmpty() ? QString() : QUrl::fromLocalFile(file).toString()},
        {"video", video}, {"audio", audio}, {"sound", audio && m.audio().audio_type() == MT::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND}, {"foreground", m.layer_type() == Action::LAYER_TYPE_FOREGROUND}, {"delay", a.delay_time()},
        {"naturalW", d.natural_size().width()}, {"naturalH", d.natural_size().height()},
        {"scaling", kScaling[std::clamp(int(d.scale_behavior()), 0, 3)]}, {"blur", d.is_blurred()}, {"align", int(d.scale_alignment())},
        {"flipH", d.flipped_horizontally()}, {"flipV", d.flipped_vertically()}, {"rotation", int(d.native_rotation())},
        {"crop", d.crop_enable()}, {"cropL", d.crop_insets().left()}, {"cropT", d.crop_insets().top()},
        {"cropR", d.crop_insets().right()}, {"cropB", d.crop_insets().bottom()},
        {"boundsX", d.custom_image_bounds().origin().x()}, {"boundsY", d.custom_image_bounds().origin().y()},
        {"boundsW", d.custom_image_bounds().size().width()}, {"boundsH", d.custom_image_bounds().size().height()},
        {"customRotation", d.custom_image_rotation()},
        {"in", t.in_point()}, {"out", t.out_point()}, {"rate", t.play_rate() > 0 ? t.play_rate() : 1.0},
        {"fadeIn", t.should_fade_in()}, {"fadeInDuration", t.fade_in_duration()}, {"fadeOut", t.should_fade_out()}, {"fadeOutDuration", t.fade_out_duration()},
        {"retrigger", m.always_retrigger() ? int(Media::TransportProperties::RETRIGGER_SETTING_ALWAYS) : t.retrigger() ? int(t.retrigger()) : 3},
        {"volume", (audio ? el.audio().has_audio() : el.video().has_audio()) ? level.volume() : 1.0},
        {"transition", m.has_transition() && m.transition().has_effect() ? Transitions::toMap(m.transition()) : QVariantMap()},
        {"effects", mediafx::toList(m.effects_size() ? m.effects() : d.effects())}};
    // the action's own playback fields win over the element's
    const auto &v = m.video();
    const auto &vp = el.video().video();
    const bool own = m.has_video();
    r["behavior"] = audio ? int(m.audio().playback_behavior()) : own ? int(v.playback_behavior()) : int(t.playback_behavior());
    r["loopCount"] = std::max(1u, audio ? m.audio().times_to_loop() : own ? v.times_to_loop() : t.times_to_loop());
    r["loopTime"] = audio ? m.audio().loop_time() : own ? v.loop_time() : t.loop_time();
    r["end"] = own ? int(v.end_behavior()) : int(vp.end_behavior());
    QList<const Action::MediaType::PlaybackMarker *> marks;
    for (const auto &k : m.markers()) marks << &k;
    std::stable_sort(marks.begin(), marks.end(), [](auto *a, auto *b) { return a->time() < b->time(); });
    QVariantList ml;
    for (const auto *k : marks) {
        QVariantList acts;
        for (const auto &x : k->actions()) acts << Actions::toMap(x);
        ml << QVariantMap{{"uuid", pro::uuid(k->uuid())}, {"time", k->time()}, {"name", QString::fromStdString(k->name())}, {"color", pro::color(k->color())}, {"actions", acts}};
    }
    r["markers"] = ml;
    r["softLoop"] = own ? v.soft_loop() : vp.soft_loop();
    r["softLoopDuration"] = own ? v.soft_loop_duration() : vp.soft_loop_duration();
    return r;
}

void initAudio(Action *a)
{
    auto *el = a->mutable_media()->mutable_element();
    if (el->has_audio()) return;
    auto *au = el->mutable_audio();
    au->mutable_audio()->set_volume(1);
    au->mutable_transport()->set_play_rate(1);
    *au->mutable_file()->mutable_local_url() = el->url();
}

// Settings that audio and video have in common, in the transport and audio properties of their element.
static bool setTransport(Media::TransportProperties *t, Media::AudioProperties *au, const QString &key, const QVariant &val)
{
    const double x = val.toDouble();
    if (key == "in") t->set_in_point(std::max(0.0, x));
    else if (key == "out") t->set_out_point(std::max(0.0, x));
    else if (key == "rate") t->set_play_rate(std::clamp(x, 0.1, 8.0));
    else if (key == "volume") au->set_volume(std::clamp(x, 0.0, 1.0));
    else if (key == "fadeIn") t->set_should_fade_in(val.toBool());
    else if (key == "fadeOut") t->set_should_fade_out(val.toBool());
    else if (key == "fadeInDuration") t->set_fade_in_duration(std::max(0.0, x));
    else if (key == "fadeOutDuration") t->set_fade_out_duration(std::max(0.0, x));
    else return false;
    return true;
}

static bool setAudio(Action *a, const QString &key, const QVariant &val)
{
    const double x = val.toDouble();
    if (!std::isfinite(x)) return false;
    if (key == "name") { a->set_name(val.toString().toStdString()); return true; }
    if (key == "delay") { a->set_delay_time(std::max(0.0, x)); return true; }
    initAudio(a);
    auto *own = a->mutable_media()->mutable_audio();
    auto *el = a->mutable_media()->mutable_element()->mutable_audio();
    auto *t = el->mutable_transport();
    if (key == "sound") own->set_audio_type(val.toBool() ? MT::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND : MT::Audio::MEDIA_ACTION_AUDIO_TYPE_TUNE);
    else if (key == "behavior") { const int i = std::clamp(val.toInt(), 0, 3); own->set_playback_behavior(MT::PlaybackBehavior(i)); t->set_playback_behavior(Media::TransportProperties::PlaybackBehavior(i)); }
    else if (key == "loopCount") { const uint n = uint(std::clamp(x, 1.0, 9999.0)); own->set_times_to_loop(n); t->set_times_to_loop(n); }
    else if (key == "loopTime") { const double s = std::clamp(x, 1.0, 86400.0); own->set_loop_time(s); t->set_loop_time(s); }
    else {
        return setTransport(t, key == "volume" ? el->mutable_audio() : nullptr, key, val);
    }
    return true;
}

bool set(Action *a, const QString &key, const QVariant &val)
{
    if (!a->has_media()) return false;
    if (a->media().has_audio()) return setAudio(a, key, val);
    auto *m = a->mutable_media();
    auto *el = m->mutable_element();
    if (el->TypeProperties_case() == Media::TYPEPROPERTIES_NOT_SET) { if (m->has_video()) el->mutable_video(); else el->mutable_image(); }
    auto *d = drawing(el);
    if (!d) return false;
    const double x = val.toDouble();
    const bool b = val.toBool();
    if (!std::isfinite(x)) return false;

    if (key == "name") a->set_name(val.toString().toStdString());
    else if (key == "foreground") m->set_layer_type(b ? Action::LAYER_TYPE_FOREGROUND : Action::LAYER_TYPE_BACKGROUND);
    else if (key == "delay") a->set_delay_time(std::max(0.0, x));
    else if (key == "scaling") {
        int i = 0;
        for (int k = 0; k < 4; ++k) if (val.toString() == kScaling[k]) i = k;
        d->set_scale_behavior(Media::ScaleBehavior(i));
        if (i == 3 && d->custom_image_bounds().size().width() <= 0) {
            d->mutable_custom_image_bounds()->mutable_origin();
            d->mutable_custom_image_bounds()->mutable_size()->set_width(1920);
            d->mutable_custom_image_bounds()->mutable_size()->set_height(1080);
        }
    }
    else if (key == "blur") d->set_is_blurred(b);
    else if (key == "align") d->set_scale_alignment(Media::ScaleAlignment(std::clamp(val.toInt(), 0, 8)));
    else if (key == "flipH") d->set_flipped_horizontally(b);
    else if (key == "flipV") d->set_flipped_vertically(b);
    else if (key == "rotation") d->set_native_rotation(Media::DrawingProperties::NativeRotationType(((qRound(x / 90) % 4 + 4) % 4) * 90));
    else if (key == "crop") d->set_crop_enable(b);
    else if (key == "cropL") d->mutable_crop_insets()->set_left(std::max(0.0, x));
    else if (key == "cropT") d->mutable_crop_insets()->set_top(std::max(0.0, x));
    else if (key == "cropR") d->mutable_crop_insets()->set_right(std::max(0.0, x));
    else if (key == "cropB") d->mutable_crop_insets()->set_bottom(std::max(0.0, x));
    else if (key == "boundsX") d->mutable_custom_image_bounds()->mutable_origin()->set_x(x);
    else if (key == "boundsY") d->mutable_custom_image_bounds()->mutable_origin()->set_y(x);
    else if (key == "boundsW") d->mutable_custom_image_bounds()->mutable_size()->set_width(std::max(1.0, x));
    else if (key == "boundsH") d->mutable_custom_image_bounds()->mutable_size()->set_height(std::max(1.0, x));
    else if (key == "customRotation") d->set_custom_image_rotation(x);
    else if (key == "transition") {
        if (val.toMap().isEmpty()) m->clear_transition();
        else { Transitions::fromMap(val.toMap(), m->mutable_transition()); m->set_transition_duration(m->transition().duration()); }
    }
    else if (key == "markers") {
        const auto old = m->markers();
        m->clear_markers();
        for (const auto &v : val.toList()) {
            const QVariantMap k = v.toMap();
            auto *n = m->add_markers();
            for (const auto &o : old) if (pro::uuid(o.uuid()) == k["uuid"].toString()) *n = o; // keeps what is not shown
            if (!n->has_uuid()) pro::newUuid(n->mutable_uuid());
            n->set_time(std::max(0.0, k["time"].toDouble()));
            n->set_name(k["name"].toString().toStdString());
            pro::setColor(n->mutable_color(), k["color"].value<QColor>());
            if (k.contains("actions")) {
                n->clear_actions();
                for (const auto &x : k["actions"].toList()) *n->add_actions() = Actions::fromMap(x.toMap());
            }
        }
    }
    else if (key == "effects") mediafx::fromList(val.toList(), m->mutable_effects());
    else if (!el->has_video()) return false; // the rest is for videos
    else {
        auto *t = el->mutable_video()->mutable_transport();
        auto *vp = el->mutable_video()->mutable_video();
        auto *v = m->mutable_video();
        if (key == "behavior") { const int i = std::clamp(val.toInt(), 0, 3); v->set_playback_behavior(MT::PlaybackBehavior(i)); t->set_playback_behavior(Media::TransportProperties::PlaybackBehavior(i)); }
        else if (key == "loopCount") { const uint n = uint(std::clamp(x, 1.0, 9999.0)); v->set_times_to_loop(n); t->set_times_to_loop(n); }
        else if (key == "loopTime") { v->set_loop_time(std::max(0.0, x)); t->set_loop_time(std::max(0.0, x)); }
        else if (key == "softLoop") { v->set_soft_loop(b); vp->set_soft_loop(b); }
        else if (key == "softLoopDuration") { v->set_soft_loop_duration(std::max(0.0, x)); vp->set_soft_loop_duration(std::max(0.0, x)); }
        else if (key == "end") { const int i = std::clamp(val.toInt(), 0, 4); v->set_end_behavior(MT::EndBehavior(i)); vp->set_end_behavior(Media::VideoProperties::EndBehavior(i)); }
        else if (key == "retrigger") { t->set_retrigger(Media::TransportProperties::RetriggerSetting(std::clamp(val.toInt(), 1, 3))); m->set_always_retrigger(val.toInt() == 1); }
        else return setTransport(t, key == "volume" ? el->mutable_video()->mutable_audio() : nullptr, key, val);
    }
    return true;
}

void setNaturalSize(Action *a, double w, double h)
{
    if (auto *d = drawing(a->mutable_media()->mutable_element())) {
        d->mutable_natural_size()->set_width(w);
        d->mutable_natural_size()->set_height(h);
    }
}

bool retriggers(const QVariantMap &c)
{
    switch (c.value("retrigger").toInt()) {
    case Media::TransportProperties::RETRIGGER_SETTING_ALWAYS: return true;
    case Media::TransportProperties::RETRIGGER_SETTING_NEVER: return false;
    default: return c.value("foreground").toBool() || c.value("behavior").toInt() == MT::PLAYBACK_BEHAVIOR_STOP;
    }
}

} // namespace mediacue
