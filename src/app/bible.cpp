#include "bible.h"
#include "appcontroller.h"
#include "docstore.h"
#include "importers.h"
#include "settings.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QXmlStreamReader>

namespace bible {

static const Book kBooks[BookCount] = {
    {"Gen", "Genesis", "Génesis", "gn ge gen"}, {"Exod", "Exodus", "Éxodo", "ex exo"}, {"Lev", "Leviticus", "Levítico", "lv"},
    {"Num", "Numbers", "Números", "nm nu"}, {"Deut", "Deuteronomy", "Deuteronomio", "dt"}, {"Josh", "Joshua", "Josué", "jos"},
    {"Judg", "Judges", "Jueces", "jdg jg jue"}, {"Ruth", "Ruth", "Rut", "rt"}, {"1Sam", "1 Samuel", "1 Samuel", "1sa 1s"},
    {"2Sam", "2 Samuel", "2 Samuel", "2sa 2s"}, {"1Kgs", "1 Kings", "1 Reyes", "1ki 1k 1re 1r"}, {"2Kgs", "2 Kings", "2 Reyes", "2ki 2k 2re 2r"},
    {"1Chr", "1 Chronicles", "1 Crónicas", "1ch 1cr 1cro"}, {"2Chr", "2 Chronicles", "2 Crónicas", "2ch 2cr 2cro"}, {"Ezra", "Ezra", "Esdras", "esd"},
    {"Neh", "Nehemiah", "Nehemías", "ne"}, {"Esth", "Esther", "Ester", "est"}, {"Job", "Job", "Job", "jb job"},
    {"Ps", "Psalms", "Salmos", "ps psa psalm pss sal sl salmo"}, {"Prov", "Proverbs", "Proverbios", "pr prv pro"},
    {"Eccl", "Ecclesiastes", "Eclesiastés", "ec ecc qoh"}, {"Song", "Song of Solomon", "Cantares", "sos song cant cnt ct"},
    {"Isa", "Isaiah", "Isaías", "is"}, {"Jer", "Jeremiah", "Jeremías", "je jr"}, {"Lam", "Lamentations", "Lamentaciones", "la lm"},
    {"Ezek", "Ezekiel", "Ezequiel", "eze ez"}, {"Dan", "Daniel", "Daniel", "dn"}, {"Hos", "Hosea", "Oseas", "ho os"},
    {"Joel", "Joel", "Joel", "jl"}, {"Amos", "Amos", "Amós", "am"}, {"Obad", "Obadiah", "Abdías", "ob abd"},
    {"Jonah", "Jonah", "Jonás", "jon jnh"}, {"Mic", "Micah", "Miqueas", "mi"}, {"Nah", "Nahum", "Nahúm", "na"},
    {"Hab", "Habakkuk", "Habacuc", "hab hb"}, {"Zeph", "Zephaniah", "Sofonías", "zep sof"}, {"Hag", "Haggai", "Hageo", "hg ag"},
    {"Zech", "Zechariah", "Zacarías", "zec zac zc"}, {"Mal", "Malachi", "Malaquías", "ml"}, {"Matt", "Matthew", "Mateo", "mt mat"},
    {"Mark", "Mark", "Marcos", "mk mr mc mrk"}, {"Luke", "Luke", "Lucas", "lk lc luk"}, {"John", "John", "Juan", "jn jhn"},
    {"Acts", "Acts", "Hechos", "ac hch hech"}, {"Rom", "Romans", "Romanos", "ro rm"}, {"1Cor", "1 Corinthians", "1 Corintios", "1co"},
    {"2Cor", "2 Corinthians", "2 Corintios", "2co"}, {"Gal", "Galatians", "Gálatas", "ga"}, {"Eph", "Ephesians", "Efesios", "ep"},
    {"Phil", "Philippians", "Filipenses", "php flp fil"}, {"Col", "Colossians", "Colosenses", "col"},
    {"1Thess", "1 Thessalonians", "1 Tesalonicenses", "1th 1ts 1tes"}, {"2Thess", "2 Thessalonians", "2 Tesalonicenses", "2th 2ts 2tes"},
    {"1Tim", "1 Timothy", "1 Timoteo", "1ti"}, {"2Tim", "2 Timothy", "2 Timoteo", "2ti"}, {"Titus", "Titus", "Tito", "tit"},
    {"Phlm", "Philemon", "Filemón", "phm flm"}, {"Heb", "Hebrews", "Hebreos", "he"}, {"Jas", "James", "Santiago", "jas stg sant"},
    {"1Pet", "1 Peter", "1 Pedro", "1pe 1p"}, {"2Pet", "2 Peter", "2 Pedro", "2pe 2p"}, {"1John", "1 John", "1 Juan", "1jn 1jo"},
    {"2John", "2 John", "2 Juan", "2jn 2jo"}, {"3John", "3 John", "3 Juan", "3jn 3jo"}, {"Jude", "Jude", "Judas", "jud"},
    {"Rev", "Revelation", "Apocalipsis", "re rev ap apoc revelations"},
};

const Book &book(int i) { return kBooks[qBound(0, i, BookCount - 1)]; }

static QString norm(QString s)
{
    s = s.normalized(QString::NormalizationForm_D).toLower();
    QString out;
    for (QChar c : s)
        if (c.isLetterOrNumber() && c.category() != QChar::Mark_NonSpacing) out += c;
    return out;
}

int bookIndex(const QString &name)
{
    const QString n = norm(name);
    if (n.isEmpty()) return -1;
    for (int i = 0; i < BookCount; ++i) {
        if (n == norm(kBooks[i].osis) || n == norm(QString::fromUtf8(kBooks[i].en)) || n == norm(QString::fromUtf8(kBooks[i].es))) return i;
        for (const QString &a : QString(kBooks[i].aliases).split(' '))
            if (n == a) return i;
    }
    if (n.size() < 2) return -1;
    for (int i = 0; i < BookCount; ++i)
        if (norm(QString::fromUtf8(kBooks[i].en)).startsWith(n) || norm(QString::fromUtf8(kBooks[i].es)).startsWith(n)) return i;
    return -1;
}

Ref parse(const QString &text)
{
    Ref r;
    static const QRegularExpression whole(R"(^\s*([1-3]\s*)?([^\d]+?)\s*(\d.*)?$)");
    auto m = whole.match(text);
    if (!m.hasMatch()) return r;
    r.book = bookIndex(m.captured(1) + m.captured(2));
    if (r.book < 0) return r;
    const QString rest = m.captured(3).trimmed();
    if (rest.isEmpty()) { r.chapter = r.endChapter = 1; return r; }
    static const QRegularExpression three(R"(^(\d+)\s+(\d+)\s+(\d+)$)");
    static const QRegularExpression range(R"(^(\d+)(?:\s*[:.,\s]\s*(\d+))?(?:\s*[-–]\s*(\d+)(?:\s*[:.]\s*(\d+))?)?$)");
    if (auto t = three.match(rest); t.hasMatch()) {
        r.chapter = r.endChapter = t.captured(1).toInt();
        r.verse = t.captured(2).toInt();
        r.endVerse = t.captured(3).toInt();
    } else if (auto g = range.match(rest); g.hasMatch()) {
        r.chapter = g.captured(1).toInt();
        r.verse = g.captured(2).toInt();
        if (!g.captured(4).isEmpty()) { r.endChapter = g.captured(3).toInt(); r.endVerse = g.captured(4).toInt(); }
        else if (!g.captured(3).isEmpty() && r.verse) { r.endChapter = r.chapter; r.endVerse = g.captured(3).toInt(); }
        else if (!g.captured(3).isEmpty()) r.endChapter = g.captured(3).toInt();
        else { r.endChapter = r.chapter; r.endVerse = r.verse; }
    } else r.book = -1;
    if (r.valid() && (r.endChapter < r.chapter || (r.endChapter == r.chapter && r.endVerse && r.endVerse < r.verse))) r.book = -1;
    if (r.verse && !r.endVerse) r.endVerse = 0;
    return r;
}

QString format(const Ref &r, bool spanish)
{
    if (!r.valid()) return {};
    QString s = QString::fromUtf8(spanish ? kBooks[r.book].es : kBooks[r.book].en) + " " + QString::number(r.chapter);
    if (r.verse) s += ":" + QString::number(r.verse);
    if (r.endChapter != r.chapter) s += "-" + QString::number(r.endChapter) + (r.endVerse ? ":" + QString::number(r.endVerse) : QString());
    else if (r.endVerse && r.endVerse != r.verse) s += "-" + QString::number(r.endVerse);
    return s;
}

static void put(Translation &t, int b, int c, int v, const QString &text)
{
    if (b < 0 || b >= BookCount || c < 1 || v < 1 || c > 200 || v > 200) return;
    auto &chs = t.books[b];
    if (chs.size() < c) chs.resize(c);
    auto &vs = chs[c - 1];
    while (vs.size() < v) vs << QString();
    vs[v - 1] = text.simplified();
}

static bool loadZefania(QXmlStreamReader &x, Translation &t)
{
    int b = -1, c = 0;
    while (!x.atEnd()) {
        x.readNext();
        if (!x.isStartElement()) continue;
        const auto n = x.name().toString().toUpper();
        const auto a = x.attributes();
        if (n == "XMLBIBLE") t.name = a.value("biblename").toString();
        else if (n == "TITLE" && t.name.isEmpty()) t.name = x.readElementText();
        else if (n == "IDENTIFIER") t.abbreviation = x.readElementText().trimmed();
        else if (n == "BIBLEBOOK") {
            b = a.value("bnumber").toInt() - 1;
            if (b < 0) b = bookIndex(a.value("bname").toString());
        } else if (n == "CHAPTER") c = a.value("cnumber").toInt();
        else if (n == "VERS") put(t, b, c, a.value("vnumber").toInt(), x.readElementText(QXmlStreamReader::IncludeChildElements));
    }
    return !x.hasError();
}

static bool loadOsis(QXmlStreamReader &x, Translation &t)
{
    int b = -1, c = 0, v = 0, note = 0;
    bool container = false;
    QString buf;
    auto close = [&] { if (v) put(t, b, c, v, buf); v = 0; buf.clear(); };
    while (!x.atEnd()) {
        x.readNext();
        const auto n = x.name();
        if (x.isStartElement()) {
            const auto a = x.attributes();
            if (n == u"osisText") t.abbreviation = a.value("osisIDWork").toString();
            else if (n == u"title" && t.name.isEmpty() && !v) t.name = x.readElementText(QXmlStreamReader::IncludeChildElements);
            else if (n == u"note") ++note;
            else if (n == u"verse") {
                if (a.hasAttribute("eID")) { close(); continue; }
                close();
                const auto id = (a.hasAttribute("osisID") ? a.value("osisID") : a.value("sID")).toString().split(' ').first().split('.');
                if (id.size() < 3) continue;
                b = bookIndex(id[0]); c = id[1].toInt(); v = id[2].toInt();
                container = !a.hasAttribute("sID");
            }
        } else if (x.isEndElement()) {
            if (n == u"note") --note;
            else if (n == u"verse" && container) close();
        } else if (x.isCharacters() && v && !note) buf += x.text();
    }
    close();
    return !x.hasError();
}

static bool loadJson(const QByteArray &data, Translation &t)
{
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    if (o.isEmpty()) return false;
    t.name = o["name"].toString();
    t.abbreviation = o["abbreviation"].toString();
    const QJsonArray books = o["books"].toArray();
    for (int i = 0; i < books.size(); ++i) {
        const QJsonObject bo = books[i].toObject();
        int b = bo.contains("index") ? bo["index"].toInt() - 1 : bookIndex(bo["name"].toString());
        const QJsonArray chs = bo["chapters"].toArray();
        for (int c = 0; c < chs.size(); ++c) {
            const QJsonArray vs = chs[c].toArray();
            for (int v = 0; v < vs.size(); ++v) put(t, b, c + 1, v + 1, vs[v].toString());
        }
    }
    return true;
}

bool loadData(const QByteArray &data, Translation &t)
{
    const QByteArray head = data.left(4096);
    bool ok = false;
    if (data.trimmed().startsWith('{')) ok = loadJson(data, t);
    else if (head.contains("<XMLBIBLE") || head.contains("<xmlbible")) { QXmlStreamReader x(data); ok = loadZefania(x, t); }
    else if (head.contains("<osis")) { QXmlStreamReader x(data); ok = loadOsis(x, t); }
    if (t.abbreviation.isEmpty()) t.abbreviation = t.name.left(6).toUpper();
    return ok && std::any_of(t.books.begin(), t.books.end(), [](const auto &b) { return !b.isEmpty(); });
}

bool load(const QString &file, Translation &t)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return false;
    t.file = file;
    bool ok = loadData(f.readAll(), t);
    if (t.name.isEmpty()) t.name = QFileInfo(file).completeBaseName();
    return ok;
}

