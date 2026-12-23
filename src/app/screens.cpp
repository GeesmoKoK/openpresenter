#include "notifications.h"
#include "screens.h"
#include "importers.h"
#include "actions.h"
#include "appcontroller.h"
#include "docstore.h"
#include "editorops.h"
#include "ctlconfig.h"
#include "mediaengine.h"
#include "themedoc.h"
#include "stage.h"
#include "renderer.h"
#include "slideview.h"
#include <QDateTime>
#include <QDir>
#include <QPainter>
#include <QFile>
#include <QSaveFile>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

using namespace rv::data;
using Outs = google::protobuf::RepeatedPtrField<Screen>;

static Outs *outs(ProPresenterScreen &s)
{
    switch (s.Arrangement_case()) {
    case ProPresenterScreen::kArrangementCombined: return s.mutable_arrangement_combined()->mutable_screens();
    case ProPresenterScreen::kArrangementEdgeBlend: return s.mutable_arrangement_edge_blend()->mutable_screens();
    default: return s.mutable_arrangement_single()->mutable_screens();
    }
}
static const Outs &outs(const ProPresenterScreen &s)
{
    switch (s.Arrangement_case()) {
    case ProPresenterScreen::kArrangementCombined: return s.arrangement_combined().screens();
    case ProPresenterScreen::kArrangementEdgeBlend: return s.arrangement_edge_blend().screens();
    default: return s.arrangement_single().screens();
    }
}
static QString arrangementOf(const ProPresenterScreen &s)
{
    switch (s.Arrangement_case()) {
    case ProPresenterScreen::kArrangementCombined: return "grouped";
    case ProPresenterScreen::kArrangementEdgeBlend: return "edgeblend";
    default: return s.arrangement_single().screens_size() > 1 ? "mirror" : "single";
    }
}
static bool enabledOf(const ProPresenterScreen &s)
{
    return s.RenderingEnabledOptional_case() == ProPresenterScreen::RENDERINGENABLEDOPTIONAL_NOT_SET || s.rendering_enabled();
}
static void setRect(Graphics::Rect *r, double x, double y, double w, double h)
{
    r->mutable_origin()->set_x(x); r->mutable_origin()->set_y(y);
    r->mutable_size()->set_width(w); r->mutable_size()->set_height(h);
}
static QScreen *qscreen(const QString &name)
{
    for (QScreen *s : QGuiApplication::screens()) if (s->name() == name) return s;
    return nullptr;
}
static void newOutput(Screen *o, int w = 1920, int h = 1080)
{
    pro::newUuid(o->mutable_uuid());
    setRect(o->mutable_bounds(), 0, 0, w, h);
    setRect(o->mutable_subscreen_unit_rect(), 0, 0, 1, 1);
    o->set_aspect_ratio_locked(true);
    o->set_gamma(1);
    auto *ca = o->mutable_color_adjustment();
    ca->set_gamma(1); ca->set_red_level(1); ca->set_green_level(1); ca->set_blue_level(1); ca->set_contrast(1);
    o->mutable_alpha_settings()->set_mode(Screen::AlphaSettings::MODE_DISABLED);
    for (auto *p : {o->mutable_corner_values()->mutable_top_right(), o->mutable_corner_values()->mutable_bottom_right()}) p->set_x(1);
    for (auto *p : {o->mutable_corner_values()->mutable_bottom_left(), o->mutable_corner_values()->mutable_bottom_right()}) p->set_y(1);
    auto *d = o->mutable_output_display();
    d->set_type(OutputDisplay::TYPE_SCREEN);
    d->mutable_mode()->set_width(w); d->mutable_mode()->set_height(h); d->mutable_mode()->set_refresh_rate(60);
}
static void assignDisplay(Screen *o, const QString &name)
{
    auto *d = o->mutable_output_display();
    QScreen *qs = qscreen(name);
    if (!qs) { d->clear_name(); d->clear_devicename(); d->clear_model(); d->clear_serial(); d->clear_vendor(); return; }
    d->set_type(OutputDisplay::TYPE_SCREEN);
    d->set_name(name.toStdString());
    d->set_devicename(name.toStdString());
    d->set_model(qs->model().toStdString());
    d->set_vendor(qs->manufacturer().toStdString());
    d->set_serial(qs->serialNumber().toStdString());
    const QRect g = qs->geometry();
    const int w = qRound(g.width() * qs->devicePixelRatio()), h = qRound(g.height() * qs->devicePixelRatio());
    setRect(d->mutable_bounds(), g.x(), g.y(), w, h);
    d->mutable_mode()->set_name(QStringLiteral("%1x%2").arg(w).arg(h).toStdString());
    d->mutable_mode()->set_width(w); d->mutable_mode()->set_height(h);
    d->mutable_mode()->set_refresh_rate(qs->refreshRate());
    o->mutable_bounds()->mutable_size()->set_width(w);
    o->mutable_bounds()->mutable_size()->set_height(h);
}
// Edge-blend: lay N outputs of w px side by side with ov px overlaps (stored as unit rects).
static void layoutEdgeBlend(ProPresenterScreen &s, double ov)
{
    auto *a = s.mutable_arrangement_edge_blend();
    const int n = a->screens_size();
    if (!n) return;
    const double w = a->screens(0).bounds().size().width(), W = n * w - (n - 1) * ov;
    for (int i = 0; i < n; ++i) setRect(a->mutable_screens(i)->mutable_subscreen_unit_rect(), i * (w - ov) / W, 0, w / W, 1);
    a->set_screen_count(n);
    while (a->edge_blends_size() > n - 1) a->mutable_edge_blends()->RemoveLast();
    while (a->edge_blends_size() < n - 1) {
        auto *b = a->add_edge_blends();
        pro::newUuid(b->mutable_uuid());
        b->set_radius(1); b->set_intensity(1); b->set_mode(EdgeBlend::MODE_CUBIC);
    }
    for (int i = 0; i < n - 1; ++i) {
        auto *b = a->mutable_edge_blends(i);
        *b->mutable_left_screen()->mutable_uuid() = a->screens(i).uuid();
        b->mutable_left_screen()->set_edge(EdgeBlend::Screen::EDGE_RIGHT);
        *b->mutable_right_screen()->mutable_uuid() = a->screens(i + 1).uuid();
        b->mutable_right_screen()->set_edge(EdgeBlend::Screen::EDGE_LEFT);
    }
}
static double edgeOverlap(const ProPresenterScreen &s)
{
    const auto &o = outs(s);
    if (o.size() < 2) return 0;
    const double uw = o[0].subscreen_unit_rect().size().width(), dx = o[1].subscreen_unit_rect().origin().x();
    return uw > 0 ? qRound(o[0].bounds().size().width() * (1 - dx / uw)) : 0;
}
static void layoutGrouped(ProPresenterScreen &s)
{
    auto *a = s.mutable_arrangement_combined();
    const int r = std::max(1u, a->rows()), c = std::max(1u, a->columns());
    a->set_rows(r); a->set_columns(c);
    const int w = a->screens_size() ? a->screens(0).bounds().size().width() : 1920, h = a->screens_size() ? a->screens(0).bounds().size().height() : 1080;
    while (a->screens_size() > r * c) a->mutable_screens()->RemoveLast();
    while (a->screens_size() < r * c) newOutput(a->add_screens(), w, h);
    for (int i = 0; i < r * c; ++i) {
        setRect(a->mutable_screens(i)->mutable_subscreen_unit_rect(), double(i % c) / c, double(i / c) / r, 1.0 / c, 1.0 / r);
        a->mutable_screens(i)->set_name(QStringLiteral("%1-%2").arg(i / c + 1).arg(i % c + 1).toStdString());
    }
}
static ProAudienceLook::ProScreenLook defaultScreenLook(const UUID &screen)
{
    ProAudienceLook::ProScreenLook l;
    *l.mutable_pro_screen_uuid() = screen;
    l.set_props_enabled(true); l.set_props_layer_enabled(true); l.set_messages_layer_enabled(true);
    l.set_announcements_enabled(true); l.set_presentation_foreground_enabled(true);
    l.set_presentation_background_enabled(true); l.set_live_video_enabled(true);
    return l;
}
static const ProAudienceLook::ProScreenLook *screenLook(const ProAudienceLook &look, const QString &screen)
{
    for (const auto &sl : look.screen_looks()) if (pro::uuid(sl.pro_screen_uuid()) == screen) return &sl;
    return nullptr;
}
static ProAudienceLook::ProScreenLook *screenLook(ProAudienceLook &look, const UUID &screen)
{
    for (auto &sl : *look.mutable_screen_looks()) if (pro::uuid(sl.pro_screen_uuid()) == pro::uuid(screen)) return &sl;
    auto *sl = look.add_screen_looks();
    *sl = defaultScreenLook(screen);
    return sl;
}
static Slide::Element blockElement(const QString &name, const QRectF &r)
{
    Slide::Element se;
    auto e = pro::defaultTextElement({}, 1920, 1080);
    e.clear_text();
    e.set_name(name.toStdString());
    setRect(e.mutable_bounds(), r.x(), r.y(), r.width(), r.height());
    e.mutable_fill()->set_enable(true);
    pro::setColor(e.mutable_fill()->mutable_color(), Qt::black);
    e.mutable_stroke()->set_enable(false);
    *se.mutable_element() = e;
    return se;
}

