#include "renderer.h"
#include "prodoc.h"
#include "rtf.h"
#include "chords.h"
#include <QAbstractTextDocumentLayout>
#include <QEasingCurve>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QtMath>

using namespace rv::data;

namespace render {

QSizeF slideSize(const Slide &s)
{
    if (s.has_size() && s.size().width() > 0 && s.size().height() > 0) return {s.size().width(), s.size().height()};
    return {1920, 1080};
}

static QRectF rectOf(const Graphics::Rect &r)
{
    return {r.origin().x(), r.origin().y(), r.size().width(), r.size().height()};
}

static QPolygonF regular(const QRectF &r, unsigned n, double inner = 0)
{
    n = std::clamp(n, 3u, 360u); // untrusted documents
    QPolygonF poly;
    const int count = inner > 0 ? n * 2 : n;
    for (int i = 0; i < count; ++i) {
        double a = -M_PI / 2 + i * 2 * M_PI / count;
        double k = (inner > 0 && i % 2) ? inner : 1.0;
        poly << QPointF(r.center().x() + std::cos(a) * r.width() / 2 * k, r.center().y() + std::sin(a) * r.height() / 2 * k);
    }
    return poly;
}

QPainterPath shapePath(const Graphics::Path &path, const QRectF &r)
{
    using S = Graphics::Path::Shape;
    QPainterPath pp;
    switch (path.shape().type()) {
    case S::TYPE_ELLIPSE: pp.addEllipse(r); return pp;
    case S::TYPE_ROUNDED_RECTANGLE: {
        double rad = path.shape().rounded_rectangle().roundness();
        if (rad <= 1) rad *= std::min(r.width(), r.height()) / 2; // stored as fraction in some versions
        pp.addRoundedRect(r, rad, rad);
        return pp;
    }
    case S::TYPE_ISOSCELES_TRIANGLE: pp.addPolygon(QPolygonF{{r.center().x(), r.top()}, r.bottomRight(), r.bottomLeft()}); pp.closeSubpath(); return pp;
    case S::TYPE_RIGHT_TRIANGLE: pp.addPolygon(QPolygonF{r.topLeft(), r.bottomRight(), r.bottomLeft()}); pp.closeSubpath(); return pp;
    case S::TYPE_RHOMBUS: pp.addPolygon(QPolygonF{{r.center().x(), r.top()}, {r.right(), r.center().y()}, {r.center().x(), r.bottom()}, {r.left(), r.center().y()}}); pp.closeSubpath(); return pp;
    case S::TYPE_POLYGON: pp.addPolygon(regular(r, path.shape().polygon().number_sides())); pp.closeSubpath(); return pp;
    case S::TYPE_STAR: {
        const auto &st = path.shape().star();
        pp.addPolygon(regular(r, st.number_points() ? st.number_points() : 5u, st.inner_radius() > 0 ? st.inner_radius() : 0.4));
        pp.closeSubpath();
        return pp;
    }
    case S::TYPE_RIGHT_ARROW: {
        double hx = r.left() + r.width() * 0.6, t = r.height() * 0.25;
        pp.addPolygon(QPolygonF{{r.left(), r.top() + t}, {hx, r.top() + t}, {hx, r.top()}, {r.right(), r.center().y()},
                                {hx, r.bottom()}, {hx, r.bottom() - t}, {r.left(), r.bottom() - t}});
        pp.closeSubpath();
        return pp;
    }
    case S::TYPE_DOUBLE_ARROW: {
        double a = r.width() * 0.25, t = r.height() * 0.25;
        pp.addPolygon(QPolygonF{{r.left(), r.center().y()}, {r.left() + a, r.top()}, {r.left() + a, r.top() + t}, {r.right() - a, r.top() + t},
                                {r.right() - a, r.top()}, {r.right(), r.center().y()}, {r.right() - a, r.bottom()}, {r.right() - a, r.bottom() - t},
                                {r.left() + a, r.bottom() - t}, {r.left() + a, r.bottom()}});
        pp.closeSubpath();
        return pp;
    }
    default: break;
    }
    if (path.points_size() < 2) { pp.addRect(r); return pp; }
    auto map = [&](const Graphics::Point &p) { return QPointF(r.left() + p.x() * r.width(), r.top() + p.y() * r.height()); };
    const auto &pts = path.points();
    pp.moveTo(map(pts[0].point()));
    const int n = pts.size();
    for (int i = 1; i <= n; ++i) {
        if (i == n && !path.closed()) break;
        const auto &a = pts[i - 1], &b = pts[i % n];
        if (a.curved() || b.curved()) pp.cubicTo(map(a.q1()), map(b.q0()), map(b.point()));
        else pp.lineTo(map(b.point()));
    }
    if (path.closed()) pp.closeSubpath();
    return pp;
}

static QBrush gradientBrush(const Graphics::Gradient &g, const QRectF &r)
{
    QGradientStops stops;
    for (const auto &s : g.stops()) stops << QGradientStop(std::clamp(s.position(), 0.0, 1.0), pro::color(s.color()));
    if (stops.isEmpty()) return Qt::NoBrush;
    if (g.type() == Graphics::Gradient::TYPE_RADIAL) {
        QRadialGradient rg(r.center(), std::max(r.width(), r.height()) / 2 * (g.length() > 0 ? g.length() : 1));
        rg.setStops(stops);
        return rg;
    }
    if (g.type() == Graphics::Gradient::TYPE_ANGLE) {
        QConicalGradient cg(r.center(), -g.angle());
        cg.setStops(stops);
        return cg;
    }
    double a = qDegreesToRadians(g.angle());
    QPointF d(std::cos(a) * r.width() / 2, -std::sin(a) * r.height() / 2);
    QLinearGradient lg(r.center() - d, r.center() + d);
    lg.setStops(stops);
    return lg;
}

static QImage load(const Context &ctx, const QString &path)
{
    if (path.isEmpty()) return {};
    return ctx.loadImage ? ctx.loadImage(path) : QImage(path);
}

// Media inside an object: crop, native rotation, flips, scaling and 9-point alignment.
static void paintMedia(QPainter *p, QImage img, const QRectF &r, const Media::DrawingProperties &d)
{
    if (d.crop_enable()) {
        const auto &c = d.crop_insets();
        QRect cut = img.rect().adjusted(int(c.left()), int(c.top()), -int(c.right()), -int(c.bottom()));
        if (cut.isValid()) img = img.copy(cut & img.rect());
    }
    if (d.native_rotation()) img = img.transformed(QTransform().rotate(d.native_rotation()));
    if (d.flipped_horizontally() || d.flipped_vertically()) img = img.transformed(QTransform::fromScale(d.flipped_horizontally() ? -1 : 1, d.flipped_vertically() ? -1 : 1));
    if (img.isNull()) return;
    // ponytail: "Scale + Blur" and custom bounds draw as Fit
    const auto sb = d.scale_behavior();
    const QSizeF s = sb == Media::SCALE_BEHAVIOR_STRETCH ? r.size()
                   : QSizeF(img.size()).scaled(r.size(), sb == Media::SCALE_BEHAVIOR_FILL ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    double fx = 0.5, fy = 0.5;
    switch (d.scale_alignment()) {
    case Media::SCALE_ALIGNMENT_TOP_LEFT: fx = 0; fy = 0; break;
    case Media::SCALE_ALIGNMENT_TOP_CENTER: fy = 0; break;
    case Media::SCALE_ALIGNMENT_TOP_RIGHT: fx = 1; fy = 0; break;
    case Media::SCALE_ALIGNMENT_MIDDLE_LEFT: fx = 0; break;
    case Media::SCALE_ALIGNMENT_MIDDLE_RIGHT: fx = 1; break;
    case Media::SCALE_ALIGNMENT_BOTTOM_LEFT: fx = 0; fy = 1; break;
    case Media::SCALE_ALIGNMENT_BOTTOM_CENTER: fy = 1; break;
    case Media::SCALE_ALIGNMENT_BOTTOM_RIGHT: fx = 1; fy = 1; break;
    default: break;
    }
    p->drawImage(QRectF(r.left() + (r.width() - s.width()) * fx, r.top() + (r.height() - s.height()) * fy, s.width(), s.height()), img);
}

// Pieces of a text that delivery "By Bullet" (paragraphs) or "Underline" (underlined runs) shows one at a time.
static QVector<std::pair<int, int>> revealUnits(const QTextDocument &doc, int type)
{
    QVector<std::pair<int, int>> out;
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        if (type == Slide::Element::TEXT_REVEAL_TYPE_BULLET) {
            if (b.length() > 1) out.push_back({b.position(), b.position() + b.length() - 1});
            continue;
        }
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (!f.charFormat().fontUnderline()) continue;
            if (!out.isEmpty() && out.back().second == f.position()) out.back().second += f.length();
            else out.push_back({f.position(), f.position() + f.length()});
        }
    }
    return out;
}

