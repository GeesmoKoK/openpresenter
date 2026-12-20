#include "slideops.h"
#include "docstore.h"
#include "rtf.h"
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

static void placeAfter(Presentation &p, int newCue, int afterCue)
{
    // keep the new cue in the same group, right after afterCue
    if (afterCue < 0) {
        if (p.cue_groups_size()) *p.mutable_cue_groups(p.cue_groups_size() - 1)->add_cue_identifiers() = p.cues(newCue).uuid();
        return;
    }
    int g = groupOf(p, afterCue);
    if (g < 0) return;
    auto *ids = p.mutable_cue_groups(g)->mutable_cue_identifiers();
    const QString after = pro::uuid(p.cues(afterCue).uuid());
    *ids->Add() = p.cues(newCue).uuid();
    for (int i = ids->size() - 1; i > 0 && pro::uuid(ids->Get(i - 1)) != after; --i) ids->SwapElements(i, i - 1);
}

int SlideOps::addSlide(const QString &path, const QString &text, int afterCue)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return -1;
    int c = pro::addTextSlide(*p, text);
    placeAfter(*p, c, afterCue);
    commit(path);
    return c;
}

int SlideOps::duplicateSlide(const QString &path, int cue)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return -1;
    rv::data::Cue copy = p->cues(cue);
    pro::newUuid(copy.mutable_uuid());
    for (auto &a : *copy.mutable_actions()) {
        pro::newUuid(a.mutable_uuid());
        if (auto *s = a.has_slide() && a.slide().has_presentation() ? a.mutable_slide()->mutable_presentation()->mutable_base_slide() : nullptr) {
            pro::newUuid(s->mutable_uuid());
            for (auto &e : *s->mutable_elements()) pro::newUuid(e.mutable_element()->mutable_uuid());
        }
    }
    *p->add_cues() = copy;
    int c = p->cues_size() - 1;
    placeAfter(*p, c, cue);
    commit(path);
    return c;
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

void SlideOps::setGroup(const QString &path, int cue, const QString &groupUuid)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    const auto cueId = p->cues(cue).uuid();
    int from = groupOf(*p, cue);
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

void SlideOps::toggleEnabled(const QString &path, int cue)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return;
    auto *c = p->mutable_cues(cue);
    c->set_isenabled(!c->isenabled());
    commit(path);
}

void SlideOps::copyText(const QString &path, int cue)
{
    if (auto *s = DocStore::instance()->slide(path, cue))
        QGuiApplication::clipboard()->setText(pro::slideText(s->base_slide()));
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
            t->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(t->rtf_data()), text).toStdString());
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
            a.mutable_label()->set_text(label.toStdString());
            if (color.isValid()) pro::setColor(a.mutable_label()->mutable_color(), color);
        }
    commit(path);
}