static int verseCount(const Translation &t, int b, int c)
{
    return b >= 0 && b < BookCount && c >= 1 && c <= t.books[b].size() ? int(t.books[b][c - 1].size()) : 0;
}

Ref checked(const Translation &t, Ref r)
{
    if (!r.valid() || r.chapter > t.books[r.book].size() || r.verse > verseCount(t, r.book, r.chapter)) return {};
    if (r.endChapter > t.books[r.book].size()) { r.endChapter = int(t.books[r.book].size()); r.endVerse = 0; }
    r.endVerse = qMin(r.endVerse, verseCount(t, r.book, r.endChapter));
    return r;
}

QVector<Verse> passage(const Translation &t, const Ref &ref)
{
    QVector<Verse> out;
    const Ref r = checked(t, ref);
    if (!r.valid()) return out;
    for (int c = r.chapter; c <= r.endChapter; ++c) {
        const int n = verseCount(t, r.book, c);
        const int from = c == r.chapter && r.verse ? r.verse : 1;
        const int to = c == r.endChapter && r.endVerse ? qMin(r.endVerse, n) : n;
        for (int v = from; v <= to; ++v)
            if (!t.books[r.book][c - 1][v - 1].isEmpty()) out << Verse{r.book, c, v, t.books[r.book][c - 1][v - 1]};
    }
    return out;
}

