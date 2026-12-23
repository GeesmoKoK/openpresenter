#include "props.h"
#include "ctlconfig.h"
#include "docstore.h"
#include "mediaprobe.h"
#include "prodoc.h"
#include "transitions.h"
#include <QTimer>

Props *Props::instance()
{
    static Props *s = new Props;
    return s;
}

Props::Props(QObject *parent) : QObject(parent)
{
    ctl::load("Props", m_doc);
    const double seconds = m_doc.has_transition() ? m_doc.transition().duration() : 0.5;
    Transitions::upgradeOwn(m_doc.mutable_transition(), seconds);
    rebuild();
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { if (!m_adopting && p == renderPath()) pullEdits(); });
    connect(AppController::instance(), &AppController::clearRequested, this, [this](const QString &l) { if (l == "all" || l == "props") clearAll(); });
}

QString Props::renderPath() const { return ctl::scratchPath("props"); }

rv::data::PropSlide *Props::propSlide(rv::data::Cue &c)
{
    for (auto &a : *c.mutable_actions())
        if (a.has_slide() && a.slide().has_prop()) return a.mutable_slide()->mutable_prop();
    auto *a = c.add_actions();
    pro::newUuid(a->mutable_uuid());
    a->set_isenabled(true);
    a->set_type(rv::data::Action::ACTION_TYPE_PROP_SLIDE);
    return a->mutable_slide()->mutable_prop();
}

void Props::rebuild()
{
    // the same props as are drawn: the document stays, and with it what the editor can undo
    if (auto *now = DocStore::instance()->get(renderPath()); now && now->cues_size() == m_doc.cues_size()) {
        bool same = true;
        for (int i = 0; i < m_doc.cues_size(); ++i) same = same && pro::uuid(now->cues(i).uuid()) == pro::uuid(m_doc.cues(i).uuid());
        if (same) {
            for (int i = 0; i < m_doc.cues_size(); ++i) now->mutable_cues(i)->set_name(m_doc.cues(i).name());
            return;
        }
    }
    rv::data::Presentation p = pro::newPresentation("Props");
    for (auto &c : *m_doc.mutable_cues()) {
        int i = pro::addTextSlide(p, QString());
        p.mutable_cues(i)->set_name(c.name());
        for (auto &g : *p.mutable_cue_groups())
            for (auto &id : *g.mutable_cue_identifiers()) if (id.string() == p.cues(i).uuid().string()) id = c.uuid();
        *p.mutable_cues(i)->mutable_uuid() = c.uuid();   // whose slide it is, see pullEdits
        *pro::mutableSlideOf(p.mutable_cues(i))->mutable_base_slide() = propSlide(c)->base_slide();
    }
    m_adopting = true;
    DocStore::instance()->adopt(renderPath(), p);
    m_adopting = false;
}

void Props::pullEdits()
{
    auto *p = DocStore::instance()->get(renderPath());
    if (!p) return;
    for (const auto &c : p->cues())
        if (const int i = indexOf(pro::uuid(c.uuid())); i >= 0)
            if (auto *s = pro::slideOf(c)) *propSlide(*m_doc.mutable_cues(i))->mutable_base_slide() = s->base_slide();
    ctl::save("Props", m_doc);
    emit propsChanged();
}

void Props::changed()
{
    ctl::save("Props", m_doc);
    rebuild();
    emit propsChanged();
}

void Props::setTransitionDuration(double d)
{
    Transitions::setOwnDuration(m_doc.mutable_transition(), d);
    ctl::save("Props", m_doc);
    emit propsChanged();
}

QVariantMap Props::transition() const { return Transitions::toMap(m_doc.transition()); }

void Props::setTransition(const QVariantMap &t)
{
    Transitions::setOwn(m_doc.mutable_transition(), t);
    ctl::save("Props", m_doc);
    emit propsChanged();
}

int Props::indexOf(const QString &uuid) const
{
    for (int i = 0; i < m_doc.cues_size(); ++i) if (pro::uuid(m_doc.cues(i).uuid()) == uuid.toUpper()) return i;
    return -1;
}

rv::data::PropDocument::PropCollection *Props::mcollection(const QString &uuid)
{
    for (auto &c : *m_doc.mutable_prop_collections()) if (pro::uuid(c.uuid()) == uuid.toUpper()) return &c;
    return nullptr;
}

