#include "slideops.h"
#include "docstore.h"
#include "keymap.h"
#include "rtf.h"
#include "themedoc.h"
#include <QSet>
#include <QClipboard>
#include <QGuiApplication>

using rv::data::Presentation;

static void commit(const QString &path)
{
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
}

// group (cue_groups index) that holds the cue, or -1
static int groupOf(const Presentation &p, int cue)
{
    const QString id = pro::uuid(p.cues(cue).uuid());
    for (int g = 0; g < p.cue_groups_size(); ++g)
        for (const auto &c : p.cue_groups(g).cue_identifiers())
            if (pro::uuid(c) == id) return g;
    return -1;
}

static int gatherLoose(Presentation &p, int except = -1)   // slides without a group into a nameless one, where they are shown: at the end
{
    rv::data::Presentation::CueGroup loose;
    pro::newUuid(loose.mutable_group()->mutable_uuid());
    for (int i = 0; i < p.cues_size(); ++i) if (i != except && groupOf(p, i) < 0) *loose.add_cue_identifiers() = p.cues(i).uuid();
    *p.add_cue_groups() = loose;
    return p.cue_groups_size() - 1;
}

static void place(Presentation &p, int newCue, int refCue, bool before = false)
{
    // keep the new cue in the same group, right after (or before) refCue
    if (refCue < 0) {
        if (p.cue_groups_size()) *p.mutable_cue_groups(p.cue_groups_size() - 1)->add_cue_identifiers() = p.cues(newCue).uuid();
        return;
    }
    int g = groupOf(p, refCue);
    if (g < 0) {   // slides without a group: they get a nameless one, moving cues would change the index of the slide on air
        g = gatherLoose(p, newCue);
    }
    auto *ids = p.mutable_cue_groups(g)->mutable_cue_identifiers();
    const QString ref = pro::uuid(p.cues(refCue).uuid());
    *ids->Add() = p.cues(newCue).uuid();
    for (int i = ids->size() - 1; i > 0 && (before || pro::uuid(ids->Get(i - 1)) != ref); --i) {
        ids->SwapElements(i, i - 1);
        if (before && pro::uuid(ids->Get(i)) == ref) break;
    }
}

int SlideOps::addSlide(const QString &path, const QString &text, int afterCue)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return -1;
    // a new slide looks like the one before it
    const int model = afterCue >= 0 ? afterCue : p->cues_size() - 1;
    int c = pro::addTextSlide(*p, text);
    const auto *like = model >= 0 && model < c ? pro::slideOf(p->cues(model)) : nullptr;
    auto *s = pro::mutableSlideOf(p->mutable_cues(c))->mutable_base_slide();
    const auto look = like ? theme::lookOf(like->base_slide()) : rv::data::Slide();
    if (look.elements_size()) theme::apply(look, s);
    place(*p, c, afterCue);
    commit(path);
    return c;
}

int SlideOps::insertCue(const QString &path, rv::data::Cue copy, int refCue, bool before)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || refCue >= p->cues_size()) return -1;
    pro::newUuid(copy.mutable_uuid());
    copy.clear_hot_key();   // two slides must not answer to one key
    for (auto &a : *copy.mutable_actions()) {
        pro::newUuid(a.mutable_uuid());
        if (auto *s = a.has_slide() && a.slide().has_presentation() ? a.mutable_slide()->mutable_presentation()->mutable_base_slide() : nullptr) {
            pro::newUuid(s->mutable_uuid());
            for (auto &e : *s->mutable_elements()) pro::newUuid(e.mutable_element()->mutable_uuid());
        }
    }
    *p->add_cues() = copy;
    const int c = p->cues_size() - 1;
    place(*p, c, refCue, before);
    commit(path);
    return c;
}

rv::data::Cue SlideOps::mediaCue(const rv::data::Action &media)
{
    Presentation one;
    pro::addTextSlide(one, {});
    rv::data::Cue c = one.cues(0);
    pro::mutableSlideOf(&c)->mutable_base_slide()->clear_elements();
    *c.add_actions() = media;
    return c;
}