// Calls fn(format) for every run of equal format in [from, to) and writes the format back when fn returns true.
template <class F> static void eachRun(QTextDocument *doc, int from, int to, F fn)
{
    struct Run { int a, z; QTextCharFormat f; };
    QVector<Run> runs; // collected first: writing formats invalidates the fragment iterators
    for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment t = it.fragment();
            const int a = std::max(from, t.position()), z = std::min(to, t.position() + t.length());
            if (a < z) runs.push_back({a, z, t.charFormat()});
        }
    for (auto &r : runs) {
        if (!fn(r.f)) continue;
        QTextCursor c(doc);
        c.setPosition(r.a);
        c.setPosition(r.z, QTextCursor::KeepAnchor);
        c.setCharFormat(r.f);
    }
}

static void fadeUnits(QTextDocument *doc, const ElementAnim &a)
{
    const auto units = revealUnits(*doc, a.revealType);
    const bool blanks = a.revealType == Slide::Element::TEXT_REVEAL_TYPE_UNDERLINE;
    for (int i = 0; i < units.size(); ++i) {
        const double k = a.reveal.value(i, 1);
        if (k >= 1) continue;
        auto fade = [k](QColor c) { c.setAlphaF(c.alphaF() * k); return c; };
        eachRun(doc, units[i].first, units[i].second, [&](QTextCharFormat &f) {
            const QColor fg = f.foreground().color(), line = f.underlineColor().isValid() ? f.underlineColor() : fg;
            f.setUnderlineColor(blanks ? line : fade(line)); // a blank keeps its line
            if (!blanks && f.background().style() != Qt::NoBrush) f.setBackground(fade(f.background().color()));
            f.setForeground(fade(fg));
            if (f.textOutline().style() != Qt::NoPen) { QPen o = f.textOutline(); o.setColor(fade(o.color())); f.setTextOutline(o); }
            return true;
        });
    }
}

