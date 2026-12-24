#include "transitions.h"
#include "docstore.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QUuid>

using namespace rv::data;
using Dir = Effect::EffectVariable::EffectDirection;

namespace {
struct TypeInfo { const char *id, *name, *category; bool directional; const char *renderId; };
// Render ids of Cut / Dissolve / Wipe / Cube are the ones real files use [FIX]; others are our own stable ids.
const TypeInfo kTypes[] = {
    {"cut", "Cut", "None", false, "AB29D07B-E9E2-4E0A-93BD-AD3EA58120FA"},
    {"dissolve", "Dissolve", "Dissolves", false, "EC52A828-AD85-4602-B70C-1DEE7C904DB6"},
    {"fade", "Fade Through Color", "Dissolves", false, nullptr},
    {"blur", "Blur Dissolve", "Dissolves", false, nullptr},
    {"push", "Push", "Moves", true, nullptr},
    {"moveIn", "Move In", "Moves", true, nullptr},
    {"reveal", "Reveal", "Moves", true, nullptr},
    {"wipe", "Wipe", "Wipes", true, "7084A71F-C12C-4EEA-8D90-A2D30FB0B256"},
    {"iris", "Iris", "Wipes", false, nullptr},
    {"zoomIn", "Zoom In", "Zooms", false, nullptr},
    {"zoomOut", "Zoom Out", "Zooms", false, nullptr},
    {"swap", "Swap", "3D", true, nullptr},
    {"doorway", "Doorway", "3D", false, nullptr},
    {"pageCurl", "Page Curl", "3D", true, nullptr},
    {"ripple", "Ripple", "Stylize", false, nullptr},
    {"mosaic", "Mosaic", "Stylize", false, nullptr},
    {"lightLeak", "Light Leak", "Stylize", false, nullptr},
    {"flip", "Flip", "3D", true, nullptr},
    {"cube", "Cube", "3D", true, "CD545FC3-70FA-4120-8A48-29EFE903BD10"},
};
const struct { const char *name; Dir::EffectDirection dir; } kDirs[] = {
    {"left", Dir::EFFECT_DIRECTION_LEFT}, {"right", Dir::EFFECT_DIRECTION_RIGHT}, {"up", Dir::EFFECT_DIRECTION_TOP},
    {"down", Dir::EFFECT_DIRECTION_BOTTOM}, {"topLeft", Dir::EFFECT_DIRECTION_TOP_LEFT}, {"topRight", Dir::EFFECT_DIRECTION_TOP_RIGHT},
    {"bottomLeft", Dir::EFFECT_DIRECTION_BOTTOM_LEFT}, {"bottomRight", Dir::EFFECT_DIRECTION_BOTTOM_RIGHT},
};
const TypeInfo *typeById(const QString &id)
{
    for (const auto &t : kTypes) if (id == t.id) return &t;
    return nullptr;
}
const TypeInfo *typeByName(QString n)
{
    n = n.toLower();
    for (const auto &t : kTypes) if (n == QString(t.name).toLower()) return &t;
    // loose matches for effects from other versions ("Fade", "Slide", "Circle", "Zoom"...)
    static const QList<QPair<QString, QString>> loose = {{"fade", "fade"}, {"slide", "moveIn"}, {"move", "moveIn"}, {"circle", "iris"},
                                                         {"zoom", "zoomIn"}, {"wipe", "wipe"}, {"push", "push"}, {"cube", "cube"},
                                                         {"flip", "flip"}, {"blur", "blur"}, {"cut", "cut"}, {"reveal", "reveal"},
                                                         {"curl", "pageCurl"}, {"ripple", "ripple"}, {"mosaic", "mosaic"}, {"pixel", "mosaic"},
                                                         {"swap", "swap"}, {"door", "doorway"}, {"leak", "lightLeak"}};
    for (const auto &l : loose) if (n.contains(l.first)) return typeById(l.second);
    return typeById("dissolve");
}
} // namespace

Transitions *Transitions::instance()
{
    static Transitions *s = new Transitions;
    return s;
}

Transitions::Transitions(QObject *parent) : QObject(parent)
{
    QSettings s;
    m_slide = s.value("transitions/slide", make("dissolve", 0.5)).toMap();
    m_media = s.value("transitions/media", make("dissolve", 1.0)).toMap();
    m_favorites = QJsonDocument::fromJson(s.value("transitions/favorites").toByteArray()).array().toVariantList();
}

void Transitions::store()
{
    QSettings s;
    s.setValue("transitions/slide", m_slide);
    s.setValue("transitions/media", m_media);
    s.setValue("transitions/favorites", QJsonDocument(QJsonArray::fromVariantList(m_favorites)).toJson(QJsonDocument::Compact));
    ++m_rev;
    emit changed();
}

QVariantList Transitions::types() const
{
    QVariantList l;
    for (const auto &t : kTypes) l << QVariantMap{{"type", t.id}, {"name", tr(t.name)}, {"category", tr(t.category)}, {"directional", t.directional}};
    return l;
}