int SlideOps::duplicateSlide(const QString &path, int cue)
{
    auto *p = DocStore::instance()->get(path);
    return p && cue >= 0 && cue < p->cues_size() ? SlideOps::insertCue(path, p->cues(cue), cue) : -1;
}

static QVariantList insertCopies(const QString &path, const QList<rv::data::Cue> &cues, int afterCue)
{
    QVariantList out;
    for (const auto &c : cues) {
        const int n = SlideOps::insertCue(path, c, afterCue);
        if (n < 0) break;
        out << n;
        afterCue = n;
    }
    return out;
}

static QList<rv::data::Cue> cuesAt(const QString &path, const QVariantList &cues)
{
    QList<rv::data::Cue> out;
    if (auto *p = DocStore::instance()->get(path))
        for (const QVariant &v : cues) if (const int c = v.toInt(); c >= 0 && c < p->cues_size()) out << p->cues(c);
    return out;
}

QVariantList SlideOps::duplicateSlides(const QString &path, const QVariantList &cues)
{
    return cues.isEmpty() ? QVariantList() : insertCopies(path, cuesAt(path, cues), cues.last().toInt());
}

static QList<rv::data::Cue> s_clip;

void SlideOps::copySlides(const QString &path, const QVariantList &cues)
{
    const auto copy = cuesAt(path, cues);
    if (copy.isEmpty()) return;
    s_clip = copy;
    copyText(path, cues);
}

bool SlideOps::canPaste() const { return !s_clip.isEmpty(); }
QVariantList SlideOps::pasteSlides(const QString &path, int afterCue) { return insertCopies(path, s_clip, afterCue); }

void SlideOps::setHotKey(const QString &path, int cue, const QString &key)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    const auto code = hotkey::code(key);
    // one slide per key
    if (code) for (auto &c : *p->mutable_cues()) if (c.hot_key().code() == code) c.clear_hot_key();
    if (code) p->mutable_cues(cue)->mutable_hot_key()->set_code(code);
    else p->mutable_cues(cue)->clear_hot_key();
    commit(path);
}

QVariantMap SlideOps::ccli(const QString &path) const
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return {};
    const auto &c = p->ccli();
    auto q = [](const std::string &s) { return QString::fromStdString(s); };
    return {{"title", q(c.song_title())}, {"author", q(c.author())}, {"artist", q(c.artist_credits())}, {"publisher", q(c.publisher())},
            {"album", q(c.album())}, {"year", c.copyright_year()}, {"song", c.song_number()}, {"display", c.display()}};
}

void SlideOps::setCcli(const QString &path, const QVariantMap &m)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return;
    auto *c = p->mutable_ccli();
    auto s = [&](const char *k) { return m.value(k).toString().trimmed().toStdString(); };
    c->set_song_title(s("title")); c->set_author(s("author")); c->set_artist_credits(s("artist"));
    c->set_publisher(s("publisher")); c->set_album(s("album"));
    c->set_copyright_year(m.value("year").toUInt()); c->set_song_number(m.value("song").toUInt());
    c->set_display(m.value("display").toBool());
    commit(path);
}

// A group whose last slide goes, goes too, unless it is `keep`; one that was empty before stays.
static void takeFromGroups(Presentation *p, const QStringList &cues, const QString &keep = {})
{
    for (int k = p->cue_groups_size() - 1; k >= 0; --k) {
        auto *ids = p->mutable_cue_groups(k)->mutable_cue_identifiers();
        const int before = ids->size();
        for (int i = ids->size() - 1; i >= 0; --i)
            if (cues.contains(pro::uuid(ids->Get(i)))) ids->DeleteSubrange(i, 1);
        const QString group = pro::uuid(p->cue_groups(k).group().uuid());
        if (!before || ids->size() || p->cue_groups_size() == 1 || group == keep) continue;
        p->mutable_cue_groups()->DeleteSubrange(k, 1);
        for (auto &a : *p->mutable_arrangements())
            for (int i = a.group_identifiers_size() - 1; i >= 0; --i)
                if (pro::uuid(a.group_identifiers(i)) == group) a.mutable_group_identifiers()->DeleteSubrange(i, 1);
    }
}

