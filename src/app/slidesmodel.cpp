#include "slidesmodel.h"
#include "actions.h"
#include "docstore.h"
#include "keymap.h"
#include "settings.h"
#include "rtf.h"

SlidesModel::SlidesModel(QObject *parent) : QAbstractListModel(parent)
{
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { if (p == m_path) rebuild(); });
    connect(Prefs::instance(), &Prefs::groupsChanged, this, &SlidesModel::rebuild);
}

void SlidesModel::setPath(const QString &p)
{
    if (p == m_path) return;
    m_path = p;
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
    if (auto *doc = DocStore::instance()->get(m_path)) {
        m_arrangement = m_item == "-" ? QString() : !m_item.isEmpty() ? m_item : pro::uuid(doc->selected_arrangement());
        // an empty arrangement id means "no arrangement": plain group order
        m_rows = pro::slidesInOrder(*doc, m_arrangement.isEmpty() ? QStringLiteral("-") : m_arrangement);
        QHash<QString, QString> groupOfCue;
        for (const auto &cg : doc->cue_groups())
            for (const auto &c : cg.cue_identifiers()) groupOfCue.insert(pro::uuid(c), pro::uuid(cg.group().uuid()));
        for (const auto &r : m_rows) m_groupIds << groupOfCue.value(pro::uuid(doc->cues(r.cueIndex).uuid()));
    }
    endResetModel();
    emit contentChanged();
    if (m_arrangement != before) emit arrangementChanged();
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
    case ActionsRole: { // types of the attached actions, for the icons on the label bar
        QStringList t;
        for (const auto &a : cue.actions()) if (!a.has_slide()) if (const QString k = Actions::toMap(a)["type"].toString(); !t.contains(k)) t << k;
        return t;
    }
    case AdvanceRole: return Actions::autoAdvanceSeconds(cue, doc->slide_show_duration());
    }
    return {};
}

QHash<int, QByteArray> SlidesModel::roleNames() const
{
    return {{CueRole, "cue"}, {NumberRole, "number"}, {GroupRole, "group"}, {GroupColorRole, "groupColor"},
            {LabelRole, "label"}, {LabelColorRole, "labelColor"}, {HotKeyRole, "hotKey"}, {TextRole, "text"},
            {EnabledRole, "enabled"}, {NotesRole, "notes"}, {GroupIdRole, "groupId"}, {ActionsRole, "actions"}, {AdvanceRole, "advance"}};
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
