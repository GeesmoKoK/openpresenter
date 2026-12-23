#include "themedoc.h"
#include "rtf.h"
#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QTextBlock>
#include <QTextDocument>
#include <QUuid>

using rv::data::Slide;

namespace theme {

bool isTheme(const QString &path) { return path.contains("/Themes/") && !path.endsWith(".pro", Qt::CaseInsensitive); }

bool load(const QString &path, rv::data::Presentation &out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray data = f.readAll();
    rv::data::Template::Document doc;
    if (!doc.ParseFromArray(data.constData(), int(data.size()))) return false;
    out.Clear();
    *out.mutable_application_info() = doc.application_info();
    auto *group = out.add_cue_groups();
    pro::newUuid(group->mutable_group()->mutable_uuid());
    for (const auto &s : doc.slides()) {
        auto *cue = out.add_cues();
        pro::newUuid(cue->mutable_uuid());
        cue->set_isenabled(true);
        *group->add_cue_identifiers() = cue->uuid();
        auto *a = cue->add_actions();
        pro::newUuid(a->mutable_uuid());
        a->set_isenabled(true);
        a->set_type(rv::data::Action::ACTION_TYPE_PRESENTATION_SLIDE);
        if (!s.name().empty()) a->mutable_label()->set_text(s.name());
        *a->mutable_slide()->mutable_presentation()->mutable_base_slide() = s.base_slide();
        for (const auto &x : s.actions()) *cue->add_actions() = x;
    }
    return true;
}

bool save(const QString &path, const rv::data::Presentation &p)
{
    rv::data::Template::Document doc;
    *doc.mutable_application_info() = p.application_info();
    for (const auto &ref : pro::slidesInOrder(p)) {
        const auto &cue = p.cues(ref.cueIndex);
        const auto *ps = pro::slideOf(cue);
        if (!ps) continue;
        auto *s = doc.add_slides();
        *s->mutable_base_slide() = ps->base_slide();
        for (const auto &a : cue.actions()) {
            if (a.has_slide()) s->set_name(a.label().text());
            else *s->add_actions() = a;
        }
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const std::string bytes = doc.SerializeAsString();
    f.write(bytes.data(), qint64(bytes.size()));
    return f.commit();
}

// What a theme adds to a slide gets a name-based (version 5) id, so the next theme can take it away again.
static void markPlaced(rv::data::UUID *u)
{
    u->set_string(QUuid::createUuidV5(QUuid::createUuid(), QByteArray("theme")).toString(QUuid::WithoutBraces).toUpper().toStdString());
}
static bool placed(const rv::data::UUID &u) { return QUuid::fromString(QString::fromStdString(u.string())).version() == QUuid::Sha1; }

static QString textOf(const Slide::Element &e) { return e.element().has_text() ? rtf::toPlainText(QByteArray::fromStdString(e.element().text().rtf_data())) : QString(); }
static bool takesText(const Slide::Element &e)   // linked boxes bring their own words
{
    for (const auto &l : e.data_links()) if (!l.has_visibility_link()) return false;
    return e.element().has_text();
}
// ProPresenter gives pictures and shapes an empty text too: what shows without words is not a text box
static bool plainBox(const Slide::Element &e)
{
    const auto shape = e.element().path().shape().type();
    return !e.element().fill().enable() && !e.element().stroke().enable()
        && (shape == rv::data::Graphics::Path::Shape::TYPE_RECTANGLE || shape == rv::data::Graphics::Path::Shape::TYPE_UNKNOWN);
}
static bool textBox(const Slide::Element &e) { return takesText(e) && (plainBox(e) || !textOf(e).isEmpty()); }

struct Run { int from, to; QTextCharFormat f; };
static QVector<Run> runsOf(const QTextDocument &d)
{
    QVector<Run> out;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it)
            out.push_back({it.fragment().position(), it.fragment().position() + it.fragment().length(), it.fragment().charFormat()});
    return out;
}

void restyle(rv::data::Graphics::Text *look, const rv::data::Graphics::Text &words)
{
    QTextDocument src, dst;
    rtf::load(*look, &dst);
    const auto lookRuns = runsOf(dst);
    const int caps = lookRuns.isEmpty() ? int(look->attributes().capitalization()) : lookRuns.first().f.intProperty(rtf::Caps);
    rtf::load(words, &src);
    look->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(look->rtf_data()), src.toPlainText()).toStdString());
    look->mutable_attributes()->clear_custom_attributes();
    look->mutable_attributes()->set_capitalization(rv::data::Graphics::Text::Attributes::Capitalization(std::clamp(caps, 0, 4)));
    rtf::load(*look, &dst);
    // the format most characters have is the box's own; what differs from it stands out
    const auto runs = runsOf(src);
    QTextCharFormat base;
    int best = 0;
    for (const auto &r : runs) {
        int n = 0;
        for (const auto &o : runs)
            if (o.f.fontWeight() == r.f.fontWeight() && o.f.fontItalic() == r.f.fontItalic() && o.f.fontUnderline() == r.f.fontUnderline() && o.f.foreground() == r.f.foreground()) n += o.to - o.from;
        if (n > best) { best = n; base = r.f; }
    }
    const int last = dst.characterCount() - 1;
    for (const auto &r : runs) {
        QTextCharFormat f;
        if (r.f.fontWeight() != base.fontWeight()) f.setFontWeight(r.f.fontWeight());
        if (r.f.fontItalic() != base.fontItalic()) f.setFontItalic(r.f.fontItalic());
        if (r.f.fontUnderline() != base.fontUnderline()) {
            f.setFontUnderline(r.f.fontUnderline());
            if (r.f.hasProperty(rtf::UnderlineLook)) f.setProperty(rtf::UnderlineLook, r.f.property(rtf::UnderlineLook));
        }
        if (r.f.foreground() != base.foreground()) f.setForeground(r.f.foreground());
        if (r.f.verticalAlignment() != base.verticalAlignment()) f.setVerticalAlignment(r.f.verticalAlignment());
        for (int prop : {int(rtf::Chord), int(rtf::ChordId)}) if (r.f.hasProperty(prop)) f.setProperty(prop, r.f.property(prop));
        if (f.isEmpty() || r.from >= last) continue;
        QTextCursor c(&dst);
        c.setPosition(r.from);
        c.setPosition(std::min(r.to, last), QTextCursor::KeepAnchor);
        c.mergeCharFormat(f);
    }
    rtf::store(&dst, look);
}