// ----------------------------------------------------------------

Screens *Screens::instance()
{
    static Screens *s = new Screens;
    return s;
}

QString Screens::configDir()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)).filePath("Workspace");
}

Screens::Screens(QObject *parent) : QObject(parent)
{
    QSettings st;
    m_audienceOn = st.value("outputs/audience", false).toBool();
    m_stageOn = st.value("outputs/stage", false).toBool();
    m_windowed = st.value("outputs/windowed").toStringList();
    m_layerSources = {};
    m_testPattern = {{"active", false}, {"type", "colorBars"}, {"screen", QString()}, {"color", QColor(Qt::red)}, {"intensity", 1.0},
                     {"text", tr("Test Pattern")}, {"gridSpacing", 100}, {"drawGrid", true}, {"drawCircles", true}, {"drawLines", true}, {"invert", false}};
    reload();
    auto *app = AppController::instance();
    connect(app, &AppController::liveChanged, this, &Screens::syncAudience);
    auto follow = [this](const QString &p) { if (p == m_ann.path && m_ann.follow()) emit announcementsChanged(); };
    connect(DocStore::instance(), &DocStore::documentChanged, this, follow);
    connect(EditorOps::instance(), &EditorOps::slideEdited, this, follow);
    connect(DocStore::instance(), &DocStore::documentRenamed, this, [this](const QString &from, const QString &to) {
        if (m_audPath == from) { m_audPath = to; emit audienceChanged(); }
        if (m_ann.path == from) { m_ann.path = to; emit announcementsChanged(); }
    });
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { // free-form mask editor
        if (m_editMask.isEmpty() || p != ctl::scratchPath("mask")) return;
        const auto *s = DocStore::instance()->slide(p, 0);
        for (auto &m : *m_ws.mutable_masks()) {
            if (!s || pro::uuid(m.base_slide().uuid()) != m_editMask) continue;
            const UUID id = m.base_slide().uuid();
            *m.mutable_base_slide() = s->base_slide();
            *m.mutable_base_slide()->mutable_uuid() = id;
            edited();
        }
    });
    connect(app, &AppController::clearRequested, this, [this](const QString &l) { if (l == "announcements" || l == "all") clearAnnouncements(); });
    m_annTimer.setSingleShot(true);
    connect(&m_annTimer, &QTimer::timeout, this, &Screens::advanceAnnouncement);
    // looks, masks, stage layouts and slide destination triggered by slides / macros
    // (deferred: Actions' own start-up may already need Screens::instance())
    QTimer::singleShot(0, this, [this] { connect(Actions::instance(), &Actions::externalAction, this, &Screens::runExternal); });
    syncAudience();
    auto displays = [this] { emit displaysChanged(); emit outputWindowsChanged(); };
    connect(qApp, &QGuiApplication::screenAdded, this, displays);
    connect(qApp, &QGuiApplication::screenRemoved, this, displays);
}

void Screens::reload()
{
    m_ws.Clear();
    QFile f(QDir(configDir()).filePath("ProPresenterWorkspace"));
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray b = f.readAll();
        if (!m_ws.ParseFromArray(b.constData(), int(b.size()))) { // keep the unreadable file, defaults would overwrite it
            m_ws.Clear();
            Notifications::instance()->loaded(f.fileName(), false);
        }
    }
    ensureDefaults();
    ++m_rev;
    emit changed();
    emit outputWindowsChanged();
}

bool Screens::save() const
{
    QDir().mkpath(configDir());
    QSaveFile f(QDir(configDir()).filePath("ProPresenterWorkspace"));
    if (!f.open(QIODevice::WriteOnly)) return false;
    const std::string b = m_ws.SerializeAsString();
    return f.write(b.data(), qint64(b.size())) == qint64(b.size()) && f.commit();
}

