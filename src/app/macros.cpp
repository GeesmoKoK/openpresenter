#include "macros.h"
#include "actions.h"
#include "settings.h"
#include "ctlconfig.h"
#include "prodoc.h"
#include <QTimer>

Macros *Macros::instance()
{
    static Macros *s = new Macros;
    return s;
}

Macros::Macros(QObject *parent) : QObject(parent)
{
    ctl::load("Macros", m_doc);
    // Trigger on Startup
    QTimer::singleShot(1500, this, [this] {
        if (Prefs::instance()->value("advanced/suppressAutoStart").toBool()) return;
        for (const auto &m : m_doc.macros()) if (m.trigger_on_startup()) trigger(pro::uuid(m.uuid()));
    });
}

QStringList Macros::iconNames() const
{
    QStringList out;
    for (int i = 0; i <= rv::data::MacrosDocument::Macro::ImageTypeCustom; ++i)
        out << QString::fromStdString(rv::data::MacrosDocument::Macro::ImageType_Name(rv::data::MacrosDocument::Macro::ImageType(i))).mid(9);
    return out;
}

void Macros::changed()
{
    ctl::save("Macros", m_doc);
    emit macrosChanged();
}

rv::data::MacrosDocument::Macro *Macros::mfind(const QString &uuid)
{
    for (auto &m : *m_doc.mutable_macros()) if (pro::uuid(m.uuid()) == uuid.toUpper()) return &m;
    return nullptr;
}

rv::data::MacrosDocument::MacroCollection *Macros::mcollection(const QString &uuid)
{
    for (auto &c : *m_doc.mutable_macro_collections()) if (pro::uuid(c.uuid()) == uuid.toUpper()) return &c;
    return nullptr;
}

QString Macros::resolve(const rv::data::CollectionElementType &id) const
{
    for (const auto &m : m_doc.macros()) if (pro::uuid(m.uuid()) == pro::uuid(id.parameter_uuid()) && id.has_parameter_uuid()) return pro::uuid(m.uuid());
    for (const auto &m : m_doc.macros()) if (m.name() == id.parameter_name()) return pro::uuid(m.uuid());
    return {};
}

QVariantMap Macros::look(const rv::data::CollectionElementType &id) const
{
    const auto *m = const_cast<Macros *>(this)->mfind(resolve(id));
    if (!m) return {};
    return {{"uuid", pro::uuid(m->uuid())}, {"color", m->has_color() ? pro::color(m->color(), true) : QColor("#3A3A3D")}, {"kind", iconNames().value(m->image_type())}};
}

QVariantMap Macros::entry(const rv::data::MacrosDocument::Macro &m) const
{
    QStringList summary;
    for (const auto &a : m.actions()) summary << Actions::describe(Actions::toMap(a));
    return {{"uuid", pro::uuid(m.uuid())}, {"name", QString::fromStdString(m.name())},
            {"color", m.has_color() ? pro::color(m.color(), true) : QColor("#3A3A3D")}, {"imageType", int(m.image_type())},
            {"triggerOnStartup", m.trigger_on_startup()}, {"actionCount", m.actions_size()}, {"summary", summary.join(", ")}};
}

QVariantList Macros::list() const
{
    auto *coll = const_cast<Macros *>(this)->mcollection(m_collection);
    if (!coll) return allMacros();
    QVariantList out;
    for (const auto &it : coll->items())
        if (auto *m = const_cast<Macros *>(this)->mfind(pro::uuid(it.macro_id()))) out << entry(*m);
    return out;
}

QVariantList Macros::allMacros() const
{
    QVariantList out;
    for (const auto &m : m_doc.macros()) out << entry(m);
    return out;
}

QVariantList Macros::collections() const
{
    QVariantList out;
    for (const auto &c : m_doc.macro_collections())
        out << QVariantMap{{"uuid", pro::uuid(c.uuid())}, {"name", QString::fromStdString(c.name())}, {"count", c.items_size()}};
    return out;
}

QString Macros::add(const QString &name)
{
    auto *m = m_doc.add_macros();
    pro::newUuid(m->mutable_uuid());
    m->set_name((name.isEmpty() ? tr("Macro") : name).toStdString());
    pro::setColor(m->mutable_color(), QColor("#3D8EF7"));
    if (auto *coll = mcollection(m_collection)) *coll->add_items()->mutable_macro_id() = m->uuid();
    QString id = pro::uuid(m->uuid());
    changed();
    return id;
}

