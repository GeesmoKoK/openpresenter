// After an import: the fonts that are not installed here, and others in their place.
#include "importers.h"
#include "docstore.h"
#include "rtf.h"
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

using rv::data::Graphics;

// Calls fn for every text of the slides and, with notes, for their notes.
static void forEachText(google::protobuf::Message &msg, bool notes, const std::function<bool(Graphics::Text &)> &fn)
{
    if (auto *t = dynamic_cast<Graphics::Text *>(&msg)) fn(*t);
    else if (auto *n = dynamic_cast<rv::data::PresentationSlide::Notes *>(&msg)) {
        Graphics::Text text;
        text.set_rtf_data(n->rtf_data());
        *text.mutable_attributes() = n->attributes();
        if (notes && fn(text)) { n->set_rtf_data(text.rtf_data()); *n->mutable_attributes() = text.attributes(); }
        return;
    }
    const auto *refl = msg.GetReflection();
    std::vector<const google::protobuf::FieldDescriptor *> fields;
    refl->ListFields(msg, &fields);
    for (const auto *f : fields) {
        if (f->cpp_type() != google::protobuf::FieldDescriptor::CPPTYPE_MESSAGE) continue;
        if (f->is_repeated())
            for (int i = 0; i < refl->FieldSize(msg, f); ++i) forEachText(*refl->MutableRepeatedMessage(&msg, f, i), notes, fn);
        else forEachText(*refl->MutableMessage(&msg, f), notes, fn);
    }
}

static bool replaceFonts(Graphics::Text &t, const QVariantMap &with)
{
    QTextDocument doc;
    rtf::load(t, &doc);
    struct Run { int from, to; QString family; };
    QList<Run> runs;
    auto wanted = [&](const QTextCharFormat &f) { return with.value(f.fontFamilies().toStringList().value(0)).toString(); };
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it)
            if (const QString to = wanted(it.fragment().charFormat()); !to.isEmpty()) runs << Run{it.fragment().position(), it.fragment().position() + it.fragment().length(), to};
    QTextCursor c(&doc);
    QTextCharFormat f;
    for (const Run &r : runs) {
        f.setFontFamilies({r.family});
        c.setPosition(r.from);
        c.setPosition(r.to, QTextCursor::KeepAnchor);
        c.mergeCharFormat(f);
    }
    const QString typed = doc.isEmpty() ? wanted(c.blockCharFormat()) : QString();   // an empty box: what will be typed there
    if (!typed.isEmpty()) { f.setFontFamilies({typed}); c.mergeBlockCharFormat(f); }
    bool changed = !runs.isEmpty() || !typed.isEmpty();
    if (changed) rtf::store(&doc, &t);
    if (const QString to = with.value(QString::fromStdString(t.attributes().font().family())).toString(); !to.isEmpty()) {
        auto *font = t.mutable_attributes()->mutable_font();
        font->set_family(to.toStdString());
        font->set_name(to.toStdString());
        changed = true;
    }
    return changed;
}

QStringList LibraryOps::missingFonts(const QStringList &paths)
{
    QStringList out;
    for (const QString &path : paths) {
        rv::data::Presentation p;
        if (DocStore::instance()->isOpen(path)) p = *DocStore::instance()->get(path);
        else if (!pro::loadPresentation(path, p)) continue;
        forEachText(p, false, [&](Graphics::Text &t) { out << rtf::missingFonts(t); return false; });
        out.removeDuplicates();
    }
    out.sort(Qt::CaseInsensitive);
    return out;
}

void LibraryOps::replaceFonts(const QStringList &paths, const QVariantMap &with)
{
    auto *store = DocStore::instance();
    for (const QString &path : paths) {
        auto *p = store->get(path);
        if (!p) continue;
        bool changed = false;
        forEachText(*p, true, [&](Graphics::Text &t) { const bool did = ::replaceFonts(t, with); changed |= did; return did; });
        if (changed) { store->touch(path); store->save(path); }
    }
}