void Screens::ensureDefaults()
{
    // Looks first: addScreen() adds its columns to every look, the live one included.
    if (m_ws.audience_looks_size() == 0) {
        auto *l = m_ws.add_audience_looks();
        pro::newUuid(l->mutable_uuid());
        l->set_name(tr("Default").toStdString());
    }
    if (m_ws.live_audience_look().uuid().string().empty()) {
        *m_ws.mutable_live_audience_look() = m_ws.audience_looks(0);
        *m_ws.mutable_live_audience_look()->mutable_original_look_uuid() = m_ws.audience_looks(0).uuid();
    }
    if (m_ws.pro_screens_size() == 0) {
        // First run: Audience on the 2nd display, Stage on the 3rd (if present), else placeholders.
        const auto qs = QGuiApplication::screens();
        addScreen("audience", "single", qs.size() > 1 ? qs[1]->name() : QString(), tr("Audience"));
        addScreen("stage", "single", qs.size() > 2 ? qs[2]->name() : QString(), tr("Stage"));
    }
    for (auto &l : *m_ws.mutable_audience_looks())
        for (const auto &s : m_ws.pro_screens())
            if (s.screen_type() == ProPresenterScreen::SCREEN_TYPE_AUDIENCE) screenLook(l, s.uuid());
    for (const auto &s : m_ws.pro_screens())
        if (s.screen_type() == ProPresenterScreen::SCREEN_TYPE_AUDIENCE) screenLook(*m_ws.mutable_live_audience_look(), s.uuid());
}

void Screens::edited(bool outputsChanged)
{
    ++m_rev;
    save();
    emit changed();
    if (outputsChanged) emit outputWindowsChanged();
}

ProPresenterScreen *Screens::find(const QString &uuid)
{
    for (auto &s : *m_ws.mutable_pro_screens()) if (pro::uuid(s.uuid()) == uuid.toUpper()) return &s;
    return nullptr;
}
const ProPresenterScreen *Screens::find(const QString &uuid) const { return const_cast<Screens *>(this)->find(uuid); }

ProAudienceLook *Screens::findLook(const QString &uuid)
{
    if (uuid == "live") return m_ws.mutable_live_audience_look();
    for (auto &l : *m_ws.mutable_audience_looks()) if (pro::uuid(l.uuid()) == uuid.toUpper()) return &l;
    return nullptr;
}
const ProAudienceLook *Screens::findLook(const QString &uuid) const { return const_cast<Screens *>(this)->findLook(uuid); }

// ---------------------------------------------------------------- screens

QString Screens::addScreen(const QString &type, const QString &arrangement, const QString &display, const QString &name)
{
    auto *s = m_ws.add_pro_screens();
    pro::newUuid(s->mutable_uuid());
    const bool stage = type == "stage";
    s->set_screen_type(stage ? ProPresenterScreen::SCREEN_TYPE_STAGE : ProPresenterScreen::SCREEN_TYPE_AUDIENCE);
    int n = 0;
    for (const auto &o : m_ws.pro_screens()) n += o.screen_type() == s->screen_type();
    s->set_name((name.isEmpty() ? (stage ? tr("Stage") : tr("Audience")) + (n > 1 ? QStringLiteral(" %1").arg(n) : QString()) : name).toStdString());
    pro::setColor(s->mutable_background_color(), Qt::black);
    if (arrangement == "grouped") {
        s->mutable_arrangement_combined()->set_rows(1);
        s->mutable_arrangement_combined()->set_columns(2);
        layoutGrouped(*s);
    } else if (arrangement == "edgeblend") {
        for (int i = 0; i < 2; ++i) newOutput(s->mutable_arrangement_edge_blend()->add_screens());
        layoutEdgeBlend(*s, 240);
    } else {
        for (int i = 0; i < (arrangement == "mirror" ? 2 : 1); ++i) newOutput(s->mutable_arrangement_single()->add_screens());
    }
    auto *o = outs(*s);
    for (int i = 0; i < o->size(); ++i) {
        if (o->size() > 1 && arrangement != "grouped") (*o)[i].set_name(QStringLiteral("%1").arg(i + 1).toStdString());
        if (i == 0 && !display.isEmpty()) assignDisplay(&(*o)[0], display);
    }
    const QString id = pro::uuid(s->uuid());
    if (!stage) {
        for (auto &l : *m_ws.mutable_audience_looks()) screenLook(l, s->uuid());
        screenLook(*m_ws.mutable_live_audience_look(), s->uuid());
    }
    if (m_ws.pro_screens_size() > 16) qWarning("OpenPresenter: more than 16 screens configured");
    edited(true);
    return id;
}

void Screens::removeScreen(const QString &uuid)
{
    auto *list = m_ws.mutable_pro_screens();
    for (int i = 0; i < list->size(); ++i)
        if (pro::uuid((*list)[i].uuid()) == uuid.toUpper()) { list->DeleteSubrange(i, 1); break; }
    auto dropLook = [&](ProAudienceLook &l) {
        auto *sl = l.mutable_screen_looks();
        for (int i = sl->size() - 1; i >= 0; --i) if (pro::uuid((*sl)[i].pro_screen_uuid()) == uuid.toUpper()) sl->DeleteSubrange(i, 1);
    };
    for (auto &l : *m_ws.mutable_audience_looks()) dropLook(l);
    dropLook(*m_ws.mutable_live_audience_look());
    auto *maps = m_ws.mutable_stage_layout_mappings();
    for (int i = maps->size() - 1; i >= 0; --i) if (pro::uuid((*maps)[i].screen().parameter_uuid()) == uuid.toUpper()) maps->DeleteSubrange(i, 1);
    m_windowed.removeAll(uuid.toUpper());
    edited(true);
}

