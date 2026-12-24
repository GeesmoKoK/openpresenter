#include "rtf.h"
#include <algorithm>
#include <QAbstractTextDocumentLayout>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QImage>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>
#include <QColor>
#include <QPen>
#include <QSet>
#include <QMap>

namespace {

// Texts are laid out at 72 dpi, and Qt multiplies the letter spacing by the whole number document dpi / screen dpi: 0 with a
// screen of 96, so no spacing at all. With 72 for the screen too, as on macOS, it stays. Sizes of the interface are pixels.
// Programs started by this one get the variable as it was.
QByteArray s_dpiBefore;
bool s_dpiWasSet = false;
[[maybe_unused]] const bool s_dpi = [] {
    s_dpiWasSet = qEnvironmentVariableIsSet("QT_FONT_DPI");
    s_dpiBefore = qgetenv("QT_FONT_DPI");
    return qputenv("QT_FONT_DPI", "72");
}();
void restoreDpi()   // the screens exist by now and Qt has read it
{
    if (s_dpiWasSet) qputenv("QT_FONT_DPI", s_dpiBefore);
    else qunsetenv("QT_FONT_DPI");
}
Q_COREAPP_STARTUP_FUNCTION(restoreDpi)

// Windows-1252 0x80..0x9F; everything else is Latin-1.
const char16_t kCp1252[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                              0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
                              0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                              0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
QChar cp1252(int b) { return (b >= 0x80 && b < 0xA0) ? QChar(kCp1252[b - 0x80]) : QChar(b); }

struct FontInfo {
    QString ps;     // name as written in the RTF (often PostScript, e.g. "Arial-BoldMT")
    QString family; // resolved family
    bool bold = false, italic = false;
};

FontInfo resolveFont(QString ps)
{
    FontInfo f;
    f.ps = ps.trimmed();
    QString name = f.ps, style;
    if (int dash = name.indexOf('-'); dash > 0) { style = name.mid(dash + 1); name = name.left(dash); }
    for (const char *suf : {"PSMT", "MT", "PS"})
        if (name.endsWith(suf) && name.size() > int(strlen(suf)) + 2) name.chop(strlen(suf));
    style.remove("MT");
    f.bold = style.contains("Bold") || style.contains("Black") || style.contains("Heavy");
    f.italic = style.contains("Italic") || style.contains("Oblique");
    static const QStringList fams = QFontDatabase::families();
    auto has = [](const QString &n) { return fams.contains(n, Qt::CaseInsensitive); };
    if (has(name)) { f.family = name; return f; }
    QString spaced; // "TimesNewRoman" -> "Times New Roman"
    for (int i = 0; i < name.size(); ++i) {
        if (i && name[i].isUpper() && name[i - 1].isLower()) spaced += ' ';
        spaced += name[i];
    }
    f.family = spaced.isEmpty() ? f.ps : spaced;
    return f;
}

// Underline words of the RTF standard and their look (rtf::UnderlineLook).
const struct { const char *word; int look; } kUnderlines[] = {
    {"ul", 1}, {"uld", 1 | 1 << 4}, {"uldash", 1 | 2 << 4}, {"uldashd", 1 | 3 << 4}, {"uldashdd", 1 | 4 << 4},
    {"ulth", 2}, {"ulthd", 2 | 1 << 4}, {"ulthdash", 2 | 2 << 4}, {"ulthdashd", 2 | 3 << 4}, {"ulthdashdd", 2 | 4 << 4},
    {"uldb", 3}, {"ulw", 1 | 1 << 8}, {"ulwave", 1}};
int underlineWord(const QByteArray &w)
{
    for (const auto &u : kUnderlines) if (w == u.word) return u.look;
    return 0;
}
// Cocoa's ulstyle / strikestyle numbers: 1 single, 2 thick, 9 double, pattern << 8, 0x8000 by word.
int fromNsUnderline(int n)
{
    const int style = (n & 9) == 9 ? 3 : (n & 2) ? 2 : (n & 1) ? 1 : 0;
    return style ? style | std::min(n >> 8 & 7, 4) << 4 | (n & 0x8000 ? 1 << 8 : 0) : 0;
}
int toNsUnderline(int look) { return ((look & 15) == 3 ? 9 : look & 15) | (look >> 4 & 15) << 8 | (look >> 8 & 1) << 15; }

struct State {
    int font = 0, fg = -1, bg = -1, uc = 1;
    double size = 12;
    bool bold = false, italic = false;
    int underline = 0, strike = 0;     // rtf::UnderlineLook
    int ulColor = 0, strikeColor = 0;
    int caps = 0, script = 0;          // Capitalization; 1 super, -1 sub
    double rise = 0;                   // up / dn, slide units
    double strokeWidth = 0; int strokeColor = -1;
    double kern = 0;
    Qt::Alignment align = Qt::AlignLeft;
    double sb = 0, sa = 0, li = 0, ri = 0, fi = 0, sl = 0, lead = 0, lineMin = 0, lineMax = 0, tabEvery = 0;
    bool slMult = false;
    QList<QTextOption::Tab> tabs;
    QTextOption::TabType tabType = QTextOption::LeftTab;
    QString mark;
    enum Dest { Text, ListText, Skip, ExpColorTbl, FontTbl, ColorTbl } dest = Text;
};

class Parser {
public:
    Parser(const QByteArray &s, QTextDocument *d) : src(s), doc(d), cur(d) {}
    void run();

private:
    const QByteArray &src;
    QTextDocument *doc;
    QTextCursor cur;
    int pos = 0;
    QVector<State> stack;
    State st;
    QMap<int, FontInfo> fonts;
    QVector<QColor> colors;
    int fontTblIndex = 0;
    QString fontName, listMark;
    QColor pendingColor = QColor(0, 0, 0);
    bool colorHasValue = false;
    bool cocoa = false;
    bool sized = false;   // some \fs was read
    int expIndex = 0, expComps = 0, expLast = 0;
    int skipChars = 0;
    QString pending;

    void flush();
    void emitChar(QChar c);
    void control(const QByteArray &word, bool hasParam, int param);
    QTextCharFormat charFormat() const;
    QTextBlockFormat blockFormat() const;
    QColor color(int i, QColor def) const { return (i > 0 && i < colors.size() && colors[i].isValid()) ? colors[i] : def; }
};

QTextCharFormat Parser::charFormat() const
{
    QTextCharFormat f;
    FontInfo fi = fonts.value(st.font);
    if (!fi.family.isEmpty()) f.setFontFamilies(QStringList{fi.family});
    if (!fi.ps.isEmpty()) f.setProperty(rtf::PsFontName, fi.ps);
    f.setFontPointSize(st.size);
    f.setFontWeight(st.bold || fi.bold ? QFont::Bold : QFont::Normal);
    f.setFontItalic(st.italic || fi.italic);
    f.setFontUnderline(st.underline);
    if (st.underline > 1) f.setProperty(rtf::UnderlineLook, st.underline);
    if (const QColor c = color(st.ulColor, QColor()); c.isValid()) f.setUnderlineColor(c);
    f.setFontStrikeOut(st.strike);
    if (st.strike > 1) f.setProperty(rtf::StrikeLook, st.strike);
    if (const QColor c = color(st.strikeColor, QColor()); c.isValid()) f.setProperty(rtf::StrikeColor, c);
    if (st.caps) { f.setProperty(rtf::Caps, st.caps); f.setFontCapitalization(st.caps == 1 ? QFont::AllUppercase : QFont::SmallCaps); }
    if (st.script) f.setVerticalAlignment(st.script > 0 ? QTextCharFormat::AlignSuperScript : QTextCharFormat::AlignSubScript);
    else if (st.rise && st.size > 0) f.setBaselineOffset(100 * st.rise / st.size);
    if (st.kern) { f.setFontLetterSpacingType(QFont::AbsoluteSpacing); f.setFontLetterSpacing(st.kern); }
    f.setForeground(color(st.fg, Qt::black));
    if (st.bg > 0) f.setBackground(color(st.bg, Qt::transparent));
    if (st.strokeWidth != 0) {
        // \strokewidth is 20 x % of font size (Cocoa twips; ProPresenter's stroke_width 5 is written as 100).
        QPen pen(color(st.strokeColor, Qt::black), std::abs(st.strokeWidth) / 2000.0 * st.size);
        pen.setJoinStyle(Qt::RoundJoin);
        f.setTextOutline(pen);
        if (st.strokeWidth > 0 && cocoa) f.setForeground(Qt::transparent); // positive = hollow in Cocoa; ProPresenter for Windows still fills
    }
    return f;
}

QTextBlockFormat Parser::blockFormat() const
{
    QTextBlockFormat b;
    b.setAlignment(st.align);
    b.setTopMargin(st.sb);
    b.setBottomMargin(st.sa);
    b.setLeftMargin(st.li);
    b.setRightMargin(st.ri);
    b.setTextIndent(st.fi);
    if (st.slMult) { if (st.sl > 0) b.setLineHeight(st.sl / 240 * 100, QTextBlockFormat::ProportionalHeight); }
    else if (st.sl > 20) b.setProperty(rtf::LineMin, st.sl / 20);   // the Windows app writes sl20 slmult0 for "normal"
    else if (st.sl < 0) { b.setProperty(rtf::LineMin, -st.sl / 20); b.setProperty(rtf::LineMax, -st.sl / 20); }
    if (st.lead) b.setProperty(rtf::LineLead, st.lead);
    if (st.lineMin > 0) b.setProperty(rtf::LineMin, st.lineMin);
    if (st.lineMax > 0) b.setProperty(rtf::LineMax, st.lineMax);
    if (st.tabEvery > 0) b.setProperty(rtf::TabInterval, st.tabEvery);
    if (!st.tabs.isEmpty()) b.setTabPositions(st.tabs);
    if (!st.mark.isEmpty()) b.setProperty(rtf::ListMark, st.mark);
    return b;
}

void Parser::flush()
{
    if (pending.isEmpty()) return;
    cur.setBlockFormat(blockFormat());
    cur.insertText(pending, charFormat());
    pending.clear();
}

void Parser::emitChar(QChar c)
{
    if (skipChars > 0) { --skipChars; return; }
    switch (st.dest) {
    case State::Text: pending += c; break;
    case State::FontTbl:
        if (c == ';') { fonts[fontTblIndex] = resolveFont(fontName); fontName.clear(); }
        else fontName += c;
        break;
    case State::ColorTbl:
        if (c == ';') { colors.append(colorHasValue ? pendingColor : QColor()); pendingColor = QColor(0, 0, 0); colorHasValue = false; }
        break;
    case State::ExpColorTbl: // 4th component = alpha; same indices as colortbl
        if (c == ';') {
            if (expComps == 4 && expIndex < colors.size() && colors[expIndex].isValid()) colors[expIndex].setAlphaF(qBound(0, expLast, 100000) / 100000.f);
            ++expIndex; expComps = 0;
        }
        break;
    case State::ListText: listMark += c; break;
    case State::Skip: break;
    }
}

void Parser::control(const QByteArray &w, bool hasParam, int p)
{
    auto on = [&] { return !hasParam || p != 0; };
    if (st.dest == State::ColorTbl) {
        if (w == "red") { pendingColor.setRed(p); colorHasValue = true; }
        else if (w == "green") { pendingColor.setGreen(p); colorHasValue = true; }
        else if (w == "blue") { pendingColor.setBlue(p); colorHasValue = true; }
        return;
    }
    if (st.dest == State::FontTbl) {
        if (w == "f") fontTblIndex = p;
        return;
    }
    if (st.dest == State::ExpColorTbl) { if (w == "c") { ++expComps; expLast = p; } return; }
    if (st.dest == State::Skip) { if (w == "expandedcolortbl") { st.dest = State::ExpColorTbl; expIndex = expComps = 0; } return; }

    if (st.dest == State::ListText) {
        if (w == "u") { listMark += QChar(char16_t(p < 0 ? p + 65536 : p)); skipChars = st.uc; }
        else if (w == "uc") st.uc = p;
        return;
    }
    if (w == "listtext") { flush(); st.dest = State::ListText; listMark.clear(); return; }
    if (w == "fonttbl") { st.dest = State::FontTbl; return; }
    if (w == "colortbl") { st.dest = State::ColorTbl; return; }
    static const QSet<QByteArray> skipDest = {"stylesheet", "info", "pict", "header", "footer", "listtable",
                                              "listoverridetable", "expandedcolortbl", "themedata", "generator"};
    if (skipDest.contains(w)) { st.dest = State::Skip; return; }

    if (w == "par" || w == "sect") { flush(); cur.setBlockFormat(blockFormat()); cur.insertBlock(blockFormat(), charFormat()); }
    else if (w == "line") pending += QChar::LineSeparator;
    else if (w == "tab") pending += '\t';
    else if (w == "u") { pending += QChar(char16_t(p < 0 ? p + 65536 : p)); skipChars = st.uc; }
    else if (w == "uc") st.uc = p;
    else {
        flush();
        if (w == "pard") { st.align = Qt::AlignLeft; st.sb = st.sa = st.li = st.ri = st.fi = st.sl = st.lead = st.lineMin = st.lineMax = st.tabEvery = 0; st.slMult = false; st.tabs.clear(); st.mark.clear(); }
        else if (w == "plain") {   // resets character properties only
            st.font = st.underline = st.strike = st.ulColor = st.strikeColor = st.caps = st.script = 0;
            st.fg = st.bg = st.strokeColor = -1;
            st.size = 12;
            st.bold = st.italic = false;
            st.rise = st.strokeWidth = st.kern = 0;
        }
        else if (w == "ql") st.align = Qt::AlignLeft;
        else if (w == "qc") st.align = Qt::AlignHCenter;
        else if (w == "qr") st.align = Qt::AlignRight;
        else if (w == "qj") st.align = Qt::AlignJustify;
        else if (w == "f") st.font = p;
        else if (w == "fs") { st.size = p / 2.0; sized = true; }
        else if (w == "b") st.bold = on();
        else if (w == "i") st.italic = on();
        else if (const int look = underlineWord(w)) st.underline = on() ? look : 0;
        else if (w == "ulnone") st.underline = 0;
        else if (w == "ulstyle") st.underline = fromNsUnderline(p);
        else if (w == "ulc") st.ulColor = p;
        else if (w == "strike") st.strike = on();
        else if (w == "striked") st.strike = on() ? 3 : 0;
        else if (w == "strikestyle") st.strike = fromNsUnderline(p);
        else if (w == "strikec") st.strikeColor = p;
        else if (w == "caps") st.caps = on() ? 1 : 0;
        else if (w == "scaps") st.caps = on() ? 2 : 0;
        else if (w == "super") st.script = on();
        else if (w == "sub") st.script = -int(on());
        else if (w == "nosupersub") { st.script = 0; st.rise = 0; }
        else if (w == "up") st.rise = p / 2.0;
        else if (w == "dn") st.rise = -p / 2.0;
        else if (w == "cf") st.fg = p;
        else if (w == "cb" || w == "highlight") st.bg = p;
        else if (w == "cocoartf") cocoa = true;
        else if (w == "strokewidth") st.strokeWidth = p;
        else if (w == "strokec") st.strokeColor = p;
        else if (w == "expnd") st.kern = p / 4.0;
        else if (w == "expndtw") st.kern = p / 20.0;
        else if (w == "sb") st.sb = p / 20.0;
        else if (w == "sa") st.sa = p / 20.0;
        else if (w == "li") st.li = p / 20.0;
        else if (w == "ri") st.ri = p / 20.0;
        else if (w == "fi") st.fi = p / 20.0;
        else if (w == "sl") st.sl = p;
        else if (w == "slmult") st.slMult = p == 1;
        else if (w == "slleading") st.lead = p / 20.0;
        else if (w == "slminimum") st.lineMin = p / 20.0;
        else if (w == "slmaximum") st.lineMax = p / 20.0;
        else if (w == "pardeftab" || w == "deftab") st.tabEvery = p / 20.0;
        else if (w == "tqc") st.tabType = QTextOption::CenterTab;
        else if (w == "tqr") st.tabType = QTextOption::RightTab;
        else if (w == "tx") { if (st.tabs.size() < 100) st.tabs << QTextOption::Tab(p / 20.0, st.tabType); st.tabType = QTextOption::LeftTab; }
        else if (w == "ls" && p == 0) st.mark.clear();
    }
}

void Parser::run()
{
    doc->clear();
    cur = QTextCursor(doc);
    const int n = src.size();
    while (pos < n) {
        char c = src[pos];
        if (c == '{') { flush(); stack.push_back(st); ++pos; continue; }
        if (c == '}') {
            flush();
            if (st.dest == State::FontTbl && !fontName.trimmed().isEmpty()) { fonts[fontTblIndex] = resolveFont(fontName); fontName.clear(); }
            const bool mark = st.dest == State::ListText;
            if (stack.size() == 1 && st.dest == State::Text && sized && doc->isEmpty()) { cur.setBlockFormat(blockFormat()); cur.setBlockCharFormat(charFormat()); }
            if (!stack.isEmpty()) st = stack.takeLast();
            if (mark) st.mark = listMark.trimmed().left(32);
            ++pos; continue;
        }
        if (c == '\r' || c == '\n') { ++pos; continue; }
        if (c != '\\') { emitChar(cp1252(uchar(c))); ++pos; continue; }
        ++pos;
        if (pos >= n) break;
        char d = src[pos];
        if (isalpha(uchar(d))) {
            int s = pos;
            while (pos < n && isalpha(uchar(src[pos]))) ++pos;
            QByteArray word = src.mid(s, pos - s);
            bool hasParam = false; int param = 0, sign = 1;
            if (pos < n && src[pos] == '-') { sign = -1; ++pos; }
            int ps = pos;
            while (pos < n && isdigit(uchar(src[pos]))) ++pos;
            if (pos > ps) { hasParam = true; param = sign * src.mid(ps, pos - ps).toInt(); }
            if (pos < n && src[pos] == ' ') ++pos;
            control(word, hasParam, param);
            continue;
        }
        ++pos;
        switch (d) {
        case '\\': case '{': case '}': emitChar(QChar(d)); break;
        case '~': emitChar(QChar(0xA0)); break;
        case '_': emitChar(QChar(0x2011)); break;
        case '-': break;
        case '*': if (st.dest == State::Text) { flush(); st.dest = State::Skip; } break;
        case '\n': case '\r': control("par", false, 0); break;
        case '\'': {
            int b = src.mid(pos, 2).toInt(nullptr, 16);
            pos += 2;
            emitChar(cp1252(b));
            break;
        }
        default: break;
        }
    }
    flush();
}

QString escapeRtf(const QString &s)
{
    QString out;
    for (QChar c : s) {
        ushort u = c.unicode();
        if (c == '\\' || c == '{' || c == '}') { out += '\\'; out += c; }
        else if (c == QChar::LineSeparator) out += "\\line ";
        else if (c == '\t') out += "\\tab ";
        else if (u < 0x80) out += c;
        else out += QStringLiteral("\\uc0\\u%1 ").arg(short(u));
    }
    return out;
}

} // namespace

namespace rtf {

void setSlideMetrics(QTextDocument *doc)
{
    // 2835 dots/m == 72 dpi, so point sizes equal slide units
    static QImage dev = [] { QImage i(1, 1, QImage::Format_ARGB32); i.setDotsPerMeterX(2835); i.setDotsPerMeterY(2835); return i; }();
    doc->documentLayout()->setPaintDevice(&dev);
}

void toDocument(const QByteArray &src, QTextDocument *doc)
{
    setSlideMetrics(doc);
    if (!src.startsWith("{\\rtf")) { doc->setPlainText(QString::fromUtf8(src)); return; }
    Parser(src, doc).run();
}

QString toPlainText(const QByteArray &src)
{
    QTextDocument d;
    toDocument(src, &d);
    return d.toPlainText();
}

QByteArray fromDocument(const QTextDocument *doc)
{
    QStringList fontNames;
    QVector<QColor> colorList;
    auto fontIdx = [&](const QTextCharFormat &f) {
        QString ps = f.property(PsFontName).toString();
        QString fam = f.fontFamilies().toStringList().value(0, "Helvetica");
        // keep the original PostScript name only while the family was not changed
        QString name = (!ps.isEmpty() && resolveFont(ps).family.compare(fam, Qt::CaseInsensitive) == 0) ? ps : fam;
        int i = fontNames.indexOf(name);
        if (i < 0) { fontNames << name; i = fontNames.size() - 1; }
        return i;
    };
    auto colorIdx = [&](const QColor &c) {
        int i = colorList.indexOf(c);
        if (i < 0) { colorList << c; i = colorList.size() - 1; }
        return i + 1;
    };

    QString body;
    bool kernUsed = false, hlUsed = false, strokeUsed = false, ulcUsed = false, strikecUsed = false, smallUsed = false, scriptUsed = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat bf = b.blockFormat();
        Qt::Alignment a = bf.alignment();
        body += "\\pard\\pardirnatural";
        body += (a & Qt::AlignHCenter) ? "\\qc" : (a & Qt::AlignRight) ? "\\qr" : (a & Qt::AlignJustify) ? "\\qj" : "\\ql";
        if (bf.topMargin()) body += QString("\\sb%1").arg(qRound(bf.topMargin() * 20));
        if (bf.bottomMargin()) body += QString("\\sa%1").arg(qRound(bf.bottomMargin() * 20));
        if (bf.leftMargin()) body += QString("\\li%1").arg(qRound(bf.leftMargin() * 20));
        if (bf.rightMargin()) body += QString("\\ri%1").arg(qRound(bf.rightMargin() * 20));
        if (bf.textIndent()) body += QString("\\fi%1").arg(qRound(bf.textIndent() * 20));
        if (bf.lineHeightType() == QTextBlockFormat::ProportionalHeight && bf.lineHeight() != 100)
            body += QString("\\sl%1\\slmult1").arg(qRound(bf.lineHeight() / 100 * 240));
        for (auto [prop, word] : {std::pair{LineLead, "slleading"}, {LineMin, "slminimum"}, {LineMax, "slmaximum"}, {TabInterval, "pardeftab"}})
            if (bf.hasProperty(prop)) body += QString("\\%1%2").arg(word).arg(qRound(bf.doubleProperty(prop) * 20));
        for (const auto &t : bf.tabPositions())
            body += QString(t.type == QTextOption::CenterTab ? "\\tqc" : t.type == QTextOption::RightTab ? "\\tqr" : "") + QString("\\tx%1").arg(qRound(t.position * 20));
        body += "\\partightenfactor0\n";
        if (bf.hasProperty(ListMark)) body += "\\ls1\\ilvl0{\\listtext\t" + escapeRtf(bf.stringProperty(ListMark)) + "\t}";
        QVector<std::pair<QTextCharFormat, QString>> runs;
        for (auto it = b.begin(); !it.atEnd(); ++it) runs.push_back({it.fragment().charFormat(), it.fragment().text()});
        if (doc->isEmpty() && b.charFormat().fontPointSize() > 0) runs.push_back({b.charFormat(), {}}); // no text: keep the style to type in
        for (const auto &[f, text] : runs) {
            const int font = fontIdx(f);
            const QString ps = fontNames[font] == f.property(PsFontName).toString() ? fontNames[font] : QString();   // says bold or italic only if it is written
            body += QString("\\f%1\\fs%2").arg(font).arg(qRound(f.fontPointSize() * 2));
            body += (f.fontWeight() >= QFont::Bold && !ps.contains("Bold")) ? "\\b" : "\\b0";
            body += (f.fontItalic() && !ps.contains("Italic")) ? "\\i" : "\\i0";
            const int ul = f.fontUnderline() ? std::max(1, f.intProperty(UnderlineLook)) : 0;
            const int strike = f.fontStrikeOut() ? std::max(1, f.intProperty(StrikeLook)) : 0;
            QString ulWord = "ulnone";
            if (ul) ulWord = "ul";
            for (const auto &u : kUnderlines) if (u.look == ul) { ulWord = u.word; break; }
            body += '\\' + ulWord;
            if (ul > 1) body += QString("\\ulstyle%1").arg(toNsUnderline(ul));
            body += strike ? "\\strike" : "\\strike0";
            if (strike > 1) body += QString("\\strikestyle%1").arg(toNsUnderline(strike));
            body += f.fontCapitalization() == QFont::AllUppercase ? "\\caps" : "\\caps0";
            // these persist across runs, so reset them once they were used
            const QColor ulc = f.underlineColor(), strikec = f.colorProperty(StrikeColor);
            if (ulc.isValid() || ulcUsed) body += QString("\\ulc%1").arg(ulc.isValid() ? colorIdx(ulc) : 0);
            ulcUsed |= ulc.isValid();
            if (strikec.isValid() || strikecUsed) body += QString("\\strikec%1").arg(strikec.isValid() ? colorIdx(strikec) : 0);
            strikecUsed |= strikec.isValid();
            const bool small = f.intProperty(Caps) == 2;
            if (small || smallUsed) body += small ? "\\scaps" : "\\scaps0";
            smallUsed |= small;
            const bool super = f.verticalAlignment() == QTextCharFormat::AlignSuperScript, subs = f.verticalAlignment() == QTextCharFormat::AlignSubScript;
            const int rise = super || subs ? 0 : qRound(f.baselineOffset() / 100 * f.fontPointSize() * 2);
            if (super || subs || rise || scriptUsed) body += "\\nosupersub";
            scriptUsed |= super || subs || rise;
            if (super) body += "\\super";
            if (subs) body += "\\sub";
            if (rise) body += QString(rise > 0 ? "\\up%1" : "\\dn%1").arg(std::abs(rise));
            const double kern = f.fontLetterSpacingType() == QFont::AbsoluteSpacing ? f.fontLetterSpacing() : 0;
            if (kern != 0 || kernUsed) body += QString("\\expndtw%1").arg(qRound(kern * 20));
            kernUsed |= kern != 0;
            const bool hl = f.background().style() != Qt::NoBrush && f.background().color().alpha();
            if (hl || hlUsed) body += QString("\\cb%1").arg(hl ? colorIdx(f.background().color()) : 0);
            hlUsed |= hl;
            QColor fg = f.foreground().color();
            body += QString("\\cf%1").arg(colorIdx(fg));
            const bool stroke = f.textOutline().style() != Qt::NoPen && f.fontPointSize() > 0;
            if (!stroke && strokeUsed) body += "\\strokewidth0";
            strokeUsed |= stroke;
            if (stroke) {
                int pct = qRound(f.textOutline().widthF() / f.fontPointSize() * 2000);
                body += QString("\\strokewidth%1\\strokec%2").arg(fg.alpha() ? -pct : pct).arg(colorIdx(f.textOutline().color()));
            }
            body += ' ' + escapeRtf(text);
        }
        if (b.next().isValid()) body += "\\\n";
    }