QVariantMap Transitions::make(const QString &type, double duration, const QString &direction)
{
    const TypeInfo *t = typeById(type);
    if (!t) t = typeById("dissolve");
    return {{"type", t->id}, {"name", t->name}, {"duration", type == "cut" ? 0.0 : duration},
            {"direction", t->directional ? (direction.isEmpty() ? QString("left") : direction) : QString()}};
}

QVariantMap Transitions::normalized(const QVariantMap &t)
{
    QVariantMap m = make(t.value("type").toString(), std::clamp(t.value("duration", 0.5).toDouble(), 0.0, 60.0), t.value("direction").toString());
    if (m["type"] == "fade") {
        const QColor c = t.value("color").value<QColor>();
        m["color"] = c.isValid() ? c.name() : QString("#000000");
    }
    return m;
}

QVariantMap Transitions::toMap(const Transition &tr)
{
    if (!tr.has_effect()) return make("cut", 0);
    const TypeInfo *t = typeByName(QString::fromStdString(tr.effect().name()));
    QString dir;
    for (const auto &v : tr.effect().variables())
        if (v.has_direction())
            for (const auto &d : kDirs) if (d.dir == v.direction().direction()) dir = d.name;
    QVariantMap m{{"type", t->id}, {"duration", tr.duration()}, {"direction", dir}};
    for (const auto &v : tr.effect().variables()) if (v.has_color()) m["color"] = pro::color(v.color().color());
    m = normalized(m);
    m["name"] = QString::fromStdString(tr.effect().name());
    return m;
}

namespace {
const struct { const char *id, *name; } kTexts[] = {{"fade", QT_TRANSLATE_NOOP("Transitions", "Fade")}, {"slide", QT_TRANSLATE_NOOP("Transitions", "Slide")}, {"grow", QT_TRANSLATE_NOOP("Transitions", "Grow")},
                                                    {"bounce", QT_TRANSLATE_NOOP("Transitions", "Bounce")}, {"type", QT_TRANSLATE_NOOP("Transitions", "Typewriter")}};
}

QVariantList Transitions::textAnimations()
{
    QVariantList l;
    for (const auto &t : kTexts) l << QVariantMap{{"type", t.id}, {"name", tr(t.name)}};
    return l;
}

QVariantMap Transitions::textAnimation(const Transition &tr)
{
    using By = Effect::EffectVariable::EffectGrouping;
    if (!tr.has_text_animation() || !tr.text_animation().has_effect()) return {{"type", ""}, {"by", int(By::EFFECT_GROUPING_WORD)}, {"direction", "up"}};
    const auto &e = tr.text_animation().effect();
    const QString n = QString::fromStdString(e.name()).toLower();
    // by name: effects of other programs come out as the nearest of ours
    QString type = "fade", dir = "up";
    for (const auto &[word, to] : {std::pair{"type", "type"}, {"bounc", "bounce"}, {"spring", "bounce"}, {"grow", "grow"}, {"zoom", "grow"}, {"scale", "grow"}, {"pop", "grow"},
                                   {"slide", "slide"}, {"move", "slide"}, {"rise", "slide"}, {"fall", "slide"}, {"drop", "slide"}, {"fly", "slide"}})
        if (n.contains(word)) { type = to; break; }
    int by = By::EFFECT_GROUPING_WORD;
    for (const auto &v : e.variables()) {
        if (v.has_grouping() && v.grouping().grouping() != By::EFFECT_GROUPING_INVALID) by = int(v.grouping().grouping());
        if (v.has_direction()) for (const auto &d : kDirs) if (d.dir == v.direction().direction()) dir = d.name;
    }
    return {{"type", type}, {"by", by}, {"direction", dir}};
}

void Transitions::setTextAnimation(Transition *t, const QVariantMap &m)
{
    using By = Effect::EffectVariable::EffectGrouping;
    const QString type = m.value("type").toString();
    if (type.isEmpty()) { t->clear_text_animation(); return; }
    auto *a = t->mutable_text_animation();
    a->set_duration(t->duration());
    auto *e = a->mutable_effect();
    e->Clear();
    pro::newUuid(e->mutable_uuid());
    e->set_enabled(true);
    for (const auto &x : kTexts) if (type == x.id) e->set_name(x.name);
    e->set_render_id(QUuid::createUuidV5(QUuid("6ba7b811-9dad-11d1-80b4-00c04fd430c8"), "openpresenter.text." + type).toString(QUuid::WithoutBraces).toUpper().toStdString());
    e->set_category("Text");
    auto *g = e->add_variables();
    g->set_name("Grouping");
    g->mutable_grouping()->set_grouping(By::EffectGrouping(m.value("by").toInt()));
    g->mutable_grouping()->set_default_grouping(By::EFFECT_GROUPING_WORD);
    g->mutable_grouping()->set_available_groupings(7);
    if (type != "slide" && type != "bounce") return;
    auto *v = e->add_variables();
    v->set_name("Direction");
    Dir::EffectDirection d = Dir::EFFECT_DIRECTION_TOP;
    for (const auto &x : kDirs) if (m.value("direction").toString() == x.name) d = x.dir;
    v->mutable_direction()->set_direction(d);
    v->mutable_direction()->set_default_direction(Dir::EFFECT_DIRECTION_TOP);
    v->mutable_direction()->set_available_directions(170);
}