// Whole groups dropped beside a group keep being groups: the song, or the arrangement in view, plays them in another order.
// Other slides join the group they are dropped in, like pasted ones.
QVariantList SlideOps::moveSlides(const QString &path, const QVariantList &rows, int to, int side, const QString &arrangement)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return {};
    const auto refs = pro::slidesInOrder(*p, arrangement);
    const int n = int(refs.size());
    if (to < 0 || to >= n) return {};
    const int gap = side < 0 ? to : to + 1;
    QVector<bool> moved(n, false);
    QStringList ids;
    for (int r = 0; r < n; ++r) moved[r] = rows.contains(r);
    auto idAt = [&](int r) { return pro::uuid(p->cues(refs[r].cueIndex).uuid()); };
    for (int r = 0; r < n; ++r) if (moved[r] && !ids.contains(idAt(r))) ids << idAt(r);
    if (ids.isEmpty()) return {};

    // the groups as they are played: rows first..first+n-1 each; slides without a group come after them
    struct Block { int first, n; QString group; };
    QVector<Block> blocks;
    rv::data::Presentation::Arrangement *arr = nullptr;
    const QString shown = arrangement.isEmpty() ? pro::uuid(p->selected_arrangement()) : arrangement.toUpper();
    for (auto &a : *p->mutable_arrangements()) if (!arr && pro::uuid(a.uuid()) == shown) arr = &a;
    QSet<QString> cues;
    for (const auto &c : p->cues()) cues << pro::uuid(c.uuid());
    int at = 0;
    auto add = [&](const rv::data::Presentation::CueGroup &g) {
        int size = 0;
        for (const auto &c : g.cue_identifiers()) size += cues.contains(pro::uuid(c));
        blocks.push_back({at, size, pro::uuid(g.group().uuid())});
        at += size;
    };
    if (!arr) for (const auto &g : p->cue_groups()) add(g);
    else for (const auto &id : arr->group_identifiers()) {
        const rv::data::Presentation::CueGroup *found = nullptr;
        for (const auto &g : p->cue_groups()) if (pro::uuid(g.group().uuid()) == pro::uuid(id)) found = &g;   // the last one, as slidesInOrder
        if (found) add(*found);
        else blocks.push_back({at, 0, {}});
    }
    if (at > n) return {};   // never past the rows, whatever the file says

    int target = -1, inWhole = 0;
    QVector<int> take, stay;
    for (int b = 0; b < blocks.size(); ++b) {
        const auto &k = blocks[b];
        if (k.n && to >= k.first && to < k.first + k.n) target = b;
        const bool whole = k.n && std::all_of(moved.cbegin() + k.first, moved.cbegin() + k.first + k.n, [](bool m) { return m; });
        if (whole) { take << b; inWhole += k.n; }
    }
    const bool groups = target >= 0 && inWhole == moved.count(true) && (gap == blocks[target].first || gap == blocks[target].first + blocks[target].n);
    if (groups) {
        const int pos = target + (gap == blocks[target].first ? 0 : 1);
        QVector<int> order;
        for (int b = 0; b < pos; ++b) if (!take.contains(b)) order << b;
        order += take;
        for (int b = pos; b < blocks.size(); ++b) if (!take.contains(b)) order << b;
        if (std::is_sorted(order.cbegin(), order.cend())) return {};
        if (arr) {
            const auto old = arr->group_identifiers();
            for (int i = 0; i < order.size(); ++i) *arr->mutable_group_identifiers(i) = old[order[i]];
        } else {
            const auto old = p->cue_groups();
            for (int i = 0; i < order.size(); ++i) *p->mutable_cue_groups(i) = old[order[i]];
        }
    } else {
        // after the nearest slide before the gap that stays
        const int first = target >= 0 ? blocks[target].first : at;
        QString after;
        for (int r = gap - 1; r >= first && after.isEmpty(); --r) if (!moved[r]) after = idAt(r);
        const std::string was = p->SerializeAsString();
        takeFromGroups(p, ids, target >= 0 ? blocks[target].group : QString());
        if (target >= 0) {
            for (auto &g : *p->mutable_cue_groups()) {
                if (pro::uuid(g.group().uuid()) != blocks[target].group) continue;
                const auto old = g.cue_identifiers();
                g.clear_cue_identifiers();
                auto put = [&] { for (const QString &id : std::as_const(ids)) g.add_cue_identifiers()->set_string(id.toStdString()); };
                if (after.isEmpty()) put();
                for (const auto &c : old) { *g.add_cue_identifiers() = c; if (pro::uuid(c) == after) put(); }
                break;
            }
        } else {   // slides without a group are played in the order of the file
            QString before;
            for (int r = gap; r < n && before.isEmpty(); ++r) if (!moved[r]) before = idAt(r);
            const auto old = p->cues();
            p->clear_cues();
            auto put = [&] { for (const QString &id : std::as_const(ids)) for (const auto &c : old) if (pro::uuid(c.uuid()) == id) *p->add_cues() = c; };
            for (const auto &c : old) {
                const QString id = pro::uuid(c.uuid());
                if (after.isEmpty() && id == before) put();
                if (!ids.contains(id)) *p->add_cues() = c;
                if (!after.isEmpty() && id == after) put();
            }
            if (after.isEmpty() && before.isEmpty()) put();
        }
        if (p->SerializeAsString() == was) return {};
    }
    commit(path);
    QVariantList out;
    for (const QString &id : std::as_const(ids)) for (int i = 0; i < p->cues_size(); ++i) if (pro::uuid(p->cues(i).uuid()) == id) out << i;
    return out;
}