// Qt shrinks vertical margins, line heights and tab stops of a 72 dpi document by 72 / screen dpi, but nothing else.
static double pixelFix()
{
    static const double k = [] {
        QTextDocument d;
        rtf::setSlideMetrics(&d);
        QTextCursor c(&d);
        const double h = d.size().height();
        QTextBlockFormat f;
        f.setTopMargin(1000);
        c.insertBlock(f);
        const double extra = d.size().height() - 2 * (h - 2 * d.documentMargin()) - 2 * d.documentMargin();
        return extra > 0 ? 1000 / extra : 1.0;
    }();
    return k;
}

static QString roman(int n)
{
    static const std::pair<int, const char *> k[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"}};
    QString s;
    if (n > 3999) return QString::number(n);
    for (const auto &[v, t] : k) while (n >= v) { s += t; n -= v; }
    return s;
}

static QString listMarker(const Graphics::Text::Attributes::Paragraph::TextList &l, int index)
{
    using L = Graphics::Text::Attributes::Paragraph::TextList;
    static const QMap<int, QString> glyphs = {{L::NUMBER_TYPE_BOX, "\u2610"}, {L::NUMBER_TYPE_CHECK, "\u2713"}, {L::NUMBER_TYPE_CIRCLE, "\u25E6"}, {L::NUMBER_TYPE_DIAMOND, "\u25C6"},
                                              {L::NUMBER_TYPE_DISC, "\u2022"}, {L::NUMBER_TYPE_HYPHEN, "\u2043"}, {L::NUMBER_TYPE_SQUARE, "\u25AA"}};
    const int n = int(std::clamp<int64_t>(int64_t(std::max(1, l.starting_number())) + index, 1, 1000000));
    QString s = glyphs.value(l.number_type());
    if (s.isEmpty()) switch (l.number_type()) {
    case L::NUMBER_TYPE_LOWERCASE_ALPHA:
    case L::NUMBER_TYPE_UPPERCASE_ALPHA:
        for (int k = n; k > 0; k = (k - 1) / 26) s.prepend(QChar('A' + (k - 1) % 26));
        break;
    case L::NUMBER_TYPE_LOWERCASE_ROMAN:
    case L::NUMBER_TYPE_UPPERCASE_ROMAN: s = roman(n); break;
    default: s = QString::number(n);
    }
    if (l.number_type() == L::NUMBER_TYPE_LOWERCASE_ALPHA || l.number_type() == L::NUMBER_TYPE_LOWERCASE_ROMAN) s = s.toLower();
    return QString::fromStdString(l.prefix()) + s + QString::fromStdString(l.postfix());
}

// Turns what Qt can't lay out by itself (list markers, title case, line height limits) into plain formats.
static void prepareText(QTextDocument *doc, const Graphics::Text &t, double width, bool chords)
{
    const auto &para = t.attributes().paragraph_style();
    doc->setDocumentMargin(0);
    // title / start case: capitalize word by word
    static const QSet<QString> small = {"a", "an", "and", "as", "at", "but", "by", "de", "del", "el", "for", "from", "in", "into", "la", "las", "los",
                                        "nor", "of", "off", "on", "or", "over", "per", "so", "the", "to", "up", "via", "with", "y", "yet"};
    static const QRegularExpression word("[\\w'\u2019]+", QRegularExpression::UseUnicodePropertiesOption);
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (auto it = word.globalMatch(b.text()); it.hasNext();) {
            const auto m = it.next();
            QTextCursor c(doc);
            c.setPosition(b.position() + int(m.capturedStart()) + 1);
            const int k = c.charFormat().intProperty(rtf::Caps);
            const bool first = m.capturedStart() == 0;
            if (k != Graphics::Text::Attributes::CAPITALIZATION_START_CASE && (k != Graphics::Text::Attributes::CAPITALIZATION_TITLE_CASE || (!first && small.contains(m.captured().toLower())))) continue;
            c.setPosition(b.position() + int(m.capturedStart()));
            c.setPosition(c.position() + 1, QTextCursor::KeepAnchor);
            QTextCharFormat f;
            f.setFontCapitalization(QFont::AllUppercase);
            c.mergeCharFormat(f);
        }
    double tab = 28;                      // Cocoa's default stops
    if (para.default_tab_interval() > 0) tab = para.default_tab_interval();
    if (const double t = doc->begin().blockFormat().doubleProperty(rtf::TabInterval); t > 0) tab = t;
    // list markers; left aligned items hang by the widest one
    QImage dev(1, 1, QImage::Format_ARGB32);
    dev.setDotsPerMeterX(2835); dev.setDotsPerMeterY(2835);
    double hang = 0;
    int number = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QString mark = b.blockFormat().stringProperty(rtf::ListMark);
        if (para.text_list().is_enabled()) mark = listMarker(para.text_list(), number);
        QTextBlockFormat f = b.blockFormat();
        f.clearProperty(rtf::ListMark);
        QTextCursor c(b);
        if (!mark.isEmpty() && b.length() > 1) {
            ++number;
            f.setProperty(rtf::ListMark, mark);
            c.setPosition(b.position() + 1);
            QTextCharFormat cf = c.charFormat();
            for (int prop : {int(QTextFormat::TextUnderlineStyle), int(QTextFormat::FontStrikeOut), int(rtf::UnderlineLook), int(rtf::Chord), int(rtf::ChordId)}) cf.clearProperty(prop);
            cf.setFontUnderline(false);
            c.setPosition(b.position());
            const bool left = !(f.alignment() & (Qt::AlignHCenter | Qt::AlignRight));
            c.insertText(mark + (left ? "\t" : "\u00A0\u00A0"), cf);
            if (left) hang = std::max(hang, QFontMetricsF(cf.font(), &dev).horizontalAdvance(mark + "\u00A0\u00A0"));
        }
        c.setBlockFormat(f);
    }
    double after = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat f = b.blockFormat();
        auto tabs = f.tabPositions();
        if (f.hasProperty(rtf::ListMark) && !(f.alignment() & (Qt::AlignHCenter | Qt::AlignRight))) {
            f.setLeftMargin(f.leftMargin() + hang);
            f.setTextIndent(f.textIndent() - hang);
            tabs.prepend(QTextOption::Tab(hang, QTextOption::LeftTab));
        }
        for (auto &x : tabs) x.position *= pixelFix();
        if (!tabs.isEmpty()) f.setTabPositions(tabs);
        // space after one paragraph and before the next add up; Qt would use the larger one
        const double before = b == doc->begin() ? 0 : after + f.topMargin();
        after = f.bottomMargin();
        f.setTopMargin(before * pixelFix());
        f.setBottomMargin(0);
        QTextCursor(b).setBlockFormat(f);
    }
    QTextOption o = doc->defaultTextOption();
    o.setTabStopDistance(tab * pixelFix());
    doc->setDefaultTextOption(o);
    doc->setTextWidth(width);
    // line heights need the natural ones, known only after a first layout
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat f = b.blockFormat();
        const double mult = f.lineHeightType() == QTextBlockFormat::ProportionalHeight ? f.lineHeight() / 100 : 1;
        double lead = f.doubleProperty(rtf::LineLead);
        for (auto it = b.begin(); chords && !it.atEnd(); ++it)   // room for the chord line
            if (it.fragment().charFormat().hasProperty(rtf::Chord)) lead = std::max(lead, f.doubleProperty(rtf::LineLead) + it.fragment().charFormat().fontPointSize() * 0.6);
        const double lo = f.doubleProperty(rtf::LineMin), hi = f.doubleProperty(rtf::LineMax);
        if ((mult == 1 && !lead && !lo && !hi) || !b.layout()->lineCount()) continue;
        double h = 0;
        for (int i = 0; i < b.layout()->lineCount(); ++i) h = std::max(h, b.layout()->lineAt(i).height());
        // ponytail: one height per paragraph; lines with smaller type get the paragraph's tallest
        h = std::max(h * mult, lo);
        if (hi > 0) h = std::min(h, hi);
        f.setLineHeight(std::max(1.0, h + lead) * pixelFix(), QTextBlockFormat::FixedHeight);
        QTextCursor(b).setBlockFormat(f);
    }
}

