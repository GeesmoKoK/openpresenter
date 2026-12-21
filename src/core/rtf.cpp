#include "rtf.h"
#include <QAbstractTextDocumentLayout>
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

struct State {
    int font = 0, fg = -1, bg = -1, uc = 1;
    double size = 12;
    bool bold = false, italic = false, underline = false, strike = false, caps = false;
    double strokeWidth = 0; int strokeColor = -1;
    double kern = 0;
    Qt::Alignment align = Qt::AlignLeft;
    double sb = 0, sa = 0, li = 0, ri = 0, fi = 0, lineMult = 0;
    enum Dest { Text, Skip, ExpColorTbl, FontTbl, ColorTbl } dest = Text;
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
    QString fontName;
    QColor pendingColor = QColor(0, 0, 0);
    bool colorHasValue = false;
    bool cocoa = false;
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
    f.setFontStrikeOut(st.strike);
    if (st.caps) f.setFontCapitalization(QFont::AllUppercase);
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
    if (st.lineMult > 0) b.setLineHeight(st.lineMult * 100, QTextBlockFormat::ProportionalHeight);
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
        if (w == "pard") { st.align = Qt::AlignLeft; st.sb = st.sa = st.li = st.ri = st.fi = st.lineMult = 0; }
        else if (w == "plain") { State keep = st; st = State(); st.dest = keep.dest; st.uc = keep.uc; st.align = keep.align; }
        else if (w == "ql") st.align = Qt::AlignLeft;
        else if (w == "qc") st.align = Qt::AlignHCenter;
        else if (w == "qr") st.align = Qt::AlignRight;
        else if (w == "qj") st.align = Qt::AlignJustify;
        else if (w == "f") st.font = p;
        else if (w == "fs") st.size = p / 2.0;
        else if (w == "b") st.bold = on();
        else if (w == "i") st.italic = on();
        else if (w == "ul") st.underline = on();
        else if (w == "ulnone") st.underline = false;
        else if (w == "strike") st.strike = on();
        else if (w == "caps") st.caps = on();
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
        else if (w == "sl") st.lineMult = p > 0 ? p / 240.0 : 0;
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
            if (!stack.isEmpty()) st = stack.takeLast();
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
    auto colorIdx = [&](QColor c) {
        c.setAlpha(255);
        int i = colorList.indexOf(c);
        if (i < 0) { colorList << c; i = colorList.size() - 1; }
        return i + 1;
    };

    QString body;
    bool kernUsed = false, hlUsed = false;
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
        body += "\\partightenfactor0\n";
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            QTextFragment fr = it.fragment();
            QTextCharFormat f = fr.charFormat();
            const QString ps = f.property(PsFontName).toString();
            body += QString("\\f%1\\fs%2").arg(fontIdx(f)).arg(qRound(f.fontPointSize() * 2));
            body += (f.fontWeight() >= QFont::Bold && !ps.contains("Bold")) ? "\\b" : "\\b0";
            body += (f.fontItalic() && !ps.contains("Italic")) ? "\\i" : "\\i0";
            body += f.fontUnderline() ? "\\ul" : "\\ulnone";
            body += f.fontStrikeOut() ? "\\strike" : "\\strike0";
            body += f.fontCapitalization() == QFont::AllUppercase ? "\\caps" : "\\caps0";
            // kerning/highlight persist across runs in RTF, so reset them once they were used
            const double kern = f.fontLetterSpacingType() == QFont::AbsoluteSpacing ? f.fontLetterSpacing() : 0;
            if (kern != 0 || kernUsed) body += QString("\\expndtw%1").arg(qRound(kern * 20));
            kernUsed |= kern != 0;
            const bool hl = f.background().style() != Qt::NoBrush && f.background().color().alpha();
            if (hl || hlUsed) body += QString("\\cb%1").arg(hl ? colorIdx(f.background().color()) : 0);
            hlUsed |= hl;
            QColor fg = f.foreground().color();
            body += QString("\\cf%1").arg(colorIdx(fg));
            if (f.textOutline().style() != Qt::NoPen && f.fontPointSize() > 0) {
                int pct = qRound(f.textOutline().widthF() / f.fontPointSize() * 2000);
                body += QString("\\strokewidth%1\\strokec%2").arg(fg.alpha() ? -pct : pct).arg(colorIdx(f.textOutline().color()));
            }
            body += ' ' + escapeRtf(fr.text());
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
    const QStringList paras = text.split('\n');
    for (int i = 0; i < paras.size(); ++i) {
        if (i) w.insertBlock(b, f);
        w.insertText(paras[i], f);
    }
    return fromDocument(&d);
}

} // namespace rtf
