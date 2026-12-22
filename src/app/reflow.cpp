#include "reflow.h"
#include "docstore.h"
#include "editorops.h"
#include "rtf.h"
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextLayout>
#include <climits>

using namespace rv::data;
using Text = Graphics::Text;

static const Text *textOf(const Cue &cue)
{
    if (const auto *s = pro::slideOf(cue))
        for (const auto &e : s->base_slide().elements())
            if (e.element().has_text()) return &e.element().text();
    return nullptr;
}
static Text *textOf(Cue *cue) { return const_cast<Text *>(textOf(std::as_const(*cue))); }

// moves the per-range attributes that rtf::load() does not know along with their characters
static void shiftRanges(Text *t, int by)
{
    for (auto &c : *t->mutable_attributes()->mutable_custom_attributes()) {
        c.mutable_range()->set_start(int(std::clamp<qint64>(qint64(c.range().start()) + by, 0, INT_MAX)));
        c.mutable_range()->set_end(int(std::clamp<qint64>(qint64(c.range().end()) + by, 0, INT_MAX)));
    }
}

// Removes [from, to) and stores the rest with its formats, also when nothing is left.
static void cut(Text *t, int from, int to)
{
    if (from >= to) return;
    QTextDocument d;
    rtf::load(*t, &d);
    QTextCursor c(&d);
    c.setPosition(std::max(from, 1));
    const QTextCharFormat style = d.isEmpty() ? d.firstBlock().charFormat() : c.charFormat();
    const QTextBlockFormat para = d.findBlock(from ? from : to).blockFormat();
    c.setPosition(from);
    c.setPosition(to, QTextCursor::KeepAnchor);
    c.removeSelectedText();
    if (!from) { c.setBlockFormat(para); shiftRanges(t, -to); }
    if (d.isEmpty()) c.setBlockCharFormat(style);
    rtf::store(&d, t);
}

// New ids for the slide and everything in it; builds and links inside the slide follow, because ids are replaced as text.
static void freshSlideIds(Slide *s)
{
    QByteArray data = QByteArray::fromStdString(s->SerializeAsString());
    QList<UUID> ids{s->uuid()};
    for (const auto &e : s->elements()) ids << e.element().uuid();
    for (const UUID &old : ids) {
        if (old.string().size() != 36) continue;   // the length must not change inside a serialized message
        UUID id;
        pro::newUuid(&id);
        data.replace(QByteArray::fromStdString(old.string()), QByteArray::fromStdString(id.string()));
    }
    s->ParseFromArray(data.constData(), int(data.size()));
}

int reflow::split(Presentation &p, int cue, int at)
{
    if (cue < 0 || cue >= p.cues_size() || !textOf(p.cues(cue))) return -1;
    const QString text = rtf::toPlainText(QByteArray::fromStdString(textOf(p.cues(cue))->rtf_data()));
    at = std::clamp(at, 0, int(text.size()));
    const int first = at > 0 && text[at - 1] == '\n' ? at - 1 : at, second = at < text.size() && text[at] == '\n' ? at + 1 : at;

    Cue added = p.cues(cue);
    pro::newUuid(added.mutable_uuid());
    added.clear_hot_key();
    const auto *own = pro::slideOf(p.cues(cue));
    for (int i = added.actions_size() - 1; i >= 0; --i) {
        auto *a = added.mutable_actions(i);
        if (&p.cues(cue).actions(i).slide().presentation() != own) { added.mutable_actions()->DeleteSubrange(i, 1); continue; }
        pro::newUuid(a->mutable_uuid());
        a->clear_label();
        a->mutable_slide()->mutable_presentation()->clear_notes();
        freshSlideIds(a->mutable_slide()->mutable_presentation()->mutable_base_slide());
    }
    cut(textOf(&added), 0, second);
    cut(textOf(p.mutable_cues(cue)), first, text.size());

    const QString before = pro::uuid(p.cues(cue).uuid());
    *p.add_cues() = added;
    bool grouped = false;
    for (auto &g : *p.mutable_cue_groups()) {
        auto *ids = g.mutable_cue_identifiers();
        for (int i = 0; i < ids->size(); ++i) {
            if (pro::uuid(ids->Get(i)) != before) continue;
            *ids->Add() = added.uuid();
            for (int k = ids->size() - 1; k > i + 1; --k) ids->SwapElements(k, k - 1);
            grouped = true;
            break;
        }
    }
    if (grouped) return p.cues_size() - 1;
    // slides outside the groups play in the order of the file
    for (int k = p.cues_size() - 1; k > cue + 1; --k) p.mutable_cues()->SwapElements(k, k - 1);
    return cue + 1;
}