void layoutText(const Graphics::Text &t, QTextDocument *doc, double width)
{
    rtf::load(t, doc);
    prepareText(doc, t, width, t.chord_pro().enabled());
}

// Lines under / through the text that Qt has no style for: thick, double, by word, patterned strikethrough.
static void paintLines(QPainter *p, const QTextDocument &doc)
{
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        const QPointF at = doc.documentLayout()->blockBoundingRect(b).topLeft();
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const QTextCharFormat f = fr.charFormat();
            const int ul = f.intProperty(rtf::UnderlineLook), strike = f.intProperty(rtf::StrikeLook);
            if (ul <= 1 && !strike) continue;
            const double size = f.fontPointSize(), pen = std::max(1.0, size / 18);
            const int from = fr.position() - b.position(), to = from + fr.length();
            const QFontMetricsF fm(f.font(), doc.documentLayout()->paintDevice());
            auto draw = [&](int look, double y, QColor c, int s, int e) {
                for (int i = 0; i < b.layout()->lineCount(); ++i) {
                    const QTextLine l = b.layout()->lineAt(i);
                    int a = std::max(s, l.textStart()), z = std::min(e, l.textStart() + l.textLength());
                    while (z > a && b.text().at(z - 1).isSpace()) --z;
                    if (a >= z) continue;
                    const double w = (look & 15) == 2 ? pen * 2 : pen, x1 = l.cursorToX(a), x2 = l.cursorToX(z), base = l.y() + l.ascent() + y;
                    QPen q(c, w, Qt::PenStyle(std::array{Qt::SolidLine, Qt::DotLine, Qt::DashLine, Qt::DashDotLine, Qt::DashDotDotLine}[std::clamp(look >> 4 & 15, 0, 4)]), Qt::FlatCap);
                    p->setPen(q);
                    p->drawLine(at + QPointF(x1, base), at + QPointF(x2, base));
                    if ((look & 15) == 3) p->drawLine(at + QPointF(x1, base + 2 * w), at + QPointF(x2, base + 2 * w));
                }
            };
            auto each = [&](int look, double y, QColor c) {
                if (!(look >> 8 & 1)) { draw(look, y, c, from, to); return; }
                static const QRegularExpression words("\\S+");
                for (auto m = words.globalMatch(b.text().mid(from, to - from)); m.hasNext();) {
                    const auto w = m.next();
                    draw(look, y, c, from + int(w.capturedStart()), from + int(w.capturedEnd()));
                }
            };
            const QColor fg = f.foreground().color(), ulc = f.underlineColor(), sc = f.colorProperty(rtf::StrikeColor);
            if (ul > 1) each(ul, fm.underlinePos() + pen / 2, ulc.isValid() ? ulc : fg);
            if (strike) each(strike, -fm.strikeOutPos(), sc.isValid() ? sc : fg);
        }
    }
}