QString Props::resolve(const rv::data::CollectionElementType &id) const
{
    if (indexOf(pro::uuid(id.parameter_uuid())) >= 0) return pro::uuid(id.parameter_uuid());
    for (const auto &c : m_doc.cues()) if (c.name() == id.parameter_name()) return pro::uuid(c.uuid());
    return {};
}

QVariantMap Props::entry(int i) const
{
    auto &c = const_cast<rv::data::Cue &>(m_doc.cues(i));
    auto *ps = const_cast<Props *>(this)->propSlide(c);
    const QString id = pro::uuid(c.uuid());
    return {{"uuid", id}, {"name", QString::fromStdString(c.name())}, {"index", i}, {"active", isActive(id)},
            {"autoClear", ps->auto_clear_enabled()}, {"autoClearDuration", ps->auto_clear_duration()}};
}

QVariantList Props::list() const
{
    auto *coll = const_cast<Props *>(this)->mcollection(m_collection);
    if (!coll) return allProps();
    QVariantList out;
    for (const auto &it : coll->items()) if (int i = indexOf(pro::uuid(it.prop_cue_uuid())); i >= 0) out << entry(i);
    return out;
}

QVariantList Props::allProps() const
{
    QVariantList out;
    for (int i = 0; i < m_doc.cues_size(); ++i) out << entry(i);
    return out;
}

QVariantList Props::collections() const
{
    QVariantList out;
    for (const auto &c : m_doc.prop_collections())
        out << QVariantMap{{"uuid", pro::uuid(c.uuid())}, {"name", QString::fromStdString(c.name())}, {"singleProp", c.single_prop_enabled()}, {"count", c.items_size()}};
    return out;
}

QVariantList Props::activeIndices() const
{
    QVariantList out;
    for (int i = 0; i < m_doc.cues_size(); ++i) if (m_active.contains(pro::uuid(m_doc.cues(i).uuid()))) out << i;
    return out;
}

QString Props::add(const QString &name)
{
    auto *c = m_doc.add_cues();
    pro::newUuid(c->mutable_uuid());
    c->set_isenabled(true);
    c->set_name((name.isEmpty() ? tr("Prop") : name).toStdString());
    auto *s = propSlide(*c)->mutable_base_slide();
    pro::newUuid(s->mutable_uuid());
    s->mutable_size()->set_width(1920);
    s->mutable_size()->set_height(1080);
    auto e = pro::defaultTextElement(QString::fromStdString(c->name()), 1920, 1080);
    e.mutable_bounds()->mutable_origin()->set_y(860);
    e.mutable_bounds()->mutable_size()->set_height(160);
    e.mutable_stroke()->set_width(0);
    *s->add_elements()->mutable_element() = e;
    if (auto *coll = mcollection(m_collection)) *coll->add_items()->mutable_prop_cue_uuid() = c->uuid();
    QString id = pro::uuid(c->uuid());
    changed();
    return id;
}

QString Props::duplicate(const QString &uuid)
{
    int i = indexOf(uuid);
    if (i < 0) return {};
    auto *c = m_doc.add_cues();
    *c = m_doc.cues(i);
    pro::newUuid(c->mutable_uuid());
    c->set_name(c->name() + " " + tr("Copy").toStdString());
    QString id = pro::uuid(c->uuid());
    if (mcollection(m_collection)) addToCollection(id, m_collection);   // where it can be seen
    else changed();
    return id;
}

void Props::remove(const QString &uuid)
{
    int i = indexOf(uuid);
    if (i < 0) return;
    hide(uuid);
    for (auto &coll : *m_doc.mutable_prop_collections()) {
        auto *items = coll.mutable_items();
        for (int k = items->size() - 1; k >= 0; --k) if (pro::uuid(items->Get(k).prop_cue_uuid()) == uuid.toUpper()) items->DeleteSubrange(k, 1);
    }
    m_doc.mutable_cues()->DeleteSubrange(i, 1);
    changed();
    emit activeChanged();
}

void Props::rename(const QString &uuid, const QString &name)
{
    if (int i = indexOf(uuid); i >= 0) { if (!name.trimmed().isEmpty()) m_doc.mutable_cues(i)->set_name(name.toStdString()); changed(); }
}