int reflow::merge(Presentation &p, int into, int cue)
{
    if (into < 0 || cue < 0 || into == cue || into >= p.cues_size() || cue >= p.cues_size()) return -1;
    Cue *to = p.mutable_cues(into);
    Cue from = p.cues(cue);
    Text *t = textOf(to), *u = textOf(&from);
    if (!t || !u) return -1;

    QTextDocument a, b;
    rtf::load(*t, &a);
    rtf::load(*u, &b);
    int at = a.isEmpty() ? 0 : a.characterCount();
    if (!b.isEmpty()) {
        // both texts number their chords from 1: equal ones on either side of the join must stay two
        QTextCursor c(&b);
        QVector<QTextLayout::FormatRange> chords;
        for (QTextBlock x = b.begin(); x.isValid(); x = x.next())
            for (auto it = x.begin(); !it.atEnd(); ++it)
                if (const int id = it.fragment().charFormat().intProperty(rtf::ChordId)) {
                    QTextCharFormat f;
                    f.setProperty(rtf::ChordId, id + (1 << 20));
                    chords.push_back({it.fragment().position(), it.fragment().length(), f});
                }
        for (const auto &r : chords) {
            c.setPosition(r.start);
            c.setPosition(r.start + r.length, QTextCursor::KeepAnchor);
            c.mergeCharFormat(r.format);
        }
        QTextCursor end(&a);
        end.movePosition(QTextCursor::End);
        if (at) end.insertBlock(b.begin().blockFormat(), b.begin().charFormat());
        else end.setBlockFormat(b.begin().blockFormat());
        end.insertFragment(QTextDocumentFragment(&b));
        shiftRanges(u, at);
        t->mutable_attributes()->mutable_custom_attributes()->MergeFrom(u->attributes().custom_attributes());
        rtf::store(&a, t);
    } else at = std::max(0, at - 1);

    // what the removed slide did is not lost: its notes, and the actions of a kind the other slide does not have
    QSet<int> kinds;
    for (const auto &x : to->actions()) kinds << x.type();
    for (const auto &x : from.actions()) if (!kinds.contains(x.type())) *to->add_actions() = x;
    auto *slide = pro::mutableSlideOf(to);
    if (const auto *gone = pro::slideOf(from); gone->has_notes()) {
        const auto plain = [](const PresentationSlide &s) { return rtf::toPlainText(QByteArray::fromStdString(s.notes().rtf_data())); };
        const QString mine = plain(*slide), theirs = plain(*gone);
        if (mine.isEmpty()) *slide->mutable_notes() = gone->notes();
        else if (!theirs.isEmpty()) slide->mutable_notes()->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(slide->notes().rtf_data()), mine + '\n' + theirs).toStdString());
    }

    // remove the slide, and its group if that was the last one in it
    const QString id = pro::uuid(from.uuid());
    for (int g = p.cue_groups_size() - 1; g >= 0; --g) {
        auto *ids = p.mutable_cue_groups(g)->mutable_cue_identifiers();
        const int had = ids->size();
        for (int i = had - 1; i >= 0; --i) if (pro::uuid(ids->Get(i)) == id) ids->DeleteSubrange(i, 1);
        if (!had || ids->size()) continue;
        const QString group = pro::uuid(p.cue_groups(g).group().uuid());
        p.mutable_cue_groups()->DeleteSubrange(g, 1);
        for (auto &arr : *p.mutable_arrangements()) {
            auto *groups = arr.mutable_group_identifiers();
            for (int i = groups->size() - 1; i >= 0; --i) if (pro::uuid(groups->Get(i)) == group) groups->DeleteSubrange(i, 1);
        }
    }
    p.mutable_cues()->DeleteSubrange(cue, 1);
    return at;
}

// ---------------------------------------------------------------- model

ReflowModel::ReflowModel(QObject *parent) : QAbstractListModel(parent)
{
    const auto changed = [this](const QString &p) { if (p == m_path) sync(); };
    connect(DocStore::instance(), &DocStore::documentChanged, this, changed);
    connect(EditorOps::instance(), &EditorOps::slideEdited, this, changed);
}