// Chord names over the character they start on.
static void paintChords(QPainter *p, const QTextDocument &doc, const Graphics::Text::ChordPro &look, const Context &ctx)
{
    int last = -1;
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        const QPointF at = doc.documentLayout()->blockBoundingRect(b).topLeft();
        double right = -1e9, lineY = -1e9;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat f = it.fragment().charFormat();
            const int id = f.intProperty(rtf::ChordId);
            if (!f.hasProperty(rtf::Chord) || id == last) continue;
            last = id;
            const int pos = it.fragment().position() - b.position();
            const QTextLine l = b.layout()->lineForTextPosition(pos);
            if (!l.isValid()) continue;
            const double size = f.fontPointSize();
            QFont font(f.font().family());
            font.setPointSizeF(std::max(1.0, size * 0.6));
            font.setBold(true);
            const QString text = chords::display(f.stringProperty(rtf::Chord), look.notation(), ctx.key, ctx.userKey);
            if (l.y() != lineY) { right = -1e9; lineY = l.y(); }
            const double x = std::max(l.cursorToX(pos), right + size * 0.2);   // close chords move apart
            const double y = l.y() + l.ascent() - QFontMetricsF(f.font(), doc.documentLayout()->paintDevice()).capHeight() - size * 0.12;
            right = x + QFontMetricsF(font, doc.documentLayout()->paintDevice()).horizontalAdvance(text);
            QPainterPath path;   // a path: the size is in slide units whatever the painter's dpi
            font.setPixelSize(std::max(1, qRound(size * 0.6)));
            path.addText(at + QPointF(x, y), font, text);
            QColor c = look.has_color() ? pro::color(look.color()) : f.foreground().color();
            c.setAlphaF(c.alphaF() * f.foreground().color().alphaF());          // hidden with its line while builds play
            p->fillPath(path, c);
        }
    }
}

// Removes Qt's own lines where paintLines() draws them.
static void hideLines(QTextDocument *doc)
{
    eachRun(doc, 0, doc->characterCount(), [](QTextCharFormat &f) {
        int ul = f.fontUnderline() ? f.intProperty(rtf::UnderlineLook) : 0, strike = f.fontStrikeOut() ? f.intProperty(rtf::StrikeLook) : 0;
        if (f.fontStrikeOut() && f.hasProperty(rtf::StrikeColor)) strike = std::max(1, strike);
        if (!ul && !strike && !f.hasProperty(rtf::UnderlineLook) && !f.hasProperty(rtf::StrikeLook)) return false;
        f.setProperty(rtf::UnderlineLook, ul);
        f.setProperty(rtf::StrikeLook, strike);
        if (ul > 1) f.setProperty(QTextFormat::TextUnderlineStyle, int(QTextCharFormat::NoUnderline));
        if (strike) f.setFontStrikeOut(false);
        return true;
    });
}

