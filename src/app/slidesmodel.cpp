#include "slidesmodel.h"
#include "actions.h"
#include "docstore.h"
#include "keymap.h"
#include "macros.h"
#include "mediacue.h"
#include "mediaplaylists.h"
#include "settings.h"
#include "transitions.h"
#include "rtf.h"

SlidesModel::SlidesModel(QObject *parent) : QAbstractListModel(parent)
{
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { if (p == m_path) rebuild(); });
    connect(Prefs::instance(), &Prefs::groupsChanged, this, &SlidesModel::rebuild);
    connect(Macros::instance(), &Macros::macrosChanged, this, [this] {   // colour and icon of the macros on the slides
        if (m_rows.isEmpty()) return;
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {ActionsRole});
        emit contentChanged();
    });
}

void SlidesModel::setPath(const QString &p)
{
    if (p == m_path) return;
    m_path = p;
    m_ids.clear();
    rebuild();
    emit pathChanged();
}

void SlidesModel::setItemArrangement(const QString &a)
{
    if (a == m_item) return;
    m_item = a;
    rebuild();
    emit itemArrangementChanged();
}

// The arrangement chosen in the document, saved with it like the original does.
void SlidesModel::setArrangement(const QString &a)
{
    auto *doc = DocStore::instance()->get(m_path);
    if (!doc || a == pro::uuid(doc->selected_arrangement())) return;
    if (a.isEmpty()) doc->clear_selected_arrangement();
    else doc->mutable_selected_arrangement()->set_string(a.toStdString());
    DocStore::instance()->touch(m_path);
    DocStore::instance()->save(m_path);
}

void SlidesModel::rebuild()
{
    const QString before = m_arrangement;
    beginResetModel();
    m_rows.clear();
    m_groupIds.clear();
    m_arrangement.clear();
    m_before = std::exchange(m_ids, {});
    if (auto *doc = DocStore::instance()->get(m_path)) {
        m_arrangement = m_item == "-" ? QString() : !m_item.isEmpty() ? m_item : pro::uuid(doc->selected_arrangement());
        // an empty arrangement id means "no arrangement": plain group order
        m_rows = pro::slidesInOrder(*doc, m_arrangement.isEmpty() ? QStringLiteral("-") : m_arrangement);
        QHash<QString, QString> groupOfCue;
        for (const auto &cg : doc->cue_groups())
            for (const auto &c : cg.cue_identifiers()) groupOfCue.insert(pro::uuid(c), pro::uuid(cg.group().uuid()));
        for (const auto &r : m_rows) m_ids << pro::uuid(doc->cues(r.cueIndex).uuid());
        for (const auto &r : m_rows) m_groupIds << groupOfCue.value(pro::uuid(doc->cues(r.cueIndex).uuid()));
    }
    endResetModel();
    emit contentChanged();
    if (m_arrangement != before) emit arrangementChanged();
}

QVariantList SlidesModel::followed(const QVariantList &rows) const
{
    if (m_before == m_ids || m_before.isEmpty()) return rows;
    QVariantList out;
    for (const QVariant &r : rows)
        if (const pro::Place p = pro::follow(m_before, {r.toInt(), true}, m_before.value(r.toInt()), m_ids); p.there && !out.contains(p.row)) out << p.row;
    return out;
}

int SlidesModel::rowOfCue(int cue) const
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].cueIndex == cue) return i;
    return -1;
}