void Macros::remove(const QString &uuid)
{
    auto *ms = m_doc.mutable_macros();
    for (int i = 0; i < ms->size(); ++i)
        if (pro::uuid(ms->Get(i).uuid()) == uuid.toUpper()) { ms->DeleteSubrange(i, 1); break; }
    for (auto &c : *m_doc.mutable_macro_collections()) {
        auto *items = c.mutable_items();
        for (int k = items->size() - 1; k >= 0; --k) if (pro::uuid(items->Get(k).macro_id()) == uuid.toUpper()) items->DeleteSubrange(k, 1);
    }
    changed();
}

QString Macros::duplicate(const QString &uuid)
{
    auto *src = mfind(uuid);
    if (!src) return {};
    rv::data::MacrosDocument::Macro copy = *src;
    pro::newUuid(copy.mutable_uuid());
    copy.set_name(copy.name() + " " + tr("Copy").toStdString());
    *m_doc.add_macros() = copy;
    if (mcollection(m_collection)) addToCollection(pro::uuid(copy.uuid()), m_collection);   // where it can be seen
    else changed();
    return pro::uuid(copy.uuid());
}

void Macros::rename(const QString &uuid, const QString &name)
{
    if (auto *m = mfind(uuid)) { if (!name.trimmed().isEmpty()) m->set_name(name.toStdString()); changed(); }
}

void Macros::setColor(const QString &uuid, const QColor &c)
{
    if (auto *m = mfind(uuid)) { pro::setColor(m->mutable_color(), c); changed(); }
}

void Macros::setIcon(const QString &uuid, int t)
{
    if (auto *m = mfind(uuid); m && rv::data::MacrosDocument::Macro::ImageType_IsValid(t)) { m->set_image_type(rv::data::MacrosDocument::Macro::ImageType(t)); changed(); }
}

void Macros::setTriggerOnStartup(const QString &uuid, bool on)
{
    if (auto *m = mfind(uuid)) { m->set_trigger_on_startup(on); changed(); }
}

QVariantList Macros::actions(const QString &uuid) const
{
    QVariantList out;
    if (auto *m = const_cast<Macros *>(this)->mfind(uuid))
        for (const auto &a : m->actions()) out << Actions::toMap(a);
    return out;
}

void Macros::setActions(const QString &uuid, const QVariantList &actions)
{
    auto *m = mfind(uuid);
    if (!m) return;
    m->clear_actions();
    for (const auto &v : actions) *m->add_actions() = Actions::fromMap(v.toMap());
    changed();
}

void Macros::addAction(const QString &uuid, const QVariantMap &action)
{
    if (auto *m = mfind(uuid)) { *m->add_actions() = Actions::fromMap(action); changed(); }
}

void Macros::trigger(const QString &uuid)
{
    auto *m = mfind(uuid);
    if (!m) return;
    emit triggered(pro::uuid(m->uuid()));
    Actions::instance()->runList(m->actions());
}

void Macros::triggerIndex(int index)
{
    QVariantList l = list();
    if (index >= 0 && index < l.size()) trigger(l[index].toMap()["uuid"].toString());
}

QString Macros::addCollection(const QString &name)
{
    auto *c = m_doc.add_macro_collections();
    pro::newUuid(c->mutable_uuid());
    c->set_name((name.isEmpty() ? tr("Collection") : name).toStdString());
    m_collection = pro::uuid(c->uuid());
    changed();
    return m_collection;
}

void Macros::removeCollection(const QString &uuid)
{
    auto *cs = m_doc.mutable_macro_collections();
    for (int i = 0; i < cs->size(); ++i)
        if (pro::uuid(cs->Get(i).uuid()) == uuid.toUpper()) { cs->DeleteSubrange(i, 1); if (m_collection == uuid.toUpper()) m_collection.clear(); changed(); return; }
}

void Macros::renameCollection(const QString &uuid, const QString &name)
{
    if (auto *c = mcollection(uuid)) { if (!name.trimmed().isEmpty()) c->set_name(name.toStdString()); changed(); }
}

void Macros::addToCollection(const QString &macro, const QString &collection)
{
    auto *c = mcollection(collection);
    auto *m = mfind(macro);
    if (!c || !m) return;
    for (const auto &it : c->items()) if (pro::uuid(it.macro_id()) == macro.toUpper()) return;
    *c->add_items()->mutable_macro_id() = m->uuid();
    changed();
}

void Macros::removeFromCollection(const QString &macro, const QString &collection)
{
    auto *c = mcollection(collection);
    if (!c) return;
    auto *items = c->mutable_items();
    for (int k = items->size() - 1; k >= 0; --k) if (pro::uuid(items->Get(k).macro_id()) == macro.toUpper()) items->DeleteSubrange(k, 1);
    changed();
}
