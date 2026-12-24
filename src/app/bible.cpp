#include "bible.h"
#include "appcontroller.h"
#include "docstore.h"
#include "zip.h"
#include "rtf.h"
#include "importers.h"
#include "settings.h"
#include "transitions.h"
#include "themes.h"
#include "notifications.h"
#include <QDir>
#include <QSet>
#include <QTextDocument>
#include <QTextCursor>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QColor>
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
    {"Eccl", "Ecclesiastes", "Eclesiastés", "ec ecc qoh"}, {"Song", "Song of Solomon", "Cantares", "sos song cant cnt ct songofsongs cantardeloscantares cantardecantares"},
    {"Isa", "Isaiah", "Isaías", "is"}, {"Jer", "Jeremiah", "Jeremías", "je jr"}, {"Lam", "Lamentations", "Lamentaciones", "la lm"},
    {"Ezek", "Ezekiel", "Ezequiel", "eze ez"}, {"Dan", "Daniel", "Daniel", "dn"}, {"Hos", "Hosea", "Oseas", "ho os"},
    {"Joel", "Joel", "Joel", "jl"}, {"Amos", "Amos", "Amós", "am"}, {"Obad", "Obadiah", "Abdías", "ob abd"},
    {"Jonah", "Jonah", "Jonás", "jon jnh"}, {"Mic", "Micah", "Miqueas", "mi"}, {"Nah", "Nahum", "Nahúm", "na"},
    {"Hab", "Habakkuk", "Habacuc", "hab hb"}, {"Zeph", "Zephaniah", "Sofonías", "zep sof"}, {"Hag", "Haggai", "Hageo", "hg ag"},
    {"Zech", "Zechariah", "Zacarías", "zec zac zc"}, {"Mal", "Malachi", "Malaquías", "ml"}, {"Matt", "Matthew", "Mateo", "mt mat"},
    {"Mark", "Mark", "Marcos", "mk mr mc mrk"}, {"Luke", "Luke", "Lucas", "lk lc luk"}, {"John", "John", "Juan", "jn jhn"},
    {"Acts", "Acts", "Hechos", "ac hch hech actsoftheapostles hechosdelosapostoles"}, {"Rom", "Romans", "Romanos", "ro rm"}, {"1Cor", "1 Corinthians", "1 Corintios", "1co"},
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
    // "1a", "1ª", "1st", "I" for 1; "San Juan", "S. Juan"
    static const QRegularExpression ordinal(R"(^\s*(?:([1-3])\s*(?:[ªº°.]|(?:a|o|ra|da|st|nd|rd)\.?(?=\s))|(I{1,3})(?=\s))\s*)"), saint(R"(^(\s*[1-3]?\s*)(?:san\s|s\.(?=\s*\p{L}))\s*)", QRegularExpression::CaseInsensitiveOption);
    QString plain = name;
    if (const auto m = ordinal.match(plain); m.hasMatch()) plain.replace(0, m.capturedLength(), m.captured(1).isEmpty() ? QString::number(m.capturedLength(2)) : m.captured(1));
    const QString n = norm(plain.replace(saint, "\\1"));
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
        // "Jude 5", "Jude 3-4": verses of the only chapter ("Jude 1" is the chapter)
        static const QStringList single{"Obad", "Phlm", "2John", "3John", "Jude"};
        if (single.contains(kBooks[r.book].osis) && !r.verse && !r.endVerse && (r.chapter > 1 || r.endChapter > 1)) {
            r.verse = r.chapter; r.endVerse = r.endChapter;
            r.chapter = r.endChapter = 1;
        }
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

QString plain(const QString &marked) { return QString(marked).remove(RedOn).remove(RedOff); }

static bool isRed(const QString &css)
{
    static const QRegularExpression color("(?:^|;)\\s*color\\s*:\\s*(#[0-9a-f]+|[a-z]+)", QRegularExpression::CaseInsensitiveOption);
    const QColor c(color.match(css).captured(1));
    return c.isValid() && c.red() > 120 && c.green() < 90 && c.blue() < 90;
}