QVariantMap Screens::screen(const QString &uuid) const
{
    const auto *s = find(uuid);
    if (!s) return {};
    QVariantList ol;
    for (const auto &o : outs(*s)) {
        const auto &d = o.output_display();
        const auto &ca = o.color_adjustment();
        const auto &cv = o.corner_values();
        const QString disp = QString::fromStdString(d.name());
        ol << QVariantMap{
            {"uuid", pro::uuid(o.uuid())}, {"name", QString::fromStdString(o.name())}, {"display", disp},
            {"connected", qscreen(disp) != nullptr}, {"model", QString::fromStdString(d.model())},
            {"vendor", QString::fromStdString(d.vendor())}, {"serial", QString::fromStdString(d.serial())},
            {"width", int(o.bounds().size().width())}, {"height", int(o.bounds().size().height())},
            {"x", d.bounds().origin().x()}, {"y", d.bounds().origin().y()}, {"refresh", d.mode().refresh_rate()},
            {"renderFormat", int(d.render_format())}, {"videoDelay", d.video_delay()}, {"hdrNits", d.hdr_max_nits_offset()},
            {"keyMode", int(d.blackmagic().key_mode())}, {"blend", d.blackmagic().blend_value()},
            {"alphaMode", int(o.alpha_settings().mode())}, {"alphaDisplay", QString::fromStdString(o.alpha_settings().alpha_device().display().name())},
            {"gamma", ca.gamma()}, {"blackLevel", ca.black_level()}, {"red", ca.red_level()}, {"green", ca.green_level()},
            {"blue", ca.blue_level()}, {"brightness", ca.brightness()}, {"contrast", ca.contrast()},
            {"rotation", o.rotation()}, {"aspectLocked", o.aspect_ratio_locked()}, {"cornerPin", o.corner_pinning_enabled()},
            {"tlx", cv.top_left().x()}, {"tly", cv.top_left().y()}, {"trx", cv.top_right().x()}, {"try", cv.top_right().y()},
            {"blx", cv.bottom_left().x()}, {"bly", cv.bottom_left().y()}, {"brx", cv.bottom_right().x()}, {"bry", cv.bottom_right().y()},
            {"ux", o.subscreen_unit_rect().origin().x()}, {"uy", o.subscreen_unit_rect().origin().y()},
            {"uw", o.subscreen_unit_rect().size().width()}, {"uh", o.subscreen_unit_rect().size().height()},
        };
    }
    QVariantList bl;
    if (s->has_arrangement_edge_blend())
        for (const auto &b : s->arrangement_edge_blend().edge_blends())
            bl << QVariantMap{{"radius", b.radius()}, {"intensity", b.intensity()}, {"mode", int(b.mode())},
                              {"blackLevel", b.left_screen().black_level()}, {"width", edgeOverlap(*s)}};
    const QSize c = canvasSize(uuid);
    return {{"uuid", pro::uuid(s->uuid())}, {"name", QString::fromStdString(s->name())},
            {"type", s->screen_type() == ProPresenterScreen::SCREEN_TYPE_STAGE ? "stage" : "audience"},
            {"enabled", enabledOf(*s)}, {"color", pro::color(s->background_color())}, {"colorEnabled", s->background_color_enabled()},
            {"arrangement", arrangementOf(*s)}, {"rows", s->arrangement_combined().rows()}, {"columns", s->arrangement_combined().columns()},
            {"outputs", ol}, {"blends", bl}, {"width", c.width()}, {"height", c.height()},
            {"windowed", m_windowed.contains(pro::uuid(s->uuid()))}};
}

QVariantList Screens::screens() const
{
    QVariantList l;
    for (const auto &s : m_ws.pro_screens()) l << screen(pro::uuid(s.uuid()));
    return l;
}

QVariantList Screens::screensOfType(const QString &type, bool enabledOnly) const
{
    QVariantList l;
    for (const auto &s : m_ws.pro_screens()) {
        const bool stage = s.screen_type() == ProPresenterScreen::SCREEN_TYPE_STAGE;
        if (stage == (type == "stage") && (!enabledOnly || enabledOf(s)))
            l << QVariantMap{{"uuid", pro::uuid(s.uuid())}, {"name", QString::fromStdString(s.name())}, {"type", type}};
    }
    return l;
}

QString Screens::firstScreen(const QString &type) const
{
    const auto l = screensOfType(type);
    return l.isEmpty() ? QString() : l.first().toMap().value("uuid").toString();
}

QSize Screens::canvasSize(const QString &uuid) const
{
    const auto *s = find(uuid);
    if (!s || outs(*s).empty()) return {1920, 1080};
    const auto &o = outs(*s)[0];
    const double w = std::max(1.0, o.bounds().size().width()), h = std::max(1.0, o.bounds().size().height());
    const double uw = o.subscreen_unit_rect().size().width(), uh = o.subscreen_unit_rect().size().height();
    if (s->has_arrangement_combined() || s->has_arrangement_edge_blend())
        return QSize(qRound(uw > 0 ? w / uw : w), qRound(uh > 0 ? h / uh : h));
    return QSize(qRound(w), qRound(h));
}

QVariantList Screens::displays() const
{
    QVariantList l;
    const auto all = QGuiApplication::screens();
    for (QScreen *s : all) {
        const QRect g = s->geometry();
        l << QVariantMap{{"name", s->name()}, {"model", s->model()}, {"vendor", s->manufacturer()}, {"serial", s->serialNumber()},
                         {"x", g.x()}, {"y", g.y()}, {"width", qRound(g.width() * s->devicePixelRatio())},
                         {"height", qRound(g.height() * s->devicePixelRatio())}, {"refresh", s->refreshRate()},
                         {"primary", s == QGuiApplication::primaryScreen()}};
    }
    return l;
}

QVariantList Screens::outputWindows() const
{
    QVariantList l;
    for (const auto &s : m_ws.pro_screens()) {
        if (!enabledOf(s)) continue;
        const bool stage = s.screen_type() == ProPresenterScreen::SCREEN_TYPE_STAGE;
        const QString id = pro::uuid(s.uuid());
        if (m_windowed.contains(id)) l << QVariantMap{{"screen", id}, {"index", -1}, {"display", QString()}, {"windowed", true}};
        if (qApp->property("noDisplayOutputs").toBool()) continue; // --screenshot runs must not cover real displays
        if (stage ? !m_stageOn : !m_audienceOn) continue; // toolbar toggles only affect system displays
        const auto &o = outs(s);
        for (int i = 0; i < o.size(); ++i) {
            const QString d = QString::fromStdString(o[i].output_display().name());
            if (o[i].output_display().type() == OutputDisplay::TYPE_SCREEN && qscreen(d))
                l << QVariantMap{{"screen", id}, {"index", i}, {"display", d}, {"windowed", false}};
            const auto &al = o[i].alpha_settings();
            const QString key = QString::fromStdString(al.alpha_device().display().name());
            if (al.mode() >= Screen::AlphaSettings::MODE_PREMULTIPLIED && key != d && qscreen(key))
                l << QVariantMap{{"screen", id}, {"index", i}, {"display", key}, {"windowed", false}, {"key", true}};
        }
    }
    return l;
}

void Screens::setScreen(const QString &uuid, const QString &key, const QVariant &v)
{
    auto *s = find(uuid);
    if (!s) return;
    bool o = false;
    if (key == "name" && v.toString().trimmed().isEmpty()) {}   // no name: the old one stays
    else if (key == "name") s->set_name(v.toString().toStdString());
    else if (key == "color") pro::setColor(s->mutable_background_color(), v.value<QColor>());
    else if (key == "colorEnabled") s->set_background_color_enabled(v.toBool());
    else if (key == "enabled") { s->set_rendering_enabled(v.toBool()); o = true; }
    else if (key == "rows" || key == "columns") {
        if (!s->has_arrangement_combined()) return;
        if (key == "rows") s->mutable_arrangement_combined()->set_rows(std::clamp(v.toInt(), 1, 8));
        else s->mutable_arrangement_combined()->set_columns(std::clamp(v.toInt(), 1, 8));
        layoutGrouped(*s); o = true;
    } else if (key == "count") {
        const int n = std::clamp(v.toInt(), 1, 16);
        if (s->has_arrangement_combined()) return;
        const double ov = edgeOverlap(*s);
        auto *list = outs(*s);
        const int w = list->empty() ? 1920 : (*list)[0].bounds().size().width(), h = list->empty() ? 1080 : (*list)[0].bounds().size().height();
        while (list->size() > n) list->RemoveLast();
        while (list->size() < n) { newOutput(list->Add(), w, h); list->rbegin()->set_name(QString::number(list->size()).toStdString()); }
        if (s->has_arrangement_edge_blend()) layoutEdgeBlend(*s, ov);
        o = true;
    } else return;
    edited(o);
}