Ref shift(const Translation &t, const Ref &ref, int delta)
{
    const Ref r = checked(t, ref);
    QVector<Verse> cur = passage(t, r);
    if (cur.isEmpty() || !delta) return r;
    if (!r.verse && !r.endVerse && r.chapter == r.endChapter) { // whole chapter -> neighbouring chapter
        Ref n = r;
        n.chapter = n.endChapter = r.chapter + (delta > 0 ? 1 : -1);
        return verseCount(t, r.book, n.chapter) ? n : r;
    }
    QVector<QPair<int, int>> flat;
    for (int c = 1; c <= t.books[r.book].size(); ++c)
        for (int v = 1; v <= verseCount(t, r.book, c); ++v) flat << qMakePair(c, v);
    const int first = int(flat.indexOf(qMakePair(cur.first().chapter, cur.first().verse)));
    const int last = int(flat.indexOf(qMakePair(cur.last().chapter, cur.last().verse)));
    const int len = last - first + 1;
    int s = delta > 0 ? last + 1 : first - len;
    if (delta > 0 && s >= flat.size()) return r;
    if (delta < 0 && first == 0) return r;
    s = qMax(0, s);
    const int e = qMin(int(flat.size()) - 1, s + len - 1);
    Ref n;
    n.book = r.book;
    n.chapter = flat[s].first; n.verse = flat[s].second;
    n.endChapter = flat[e].first; n.endVerse = flat[e].second;
    return n;
}