// text of a VERS element without its notes
static QString zefaniaVerse(QXmlStreamReader &x)
{
    QString out;
    QVector<bool> red{false};
    int note = 0;
    while (!x.atEnd() && !red.isEmpty()) {
        x.readNext();
        if (x.isStartElement()) {
            const bool r = x.name().compare(u"STYLE", Qt::CaseInsensitive) == 0 && isRed(x.attributes().value("css").toString()) && !red.contains(true);
            red << r;
            if (r) out += RedOn;
            note += note || x.name().compare(u"NOTE", Qt::CaseInsensitive) == 0;
        } else if (x.isEndElement()) {
            if (red.takeLast()) out += RedOff;
            if (note) --note;
        } else if (x.isCharacters() && !note) out += x.text();
    }
    return out;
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
        else if (n == "VERS") put(t, b, c, a.value("vnumber").toInt(), zefaniaVerse(x));
    }
    return !x.hasError();
}

static bool loadOsis(QXmlStreamReader &x, Translation &t)
{
    int b = -1, c = 0, v = 0, note = 0;
    bool container = false;
    QString buf;
    int q = 0, red = 0;   // depth inside <q>, and the depth where the words of Jesus began (they may span verses)
    auto close = [&] { if (v) put(t, b, c, v, red ? buf + RedOff : buf); v = 0; buf.clear(); };
    auto open = [&] { if (red) buf += RedOn; };
    while (!x.atEnd()) {
        x.readNext();
        const auto n = x.name();
        if (x.isStartElement()) {
            const auto a = x.attributes();
            if (n == u"osisText") t.abbreviation = a.value("osisIDWork").toString();
            else if (n == u"title" && t.name.isEmpty() && !v) t.name = x.readElementText(QXmlStreamReader::IncludeChildElements);
            else if (n == u"title" && v && a.value("canonical") != u"true") x.skipCurrentElement();   // a heading of the edition, not words of the verse
            else if (n == u"note") ++note;
            else if (n == u"q") {
                const bool jesus = a.value("who") == u"Jesus";
                if (a.hasAttribute("sID")) { if (jesus && !red) { red = -1; buf += RedOn; } x.skipCurrentElement(); }
                else if (a.hasAttribute("eID")) { if (red == -1) { red = 0; buf += RedOff; } x.skipCurrentElement(); }
                else { ++q; if (jesus && !red) { red = q; buf += RedOn; } }
            }
            else if (n == u"verse") {
                if (a.hasAttribute("eID")) { close(); continue; }
                close();
                const auto id = (a.hasAttribute("osisID") ? a.value("osisID") : a.value("sID")).toString().split(' ').first().split('.');
                if (id.size() < 3) continue;
                b = bookIndex(id[0]); c = id[1].toInt(); v = id[2].toInt();
                container = !a.hasAttribute("sID");
                open();
            }
        } else if (x.isEndElement()) {
            if (n == u"note") --note;
            else if (n == u"q") { if (red == q && red > 0) { red = 0; buf += RedOff; } --q; }
            else if (n == u"verse" && container) close();
        } else if (x.isCharacters() && v && !note) buf += x.text();
    }
    close();
    return !x.hasError();
}