void Screens::setOutput(const QString &uuid, int index, const QString &key, const QVariant &v)
{
    auto *s = find(uuid);
    if (!s || index < 0 || index >= outs(*s)->size()) return;
    Screen *o = &(*outs(*s))[index];
    auto *d = o->mutable_output_display();
    auto *ca = o->mutable_color_adjustment();
    auto *cv = o->mutable_corner_values();
    const double x = v.toDouble();
    bool geom = false, outsChanged = false;
    if (key == "display") { assignDisplay(o, v.toString()); geom = outsChanged = true; }
    else if (key == "name") o->set_name(v.toString().toStdString());
    else if (key == "width" || key == "height") {
        const double w = o->bounds().size().width(), h = o->bounds().size().height();
        double nw = key == "width" ? x : w, nh = key == "height" ? x : h;
        if (o->aspect_ratio_locked() && w > 0 && h > 0) (key == "width" ? nh : nw) = key == "width" ? qRound(x * h / w) : qRound(x * w / h);
        o->mutable_bounds()->mutable_size()->set_width(std::max(16.0, nw));
        o->mutable_bounds()->mutable_size()->set_height(std::max(16.0, nh));
        d->mutable_mode()->set_width(uint32_t(std::max(16.0, nw))); d->mutable_mode()->set_height(uint32_t(std::max(16.0, nh)));
        geom = true;
    }
    else if (key == "refresh") d->mutable_mode()->set_refresh_rate(x);
    else if (key == "x") d->mutable_bounds()->mutable_origin()->set_x(x);
    else if (key == "y") d->mutable_bounds()->mutable_origin()->set_y(x);
    else if (key == "renderFormat") d->set_render_format(OutputDisplay::RenderFormat(v.toInt()));
    else if (key == "videoDelay") d->set_video_delay(v.toInt());
    else if (key == "hdrNits") d->set_hdr_max_nits_offset(v.toInt());
    else if (key == "keyMode") d->mutable_blackmagic()->set_key_mode(OutputDisplay::Blackmagic::KeyMode(v.toInt()));
    else if (key == "blend") d->mutable_blackmagic()->set_blend_value(x);
    else if (key == "alphaMode") outsChanged = true, o->mutable_alpha_settings()->set_mode(Screen::AlphaSettings::Mode(v.toInt()));
    else if (key == "alphaDisplay") outsChanged = true, o->mutable_alpha_settings()->mutable_alpha_device()->mutable_display()->set_name(v.toString().toStdString());
    else if (key == "gamma") { ca->set_gamma(x); o->set_gamma(x); }
    else if (key == "blackLevel") { ca->set_black_level(x); o->set_black_level(x); }
    else if (key == "red") ca->set_red_level(x);
    else if (key == "green") ca->set_green_level(x);
    else if (key == "blue") ca->set_blue_level(x);
    else if (key == "brightness") ca->set_brightness(x);
    else if (key == "contrast") ca->set_contrast(x);
    else if (key == "rotation") o->set_rotation(x);
    else if (key == "aspectLocked") o->set_aspect_ratio_locked(v.toBool());
    else if (key == "cornerPin") o->set_corner_pinning_enabled(v.toBool());
    else if (key == "tlx") cv->mutable_top_left()->set_x(x);
    else if (key == "tly") cv->mutable_top_left()->set_y(x);
    else if (key == "trx") cv->mutable_top_right()->set_x(x);
    else if (key == "try") cv->mutable_top_right()->set_y(x);
    else if (key == "blx") cv->mutable_bottom_left()->set_x(x);
    else if (key == "bly") cv->mutable_bottom_left()->set_y(x);
    else if (key == "brx") cv->mutable_bottom_right()->set_x(x);
    else if (key == "bry") cv->mutable_bottom_right()->set_y(x);
    else return;
    if (geom && s->has_arrangement_edge_blend()) {
        // every projector of a blend shares one resolution
        for (auto &other : *outs(*s)) *other.mutable_bounds()->mutable_size() = o->bounds().size();
        layoutEdgeBlend(*s, edgeOverlap(*s));
    }
    if (geom && s->has_arrangement_combined())
        for (auto &other : *outs(*s)) *other.mutable_bounds()->mutable_size() = o->bounds().size();
    edited(outsChanged);
}

void Screens::setEdgeBlend(const QString &uuid, int index, const QString &key, const QVariant &v)
{
    auto *s = find(uuid);
    if (!s || !s->has_arrangement_edge_blend() || index < 0 || index >= s->arrangement_edge_blend().edge_blends_size()) return;
    auto *b = s->mutable_arrangement_edge_blend()->mutable_edge_blends(index);
    if (key == "width") layoutEdgeBlend(*s, std::max(0.0, v.toDouble()));
    else if (key == "radius") b->set_radius(v.toDouble());
    else if (key == "intensity") b->set_intensity(v.toDouble());
    else if (key == "mode") { b->set_mode(EdgeBlend::Mode(v.toInt())); b->mutable_left_screen()->set_mode(b->mode()); b->mutable_right_screen()->set_mode(b->mode()); }
    else if (key == "blackLevel") { b->mutable_left_screen()->set_black_level(v.toDouble()); b->mutable_right_screen()->set_black_level(v.toDouble()); }
    else return;
    edited();
}

void Screens::toggleWindowedOutput(const QString &screenUuid)
{
    const QString id = screenUuid.toUpper();
    if (!m_windowed.removeAll(id)) m_windowed << id;
    QSettings().setValue("outputs/windowed", m_windowed);
    ++m_rev;
    emit changed();
    emit outputWindowsChanged();
}

void Screens::setAudienceEnabled(bool on)
{
    if (on == m_audienceOn) return;
    m_audienceOn = on;
    QSettings().setValue("outputs/audience", on);
    emit outputWindowsChanged();
}

void Screens::setStageEnabled(bool on)
{
    if (on == m_stageOn) return;
    m_stageOn = on;
    QSettings().setValue("outputs/stage", on);
    emit outputWindowsChanged();
}