static void paintText(QPainter *p, const Graphics::Element &e, const QRectF &r, const Context &ctx, const ElementAnim *anim)
{
    const auto &t = e.text();
    QTextDocument doc;
    rtf::load(t, &doc);
    if (doc.isEmpty()) return;
    if (t.transform() != Graphics::Text::TRANSFORM_NONE) {
        QString s = doc.toPlainText();
        switch (t.transform()) {
        case Graphics::Text::TRANSFORM_SINGLE_LINE:
        case Graphics::Text::TRANSFORM_REPLACE_LINE_RETURNS:
            s.replace(QRegularExpression("[\\n\\x2028]+"), t.transformdelimiter().empty() ? " " : QString::fromStdString(t.transformdelimiter()));
            break;
        case Graphics::Text::TRANSFORM_ONE_WORD_PER_LINE: s = s.simplified().replace(' ', '\n'); break;
        case Graphics::Text::TRANSFORM_ONE_CHARACTER_PER_LINE: { QString o; for (QChar c : s.simplified()) if (!c.isSpace()) o += c, o += '\n'; s = o.trimmed(); break; }
        default: break;
        }
        rtf::toDocument(rtf::replaceText(QByteArray::fromStdString(t.rtf_data()), s), &doc);
    }
    if (ctx.textOverride.isValid()) {
        QTextCursor c(&doc);
        c.select(QTextCursor::Document);
        QTextCharFormat f;
        f.setForeground(ctx.textOverride);
        f.setUnderlineColor(ctx.textOverride);
        f.setProperty(rtf::StrikeColor, ctx.textOverride);
        c.mergeCharFormat(f);
    }
    if (anim && !anim->reveal.isEmpty()) fadeUnits(&doc, *anim);
    const auto &m = t.margins();
    QRectF area = r.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    if (area.width() <= 1 || area.height() <= 1) return;

    double scale = 1.0;
    const bool withChords = t.chord_pro().enabled() && !ctx.textOnly;
    prepareText(&doc, t, area.width(), withChords);
    hideLines(&doc);
    const auto sb = t.scale_behavior();
    const bool down = sb == Graphics::Text::SCALE_BEHAVIOR_SCALE_FONT_DOWN || sb == Graphics::Text::SCALE_BEHAVIOR_SCALE_FONT_UP_DOWN;
    const bool up = sb == Graphics::Text::SCALE_BEHAVIOR_SCALE_FONT_UP || sb == Graphics::Text::SCALE_BEHAVIOR_SCALE_FONT_UP_DOWN;
    double h = doc.size().height();
    if ((down && h > area.height()) || (up && h < area.height())) {
        // ponytail: scales the painter instead of re-laying out every font size; same visual result
        for (int i = 0; i < 6; ++i) {
            scale *= area.height() / h;
            if (!up) scale = std::min(scale, 1.0);
            doc.setTextWidth(area.width() / scale);
            h = doc.size().height() * scale;
            if (std::abs(h - area.height()) < 1 || (h <= area.height() && !up)) break;
        }
    }
    double contentH = doc.size().height() * scale;
    double y = area.top();
    if (t.vertical_alignment() == Graphics::Text::VERTICAL_ALIGNMENT_MIDDLE) y += (area.height() - contentH) / 2;
    else if (t.vertical_alignment() == Graphics::Text::VERTICAL_ALIGNMENT_BOTTOM) y += area.height() - contentH;

    auto drawDoc = [&](QTextDocument &d, QPointF off, bool front) {
        p->save();
        p->translate(area.left() + off.x(), y + off.y());
        p->scale(scale, scale);
        QAbstractTextDocumentLayout::PaintContext pc;
        d.documentLayout()->draw(p, pc);
        paintLines(p, d);
        if (front && withChords) paintChords(p, d, t.chord_pro(), ctx);
        p->restore();
    };
    if (t.shadow().enable() && !ctx.textOnly) {
        const auto &s = t.shadow();
        QColor sc = pro::color(s.color(), true);
        sc.setAlphaF(sc.alphaF() * (s.opacity() > 0 ? s.opacity() : 1));
        QScopedPointer<QTextDocument> sd(doc.clone());
        rtf::setSlideMetrics(sd.data());
        sd->setTextWidth(doc.textWidth());
        QTextCursor c(sd.data());
        c.select(QTextCursor::Document);
        QTextCharFormat f;
        f.setForeground(sc);
        f.setTextOutline(Qt::NoPen);
        f.setUnderlineColor(sc);
        f.setProperty(rtf::StrikeColor, sc);
        c.mergeCharFormat(f);
        double a = qDegreesToRadians(s.angle());
        // ponytail: no blur on text shadows; add a blurred layer if it looks too hard
        drawDoc(*sd, QPointF(std::cos(a) * s.offset(), -std::sin(a) * s.offset()), false);
    }
    drawDoc(doc, {}, true);
}