void Props::setAutoClear(const QString &uuid, bool enabled, double seconds)
{
    int i = indexOf(uuid);
    if (i < 0) return;
    auto *ps = propSlide(*m_doc.mutable_cues(i));
    ps->set_auto_clear_enabled(enabled);
    ps->set_auto_clear_duration(seconds);
    ctl::save("Props", m_doc);
    emit propsChanged();
}

void Props::show(const QString &uuid, double autoClear)
{
    int i = indexOf(uuid);
    if (i < 0) return;
    const QString id = uuid.toUpper();
    // single-prop collections: showing one hides the others of that collection
    for (const auto &coll : m_doc.prop_collections()) {
        if (!coll.single_prop_enabled()) continue;
        bool member = false;
        for (const auto &it : coll.items()) member = member || pro::uuid(it.prop_cue_uuid()) == id;
        if (!member) continue;
        for (const auto &it : coll.items()) if (pro::uuid(it.prop_cue_uuid()) != id) m_active.remove(pro::uuid(it.prop_cue_uuid()));
    }
    const int gen = ++m_showing;
    m_active[id] = gen;
    auto *ps = propSlide(*m_doc.mutable_cues(i));
    auto hideAfter = [this, id, gen](double secs) { if (secs > 0) QTimer::singleShot(int(secs * 1000), this, [this, id, gen] { if (m_active.value(id) == gen) hide(id); }); };
    const double own = ps->auto_clear_enabled() ? ps->auto_clear_duration() : 0;
    QString video;
    if (autoClear == VideoLength)
        for (const auto &e : ps->base_slide().elements())
            if (const QString f = pro::resolveUrl(e.element().fill().media().url(), DocStore::instance()->mediaDirs()); AppController::isVideoFile(f)) video = f;
    if (video.isEmpty()) hideAfter(autoClear >= 0 ? autoClear : own);
    else MediaProbe::instance()->get(video, this, [hideAfter, own](const MediaProbe::Info &i) { hideAfter(i.ms > 0 ? i.ms / 1000.0 : own); });
    emit shown(id, QString::fromStdString(m_doc.cues(i).name()));
    emit activeChanged();
    emit propsChanged();
}

void Props::hide(const QString &uuid)
{
    if (!m_active.remove(uuid.toUpper())) return;
    emit activeChanged();
    emit propsChanged();
}

void Props::clearAll()
{
    if (m_active.isEmpty()) return;
    m_active.clear();
    emit activeChanged();
    emit propsChanged();
}

QString Props::addCollection(const QString &name)
{
    auto *c = m_doc.add_prop_collections();
    pro::newUuid(c->mutable_uuid());
    c->set_name((name.isEmpty() ? tr("Collection") : name).toStdString());
    QString id = pro::uuid(c->uuid());
    m_collection = id;
    changed();
    return id;
}

void Props::removeCollection(const QString &uuid)
{
    auto *cs = m_doc.mutable_prop_collections();
    for (int i = 0; i < cs->size(); ++i)
        if (pro::uuid(cs->Get(i).uuid()) == uuid.toUpper()) { cs->DeleteSubrange(i, 1); if (m_collection == uuid.toUpper()) m_collection.clear(); changed(); return; }
}

void Props::renameCollection(const QString &uuid, const QString &name)
{
    if (auto *c = mcollection(uuid)) { if (!name.trimmed().isEmpty()) c->set_name(name.toStdString()); changed(); }
}

void Props::setSingleProp(const QString &collection, bool on)
{
    if (auto *c = mcollection(collection)) { c->set_single_prop_enabled(on); changed(); }
}

void Props::addToCollection(const QString &prop, const QString &collection)
{
    auto *c = mcollection(collection);
    int i = indexOf(prop);
    if (!c || i < 0) return;
    for (const auto &it : c->items()) if (pro::uuid(it.prop_cue_uuid()) == prop.toUpper()) return;
    *c->add_items()->mutable_prop_cue_uuid() = m_doc.cues(i).uuid();
    changed();
}

void Props::removeFromCollection(const QString &prop, const QString &collection)
{
    auto *c = mcollection(collection);
    if (!c) return;
    auto *items = c->mutable_items();
    for (int k = items->size() - 1; k >= 0; --k) if (pro::uuid(items->Get(k).prop_cue_uuid()) == prop.toUpper()) items->DeleteSubrange(k, 1);
    changed();
}