    QString out = "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2865\n\\cocoatextscaling0\\cocoaplatform0{\\fonttbl";
    for (int i = 0; i < fontNames.size(); ++i) out += QString("\\f%1\\fnil\\fcharset0 %2;").arg(i).arg(fontNames[i]);
    out += "}\n{\\colortbl;";
    for (const QColor &c : colorList) out += QString("\\red%1\\green%2\\blue%3;").arg(c.red()).arg(c.green()).arg(c.blue());
    out += "}\n{\\*\\expandedcolortbl;";
    for (const QColor &c : colorList)
        out += c.alpha() == 255 ? QString(";") : QString("\\csgenericrgb\\c%1\\c%2\\c%3\\c%4;").arg(qRound(c.redF() * 100000)).arg(qRound(c.greenF() * 100000)).arg(qRound(c.blueF() * 100000)).arg(qRound(c.alphaF() * 100000));
    out += "}\n" + body + "}";
    return out.toLatin1();
}

QByteArray replaceText(const QByteArray &src, const QString &text)
{
    QTextDocument d;
    toDocument(src, &d);
    QTextCursor c(&d);
    c.movePosition(QTextCursor::End); // style of the last run: real lyrics follow tiny stray runs in PP files
    QTextCharFormat f = c.charFormat();
    QTextBlockFormat b = c.blockFormat();
    d.clear();
    QTextCursor w(&d);
    w.setBlockFormat(b);
    if (text.isEmpty()) w.setBlockCharFormat(f);
    const QStringList paras = text.split('\n');
    for (int i = 0; i < paras.size(); ++i) {
        if (i) w.insertBlock(b, f);
        w.insertText(paras[i], f);
    }
    return fromDocument(&d);
}

using Attr = rv::data::Graphics::Text::Attributes;

// Merges what fn sets into the characters [from, to). Ranges come from files, so they are clamped here.
template <class F> static void formatRange(QTextDocument *doc, int from, int to, F fn)
{
    const int last = doc->characterCount() - 1;
    from = std::clamp(from, 0, last);
    to = std::clamp(to, from, last);
    if (from == to) return;
    QTextCharFormat f;
    fn(f);
    QTextCursor c(doc);
    c.setPosition(from);
    c.setPosition(to, QTextCursor::KeepAnchor);
    c.mergeCharFormat(f);
}

void load(const rv::data::Graphics::Text &t, QTextDocument *doc)
{
    toDocument(QByteArray::fromStdString(t.rtf_data()), doc);
    const auto &a = t.attributes();
    auto caps = [&](int from, int to, int k) {
        if (doc->isEmpty()) {   // for what will be typed
            QTextCharFormat f;
            f.setProperty(Caps, std::clamp(k, 0, 4));
            f.setFontCapitalization(k == 1 ? QFont::AllUppercase : k == 2 ? QFont::SmallCaps : QFont::MixedCase);
            QTextCursor(doc).mergeBlockCharFormat(f);
            return;
        }
        formatRange(doc, from, to, [k = std::clamp(k, 0, 4)](QTextCharFormat &f) {
            f.setProperty(Caps, k);
            f.setFontCapitalization(k == 1 ? QFont::AllUppercase : k == 2 ? QFont::SmallCaps : QFont::MixedCase);
        });
    };
    if (a.capitalization()) caps(0, INT_MAX, a.capitalization());
    int id = 0;
    for (const auto &c : a.custom_attributes()) {
        const int from = c.range().start(), to = c.range().end();
        if (c.has_capitalization()) caps(from, to, c.capitalization());
        else if (c.has_chord())
            formatRange(doc, from, std::max(to, from < INT_MAX ? from + 1 : from), [&](QTextCharFormat &f) {
                f.setProperty(Chord, QString::fromStdString(c.chord()));
                f.setProperty(ChordId, ++id);
            });
    }
    // line metrics that a tool stored only in the attributes
    const auto &p = a.paragraph_style();
    bool inRtf = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (int prop : {LineLead, LineMin, LineMax}) inRtf |= b.blockFormat().hasProperty(prop);
    if (!inRtf && (p.line_spacing() || p.minimum_line_height() > 0 || p.maximum_line_height() > 0)) {
        QTextBlockFormat f;
        if (p.line_spacing()) f.setProperty(LineLead, p.line_spacing());
        if (p.minimum_line_height() > 0) f.setProperty(LineMin, p.minimum_line_height());
        if (p.maximum_line_height() > 0) f.setProperty(LineMax, p.maximum_line_height());
        QTextCursor c(doc);
        c.select(QTextCursor::Document);
        c.mergeBlockFormat(f);
    }
}

void store(const QTextDocument *doc, rv::data::Graphics::Text *t)
{
    t->set_rtf_data(fromDocument(doc).toStdString());
    // rebuild what load() spread over the characters
    struct Run { int from, to, caps; QString chord; int id; };
    QVector<Run> runs;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            const QTextCharFormat cf = f.charFormat();
            runs.push_back({f.position(), f.position() + f.length(), cf.intProperty(Caps), cf.stringProperty(Chord), cf.intProperty(ChordId)});
        }
    bool sameCaps = true;
    for (const auto &r : runs) sameCaps &= r.caps == runs.first().caps;
    const int length = doc->characterCount() - 1;
    auto *a = t->mutable_attributes();
    auto *list = a->mutable_custom_attributes();
    for (int i = list->size() - 1; i >= 0; --i) {
        auto &c = *list->Mutable(i);
        if (c.range().end() > length) c.mutable_range()->set_end(length);
        if (c.has_capitalization() || c.has_chord() || c.range().start() >= c.range().end()) list->DeleteSubrange(i, 1);
    }
    if (!runs.isEmpty()) a->set_capitalization(Attr::Capitalization(sameCaps ? runs.first().caps : 0));
    auto add = [&](int from, int to) {
        auto *c = list->Add();
        c->mutable_range()->set_start(from);
        c->mutable_range()->set_end(to);
        return c;
    };
    for (int i = 0, j; i < runs.size() && !sameCaps; i = j) {
        for (j = i + 1; j < runs.size() && runs[j].caps == runs[i].caps;) ++j;
        if (runs[i].caps) add(runs[i].from, runs[j - 1].to)->set_capitalization(Attr::Capitalization(runs[i].caps));
    }
    for (int i = 0, j; i < runs.size(); i = j) {
        for (j = i + 1; j < runs.size() && runs[j].id == runs[i].id && runs[j].chord == runs[i].chord;) ++j;
        if (!runs[i].chord.isEmpty()) add(runs[i].from, runs[j - 1].to)->set_chord(runs[i].chord.toStdString());
    }
}

