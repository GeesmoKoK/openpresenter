#include "cleargroups.h"
#include "actions.h"
#include "ctlconfig.h"
#include "prodoc.h"

using CG = rv::data::ClearGroupsDocument::ClearGroup;
using CT = rv::data::Action::ClearType;

struct Elem { const char *key; CT::ClearTargetLayer layer; rv::data::Action::ContentDestination dest; };
static const Elem kElems[] = {
    {"music", CT::CLEAR_TARGET_LAYER_AUDIO, rv::data::Action::CONTENT_DESTINATION_GLOBAL},
    {"effects", CT::CLEAR_TARGET_LAYER_AUDIO_EFFECTS, rv::data::Action::CONTENT_DESTINATION_GLOBAL},
    {"messages", CT::CLEAR_TARGET_LAYER_MESSAGES, rv::data::Action::CONTENT_DESTINATION_GLOBAL},
    {"props", CT::CLEAR_TARGET_LAYER_PROP, rv::data::Action::CONTENT_DESTINATION_GLOBAL},
    {"announcements", CT::CLEAR_TARGET_LAYER_SLIDE, rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS},
    {"presentation", CT::CLEAR_TARGET_LAYER_SLIDE, rv::data::Action::CONTENT_DESTINATION_GLOBAL},
    {"media", CT::CLEAR_TARGET_LAYER_BACKGROUND, rv::data::Action::CONTENT_DESTINATION_GLOBAL},
    {"videoInput", CT::CLEAR_TARGET_LAYER_LIVE_VIDEO, rv::data::Action::CONTENT_DESTINATION_GLOBAL},
};

ClearGroups *ClearGroups::instance()
{
    static ClearGroups *s = new ClearGroups;
    return s;
}

CG ClearGroups::defaultGroup()
{
    CG g;
    pro::newUuid(g.mutable_uuid());
    g.set_name(tr("Clear All").toStdString());
    g.set_image_type(CG::ImageTypeAll);
    g.set_is_icon_tinted(true);
    pro::setColor(g.mutable_icon_tint_color(), QColor("#F0EFEC"));
    for (const auto &e : kElems) setElement(g, e.key, true);
    setElement(g, "stopPresentationTimeline", true);
    setElement(g, "stopAnnouncementsTimeline", true);
    return g;
}

ClearGroups::ClearGroups(QObject *parent) : QObject(parent)
{
    if (!ctl::load("ClearGroups", m_doc) || !m_doc.groups_size()) {
        m_doc.Clear();
        *m_doc.add_groups() = defaultGroup();
    }
}

QStringList ClearGroups::elementKeys()
{
    QStringList out;
    for (const auto &e : kElems) out << e.key;
    return out << "stopPresentationTimeline" << "stopAnnouncementsTimeline";
}

bool ClearGroups::hasElement(const CG &g, const QString &key)
{
    if (key == "stopPresentationTimeline" || key == "stopAnnouncementsTimeline") {
        auto d = key == "stopPresentationTimeline" ? rv::data::Action::CONTENT_DESTINATION_GLOBAL : rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS;
        for (int t : g.timeline_targets()) if (t == d) return true;
        return false;
    }
    for (const auto &e : kElems)
        if (key == e.key)
            for (const auto &t : g.layer_targets()) if (t.target_layer() == e.layer && t.content_destination() == e.dest) return true;
    return false;
}

void ClearGroups::setElement(CG &g, const QString &key, bool on)
{
    if (hasElement(g, key) == on) return;
    if (key == "stopPresentationTimeline" || key == "stopAnnouncementsTimeline") {
        auto d = key == "stopPresentationTimeline" ? rv::data::Action::CONTENT_DESTINATION_GLOBAL : rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS;
        auto *tt = g.mutable_timeline_targets();
        if (on) tt->Add(d);
        else for (int i = tt->size() - 1; i >= 0; --i) if (tt->Get(i) == d) { tt->erase(tt->begin() + i); }
        return;
    }
    for (const auto &e : kElems) {
        if (key != e.key) continue;
        auto *lt = g.mutable_layer_targets();
        if (on) { auto *t = lt->Add(); t->set_target_layer(e.layer); t->set_content_destination(e.dest); }
        else for (int i = lt->size() - 1; i >= 0; --i) if (lt->Get(i).target_layer() == e.layer && lt->Get(i).content_destination() == e.dest) lt->DeleteSubrange(i, 1);
    }
}

QStringList ClearGroups::iconNames() const
{
    QStringList out;
    for (int i = 0; i <= CG::ImageTypeExclamation; ++i) out << QString::fromStdString(CG::ImageType_Name(CG::ImageType(i))).mid(9);
    return out;
}