void SlideOps::deleteSlide(const QString &path, int cue)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    takeFromGroups(p, {pro::uuid(p->cues(cue).uuid())});
    p->mutable_cues()->DeleteSubrange(cue, 1);
    commit(path);
}

void SlideOps::deleteSlides(const QString &path, QVariantList cues)
{
    std::sort(cues.begin(), cues.end(), [](const QVariant &a, const QVariant &b) { return a.toInt() > b.toInt(); });   // from the end: the others keep their index
    for (const QVariant &c : cues) deleteSlide(path, c.toInt());
}

// Group i joins the one before it if they have the same name and every arrangement plays them one after the other.
static void joinPrevious(Presentation &p, int i)
{
    if (i < 1 || i >= p.cue_groups_size()) return;
    const auto &a = p.cue_groups(i - 1).group(), &b = p.cue_groups(i).group();
    if (b.name().empty() || QString::fromStdString(a.name()).compare(QString::fromStdString(b.name()), Qt::CaseInsensitive) != 0) return;
    const QString first = pro::uuid(a.uuid()), second = pro::uuid(b.uuid());
    for (const auto &arr : p.arrangements())
        for (int k = 0; k < arr.group_identifiers_size(); ++k) {
            const QString id = pro::uuid(arr.group_identifiers(k));
            if (id == first && (k + 1 >= arr.group_identifiers_size() || pro::uuid(arr.group_identifiers(k + 1)) != second)) return;
            if (id == second && (!k || pro::uuid(arr.group_identifiers(k - 1)) != first)) return;
        }
    for (const auto &c : p.cue_groups(i).cue_identifiers()) *p.mutable_cue_groups(i - 1)->add_cue_identifiers() = c;
    p.mutable_cue_groups()->DeleteSubrange(i, 1);
    for (auto &arr : *p.mutable_arrangements())
        for (int k = arr.group_identifiers_size() - 1; k >= 0; --k)
            if (pro::uuid(arr.group_identifiers(k)) == second) arr.mutable_group_identifiers()->DeleteSubrange(k, 1);
}