// ---------------------------------------------------------------- looks

QVariantList Screens::looks() const
{
    QVariantList l;
    for (const auto &k : m_ws.audience_looks())
        l << QVariantMap{{"uuid", pro::uuid(k.uuid())}, {"name", QString::fromStdString(k.name())}, {"duration", k.transition_duration()}};
    return l;
}

QString Screens::liveLook() const { return pro::uuid(m_ws.live_audience_look().original_look_uuid()); }

QString Screens::addLook(const QString &name, const QString &copyFrom)
{
    auto *l = m_ws.add_audience_looks();
    QString own = name;
    if (const auto *src = findLook(copyFrom)) {
        *l = *src;
        if (own.isEmpty()) own = tr("%1 Copy").arg(QString::fromStdString(l->name()));
    }
    l->clear_original_look_uuid();
    pro::newUuid(l->mutable_uuid());
    l->set_name((own.isEmpty() ? tr("Look %1").arg(m_ws.audience_looks_size()) : own).toStdString());
    for (const auto &s : m_ws.pro_screens())
        if (s.screen_type() == ProPresenterScreen::SCREEN_TYPE_AUDIENCE) screenLook(*l, s.uuid());
    const QString id = pro::uuid(l->uuid());
    edited();
    return id;
}

void Screens::removeLook(const QString &uuid)
{
    auto *list = m_ws.mutable_audience_looks();
    if (list->size() <= 1) return; // keep at least one look
    for (int i = 0; i < list->size(); ++i)
        if (pro::uuid((*list)[i].uuid()) == uuid.toUpper()) { list->DeleteSubrange(i, 1); break; }
    edited();
}

void Screens::renameLook(const QString &uuid, const QString &name)
{
    if (auto *l = findLook(uuid)) if (!name.trimmed().isEmpty()) l->set_name(name.toStdString());
    if (liveLook() == uuid.toUpper()) if (!name.trimmed().isEmpty()) m_ws.mutable_live_audience_look()->set_name(name.toStdString());
    edited();
}

void Screens::setLookDuration(const QString &uuid, double s)
{
    if (auto *l = findLook(uuid)) l->set_transition_duration(std::max(0.0, s));
    if (liveLook() == uuid.toUpper()) m_ws.mutable_live_audience_look()->set_transition_duration(std::max(0.0, s));
    edited();
}

// "file#slide" of an alternate theme; "" when there is none or the theme is gone
static QString themeOf(const ProAudienceLook::ProScreenLook &l)
{
    if (!l.has_template_document_file_path()) return {};
    const QString file = pro::resolveUrl(l.template_document_file_path());
    if (file.isEmpty() || !theme::isTheme(file)) return {};
    const auto *doc = DocStore::instance()->get(file);
    if (!doc) return {};
    for (int i = 0; i < doc->cues_size(); ++i)
        if (const auto *s = pro::slideOf(doc->cues(i)); s && pro::uuid(s->base_slide().uuid()) == pro::uuid(l.template_slide_uuid())) return file + "#" + QString::number(i);
    return file + "#0";
}

QVariantMap Screens::lookLayers(const QString &lookUuid, const QString &screenUuid) const
{
    const auto *l = findLook(lookUuid);
    ProAudienceLook::ProScreenLook def;
    const auto *sl = l ? screenLook(*l, screenUuid.toUpper()) : nullptr;
    if (!sl) { def = defaultScreenLook({}); sl = &def; }
    return {{"slide", sl->presentation_foreground_enabled()}, {"media", sl->presentation_background_enabled()},
            {"liveVideo", sl->live_video_enabled()}, {"announcements", sl->announcements_enabled()},
            {"props", sl->props_layer_enabled()}, {"messages", sl->messages_layer_enabled()},
            {"mask", sl->has_mask_uuid() ? pro::uuid(sl->mask_uuid()) : QString()},
            {"theme", themeOf(*sl)}};
}

void Screens::setLookLayer(const QString &lookUuid, const QString &screenUuid, const QString &key, const QVariant &v)
{
    UUID su;
    su.set_string(screenUuid.toUpper().toStdString());
    QList<ProAudienceLook *> targets{findLook(lookUuid)};
    if (lookUuid != "live" && liveLook() == lookUuid.toUpper()) targets << m_ws.mutable_live_audience_look();
    for (auto *l : targets) {
        if (!l) continue;
        auto *sl = screenLook(*l, su);
        const bool b = v.toBool();
        if (key == "slide") sl->set_presentation_foreground_enabled(b);
        else if (key == "media") sl->set_presentation_background_enabled(b);
        else if (key == "liveVideo") sl->set_live_video_enabled(b);
        else if (key == "announcements") sl->set_announcements_enabled(b);
        else if (key == "props") { sl->set_props_layer_enabled(b); sl->set_props_enabled(b); }
        else if (key == "messages") sl->set_messages_layer_enabled(b);
        else if (key == "mask") { if (v.toString().isEmpty()) sl->clear_mask_uuid(); else sl->mutable_mask_uuid()->set_string(v.toString().toUpper().toStdString()); }
        else if (key == "theme") { if (v.toString().isEmpty()) { sl->clear_template_document_file_path(); sl->clear_template_slide_uuid(); } else {
            const QString file = v.toString().section('#', 0, -2);
            const auto *t = DocStore::instance()->slide(file, v.toString().section('#', -1).toInt());
            if (!t || !theme::isTheme(file)) continue;
            pro::setFileUrl(sl->mutable_template_document_file_path(), file);
            *sl->mutable_template_slide_uuid() = t->base_slide().uuid();
        } }
    }
    edited();
}

std::function<void(const QString &)> Screens::themeUsers(const QString &file)
{
    QVector<ProAudienceLook::ProScreenLook *> users;
    auto collect = [&](ProAudienceLook &l) {
        for (auto &sl : *l.mutable_screen_looks())
            if (sl.has_template_document_file_path() && QFileInfo(pro::resolveUrl(sl.template_document_file_path())) == QFileInfo(file)) users << &sl;
    };
    for (auto &l : *m_ws.mutable_audience_looks()) collect(l);
    collect(*m_ws.mutable_live_audience_look());
    return [this, users](const QString &now) {
        if (users.isEmpty()) return;
        for (auto *sl : users) pro::setFileUrl(sl->mutable_template_document_file_path(), now);
        edited();
    };
}

void Screens::makeLookLive(const QString &uuid)
{
    const auto *l = uuid.isEmpty() ? nullptr : findLook(uuid);
    if (!l) return;
    auto *live = m_ws.mutable_live_audience_look();
    *live = *l;
    *live->mutable_original_look_uuid() = l->uuid();
    edited();
}