QVariant SlidesModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const auto &r = m_rows[index.row()];
    switch (role) {
    case CueRole: return r.cueIndex;
    case NumberRole: return index.row() + 1;
    case GroupRole: return r.groupName;
    case GroupColorRole: return r.groupColor.isValid() ? r.groupColor : QColor(0x55, 0x55, 0x55);
    case LabelRole: return r.label;
    case LabelColorRole: return r.labelColor;
    case HotKeyRole: { // the slide's own key, or its group's on the group's first slide
        const auto *doc = DocStore::instance()->get(m_path);
        const bool first = !index.row() || m_rows[index.row() - 1].groupName != r.groupName;
        return !r.hotKey.isEmpty() || !first || !doc || r.groupName.isEmpty() ? r.hotKey : hotkey::name(Prefs::instance()->groupHotKey(*doc, r.groupName));
    }
    case GroupIdRole: return m_groupIds.value(index.row());
    default: break;
    }
    auto *doc = DocStore::instance()->get(m_path);
    if (!doc) return {};
    const auto &cue = doc->cues(r.cueIndex);
    switch (role) {
    case EnabledRole: return cue.isenabled() || !cue.actions_size();
    case TextRole: { auto *s = pro::slideOf(cue); return s ? pro::slideText(s->base_slide()) : QString(); }
    case NotesRole: { auto *s = pro::slideOf(cue); return s ? rtf::toPlainText(QByteArray::fromStdString(s->notes().rtf_data())) : QString(); }
    case ActionsRole: { // icons on the label bar: one per type of action and one per macro, {type} + Macros::look
        QVariantList out;
        if (!Transitions::instance()->slideTransition(m_path, r.cueIndex).isEmpty()) out << QVariantMap{{"type", "transition"}};   // its own, not the general one
        for (const auto &a : cue.actions()) {
            if (a.has_slide()) continue;
            QVariantMap m = a.has_macro() ? Macros::instance()->look(a.macro().identification()) : QVariantMap();
            m["type"] = Actions::toMap(a)["type"];
            if (!out.contains(m)) out << m;
        }
        return out;
    }
    case MediaRole: // picture or video of the slide, for its thumbnail
        for (const auto *a : pro::mediaActions(cue)) {
            if (a->media().has_audio() || a->media().has_live_video()) continue;
            const QVariantMap m = mediacue::toMap(*a);
            return QVariantMap{{"file", m["file"]}, {"foreground", m["foreground"]}, {"scaling", m["scaling"]}};
        }
        return QVariantMap();
    case MissingRole: return MediaPlaylists::missingMedia(m_path, r.cueIndex);
    case AdvanceRole: return Actions::autoAdvanceSeconds(cue, doc->slide_show_duration());
    }
    return {};
}

QHash<int, QByteArray> SlidesModel::roleNames() const
{
    return {{CueRole, "cue"}, {NumberRole, "number"}, {GroupRole, "group"}, {GroupColorRole, "groupColor"},
            {LabelRole, "label"}, {LabelColorRole, "labelColor"}, {HotKeyRole, "hotKey"}, {TextRole, "text"},
            {EnabledRole, "enabled"}, {NotesRole, "notes"}, {GroupIdRole, "groupId"}, {ActionsRole, "actions"}, {AdvanceRole, "advance"}, {MediaRole, "media"}, {MissingRole, "missing"}};
}

QVariantList SlidesModel::arrangements() const
{
    QVariantList out;
    if (auto *doc = DocStore::instance()->get(m_path))
        for (const auto &a : doc->arrangements())
            out << QVariantMap{{"uuid", pro::uuid(a.uuid())}, {"name", QString::fromStdString(a.name())}};
    return out;
}

QVariantMap SlidesModel::get(int row) const
{
    QVariantMap out;
    if (row < 0 || row >= m_rows.size()) return out;
    const auto names = roleNames();
    for (auto i = names.begin(); i != names.end(); ++i) out[QString::fromUtf8(i.value())] = data(index(row), i.key());
    return out;
}

QVariantList SlidesModel::groups() const
{
    QVariantList out;
    if (auto *doc = DocStore::instance()->get(m_path))
        for (const auto &cg : doc->cue_groups())
            out << QVariantMap{{"uuid", pro::uuid(cg.group().uuid())}, {"name", QString::fromStdString(cg.group().name())},
                               {"color", pro::color(cg.group().color(), true)}, {"count", cg.cue_identifiers_size()}};
    return out;
}