void apply(const Slide &t, Slide *s)
{
    const Slide old = *s;
    // theme box -> slide box holding its words
    QHash<int, int> from;
    QSet<int> used;
    auto eligible = [&](int i) { return takesText(old.elements(i)) && !used.contains(i) && !textOf(old.elements(i)).isEmpty(); };
    for (int k = 0; k < t.elements_size(); ++k)
        for (int i = 0; takesText(t.elements(k)) && !from.contains(k) && i < old.elements_size(); ++i)
            if (eligible(i) && old.elements(i).element().name() == t.elements(k).element().name()) { from[k] = i; used << i; }
    auto inOrder = [&](auto takes) {
        for (int k = 0; k < t.elements_size(); ++k)
            for (int i = 0; takes(t.elements(k)) && !from.contains(k) && i < old.elements_size(); ++i)
                if (eligible(i)) { from[k] = i; used << i; }
    };
    inOrder(textBox);
    if (from.isEmpty()) inOrder(takesText);

    // the box of an earlier theme that has no words now, also when it is filled
    QSet<std::string> names;
    for (const auto &e : t.elements()) if (takesText(e)) names << e.element().name();
    auto emptyBox = [&](const Slide::Element &e) { return takesText(e) && (plainBox(e) || (!e.element().fill().has_media() && names.contains(e.element().name()))); };

    s->clear_elements();
    s->clear_element_build_order();
    s->clear_element_build_order_v2();
    auto keep = [&](bool texts) {   // the slide's own objects without a place in the theme
        for (int i = 0; i < old.elements_size(); ++i) {
            const auto &e = old.elements(i);
            const bool words = takesText(e) && !textOf(e).isEmpty();
            if (used.contains(i) || words != texts || (!words && (placed(e.element().uuid()) || emptyBox(e)))) continue;
            *s->add_elements() = e;
        }
    };
    QHash<QString, std::string> builds;
    bool kept = false;
    for (int k = 0; k < t.elements_size(); ++k) {
        if (!kept && takesText(t.elements(k))) { keep(false); kept = true; }
        auto *e = s->add_elements();
        *e = t.elements(k);
        if (from.contains(k)) {
            const auto &o = old.elements(from[k]);
            *e->mutable_element()->mutable_uuid() = o.element().uuid();
            restyle(e->mutable_element()->mutable_text(), o.element().text());
            if (!e->has_build_in() && !e->has_build_out() && !e->reveal_type()) {
                if (o.has_build_in()) *e->mutable_build_in() = o.build_in();
                if (o.has_build_out()) *e->mutable_build_out() = o.build_out();
                e->set_reveal_type(o.reveal_type());
                e->set_reveal_from_index(o.reveal_from_index());
                *e->mutable_childbuilds() = o.childbuilds();
                continue;
            }
        } else {
            markPlaced(e->mutable_element()->mutable_uuid());
            if (takesText(*e)) e->mutable_element()->mutable_text()->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(e->element().text().rtf_data()), QString()).toStdString());
        }
        for (bool in : {true, false}) {
            if (!(in ? e->has_build_in() : e->has_build_out())) continue;
            auto *b = in ? e->mutable_build_in() : e->mutable_build_out();
            const QString was = pro::uuid(b->uuid());
            pro::newUuid(b->mutable_uuid());
            *b->mutable_elementuuid() = e->element().uuid();
            builds[was] = b->uuid().string();
        }
    }
    if (!kept) keep(false);
    keep(true);
    for (const auto &u : t.element_build_order()) if (builds.contains(pro::uuid(u))) s->add_element_build_order()->set_string(builds[pro::uuid(u)]);
    for (const auto &u : t.element_build_order_v2()) if (builds.contains(pro::uuid(u))) s->add_element_build_order_v2()->set_string(builds[pro::uuid(u)]);
    if (!t.element_build_order_size()) *s->mutable_element_build_order() = old.element_build_order();
    if (!t.element_build_order_v2_size()) *s->mutable_element_build_order_v2() = old.element_build_order_v2();
    if (t.has_size()) *s->mutable_size() = t.size();
    s->set_draws_background_color(t.draws_background_color());
    if (t.has_background_color()) *s->mutable_background_color() = t.background_color();
}

Slide lookOf(const Slide &slide)
{
    Slide s = slide;
    for (int i = s.elements_size() - 1; i >= 0; --i)
        if (!takesText(s.elements(i)) && !placed(s.elements(i).element().uuid())) s.mutable_elements()->DeleteSubrange(i, 1);
    return s;
}

} // namespace theme