QVariantMap Screens::liveLayers(const QString &screenUuid) const
{
    QVariantMap m = lookLayers("live", screenUuid);
    const auto *s = find(screenUuid);
    m["color"] = s && s->background_color_enabled() ? pro::color(s->background_color()) : QColor(Qt::black);
    m["enabled"] = !s || enabledOf(*s);
    return m;
}

// ---------------------------------------------------------------- masks

QVariantList Screens::masks() const
{
    QVariantList l;
    for (const auto &m : m_ws.masks()) l << QVariantMap{{"uuid", pro::uuid(m.base_slide().uuid())}, {"name", QString::fromStdString(m.name())}};
    return l;
}

const ProMask *Screens::mask(const QString &uuid) const
{
    if (uuid.isEmpty()) return nullptr;
    for (const auto &m : m_ws.masks()) if (pro::uuid(m.base_slide().uuid()) == uuid.toUpper()) return &m;
    return nullptr;
}

QString Screens::addMask(const QString &name, const QString &preset, double amount)
{
    auto *m = m_ws.add_masks();
    m->set_name((name.isEmpty() ? tr("Mask %1").arg(m_ws.masks_size()) : name).toStdString());
    pro::newUuid(m->mutable_base_slide()->mutable_uuid());
    const QString id = pro::uuid(m->base_slide().uuid());
    setMaskPreset(id, preset, amount);
    return id;
}

void Screens::removeMask(const QString &uuid)
{
    auto *list = m_ws.mutable_masks();
    for (int i = 0; i < list->size(); ++i)
        if (pro::uuid((*list)[i].base_slide().uuid()) == uuid.toUpper()) { list->DeleteSubrange(i, 1); break; }
    edited();
}

void Screens::renameMask(const QString &uuid, const QString &name)
{
    for (auto &m : *m_ws.mutable_masks()) if (pro::uuid(m.base_slide().uuid()) == uuid.toUpper()) if (!name.trimmed().isEmpty()) m.set_name(name.toStdString());
    edited();
}

QString Screens::editMask(const QString &uuid)
{
    const auto *m = mask(uuid);
    if (!m) return {};
    const QString path = ctl::scratchPath("mask");
    auto p = pro::newPresentation(QString::fromStdString(m->name()));
    const int c = p.cues_size() ? 0 : pro::addTextSlide(p, QString());
    *pro::mutableSlideOf(p.mutable_cues(c))->mutable_base_slide() = m->base_slide();
    p.mutable_background()->set_is_enabled(true);   // black shapes must be visible while editing; not part of the mask
    pro::setColor(p.mutable_background()->mutable_color(), QColor("#4A6FA5"));
    m_editMask.clear();
    DocStore::instance()->adopt(path, p);
    m_editMask = uuid.toUpper();
    return path;
}

static QList<std::pair<QString, QRectF>> maskBars(const QString &preset, double a)
{
    const double W = 1920, H = 1080, h = H * a, w = W * a;
    QList<std::pair<QString, QRectF>> r;
    if (preset == "letterbox" || preset == "frame" || preset == "top") r.append({"Top", {0, 0, W, h}});
    if (preset == "letterbox" || preset == "frame" || preset == "bottom") r.append({"Bottom", {0, H - h, W, h}});
    if (preset == "pillarbox" || preset == "frame") { r.append({"Left", {0, 0, w, H}}); r.append({"Right", {W - w, 0, w, H}}); }
    return r;
}

QVariantMap Screens::maskPreset(const QString &uuid) const
{
    const auto *m = mask(uuid);
    if (!m) return {};
    const auto &s = m->base_slide();
    if (!s.elements_size()) return {{"preset", "blank"}, {"amount", 0.1}};
    const auto &b = s.elements(0).element().bounds().size();
    if (s.size().width() == 1920 && s.size().height() == 1080)
        for (const char *preset : {"frame", "letterbox", "pillarbox", "top", "bottom"}) {
            const double a = QLatin1String(preset) == "pillarbox" ? b.width() / 1920 : b.height() / 1080;
            const auto bars = maskBars(preset, a);
            bool same = bars.size() == s.elements_size();
            for (int i = 0; same && i < bars.size(); ++i) {
                const auto &e = s.elements(i).element();
                // everything but the id and the last digits of the place must be as the preset makes it
                auto plain = blockElement(bars[i].first, bars[i].second);
                auto *p = plain.mutable_element();
                const auto &o = e.bounds();
                same = std::abs(o.origin().x() - bars[i].second.x()) < 0.5 && std::abs(o.origin().y() - bars[i].second.y()) < 0.5
                    && std::abs(o.size().width() - bars[i].second.width()) < 0.5 && std::abs(o.size().height() - bars[i].second.height()) < 0.5;
                *p->mutable_uuid() = e.uuid();
                *p->mutable_bounds() = o;
                same = same && p->SerializeAsString() == e.SerializeAsString();
            }
            if (same) return {{"preset", preset}, {"amount", a}};
        }
    return {{"preset", ""}, {"amount", 0.1}};
}

void Screens::setMaskPreset(const QString &uuid, const QString &preset, double a)
{
    for (auto &m : *m_ws.mutable_masks()) {
        if (pro::uuid(m.base_slide().uuid()) != uuid.toUpper()) continue;
        auto *s = m.mutable_base_slide();
        s->clear_elements();
        s->mutable_size()->set_width(1920); s->mutable_size()->set_height(1080);
        for (const auto &[name, r] : maskBars(preset, a)) *s->add_elements() = blockElement(name, r);
    }
    edited();
}

// ---------------------------------------------------------------- stage mappings

QString Screens::stageLayout(const QString &screenUuid) const
{
    for (const auto &a : m_ws.stage_layout_mappings())
        if (pro::uuid(a.screen().parameter_uuid()) == screenUuid.toUpper()) return pro::uuid(a.layout().parameter_uuid());
    return {};
}

void Screens::setStageLayout(const QString &screenUuid, const QString &layoutUuid)
{
    const auto *s = find(screenUuid);
    if (!s) return;
    Stage::ScreenAssignment *a = nullptr;
    for (auto &m : *m_ws.mutable_stage_layout_mappings())
        if (pro::uuid(m.screen().parameter_uuid()) == screenUuid.toUpper()) a = &m;
    if (!a) a = m_ws.add_stage_layout_mappings();
    *a->mutable_screen()->mutable_parameter_uuid() = s->uuid();
    a->mutable_screen()->set_parameter_name(s->name());
    a->mutable_layout()->mutable_parameter_uuid()->set_string(layoutUuid.toUpper().toStdString());
    a->mutable_layout()->set_parameter_name(StageLayouts::instance()->layoutName(layoutUuid).toStdString());
    edited();
}

// ---------------------------------------------------------------- live state