void Transitions::fromMap(const QVariantMap &m, Transition *tr)
{
    const TypeInfo *t = typeById(m.value("type").toString());
    if (!t) t = typeById("dissolve");
    tr->Clear();
    tr->set_duration(m.value("duration").toDouble());
    auto *e = tr->mutable_effect();
    pro::newUuid(e->mutable_uuid());
    e->set_name(t->name);
    e->set_render_id(t->renderId ? t->renderId : QUuid::createUuidV5(QUuid("6ba7b811-9dad-11d1-80b4-00c04fd430c8"), QString("ambon.transition.") /* seed of ids already written in files: must not change */ + t->id).toString(QUuid::WithoutBraces).toUpper().toStdString());
    e->set_behavior_description(t->name);
    e->set_category(t->category);
    if (qstrcmp(t->id, "fade") == 0) {
        auto *v = e->add_variables();
        v->set_name("Color");
        pro::setColor(v->mutable_color()->mutable_color(), QColor(normalized(m)["color"].toString()));
        pro::setColor(v->mutable_color()->mutable_default_color(), Qt::black);
    }
    if (t->directional) {
        auto *v = e->add_variables();
        v->set_name("Direction");
        v->set_description(QStringLiteral("Direction of %1").arg(t->name).toStdString());
        Dir::EffectDirection d = Dir::EFFECT_DIRECTION_LEFT;
        for (const auto &x : kDirs) if (m.value("direction").toString() == x.name) d = x.dir;
        v->mutable_direction()->set_direction(d);
        v->mutable_direction()->set_default_direction(Dir::EFFECT_DIRECTION_LEFT);
        v->mutable_direction()->set_available_directions(qstrcmp(t->id, "wipe") == 0 ? 495 : 170); // all 8 / the 4 edges
    }
}

void Transitions::setOwn(Transition *t, const QVariantMap &m) { fromMap(normalized(m), t); }

void Transitions::setOwnDuration(Transition *t, double seconds)
{
    seconds = std::clamp(seconds, 0.0, 60.0);
    if (seconds > 0 && toMap(*t)["type"] == "cut") fromMap(make("dissolve", seconds), t);
    else t->set_duration(seconds);
}

void Transitions::upgradeOwn(Transition *t, double seconds)
{
    if (!t->has_effect()) fromMap(make("dissolve", std::clamp(seconds, 0.0, 60.0)), t);
}

void Transitions::setGlobal(const QString &which, const QVariantMap &t)
{
    const QVariantMap m = normalized(t);
    (which == "media" ? m_media : m_slide) = m;
    store();
}

QVariantMap Transitions::slideTransition(const QString &path, int cue) const
{
    const auto *s = DocStore::instance()->slide(path, cue);
    return s && s->has_transition() && s->transition().has_effect() ? toMap(s->transition()) : QVariantMap();
}

QVariantMap Transitions::presentationTransition(const QString &path) const
{
    auto *d = DocStore::instance()->get(path);
    return d && d->has_transition() && d->transition().has_effect() ? toMap(d->transition()) : QVariantMap();
}

QVariantMap Transitions::forSlide(const QString &path, int cue) const
{
    QVariantMap m = slideTransition(path, cue);
    if (m.isEmpty()) m = presentationTransition(path);
    return m.isEmpty() ? m_slide : m;
}

void Transitions::setSlideTransition(const QString &path, int cue, const QVariantMap &t)
{
    auto *d = DocStore::instance()->get(path);
    if (!d || cue < 0 || cue >= d->cues_size()) return;
    auto *s = pro::mutableSlideOf(d->mutable_cues(cue));
    if (!s) return;
    if (t.isEmpty()) s->clear_transition(); else fromMap(t, s->mutable_transition());
    DocStore::instance()->touch(path);
    ++m_rev;
    emit changed();
}

void Transitions::setPresentationTransition(const QString &path, const QVariantMap &t)
{
    auto *d = DocStore::instance()->get(path);
    if (!d) return;
    if (t.isEmpty()) d->clear_transition(); else fromMap(t, d->mutable_transition());
    DocStore::instance()->touch(path);
    ++m_rev;
    emit changed();
}

void Transitions::addFavorite(const QString &name, const QVariantMap &t)
{
    QVariantMap m = normalized(t);
    m["favorite"] = name;
    m_favorites << m;
    store();
}

void Transitions::removeFavorite(int i)
{
    if (i < 0 || i >= m_favorites.size()) return;
    m_favorites.removeAt(i);
    store();
}

QString Transitions::label(const QVariantMap &t) const
{
    if (t.value("type") == "cut") return tr("Cut");
    return QStringLiteral("%1 %2s").arg(t.value("name").toString()).arg(t.value("duration").toDouble(), 0, 'f', 1);
}
