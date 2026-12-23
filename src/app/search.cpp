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

// As it is typed in a hurry: no accents, straight apostrophes and quotes. Line breaks stay where they are.
static QString fold(const QString &s)
{
    QString out;
    for (QChar c : s.normalized(QString::NormalizationForm_D)) {
        if (c.category() == QChar::Mark_NonSpacing) continue;
        if (c == u'\u2019' || c == u'\u2018' || c == u'\u02BC') c = u'\'';
        else if (c == u'\u201C' || c == u'\u201D') c = u'"';
        out += c.toCaseFolded();
    }
    return out;
}

QVariantList QuickSearch::searchDirs(const QStringList &libraryDirs, const QString &query, int limit)
{
    QVariantList names, texts;
    const QStringList words = fold(query).simplified().split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty()) return {};
    auto all = [&](const QString &s) { return std::all_of(words.begin(), words.end(), [&](const QString &w) { return s.contains(w); }); };
    for (const QString &dir : libraryDirs) {
        for (const QFileInfo &fi : QDir(dir).entryInfoList({"*.pro"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
            const QString path = fi.absoluteFilePath();
            Doc &d = cache()[path];
            if (d.mtime != fi.lastModified()) { // ponytail: whole-file text cache, an index if libraries reach 10k+ songs
                rv::data::Presentation p;
                d = {fi.lastModified(), fi.completeBaseName(), {}, fold(fi.completeBaseName()), {}};
                if (pro::loadPresentation(path, p)) {
                    QStringList t;
                    for (const auto &c : p.cues())
                        if (auto *s = pro::slideOf(c)) t << pro::slideText(s->base_slide());
                    d.text = t.join('\n');
                    d.folded = fold(d.text);
                }
            }
            QVariantMap m{{"path", path}, {"name", d.name}, {"library", QFileInfo(dir).fileName()}};
            if (all(d.foldedName)) { m["nameMatch"] = true; names << m; }
            else if (all(d.folded)) {
                const int line = QStringView(d.folded).left(d.folded.indexOf(words.first())).count(u'\n');
                m["snippet"] = d.text.section('\n', line, line).simplified();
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