static rv::data::Graphics::Element textBox(const QString &name, const QString &text, double y, double h, int fs)
{
    auto e = pro::defaultTextElement(text);
    e.set_name(name.toStdString());
    e.mutable_bounds()->mutable_origin()->set_y(1080 * y);
    e.mutable_bounds()->mutable_size()->set_height(1080 * h);
    std::string r = e.text().rtf_data();
    if (auto i = r.find("\\fs120"); i != std::string::npos) r.replace(i, 6, "\\fs" + std::to_string(fs * 2));
    e.mutable_text()->set_rtf_data(r);
    return e;
}

rv::data::Presentation build(const Translation &t, const Ref &ref, const Options &o)
{
    const Ref r = checked(t, ref);
    if (!r.valid()) return pro::newPresentation({});
    const QVector<Verse> vs = passage(t, r);
    const QString abbr = o.translation ? " " + t.abbreviation : QString();
    rv::data::Presentation p = pro::newPresentation(format(r) + " (" + t.abbreviation + ")");
    p.set_category("Bible");
    const int per = qMax(1, o.versesPerSlide);
    for (int i = 0; i < vs.size(); i += per) {
        QStringList parts;
        const int end = qMin(int(vs.size()), i + per);
        for (int k = i; k < end; ++k) parts << (o.verseNumbers ? QString::number(vs[k].verse) + " " : QString()) + vs[k].text;
        Ref chunk{r.book, vs[i].chapter, vs[i].verse, vs[end - 1].chapter, vs[end - 1].verse};
        QString ref;
        if (o.reference == "verse") ref = format(chunk);
        else if (o.reference == "each" || (o.reference == "last" && end == vs.size())) ref = format(r);
        int ci = pro::addTextSlide(p, QString());
        auto *base = pro::mutableSlideOf(p.mutable_cues(ci))->mutable_base_slide();
        base->clear_elements();
        *base->add_elements()->mutable_element() = textBox("Verse", parts.join(' '), 0.05, ref.isEmpty() ? 0.9 : 0.75, 72);
        if (!ref.isEmpty()) *base->add_elements()->mutable_element() = textBox("Reference", ref + abbr, 0.84, 0.11, 44);
    }
    auto *br = p.mutable_bible_reference();
    br->set_book_index(uint32_t(r.book + 1));
    br->set_book_name(kBooks[r.book].en);
    br->set_book_key(kBooks[r.book].osis);
    br->mutable_chapter_range()->set_start(r.chapter);
    br->mutable_chapter_range()->set_end(r.endChapter);
    br->mutable_verse_range()->set_start(r.verse);
    br->mutable_verse_range()->set_end(r.endVerse);
    br->set_translation_name(t.name.toStdString());
    br->set_translation_display_abbreviation(t.abbreviation.toStdString());
    br->set_translation_internal_abbreviation(t.abbreviation.toStdString());
    return p;
}

} // namespace bible