// The order of the slides never changes: the slide and those after it in its group become the new group, in the same place,
// and arrangements play it where the old one was.
void SlideOps::assignGroup(const QString &path, int cue, const QVariantMap &group)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    const std::string name = group.value("name").toString().toStdString();
    auto called = [&](const rv::data::Group &g) { return QString::fromStdString(g.name()).compare(group.value("name").toString(), Qt::CaseInsensitive) == 0; };
    int at = groupOf(*p, cue);
    if (at < 0) at = gatherLoose(*p);
    if (called(p->cue_groups(at).group())) return;
    // the file's own group of that name says how it looks, else Settings ▸ Groups
    rv::data::Group look;
    look.set_name(name);
    pro::setColor(look.mutable_color(), group.value("color").value<QColor>());
    if (const auto code = hotkey::code(group.value("hotKey").toString()); code) look.mutable_hotkey()->set_code(code);
    if (const QString id = group.value("uuid").toString().toUpper(); !id.isEmpty()) {
        look.mutable_application_group_identifier()->set_string(id.toStdString());
        look.set_application_group_name(name);
    }
    for (const auto &cg : p->cue_groups()) if (called(cg.group())) { look = cg.group(); break; }

    const QString id = pro::uuid(p->cues(cue).uuid()), old = pro::uuid(p->cue_groups(at).group().uuid());
    auto *ids = p->mutable_cue_groups(at)->mutable_cue_identifiers();
    int first = 0;
    while (pro::uuid(ids->Get(first)) != id) ++first;
    if (!first) {   // the whole group: it keeps its id, and so its place in the arrangements
        *look.mutable_uuid() = p->cue_groups(at).group().uuid();
        *p->mutable_cue_groups(at)->mutable_group() = look;
    } else {
        pro::newUuid(look.mutable_uuid());
        rv::data::Presentation::CueGroup tail;
        *tail.mutable_group() = look;
        for (int i = first; i < ids->size(); ++i) *tail.add_cue_identifiers() = ids->Get(i);
        ids->DeleteSubrange(first, ids->size() - first);
        *p->add_cue_groups() = tail;
        for (int i = p->cue_groups_size() - 1; i > at + 1; --i) p->mutable_cue_groups()->SwapElements(i, i - 1);
        for (auto &a : *p->mutable_arrangements()) {
            auto *g = a.mutable_group_identifiers();
            for (int i = 0; i < g->size(); ++i) {
                if (pro::uuid(g->Get(i)) != old) continue;
                *g->Add() = look.uuid();
                for (int k = g->size() - 1; k > i + 1; --k) g->SwapElements(k, k - 1);
                ++i;
            }
        }
        ++at;
    }
    joinPrevious(*p, at + 1);
    joinPrevious(*p, at);
    commit(path);
}

void SlideOps::toggleEnabled(const QString &path, int cue)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    setEnabled(path, cue, !p->cues(cue).isenabled());
}

void SlideOps::setEnabled(const QString &path, int cue, bool on)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    p->mutable_cues(cue)->set_isenabled(on);
    commit(path);
}

void SlideOps::copyText(const QString &path, const QVariantList &cues)
{
    QStringList text;
    for (const QVariant &c : cues) if (auto *s = DocStore::instance()->slide(path, c.toInt())) text << pro::slideText(s->base_slide());
    if (!text.isEmpty()) QGuiApplication::clipboard()->setText(text.join("\n\n"));
}

void SlideOps::setText(const QString &path, int cue, const QString &text)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    auto *s = pro::mutableSlideOf(p->mutable_cues(cue));
    if (!s) return;
    for (auto &e : *s->mutable_base_slide()->mutable_elements())
        if (e.element().has_text()) {
            auto *t = e.mutable_element()->mutable_text();
            rtf::setPlainText(t, text);
            break;
        }
    commit(path);
}

void SlideOps::setLabel(const QString &path, int cue, const QString &label, const QColor &color)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    for (auto &a : *p->mutable_cues(cue)->mutable_actions())
        if (a.has_slide()) {
            if (label.isEmpty()) { a.clear_label(); continue; }
            a.mutable_label()->set_text(label.toStdString());
            if (color.isValid()) pro::setColor(a.mutable_label()->mutable_color(), color);
        }
    commit(path);
}