// USFM: one or more books, each starting with \\id.
static bool loadUsfm(const QByteArray &data, Translation &t)
{
    static const QStringList codes = QString("GEN EXO LEV NUM DEU JOS JDG RUT 1SA 2SA 1KI 2KI 1CH 2CH EZR NEH EST JOB PSA PRO ECC SNG ISA JER LAM EZK DAN HOS JOL AMO OBA JON MIC "
                                             "NAM HAB ZEP HAG ZEC MAL MAT MRK LUK JHN ACT ROM 1CO 2CO GAL EPH PHP COL 1TH 2TH 1TI 2TI TIT PHM HEB JAS 1PE 2PE 1JN 2JN 3JN JUD REV").split(' ');
    static const QSet<QString> body = {"p", "m", "q", "qr", "qc", "qm", "pi", "li", "nb", "b", "pc", "ph", "mi", "pmo", "pm", "pmc", "pmr", "cls", "tr", "c", "v"};
    static const QSet<QString> other = {"id", "ide", "h", "toc", "toca", "mt", "mte", "ms", "mr", "s", "sr", "r", "d", "sp", "sd", "rem", "sts", "usfm", "is", "ip", "ipi", "im", "imt", "imte",
                                        "io", "iot", "ie", "ib", "iq", "ili", "cl", "cp", "cd", "qa", "lit"};
    static const QSet<QString> note = {"f", "fe", "x", "rq", "fig", "ef", "ex"};
    static const QRegularExpression token("\\\\(\\+?[a-z]+)(\\d*)(\\*|[ \\t]?)|[^\\\\]+");
    static const QRegularExpression number("^\\s*(\\d+)[^\\s]*\\s*");
    const QString text = imp::decodeText(data);
    int b = -1, c = 0, v = 0;
    bool scripture = false, red = false;
    QString buf, inNote;
    auto close = [&] { if (v) put(t, b, c, v, red ? buf + RedOff : buf); v = 0; buf.clear(); };
    for (auto it = token.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const QString marker = m.captured(1).remove('+');
        const bool end = m.captured(3) == "*";
        if (!marker.isEmpty()) {
            if (note.contains(marker)) { inNote = end ? QString() : inNote.isEmpty() ? marker : inNote; continue; }
            if (body.contains(marker) || other.contains(marker)) inNote.clear();   // an unclosed note ends with its paragraph
            if (!inNote.isEmpty()) continue;
            if (marker == "wj") { red = !end; if (v) buf += end ? RedOff : RedOn; continue; }
            if (body.contains(marker)) { scripture = true; if (v) buf += ' '; }
            if (other.contains(marker)) scripture = false;
            if (marker != "id" && marker != "c" && marker != "v") continue;
            close();
            if (marker == "id") red = false;
            const auto next = it.hasNext() ? it.next() : QRegularExpressionMatch();
            const QString rest = next.captured(0);
            if (marker == "id") { b = int(codes.indexOf(rest.trimmed().left(3).toUpper())); c = 0; continue; }
            const auto num = number.match(rest);
            if (!num.hasMatch()) continue;
            if (marker == "c") { c = num.captured(1).toInt(); continue; }
            v = num.captured(1).toInt();
            if (red) buf += RedOn;
            buf += rest.mid(num.capturedLength());
        } else if (v && scripture && inNote.isEmpty()) {
            QString s = m.captured(0);
            if (it.hasNext() && it.peekNext().captured(3) == "*") s = s.section('|', 0, 0);   // \\w word|attributes\\w*
            buf += s;
        }
    }
    close();
    return true;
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
    else if (head.contains("\\id ")) ok = loadUsfm(data, t);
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
    if (t.abbreviation.isEmpty()) t.abbreviation = t.name.left(6).toUpper();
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
            if (const QString &s = t.books[r.book][c - 1][v - 1]; !s.isEmpty()) out << Verse{r.book, c, v, plain(s), s};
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

// the text in the style of the element, the words of Jesus red
static void setText(rv::data::Graphics::Element *e, const QString &marked, bool redLetters)
{
    QByteArray r = rtf::replaceText(QByteArray::fromStdString(e->text().rtf_data()), plain(marked));
    if (redLetters && marked.contains(RedOn)) {
        QTextDocument doc;
        rtf::setSlideMetrics(&doc);
        rtf::toDocument(r, &doc);
        QTextCharFormat red;
        red.setForeground(QColor("#E5383B"));
        QTextCursor c(&doc);
        int pos = 0, from = -1;
        for (const QChar ch : marked) {
            if (ch == RedOn) from = pos;
            else if (ch == RedOff) { if (from >= 0) { c.setPosition(from); c.setPosition(pos, QTextCursor::KeepAnchor); c.mergeCharFormat(red); } from = -1; }
            else ++pos;
        }
        r = rtf::fromDocument(&doc);
    }
    e->mutable_text()->set_rtf_data(r.toStdString());
}

rv::data::Presentation build(const QVector<const Translation *> &ts, const Ref &ref, const Options &o, const rv::data::Slide *theme)
{
    if (ts.isEmpty()) return pro::newPresentation({});
    const Translation &t = *ts.first();
    const Ref r = checked(t, ref);
    if (!r.valid()) return pro::newPresentation({});
    const QVector<Verse> vs = passage(t, r);
    QStringList abbr;
    for (const auto *x : ts) abbr << x->abbreviation;
    rv::data::Presentation p = pro::newPresentation(format(r) + " (" + abbr.join(", ") + ")");
    p.set_category("Bible");
    const int per = ts.size() > 1 ? 1 : qMax(1, o.versesPerSlide);   // several translations always break on a new verse
    for (int i = 0; i < vs.size(); i += per) {
        const int end = qMin(int(vs.size()), i + per);
        QStringList texts;   // one per translation
        for (const auto *x : ts) {
            QStringList parts;
            for (int k = i; k < end; ++k) {
                const QString s = x == &t ? vs[k].marked : passage(*x, {r.book, vs[k].chapter, vs[k].verse, vs[k].chapter, vs[k].verse}).value(0).marked;
                if (!s.isEmpty()) parts << (o.verseNumbers ? QString::number(vs[k].verse) + " " : QString()) + s;
            }
            texts << parts.join(' ');
        }
        Ref chunk{r.book, vs[i].chapter, vs[i].verse, vs[end - 1].chapter, vs[end - 1].verse};
        QString ref;
        if (o.reference == "verse") ref = format(chunk);
        else if (o.reference == "each" || (o.reference == "last" && end == vs.size())) ref = format(r);
        if (!ref.isEmpty() && o.translation) ref += " " + abbr.join(", ");
        int ci = pro::addTextSlide(p, QString());
        auto *base = pro::mutableSlideOf(p.mutable_cues(ci))->mutable_base_slide();
        if (theme) {
            const std::string id = base->uuid().string();
            *base = *theme;
            base->mutable_uuid()->set_string(id);
            QVector<rv::data::Graphics::Element *> boxes;
            rv::data::Graphics::Element *refBox = nullptr;
            for (auto &e : *base->mutable_elements()) {
                pro::newUuid(e.mutable_element()->mutable_uuid());
                if (!e.element().has_text()) continue;
                if (!refBox && QString::fromStdString(e.element().name()).contains("reference", Qt::CaseInsensitive)) refBox = e.mutable_element();
                else boxes << e.mutable_element();
            }
            if (boxes.isEmpty()) { *base->add_elements()->mutable_element() = textBox("Verse", {}, 0.05, 0.75, 72); boxes << base->mutable_elements(base->elements_size() - 1)->mutable_element(); }
            if (refBox) setText(refBox, ref, false);
            const int n = int(qMin(boxes.size(), texts.size()));
            for (int k = 0; k < boxes.size(); ++k) {
                QString s = k < n - 1 ? texts[k] : k == n - 1 ? texts.mid(k).join('\n') : QString();   // more translations than boxes share the last one
                if (k == n - 1 && !refBox && !ref.isEmpty()) s += "\n" + ref;
                setText(boxes[k], s, o.redLetters);
            }
            continue;
        }
        base->clear_elements();
        const double h = (ref.isEmpty() ? 0.9 : 0.75) / ts.size();
        for (int k = 0; k < texts.size(); ++k) {
            auto *e = base->add_elements()->mutable_element();
            *e = textBox(k ? "Verse " + ts[k]->abbreviation : QString("Verse"), "x", 0.05 + k * h, h, ts.size() > 1 ? 54 : 72);
            setText(e, texts[k], o.redLetters);
        }
        if (!ref.isEmpty()) *base->add_elements()->mutable_element() = textBox("Reference", ref, 0.84, 0.11, 44);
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
    QSettings s;
    m_current = s.value("bible/current", 0).toInt();
    // Bible slides used to follow the global transition: they start with it and go their own way from here
    if (!s.contains("bible/transition")) s.setValue("bible/transition", Transitions::instance()->slide());
    scan();
    connect(AppController::instance(), &AppController::librariesChanged, this, [this] { if (m_list.isEmpty()) scan(); });
}

QString Bibles::dir() const { return QDir(AppController::instance()->proRoot()).filePath("Bibles"); }

void Bibles::scan()
{
    m_list.clear();
    for (const QFileInfo &fi : QDir(dir()).entryInfoList({"*.xml", "*.osis", "*.json", "*.usfm", "*.sfm"}, QDir::Files, QDir::Name)) {
        Translation t;
        if (!load(fi.absoluteFilePath(), t)) continue;
        // translations are chosen by it, so no two are the same
        auto taken = [&](const QString &a) { return std::any_of(m_list.cbegin(), m_list.cend(), [&](const auto &x) { return x.abbreviation == a; }); };
        const QString base = t.abbreviation;
        for (int n = 2; taken(t.abbreviation); ++n) t.abbreviation = base + QString::number(n);
        m_list << t;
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

static bool isUsfm(const QString &f) { return f.endsWith(".usfm", Qt::CaseInsensitive) || f.endsWith(".sfm", Qt::CaseInsensitive); }

bool Bibles::install(const QString &name, const QByteArray &data)
{
    Translation t;
    if (!loadData(data, t)) return false;
    QDir().mkpath(dir());
    QSaveFile out(QDir(dir()).filePath(name)); // atomic: a failed copy keeps the installed translation
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) return false;
    scan();
    return true;
}

bool Bibles::importFile(const QString &fileOrUrl) { return importFiles({fileOrUrl}); }

bool Bibles::importFiles(const QVariantList &urls)
{
    bool ok = !urls.isEmpty();
    QByteArray usfm;
    QString usfmName;
    for (const auto &u : urls) {
        const QFileInfo fi(AppController::toLocalFile(u.toString()));
        if (fi.suffix().compare("zip", Qt::CaseInsensitive) == 0) {
            QByteArray books;
            bool any = false;
            bool good = false;
            const auto entries = zip::readFile(fi.filePath(), &good);
            for (const auto &e : entries) {
                if (isUsfm(e.name)) books += e.data + '\n';
                else if (e.name.endsWith(".xml", Qt::CaseInsensitive) || e.name.endsWith(".osis", Qt::CaseInsensitive) || e.name.endsWith(".json", Qt::CaseInsensitive)) any |= install(QFileInfo(e.name).fileName(), e.data);   // one or several translations
            }
            if (!books.isEmpty()) any |= install(fi.completeBaseName() + ".usfm", books);
            ok = good && any && ok;
            continue;
        }
        QFile in(fi.filePath());
        if (!in.open(QIODevice::ReadOnly)) { ok = false; continue; }
        if (isUsfm(fi.fileName()) && urls.size() > 1) { usfm += in.readAll() + '\n'; usfmName = fi.dir().dirName(); }
        else ok = install(fi.fileName(), in.readAll()) && ok;
    }
    return usfm.isEmpty() ? ok : install(usfmName + ".usfm", usfm) && ok;
}

bool Bibles::removeTranslation(int index)
{
    if (index < 0 || index >= m_list.size() || !pro::trash(m_list[index].file)) return false;
    scan();
    return true;
}

int Bibles::chapterCount(int b) const
{
    return m_list.isEmpty() || b < 0 || b >= BookCount ? 0 : int(m_list[m_current].books[b].size());
}

QString Bibles::normalize(const QString &ref) const { return format(parse(ref)); }

QVariantMap Bibles::transition() const { return Transitions::normalized(QSettings().value("bible/transition").toMap()); }

void Bibles::setTransition(const QVariantMap &t)
{
    QSettings().setValue("bible/transition", Transitions::normalized(t));
    const QString live = AppController::instance()->livePath();
    for (const QString &f : previewFiles()) {   // the slides on show follow at once
        if (f != m_preview && f != live) continue;
        Transitions::instance()->setPresentationTransition(f, transition());
        DocStore::instance()->save(f);
    }
    emit transitionChanged();
}

QVariantMap Bibles::savedOptions() const
{
    QVariantMap m = QSettings().value("bible/options").toMap();
    if (m.contains("theme")) m["theme"] = Themes::followed("bible/theme", m["theme"].toString());
    return m;
}

QStringList Bibles::previewFiles() const { return {QDir(dir()).filePath(".preview.pro"), QDir(dir()).filePath(".preview2.pro")}; }

rv::data::Presentation Bibles::make(int index, const Ref &r, const QVariantMap &m, int *versesPerSlide) const
{
    const Options o = options(m);
    const QVariantMap saved = savedOptions();
    QVector<const Translation *> ts{&m_list[index]};
    for (const QString &a : saved.value("secondary").toStringList())
        for (const auto &t : m_list) if (t.abbreviation == a && !ts.contains(&t)) { ts << &t; break; }
    if (versesPerSlide) *versesPerSlide = ts.size() > 1 ? 1 : qMax(1, o.versesPerSlide);   // as build() does
    const QString theme = saved.value("theme").toString();
    const auto *s = theme.isEmpty() ? nullptr : DocStore::instance()->slide(theme.section('#', 0, -2), theme.section('#', -1).toInt());
    rv::data::Presentation p = build(ts, r, o, s ? &s->base_slide() : nullptr);
    Transitions::fromMap(transition(), p.mutable_transition());   // so it wins over the global one, also once saved to a library
    return p;
}

Options Bibles::options(const QVariantMap &m) const
{
    QVariantMap merged = savedOptions();
    for (auto it = m.begin(); it != m.end(); ++it) merged[it.key()] = it.value();
    if (!m.isEmpty()) { QSettings().setValue("bible/options", merged); savedOptions(); }
    Options o;
    o.versesPerSlide = merged.value("versesPerSlide", 1).toInt();
    o.verseNumbers = merged.value("verseNumbers", true).toBool();
    o.reference = merged.value("reference", "each").toString();
    o.translation = merged.value("translation", true).toBool();
    o.redLetters = merged.value("redLetters", true).toBool();
    return o;
}

// The new slides take the ids of the old ones, so the slide on air is the one with its first verse. was, now: verses per slide.
static void keepSlides(rv::data::Presentation &p, const QString &path, int was = 1, int now = 1)
{
    const auto *old = DocStore::instance()->get(path);
    auto *app = AppController::instance();
    QSet<int> done;
    auto keep = [&](int i) {
        const int to = i * was / now;
        if (!old || i < 0 || i >= old->cues_size() || to >= p.cues_size() || done.contains(to)) return;
        *p.mutable_cues(to)->mutable_uuid() = old->cues(i).uuid();
        done << to;
    };
    if (app->livePath() == path) keep(app->liveCue());
    for (int i = 0; old && i < old->cues_size(); ++i) keep(i);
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
    const QStringList files = previewFiles();
    const bool again = format(r) == m_reference && files.contains(m_preview);
    if (!again) m_preview = AppController::instance()->livePath() == files[0] ? files[1] : files[0];
    m_ref = r;
    m_reference = format(r);
    QDir().mkpath(dir());
    const int was = m_per;
    rv::data::Presentation p = make(m_current, r, opts, &m_per);
    if (again) keepSlides(p, m_preview, was, m_per);
    store(m_preview, p);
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
                const QString txt = plain(t.books[b][c][v]);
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
    if (!Notifications::instance()->created(dst, pro::savePresentation(dst, copy))) return {};
    app->refreshLibrary();
    return dst;
}

bool Bibles::saveToPlaylist()
{
    auto *app = AppController::instance();
    if (app->currentPlaylist().isEmpty()) return false;
    const QString path = saveAsPresentation();
    if (path.isEmpty()) return false;
    int at = app->selectedItem() >= 0 ? app->selectedItem() + 1 : -1;
    const QVariantList items = app->playlistItems();
    while (at >= 0 && at < items.size() && m_saved.contains(items[at].toMap()["path"].toString())) ++at;   // after those saved before, in the order of reading
    app->addToPlaylist(path, at);
    m_saved << path;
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
    rv::data::Presentation np = make(ti, n, {});
    *np.mutable_uuid() = p->uuid();
    if (target != m_preview) { if (p->has_transition()) *np.mutable_transition() = p->transition(); else np.clear_transition(); }
    keepSlides(np, target);
    store(target, np);
    if (target == m_preview) { m_ref = n; m_reference = format(n); emit previewChanged(); }
    return true;
}