// ======================================================================== Bibles (QML)

using namespace bible;

Bibles::Bibles(QObject *parent) : QObject(parent)
{
    m_current = QSettings().value("bible/current", 0).toInt();
    scan();
    connect(AppController::instance(), &AppController::librariesChanged, this, [this] { if (m_list.isEmpty()) scan(); });
}

QString Bibles::dir() const { return QDir(AppController::instance()->proRoot()).filePath("Bibles"); }

void Bibles::scan()
{
    m_list.clear();
    for (const QFileInfo &fi : QDir(dir()).entryInfoList({"*.xml", "*.osis", "*.json"}, QDir::Files, QDir::Name)) {
        Translation t;
        if (load(fi.absoluteFilePath(), t)) m_list << t;
    }
    m_current = qBound(0, m_current, qMax(0, int(m_list.size()) - 1));
    emit translationsChanged();
}

QVariantList Bibles::translations() const
{
    QVariantList out;
    for (const auto &t : m_list) out << QVariantMap{{"name", t.name}, {"abbreviation", t.abbreviation}, {"file", t.file}};
    return out;
}

void Bibles::setCurrent(int i)
{
    if (i == m_current || i < 0 || i >= m_list.size()) return;
    m_current = i;
    QSettings().setValue("bible/current", i);
    emit translationsChanged();
    if (m_ref.valid()) show(format(m_ref));
}