void Screens::syncAudience()
{
    auto *app = AppController::instance();
    if (m_stageOnly) return; // audience keeps its last content
    if (m_audPath == app->livePath() && m_audSlide == app->live().slide) return;
    m_audPath = app->livePath();
    m_audSlide = app->live().slide;
    emit audienceChanged();
}

void Screens::setStageOnly(bool on)
{
    if (on == m_stageOnly) return;
    m_stageOnly = on;
    emit audienceChanged();
    syncAudience();
}

bool Screens::isAnnouncement(const QString &path) const
{
    auto *d = DocStore::instance()->get(path);
    return d && d->content_destination() == Action::CONTENT_DESTINATION_ANNOUNCEMENTS;
}

void Screens::setDestination(const QString &path, bool ann, int item)
{
    if (item >= 0) {
        LibraryOps().setItemDestination(item, ann);
        if (ann || !isAnnouncement(path)) return;   // a presentation that goes there by itself has to be told, too
    }
    auto *d = DocStore::instance()->get(path);
    if (!d) return;
    d->set_content_destination(ann ? Action::CONTENT_DESTINATION_ANNOUNCEMENTS : Action::CONTENT_DESTINATION_GLOBAL);
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
}

void Screens::triggerAnnouncement(const QString &path, int cue, const QString &itemUuid, const QString &arrangement, int row)
{
    auto *d = DocStore::instance()->get(path);
    if (!d || cue < 0 || cue >= d->cues_size()) return;
    m_ann.show(path, cue, row, arrangement);
    m_annItem = itemUuid;
    emit announcementsChanged();
    // Go To Next timer drives the typical announcement loop (SPEC §4.6).
    const double secs = Actions::autoAdvanceSeconds(d->cues(cue), d->slide_show_duration());
    if (secs > 0) m_annTimer.start(int(secs * 1000)); else m_annTimer.stop();
}

void Screens::advanceAnnouncement()
{
    const auto [cue, row] = Actions::advanceTarget(m_ann);
    fireAnnouncement(cue, row);
}

// Through App.trigger when possible, so the cue's actions run too.
void Screens::fireAnnouncement(int cue, int row)
{
    if (cue < 0) return;
    const OnAir on = m_ann;
    if (AppController::instance()->announces(on.path, m_annItem)) AppController::instance()->triggerAs(on.path, cue, row, m_annItem, on.arrangement);
    else {   // a normal presentation that an action put here
        triggerAnnouncement(on.path, cue, m_annItem, on.arrangement, row);
        Actions::instance()->runCue(on.path, cue, true);
    }
}

bool Screens::goToAnnouncement(int row)
{
    m_ann.follow();
    const auto order = m_ann.order();
    if (!m_ann.slide || row < 0 || row >= order.size()) return false;
    fireAnnouncement(order.at(row), row);
    return true;
}

bool Screens::stepAnnouncement(int delta)
{
    m_ann.follow();
    auto *b = Builds::instance();
    if (m_ann.slide && (delta > 0 ? b->next(m_ann.path, m_ann.id()) : b->previous(m_ann.path, m_ann.id()))) return true;
    const int row = m_ann.step(delta);
    if (row >= 0) fireAnnouncement(m_ann.order().at(row), row);
    return row >= 0;
}

void Screens::runExternal(const QString &type, const QVariantMap &m)
{
    auto pick = [&](const QVariantList &l, const QVariantMap &t) { // by uuid, else by name
        for (const auto &v : l) if (v.toMap()["uuid"] == t["target"]) return v.toMap()["uuid"].toString();
        for (const auto &v : l) if (v.toMap()["name"] == t["targetName"]) return v.toMap()["uuid"].toString();
        return QString();
    };
    if (type == "look") { if (const QString id = pick(looks(), m); !id.isEmpty()) makeLookLive(id); else Actions::notFound(m); }
    else if (type == "mask") {
        const QString id = pick(masks(), m);
        if (!id.isEmpty() || (m["target"].toString().isEmpty() && (m["targetName"].toString().isEmpty() || m["targetName"] == tr("None"))))   // None: no mask
            for (const auto &v : screensOfType("audience", false)) setLookLayer("live", v.toMap()["uuid"].toString(), "mask", id);
        else Actions::notFound(m);
    } else if (type == "stageLayout" || type == "slideDestination") {
        for (const auto &v : m["assignments"].toList()) {
            const QString scr = pick(screensOfType("stage", false), v.toMap()["screen"].toMap());
            const QString lay = pick(StageLayouts::instance()->layouts(), v.toMap()["layout"].toMap());
            if (!scr.isEmpty() && !lay.isEmpty()) setStageLayout(scr, lay);
            else if (const QVariantMap want = v.toMap()["layout"].toMap(); !want["target"].toString().isEmpty() || !want["targetName"].toString().isEmpty()) Actions::notFound(m);
        }
        const int t = m["slideTarget"].toInt();
        if (t != Action::StageLayoutType::SLIDE_TARGET_NO_CHANGE) setStageOnly(t == Action::StageLayoutType::SLIDE_TARGET_STAGE_ONLY);
    } else if (type == "announcementsClear") clearAnnouncements();
    else if (type == "announcementsPresentation") {
        m_ann = {};
        m_ann.path = m["path"].toString();
        m_annItem.clear();
        stepAnnouncement(1);
    }
}

void Screens::clearAnnouncements()
{
    m_annTimer.stop();
    MediaEngine::instance()->clearAnnouncement();
    m_ann.rewind();
    if (!m_ann.slide) return;
    m_ann.slide.reset();
    emit announcementsChanged();
}

void Screens::setLayerSource(const QString &layer, const QUrl &url)
{
    m_layerSources[layer] = url;
    emit layerSourcesChanged();
}

static QString scalingKey(const QString &f)
{
    return "outputs/scaling/" + QString::fromLatin1(QUrl::toPercentEncoding(AppController::toLocalFile(f)));
}

QString Screens::mediaScaling(const QString &file) const
{
    QSettings s;
    const QString def = s.value("outputs/scaling", "fit").toString();
    return file.isEmpty() ? def : s.value(scalingKey(file), def).toString();
}

void Screens::setMediaScaling(const QString &file, const QString &mode)
{
    QSettings().setValue(file.isEmpty() ? QString("outputs/scaling") : scalingKey(file), mode);
    ++m_rev;
    emit changed();
}

MaskView::MaskView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &MaskView::maskChanged, this, [this] { update(); });
    connect(Screens::instance(), &Screens::changed, this, [this] { update(); });
}

void MaskView::paint(QPainter *p)
{
    if (const auto *m = Screens::instance()->mask(m_mask))
        render::paintSlide(p, QRectF(0, 0, width(), height()), m->base_slide(), DocStore::instance()->renderContext());
}