void ReflowModel::setPath(const QString &p)
{
    if (p == m_path) return;
    m_path = p;
    beginResetModel();
    m_rows.clear();
    endResetModel();
    sync();
    emit pathChanged();
}

int ReflowModel::rowOf(const QString &uuid) const
{
    for (int i = 0; i < m_rows.size(); ++i) if (m_rows[i].uuid == uuid) return i;
    return -1;
}

void ReflowModel::sync()
{
    QVector<Row> now;
    if (const auto *p = DocStore::instance()->get(m_path)) {
        QSet<int> seen;
        for (const auto &r : pro::slidesInOrder(*p, QStringLiteral("-"))) {
            if (seen.contains(r.cueIndex)) continue;
            seen << r.cueIndex;
            const Text *t = textOf(p->cues(r.cueIndex));
            now.push_back({pro::uuid(p->cues(r.cueIndex).uuid()), r, t != nullptr, t ? t->rtf_data() : std::string()});
        }
    }
    const int before = m_rows.size(), common = std::min(before, int(now.size()));
    int a = 0, z = 0;
    while (a < common && m_rows[a].uuid == now[a].uuid) ++a;
    while (z < common - a && m_rows[before - 1 - z].uuid == now[now.size() - 1 - z].uuid) ++z;
    if (const int gone = before - a - z; gone > 0) {
        beginRemoveRows({}, a, a + gone - 1);
        m_rows.remove(a, gone);
        endRemoveRows();
    }
    if (const int added = now.size() - a - z; added > 0) {
        beginInsertRows({}, a, a + added - 1);
        m_rows = m_rows.mid(0, a) + now.mid(a, added) + m_rows.mid(a);
        endInsertRows();
    }
    for (int i = 0; i < now.size(); ++i) {
        const auto &o = m_rows[i].ref, &n = now[i].ref;
        if (m_rows[i].rtf == now[i].rtf && m_rows[i].hasText == now[i].hasText && o.cueIndex == n.cueIndex && o.groupName == n.groupName
            && o.groupColor == n.groupColor && o.label == n.label && o.labelColor == n.labelColor) continue;
        m_rows[i] = now[i];
        emit dataChanged(index(i), index(i));
    }
    if (before != m_rows.size()) emit countChanged();
}

QVariant ReflowModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Row &r = m_rows[index.row()];
    switch (role) {
    case CueRole: return r.ref.cueIndex;
    case TextRole: return rtf::toPlainText(QByteArray::fromStdString(r.rtf));
    case HasTextRole: return r.hasText;
    case GroupRole: return r.ref.groupName;
    case GroupColorRole: return r.ref.groupColor.isValid() ? r.ref.groupColor : QColor(0x55, 0x55, 0x55);
    case LabelRole: return r.ref.label;
    case LabelColorRole: return r.ref.labelColor;
    }
    return {};
}

QHash<int, QByteArray> ReflowModel::roleNames() const
{
    return {{CueRole, "cue"}, {TextRole, "text"}, {HasTextRole, "hasText"}, {GroupRole, "group"}, {GroupColorRole, "groupColor"},
            {LabelRole, "label"}, {LabelColorRole, "labelColor"}};
}

void ReflowModel::setText(int row, const QString &text)
{
    if (row < 0 || row >= m_rows.size() || !m_rows[row].hasText) return;
    if (rtf::toPlainText(QByteArray::fromStdString(m_rows[row].rtf)) == text) return;
    const int cue = m_rows[row].ref.cueIndex;
    EditorOps::instance()->editDocument(m_path, "reflow:" + m_rows[row].uuid, [&](Presentation &p) { rtf::setPlainText(textOf(p.mutable_cues(cue)), text); });
}

bool ReflowModel::split(int row, int at)
{
    if (row < 0 || row >= m_rows.size() || !m_rows[row].hasText) return false;
    const int cue = m_rows[row].ref.cueIndex;
    EditorOps::instance()->editDocument(m_path, {}, [&](Presentation &p) { reflow::split(p, cue, at); });
    return true;
}

int ReflowModel::merge(int row)
{
    if (row < 1 || row >= m_rows.size() || !m_rows[row].hasText || !m_rows[row - 1].hasText) return -1;
    const int into = m_rows[row - 1].ref.cueIndex, cue = m_rows[row].ref.cueIndex;
    int at = -1;
    EditorOps::instance()->editDocument(m_path, {}, [&](Presentation &p) { at = reflow::merge(p, into, cue); });
    return at;
}