QStringList Bibles::books() const
{
    QStringList out;
    const bool es = QLocale().language() == QLocale::Spanish;
    for (const auto &b : kBooks) out << QString::fromUtf8(es ? b.es : b.en);
    return out;
}

bool Bibles::importFile(const QString &fileOrUrl)
{
    const QString src = AppController::toLocalFile(fileOrUrl);
    Translation t;
    if (!load(src, t)) return false;
    QDir().mkpath(dir());
    const QString dst = QDir(dir()).filePath(QFileInfo(src).fileName());
    if (QFileInfo(src).absoluteFilePath() != QFileInfo(dst).absoluteFilePath()) {
        QFile in(src);
        QSaveFile out(dst); // atomic: a failed copy keeps the installed translation
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return false;
        const QByteArray data = in.readAll();
        if (out.write(data) != data.size() || !out.commit()) return false;
    }
    scan();
    return true;
}

bool Bibles::removeTranslation(int index)
{
    if (index < 0 || index >= m_list.size() || !QFile::moveToTrash(m_list[index].file)) return false;
    scan();
    return true;
}

int Bibles::chapterCount(int b) const
{
    return m_list.isEmpty() || b < 0 || b >= BookCount ? 0 : int(m_list[m_current].books[b].size());
}

QString Bibles::normalize(const QString &ref) const { return format(parse(ref)); }

Options Bibles::options(const QVariantMap &m) const
{
    QSettings s;
    QVariantMap merged = s.value("bible/options").toMap();
    for (auto it = m.begin(); it != m.end(); ++it) merged[it.key()] = it.value();
    if (!m.isEmpty()) s.setValue("bible/options", merged);
    Options o;
    o.versesPerSlide = merged.value("versesPerSlide", 1).toInt();
    o.verseNumbers = merged.value("verseNumbers", true).toBool();
    o.reference = merged.value("reference", "each").toString();
    o.translation = merged.value("translation", true).toBool();
    return o;
}

static void store(const QString &path, const rv::data::Presentation &p)
{
    auto *ds = DocStore::instance();
    if (auto *cur = ds->get(path)) *cur = p;
    else { pro::savePresentation(path, p); ds->reload(path); return; }
    ds->touch(path);
    ds->save(path);
}

bool Bibles::show(const QString &ref, const QVariantMap &opts)
{
    if (m_list.isEmpty()) return false;
    Ref r = parse(ref);
    if (!r.valid() || passage(m_list[m_current], r).isEmpty()) return false;
    m_ref = r;
    m_reference = format(r);
    QDir().mkpath(dir());
    m_preview = QDir(dir()).filePath(".preview.pro");
    store(m_preview, build(m_list[m_current], r, options(opts)));
    emit previewChanged();
    return true;
}

QVariantList Bibles::search(const QString &words, int limit) const
{
    QVariantList out;
    const QStringList w = words.simplified().split(' ', Qt::SkipEmptyParts);
    if (m_list.isEmpty() || w.isEmpty()) return out;
    const auto &t = m_list[m_current];
    for (int b = 0; b < BookCount; ++b)
        for (int c = 0; c < t.books[b].size(); ++c)
            for (int v = 0; v < t.books[b][c].size(); ++v) {
                const QString &txt = t.books[b][c][v];
                if (std::all_of(w.begin(), w.end(), [&](const QString &x) { return txt.contains(x, Qt::CaseInsensitive); })) {
                    out << QVariantMap{{"reference", format(Ref{b, c + 1, v + 1, c + 1, v + 1})}, {"text", txt}};
                    if (out.size() >= limit) return out;
                }
            }
    return out;
}