QVariantList ClearGroups::list() const
{
    QVariantList out;
    for (const auto &g : m_doc.groups()) {
        QVariantMap el;
        for (const QString &k : elementKeys()) el[k] = hasElement(g, k);
        out << QVariantMap{{"uuid", pro::uuid(g.uuid())}, {"name", QString::fromStdString(g.name())}, {"imageType", int(g.image_type())},
                           {"tinted", g.is_icon_tinted()}, {"tint", g.has_icon_tint_color() ? pro::color(g.icon_tint_color(), true) : QColor("#E5484D")},
                           {"hidden", g.is_hidden_in_preview()}, {"nextSlide", g.clear_presentation_next_slide()}, {"elements", el}};
    }
    return out;
}

void ClearGroups::changed()
{
    ctl::save("ClearGroups", m_doc);
    emit groupsChanged();
}

CG *ClearGroups::mfind(const QString &uuid)
{
    for (auto &g : *m_doc.mutable_groups()) if (pro::uuid(g.uuid()) == uuid.toUpper()) return &g;
    return nullptr;
}

QString ClearGroups::resolve(const rv::data::CollectionElementType &id) const
{
    for (const auto &g : m_doc.groups()) if (id.has_parameter_uuid() && pro::uuid(g.uuid()) == pro::uuid(id.parameter_uuid())) return pro::uuid(g.uuid());
    for (const auto &g : m_doc.groups()) if (g.name() == id.parameter_name()) return pro::uuid(g.uuid());
    return {};
}

QString ClearGroups::add(const QString &name)
{
    CG g = defaultGroup();
    g.set_name((name.isEmpty() ? tr("Clear Group") : name).toStdString());
    g.set_image_type(CG::ImageTypeStar);
    g.set_is_icon_tinted(false);
    *m_doc.add_groups() = g;
    changed();
    return pro::uuid(g.uuid());
}

void ClearGroups::remove(const QString &uuid)
{
    auto *gs = m_doc.mutable_groups();
    for (int i = 0; i < gs->size(); ++i) if (pro::uuid(gs->Get(i).uuid()) == uuid.toUpper()) { gs->DeleteSubrange(i, 1); changed(); return; }
}

void ClearGroups::move(int from, int to)
{
    auto *gs = m_doc.mutable_groups();
    if (from < 0 || to < 0 || from >= gs->size() || to >= gs->size() || from == to) return;
    for (int i = from; i != to; i += (to > from ? 1 : -1)) gs->SwapElements(i, i + (to > from ? 1 : -1));
    changed();
}

void ClearGroups::rename(const QString &uuid, const QString &name) { if (auto *g = mfind(uuid)) { if (!name.trimmed().isEmpty()) g->set_name(name.toStdString()); changed(); } }
void ClearGroups::setIcon(const QString &uuid, int t) { if (auto *g = mfind(uuid); g && CG::ImageType_IsValid(t)) { g->set_image_type(CG::ImageType(t)); changed(); } }
void ClearGroups::setTint(const QString &uuid, bool on, const QColor &c) { if (auto *g = mfind(uuid)) { g->set_is_icon_tinted(on); pro::setColor(g->mutable_icon_tint_color(), c); changed(); } }
void ClearGroups::setHidden(const QString &uuid, bool h) { if (auto *g = mfind(uuid)) { g->set_is_hidden_in_preview(h); changed(); } }
void ClearGroups::setNextSlide(const QString &uuid, bool on) { if (auto *g = mfind(uuid)) { g->set_clear_presentation_next_slide(on); changed(); } }
void ClearGroups::setElement(const QString &uuid, const QString &key, bool on) { if (auto *g = mfind(uuid)) { setElement(*g, key, on); changed(); } }

void ClearGroups::trigger(const QString &uuid)
{
    auto *g = mfind(uuid);
    if (!g) return;
    if (std::all_of(std::begin(kElems), std::end(kElems), [&](const auto &e) { return hasElement(*g, e.key); })) Actions::instance()->cancelWaiting();   // the Clear All button
    for (const auto &t : g->layer_targets())
        Actions::instance()->clearTarget(t.target_layer(), t.content_destination() == rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS);
    for (int d : g->timeline_targets())
        emit AppController::instance()->clearRequested(d == rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS ? "announcementsTimeline" : "presentationTimeline");
    if (g->clear_presentation_next_slide()) AppController::instance()->restart();
    emit triggered(pro::uuid(g->uuid()));
}
