// "Check Playlist": what would go wrong in front of the people, found before the service. Changes nothing.
#include "importers.h"
#include "appcontroller.h"
#include "docstore.h"
#include "prodoc.h"
#include "renderer.h"
#include "rtf.h"

static bool lost(const rv::data::URL &url)
{
    return !(url.absolute_string().empty() && url.relative_path().empty() && url.local().path().empty()) && pro::resolveUrl(url, DocStore::instance()->mediaDirs()).isEmpty();
}

static QString fileName(const rv::data::URL &url)
{
    const std::string &s = !url.local().path().empty() ? url.local().path() : !url.absolute_string().empty() ? url.absolute_string() : url.relative_path();
    return QUrl::fromPercentEncoding(QByteArray::fromStdString(s)).section('/', -1);
}

// {items, slides, problems: [{item, row, name, kind, text}]}: row is the slide in play order, -1 for the whole item.
QVariantMap LibraryOps::checkPlaylist(const QString &uuid)
{
    auto *app = AppController::instance();
    QVariantList missing, cut, fonts;
    QStringList seenFonts;
    int slides = 0;
    const QVariantList items = app->itemsOf(uuid);
    for (int i = 0; i < items.size(); ++i) {
        const QVariantMap m = items[i].toMap();
        const QString kind = m["kind"].toString(), name = m["name"].toString();
        auto add = [&](QVariantList &to, int row, const char *what, const QString &text) {
            const QVariantMap p{{"item", i}, {"row", row}, {"name", name}, {"kind", QString(what)}, {"text", text}};
            if (!to.contains(p)) to << p;
        };
        if (m["missing"].toBool()) { add(missing, -1, "missing", kind == "presentation" ? tr("The presentation is not in the library") : tr("The media file is missing")); continue; }
        if (kind == "placeholder") add(missing, -1, "missing", tr("Placeholder: nothing chosen yet"));
        const auto *doc = kind == "presentation" ? DocStore::instance()->get(m["path"].toString()) : nullptr;
        if (!doc) { if (kind == "presentation") add(missing, -1, "missing", tr("The file cannot be read")); continue; }
        const auto order = pro::slidesInOrder(*doc, m["arrangement"].toString());
        if (order.isEmpty()) add(missing, -1, "missing", tr("No slides"));
        QSet<int> seen;   // a chorus is looked at once
        for (int row = 0; row < order.size(); ++row) {
            const auto &cue = doc->cues(order[row].cueIndex);
            if (!cue.isenabled() || seen.contains(order[row].cueIndex)) continue;
            seen << order[row].cueIndex;
            ++slides;
            for (const auto &a : cue.actions())
                if (a.isenabled() && a.has_media() && lost(a.media().element().url())) add(missing, row, "missing", tr("Missing media: %1").arg(fileName(a.media().element().url())));
            const auto *s = pro::slideOf(cue);
            if (!s) continue;
            for (const auto &el : s->base_slide().elements()) {
                const auto &e = el.element();
                if (e.hidden()) continue;
                if (e.fill().enable() && e.fill().has_media() && lost(e.fill().media().url())) add(missing, row, "missing", tr("Missing picture: %1").arg(fileName(e.fill().media().url())));
                if (!e.has_text() || rtf::toPlainText(QByteArray::fromStdString(e.text().rtf_data())).trimmed().isEmpty()) continue;
                if (!el.text_scroller().should_scroll() && render::textLeavesSlide(e, render::slideSize(s->base_slide()))) add(cut, row, "cut", tr("The text runs off the screen"));
                for (const QString &f : rtf::missingFonts(e.text()))
                    if (!seenFonts.contains(f)) { seenFonts << f; add(fonts, row, "font", tr("Font not installed: %1. Another one is used wherever it appears").arg(f)); }
            }
        }
    }
    return {{"items", items.size()}, {"slides", slides}, {"problems", missing + cut + fonts}};
}