QString Bibles::saveAsPresentation()
{
    auto *p = DocStore::instance()->get(m_preview);
    if (!p) return {};
    auto *app = AppController::instance();
    const QString lib = Prefs::instance()->value("bible/importLibrary").toString();
    const QString dst = imp::uniqueFile(app->libraryDir(lib.isEmpty() ? QString() : lib), QString::fromStdString(p->name()), "pro");
    rv::data::Presentation copy = *p;
    pro::newUuid(copy.mutable_uuid());
    if (!pro::savePresentation(dst, copy)) return {};
    app->refreshLibrary();
    return dst;
}

bool Bibles::saveToPlaylist()
{
    auto *app = AppController::instance();
    if (app->currentPlaylist().isEmpty()) return false;
    const QString path = saveAsPresentation();
    if (path.isEmpty()) return false;
    app->addToPlaylist(path, app->selectedItem() >= 0 ? app->selectedItem() + 1 : -1);
    return true;
}

bool Bibles::copyToPresentation(const QString &path, int afterCue)
{
    auto *src = DocStore::instance()->get(m_preview);
    auto *dst = DocStore::instance()->get(path);
    if (!src || !dst || path == m_preview) return false;
    QString afterId = afterCue >= 0 && afterCue < dst->cues_size() ? pro::uuid(dst->cues(afterCue).uuid()) : QString();
    for (const auto &c : src->cues()) {
        rv::data::Cue copy = c;
        pro::newUuid(copy.mutable_uuid());
        *dst->add_cues() = copy;
        if (afterId.isEmpty()) {
            if (dst->cue_groups_size()) *dst->mutable_cue_groups(dst->cue_groups_size() - 1)->add_cue_identifiers() = copy.uuid();
            continue;
        }
        for (auto &g : *dst->mutable_cue_groups()) {
            auto *ids = g.mutable_cue_identifiers();
            int at = -1;
            for (int i = 0; i < ids->size(); ++i)
                if (pro::uuid(ids->Get(i)) == afterId) at = i;
            if (at < 0) continue;
            *ids->Add() = copy.uuid();
            for (int i = ids->size() - 1; i > at + 1; --i) ids->SwapElements(i, i - 1);
            break;
        }
        afterId = pro::uuid(copy.uuid());
    }
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
    return true;
}

bool Bibles::isBible(const QString &path) const
{
    auto *p = DocStore::instance()->get(path);
    return p && p->has_bible_reference() && p->bible_reference().book_index() > 0;
}

bool Bibles::step(const QString &path, int delta)
{
    const QString target = path.isEmpty() ? m_preview : path;
    auto *p = DocStore::instance()->get(target);
    if (!p || !isBible(target) || m_list.isEmpty()) return false;
    const auto &br = p->bible_reference();
    int ti = m_current;
    for (int i = 0; i < m_list.size(); ++i)
        if (m_list[i].abbreviation.toStdString() == br.translation_display_abbreviation()) ti = i;
    const int book = br.book_index() >= 1 && br.book_index() <= uint32_t(BookCount) ? int(br.book_index()) - 1 : -1;
    Ref r{book, br.chapter_range().start(), br.verse_range().start(), br.chapter_range().end(), br.verse_range().end()};
    r = checked(m_list[ti], r);
    if (!r.valid()) return false; // damaged reference, or a passage this translation lacks
    Ref n = shift(m_list[ti], r, delta);
    if (n.chapter == r.chapter && n.verse == r.verse && n.endChapter == r.endChapter && n.endVerse == r.endVerse) return false;
    rv::data::Presentation np = build(m_list[ti], n, options({}));
    *np.mutable_uuid() = p->uuid();
    store(target, np);
    if (target == m_preview) { m_ref = n; m_reference = format(n); emit previewChanged(); }
    return true;
}
