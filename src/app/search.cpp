#include "search.h"
#include "appcontroller.h"
#include "prodoc.h"
#include <QDir>
#include <QFileInfo>

QHash<QString, QuickSearch::Doc> &QuickSearch::cache()
{
    static QHash<QString, Doc> c;
    return c;
}

QVariantList QuickSearch::searchDirs(const QStringList &libraryDirs, const QString &query, int limit)
{
    QVariantList names, texts;
    const QStringList words = query.simplified().split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty()) return {};
    auto all = [&](const QString &s) { return std::all_of(words.begin(), words.end(), [&](const QString &w) { return s.contains(w, Qt::CaseInsensitive); }); };
    for (const QString &dir : libraryDirs) {
        for (const QFileInfo &fi : QDir(dir).entryInfoList({"*.pro"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
            const QString path = fi.absoluteFilePath();
            Doc &d = cache()[path];
            if (d.mtime != fi.lastModified()) { // ponytail: whole-file text cache, an index if libraries reach 10k+ songs
                rv::data::Presentation p;
                d = {fi.lastModified(), fi.completeBaseName(), {}};
                if (pro::loadPresentation(path, p)) {
                    QStringList t;
                    for (const auto &c : p.cues())
                        if (auto *s = pro::slideOf(c)) t << pro::slideText(s->base_slide());
                    d.text = t.join('\n');
                }
            }
            QVariantMap m{{"path", path}, {"name", d.name}, {"library", QFileInfo(dir).fileName()}};
            if (all(d.name)) { m["nameMatch"] = true; names << m; }
            else if (all(d.text)) {
                const int i = d.text.indexOf(words.first(), 0, Qt::CaseInsensitive);
                const int s = qMax(0, d.text.lastIndexOf('\n', i) + 1);
                int e = d.text.indexOf('\n', i);
                m["snippet"] = d.text.mid(s, (e < 0 ? d.text.size() : e) - s).simplified();
                m["nameMatch"] = false;
                texts << m;
            }
        }
    }
    QVariantList out = names + texts;
    return out.mid(0, limit);
}

QVariantList QuickSearch::search(const QString &query, int limit)
{
    auto *app = AppController::instance();
    QStringList dirs;
    // current library first, then the others
    dirs << app->libraryDir();
    for (const QString &l : app->libraries())
        if (l != app->currentLibrary()) dirs << app->libraryDir(l);
    return searchDirs(dirs, query, limit);
}