// A build in progress: same looks as the slide transitions of TransitionHost.qml, applied to one object.
static void applyBuild(QPainter *p, const ElementAnim &a, const QRectF &r, const QSizeF &slide)
{
    const double k = QEasingCurve(QEasingCurve::InOutQuad).valueForProgress(a.shown);
    const QString d = a.direction.toLower();
    const int dx = d.contains("left") ? -1 : d.contains("right") ? 1 : 0;
    const int dy = d.contains("up") || d.contains("top") ? -1 : d.contains("down") || d.contains("bottom") ? 1 : 0;
    if (a.effect == "push" || a.effect == "moveIn" || a.effect == "reveal") {   // travels from the slide's edge
        p->translate(dx < 0 ? (slide.width() - r.left()) * (1 - k) : dx > 0 ? -r.right() * (1 - k) : 0,
                     dy < 0 ? (slide.height() - r.top()) * (1 - k) : dy > 0 ? -r.bottom() * (1 - k) : 0);
    } else if (a.effect == "wipe") {
        const double w = dx ? r.width() * k : r.width(), h = dy ? r.height() * k : r.height();
        p->setClipRect(QRectF(dx < 0 ? r.right() - w : r.left(), dy < 0 ? r.bottom() - h : r.top(), w, h), Qt::IntersectClip);
    } else if (a.effect == "iris") {
        p->setClipRect(QRectF(r.center().x() - r.width() * k / 2, r.center().y() - r.height() * k / 2, r.width() * k, r.height() * k), Qt::IntersectClip);
    } else if (a.effect == "zoomIn" || a.effect == "zoomOut" || a.effect == "flip" || a.effect == "cube") {
        const double s = a.effect == "zoomIn" ? 0.3 + 0.7 * k : 1.6 - 0.6 * k;
        const bool turn = a.effect == "flip" || a.effect == "cube";
        p->translate(r.center());
        if (turn) p->scale(dy && !dx ? 1 : std::max(0.001, k), dy && !dx ? std::max(0.001, k) : 1);
        else { p->scale(s, s); p->setOpacity(p->opacity() * k); }
        p->translate(-r.center());
    } else if (a.effect == "fade") p->setOpacity(p->opacity() * std::max(0.0, 2 * k - 1));
    else p->setOpacity(p->opacity() * k);
}

QVector<QVector<BuildEvent>> buildSteps(const Slide &slide)
{
    struct Item { int element; bool out; int reveal; int start; double delay, duration; };
    QVector<Item> items;                 // default order: per element, build in, its pieces, build out
    QHash<QString, int> byId;
    for (int i = 0; i < slide.elements_size(); ++i) {
        const auto &se = slide.elements(i);
        auto add = [&](const UUID &id, Item it) { if (!pro::uuid(id).isEmpty()) byId.insert(pro::uuid(id), items.size()); items.push_back(it); };
        const double in = se.build_in().transition().duration();
        if (se.has_build_in()) add(se.build_in().uuid(), {i, false, -1, int(se.build_in().start()), se.build_in().delaytime(), in});
        if (se.reveal_type() != Slide::Element::TEXT_REVEAL_TYPE_NONE) {
            QTextDocument doc;
            rtf::toDocument(QByteArray::fromStdString(se.element().text().rtf_data()), &doc);
            const int n = revealUnits(doc, se.reveal_type()).size();
            int from = int(std::min<uint32_t>(se.reveal_from_index(), n));
            // a box that builds in brings its first bullet along
            if (se.has_build_in() && se.reveal_type() == Slide::Element::TEXT_REVEAL_TYPE_BULLET) from = std::max(from, 1);
            for (int u = from; u < n; ++u) {
                const Slide::Element::ChildBuild *cb = nullptr;
                for (const auto &c : se.childbuilds()) if (int(c.index()) == u) cb = &c;
                add(cb ? cb->uuid() : UUID(), {i, false, u, cb ? int(cb->start()) : 0, cb ? cb->delaytime() : 0, se.has_build_in() ? in : 0.3});
            }
        }
        if (se.has_build_out()) add(se.build_out().uuid(), {i, true, -1, int(se.build_out().start()), se.build_out().delaytime(), se.build_out().transition().duration()});
    }
    // the stored order wins; whatever it does not mention keeps its default place after its element's previous item
    const auto &stored = slide.element_build_order_v2_size() ? slide.element_build_order_v2() : slide.element_build_order();
    QVector<int> listed;
    for (const auto &id : stored)
        if (int k = byId.value(pro::uuid(id), -1); k >= 0 && !listed.contains(k)) listed.push_back(k);
    QVector<int> order;
    QSet<int> done;
    auto take = [&](int k) {
        for (; k < items.size() && !done.contains(k); ++k) {
            order.push_back(k);
            done.insert(k);
            if (k + 1 >= items.size() || items[k + 1].element != items[k].element || listed.contains(k + 1)) break;
        }
    };
    for (int k : listed) take(k);
    for (int k = 0; k < items.size(); ++k) take(k);

    QVector<QVector<BuildEvent>> steps(1);
    double start = 0, end = 0;           // of the previous event in this step
    for (int k : order) {
        const Item &it = items[k];
        const double delay = std::clamp(it.delay, 0.0, 3600.0), dur = std::clamp(it.duration, 0.0, 3600.0);
        QVector<BuildEvent> *step = &steps.back();
        double at = delay;
        if (it.start == Slide::Element::Build::START_ON_CLICK) { steps.push_back({}); step = &steps.back(); }
        else if (it.start == Slide::Element::Build::START_WITH_SLIDE) step = &steps.front();
        else at += it.start == Slide::Element::Build::START_AFTER_PREVIOUS ? end : start;
        step->push_back({it.element, it.out, it.reveal, at, dur});
        if (step == &steps.back()) { start = at; end = at + dur; }
    }
    return steps;
}