void setPlainText(rv::data::Graphics::Text *t, const QString &text)
{
    QTextDocument d;
    load(*t, &d);
    const QString old = d.toPlainText();
    if (old == text) return;
    if (old.isEmpty()) {
        t->set_rtf_data(replaceText(QByteArray::fromStdString(t->rtf_data()), text).toStdString());
        return;
    }
    int a = 0, z = 0;
    const int common = std::min(old.size(), text.size());
    while (a < common && old[a] == text[a]) ++a;
    while (z < common - a && old[old.size() - 1 - z] == text[text.size() - 1 - z]) ++z;
    QTextCursor c(&d);
    c.setPosition(std::max(a, 1)); // charFormat() is that of the character before
    QTextCharFormat f = c.charFormat();
    if (a == 0) { f.clearProperty(Chord); f.clearProperty(ChordId); }
    c.setPosition(a);
    c.setPosition(old.size() - z, QTextCursor::KeepAnchor);
    c.insertText(text.mid(a, text.size() - z - a), f);
    if (text.isEmpty()) c.setBlockCharFormat(f);
    store(&d, t);
}

QStringList missingFonts(const rv::data::Graphics::Text &t)
{
    static const QStringList installed = QFontDatabase::families();
    // drawn with letters of the same widths: nothing moves. Windows has Arial and no Helvetica, Linux neither of them
    static const QList<QStringList> same{{"Arial", "Helvetica", "Liberation Sans"}, {"Times New Roman", "Times", "Liberation Serif"}, {"Courier New", "Courier", "Liberation Mono"}};
    auto here = [](const QString &f) {
        if (installed.contains(f, Qt::CaseInsensitive)) return true;
        for (const QStringList &g : same) if (g.contains(f, Qt::CaseInsensitive)) return std::any_of(g.begin(), g.end(), [](const QString &x) { return installed.contains(x, Qt::CaseInsensitive); });
        return false;
    };
    QTextDocument doc;
    load(t, &doc);
    QStringList out;
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QString f = it.fragment().charFormat().fontFamilies().toStringList().value(0);
            if (!f.isEmpty() && !it.fragment().text().trimmed().isEmpty() && !here(f) && !out.contains(f)) out << f;
        }
    return out;
}

} // namespace rtf
