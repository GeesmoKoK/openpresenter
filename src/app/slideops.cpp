#include "slideops.h"
#include "docstore.h"
#include "keymap.h"
#include "rtf.h"
#include "themedoc.h"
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

static void place(Presentation &p, int newCue, int refCue, bool before = false)
{
    // keep the new cue in the same group, right after (or before) refCue
    if (refCue < 0) {
        if (p.cue_groups_size()) *p.mutable_cue_groups(p.cue_groups_size() - 1)->add_cue_identifiers() = p.cues(newCue).uuid();
        return;
    }
    int g = groupOf(p, refCue);
    if (g < 0) {   // slides without a group: they get a nameless one, moving cues would change the index of the slide on air
        rv::data::Presentation::CueGroup loose;
        pro::newUuid(loose.mutable_group()->mutable_uuid());
        for (int i = 0; i < p.cues_size(); ++i) if (i != newCue && groupOf(p, i) < 0) *loose.add_cue_identifiers() = p.cues(i).uuid();
        g = p.cue_groups_size();
        *p.add_cue_groups() = loose;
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
    for (auto &c : s_clip) c.clear_hot_key(); // two slides must not answer to one key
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

void SlideOps::deleteSlide(const QString &path, int cue)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    const QString id = pro::uuid(p->cues(cue).uuid());
    for (auto &g : *p->mutable_cue_groups()) {
        auto *ids = g.mutable_cue_identifiers();
        for (int i = ids->size() - 1; i >= 0; --i)
            if (pro::uuid(ids->Get(i)) == id) ids->DeleteSubrange(i, 1);
    }
    p->mutable_cues()->DeleteSubrange(cue, 1);
    commit(path);
}

void SlideOps::deleteSlides(const QString &path, QVariantList cues)
{
    std::sort(cues.begin(), cues.end(), [](const QVariant &a, const QVariant &b) { return a.toInt() > b.toInt(); });   // from the end: the others keep their index
    for (const QVariant &c : cues) deleteSlide(path, c.toInt());
}

void SlideOps::setGroup(const QString &path, int cue, const QString &groupUuid)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    const auto cueId = p->cues(cue).uuid();
    int from = groupOf(*p, cue);
    if (from >= 0 && pro::uuid(p->cue_groups(from).group().uuid()) == groupUuid.toUpper()) return;   // keeps its place
    if (from >= 0) {
        auto *ids = p->mutable_cue_groups(from)->mutable_cue_identifiers();
        for (int i = ids->size() - 1; i >= 0; --i)
            if (pro::uuid(ids->Get(i)) == pro::uuid(cueId)) ids->DeleteSubrange(i, 1);
    }
    for (auto &g : *p->mutable_cue_groups())
        if (pro::uuid(g.group().uuid()) == groupUuid.toUpper()) *g.add_cue_identifiers() = cueId;
    commit(path);
}

QString SlideOps::newGroup(const QString &path, int cue, const QString &name, const QColor &color)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return {};
    auto *cg = p->add_cue_groups();
    pro::newUuid(cg->mutable_group()->mutable_uuid());
    cg->mutable_group()->set_name(name.toStdString());
    pro::setColor(cg->mutable_group()->mutable_color(), color);
    QString id = pro::uuid(cg->group().uuid());
    // groups must appear in every arrangement-less view; add to arrangements is left to the user
    if (cue >= 0) setGroup(path, cue, id);
    else commit(path);
    return id;
}

QString SlideOps::assignGroup(const QString &path, int cue, const QVariantMap &group)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return {};
    const QString uuid = group.value("uuid").toString().toUpper(), name = group.value("name").toString();
    for (const auto &cg : p->cue_groups())
        if ((!uuid.isEmpty() && pro::uuid(cg.group().uuid()) == uuid) || QString::fromStdString(cg.group().name()).compare(name, Qt::CaseInsensitive) == 0) {
            const QString id = pro::uuid(cg.group().uuid());
            if (cue >= 0) setGroup(path, cue, id);
            return id;
        }
    auto *g = p->add_cue_groups()->mutable_group();
    if (uuid.isEmpty()) pro::newUuid(g->mutable_uuid());
    else g->mutable_uuid()->set_string(uuid.toStdString());
    g->set_name(name.toStdString());
    pro::setColor(g->mutable_color(), group.value("color").value<QColor>());
    if (const auto code = hotkey::code(group.value("hotKey").toString()); code) g->mutable_hotkey()->set_code(code);
    const QString id = pro::uuid(g->uuid());
    if (cue >= 0) setGroup(path, cue, id);
    else commit(path);
    return id;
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