void paintElement(QPainter *p, const Graphics::Element &e, const Context &ctx, const ElementAnim *anim, QSizeF slide)
{
    if (e.hidden() || (anim && anim->shown <= 0)) return;
    QRectF r = rectOf(e.bounds());
    p->save();
    if (anim && anim->shown < 1) applyBuild(p, *anim, r, slide);
    // ponytail: opacity 0 is proto3's "absent"; treated as opaque because other tools omit the field
    p->setOpacity(p->opacity() * (e.opacity() > 0 ? e.opacity() : 1.0));
    p->translate(r.center());
    if (e.rotation() != 0) p->rotate(e.rotation());
    if (e.flipmode() == Graphics::Element::FLIP_MODE_HORIZONTAL || e.flipmode() == Graphics::Element::FLIP_MODE_BOTH) p->scale(-1, 1);
    if (e.flipmode() == Graphics::Element::FLIP_MODE_VERTICAL || e.flipmode() == Graphics::Element::FLIP_MODE_BOTH) p->scale(1, -1);
    QRectF local(-r.width() / 2, -r.height() / 2, r.width(), r.height());
    QPainterPath shape = shapePath(e.path(), local);

    if (!ctx.textOnly) {
        if (e.shadow().enable() && e.fill().enable()) {
            const auto &s = e.shadow();
            QColor sc = pro::color(s.color(), true);
            sc.setAlphaF(sc.alphaF() * (s.opacity() > 0 ? s.opacity() : 1));
            double a = qDegreesToRadians(s.angle());
            p->fillPath(shape.translated(std::cos(a) * s.offset(), -std::sin(a) * s.offset()), sc);
        }
        if (e.fill().enable()) {
            const auto &f = e.fill();
            if (f.has_color()) p->fillPath(shape, pro::color(f.color()));
            else if (f.has_gradient()) p->fillPath(shape, gradientBrush(f.gradient(), local));
            else if (f.has_media()) {
                QImage img = load(ctx, pro::resolveUrl(f.media().url(), ctx.mediaDirs));
                if (!img.isNull()) {
                    p->save();
                    p->setClipPath(shape);
                    const auto &d = f.media().has_video() ? f.media().video().drawing() : f.media().image().drawing();
                    paintMedia(p, img, local, d);
                    p->restore();
                }
            }
        }
        if (e.stroke().enable() && e.stroke().width() > 0) {
            const auto &s = e.stroke();
            QPen pen(pro::color(s.color()), s.width());
            pen.setJoinStyle(Qt::MiterJoin);
            switch (s.style()) {
            case Graphics::Stroke::STYLE_SQUARE_DASH: pen.setDashPattern({1, 1}); break;
            case Graphics::Stroke::STYLE_SHORT_DASH: pen.setDashPattern({2, 2}); break;
            case Graphics::Stroke::STYLE_LONG_DASH: pen.setDashPattern({4, 2}); break;
            default: break;
            }
            p->strokePath(shape, pen);
        }
    }
    if (e.has_text() && !e.text().rtf_data().empty()) paintText(p, e, local, ctx, anim);
    p->restore();
}

void paintSlide(QPainter *p, const QRectF &target, const Slide &slide, const Context &ctx)
{
    QSizeF size = slideSize(slide);
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    p->translate(target.topLeft());
    p->scale(target.width() / size.width(), target.height() / size.height());
    p->setClipRect(QRectF(QPointF(), size));
    if (ctx.drawSlideBackground && slide.draws_background_color() && !ctx.textOnly)
        p->fillRect(QRectF(QPointF(), size), pro::color(slide.background_color()));
    for (int i = 0; i < slide.elements_size(); ++i) {
        const auto it = ctx.anim ? ctx.anim->constFind(i) : QHash<int, ElementAnim>::const_iterator();
        paintElement(p, slide.elements(i).element(), ctx, ctx.anim && it != ctx.anim->constEnd() ? &*it : nullptr, size);
    }
    p->restore();
}

QImage slideImage(const Slide &slide, QSize size, const Context &ctx, QColor background)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(background);
    QPainter p(&img);
    paintSlide(&p, QRectF(QPointF(), size), slide, ctx);
    return img;
}

} // namespace render
