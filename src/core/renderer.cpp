#include "renderer.h"
#include "prodoc.h"
#include "rtf.h"
#include "chords.h"
#include "imagefx.h"
#include <QAbstractTextDocumentLayout>
#include <QEasingCurve>
#include <QPainter>
#include <QPixmap>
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

QRectF slideRect(const Slide &s, const QRectF &room)
{
    const QSizeF size = slideSize(s);
    if (room.isEmpty() || std::abs(size.width() * room.height() / (size.height() * room.width()) - 1) < 0.01) return room;   // no dark line from rounding
    QRectF r(QPointF(), size.scaled(room.size(), Qt::KeepAspectRatio));
    r.moveCenter(room.center());
    return r;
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
    std::stable_sort(stops.begin(), stops.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    // blend point: where between two stops the colours are half mixed
    if (g.stops_size() == stops.size())
        for (int i = stops.size() - 2; i >= 0; --i) {
            const double at = g.stops(i).blend_point();
            if (at <= 0 || at >= 1 || std::abs(at - 0.5) < 0.01) continue;
            const QColor a = stops[i].second, b = stops[i + 1].second;
            stops.insert(i + 1, {stops[i].first + (stops[i + 1].first - stops[i].first) * at,
                                 QColor::fromRgbF((a.redF() + b.redF()) / 2, (a.greenF() + b.greenF()) / 2, (a.blueF() + b.blueF()) / 2, (a.alphaF() + b.alphaF()) / 2)});
        }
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
    const double len = g.length() > 0 ? g.length() : 1;
    QPointF d(std::cos(a) * r.width() / 2 * len, -std::sin(a) * r.height() / 2 * len);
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
    if (d.alpha_inverted()) img = fx::alphaInverted(img);
    if (d.scale_behavior() == Media::SCALE_BEHAVIOR_CUSTOM && d.custom_image_bounds().size().width() > 0 && d.custom_image_bounds().size().height() > 0) {
        const QRectF b = rectOf(d.custom_image_bounds()).translated(r.topLeft());   // inside the object, slide units
        p->save();
        p->translate(b.center());
        p->rotate(d.custom_image_rotation());
        p->drawImage(QRectF(QPointF(-b.width() / 2, -b.height() / 2), b.size()), img);
        p->restore();
        return;
    }
    if (d.is_blurred()) {   // "Scale + Blur": the picture itself, blurred, fills what it leaves free
        const QImage small = img.scaled(QSize(320, 320), Qt::KeepAspectRatio);
        const QSizeF s = QSizeF(img.size()).scaled(r.size(), Qt::KeepAspectRatioByExpanding);
        p->drawImage(QRectF(r.center() - QPointF(s.width() / 2, s.height() / 2), s), fx::blurred(small, 24));
    }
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

// Draws into a transparent image covering r at the resolution of p.
template <class F> static QImage layer(const QPainter *p, const QRectF &r, F draw)
{
    if (!(r.width() > 0 && r.height() > 0 && r.width() < 1e7 && r.height() < 1e7)) return {};
    const double k = std::min(std::sqrt(std::abs(p->deviceTransform().determinant())), 4096 / std::max(r.width(), r.height()));
    QImage img(std::max(1, int(std::ceil(r.width() * k))), std::max(1, int(std::ceil(r.height() * k))), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter q(&img);
    q.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    q.scale(img.width() / r.width(), img.height() / r.height());
    q.translate(-r.topLeft());
    draw(&q);
    return img;
}

static void compose(QImage *onto, const QImage &with, QPainter::CompositionMode mode)
{
    QPainter q(onto);
    q.setCompositionMode(mode);
    q.drawImage(onto->rect(), with);
}

// What is already painted under r, blurred or inverted.
// ponytail: sees only this slide's own objects and background colour; media and live video are other layers of the
// scene. Needs a scene graph effect (ShaderEffectSource of the layers below) to include them.
static QImage behind(const QPainter *p, const Graphics::BackgroundEffect &fx, const QRectF &r)
{
    bool ok = false;
    const QTransform back = p->deviceTransform().inverted(&ok);
    QImage under;   // QQuickPaintedItem paints into a QPixmap, renders and tests into a QImage
    if (const auto *img = dynamic_cast<const QImage *>(p->device())) under = img->copy();
    else if (const auto *pix = dynamic_cast<const QPixmap *>(p->device())) under = pix->toImage();
    if (under.isNull() || !ok) return {};
    under.setDevicePixelRatio(1);
    QImage img = layer(p, r, [&](QPainter *q) { q->setTransform(back * q->transform()); q->drawImage(0, 0, under); });
    if (fx.has_backgroundinvert()) return fx::adjusted(img, 1, true);
    const auto &b = fx.backgroundblur();
    return fx::adjusted(fx::blurred(img, std::clamp(b.blur_amount(), 0.0, 1.0) * 100 * img.width() / r.width()), b.saturation(), false);
}

static void paintFill(QPainter *p, const Graphics::Fill &f, const QPainterPath &path, const QRectF &r, const Context &ctx, const QPainter *under)
{
    if (f.has_color()) { p->fillPath(path, pro::color(f.color())); return; }
    if (f.has_gradient()) { p->fillPath(path, gradientBrush(f.gradient(), r)); return; }
    p->save();
    p->setClipPath(path, Qt::IntersectClip);
    if (f.has_backgroundeffect()) { const QRectF b = path.boundingRect(); if (const QImage img = behind(under, f.backgroundeffect(), b); !img.isNull()) p->drawImage(b, img); }
    if (f.has_media()) {
        QImage img = ctx.mediaImage ? ctx.mediaImage(f.media()) : QImage();
        if (img.isNull()) img = load(ctx, pro::resolveUrl(f.media().url(), ctx.mediaDirs));
        if (!img.isNull()) paintMedia(p, img, r, f.media().has_video() ? f.media().video().drawing() : f.media().has_live_video() ? f.media().live_video().drawing() : f.media().image().drawing());
    }
    p->restore();
}

// A text laid out in its box.
struct TextBox {
    QTextDocument doc;
    QRectF area;          // box without margins
    QPointF at;           // of the document
    double scale = 1;
    bool chords = false, sideways = false;
    QSizeF size() const { return QSizeF(sideways ? doc.textWidth() : area.width() / scale, doc.size().height()) * scale; }
};

static bool layoutBox(TextBox *box, const Graphics::Element &e, const QRectF &r, const Context &ctx, const ElementAnim *anim)
{
    const auto &t = e.text();
    QTextDocument &doc = box->doc;
    using Scroll = Slide::Element::TextScroller;
    box->sideways = ctx.scroll && (ctx.scroll->scrolling_direction() == Scroll::DIRECTION_LEFT || ctx.scroll->scrolling_direction() == Scroll::DIRECTION_RIGHT);
    rtf::load(t, &doc);
    if (doc.isEmpty()) return false;
    if (t.transform() != Graphics::Text::TRANSFORM_NONE || box->sideways) {
        QString s = doc.toPlainText();
        const QString was = s;
        switch (box->sideways ? Graphics::Text::TRANSFORM_SINGLE_LINE : t.transform()) {
        case Graphics::Text::TRANSFORM_SINGLE_LINE:
        case Graphics::Text::TRANSFORM_REPLACE_LINE_RETURNS:
            s.replace(QRegularExpression("[\\n\\x{2028}]+"), t.transformdelimiter().empty() ? " " : QString::fromStdString(t.transformdelimiter()));
            break;
        case Graphics::Text::TRANSFORM_ONE_WORD_PER_LINE: s = s.simplified().replace(' ', '\n'); break;
        case Graphics::Text::TRANSFORM_ONE_CHARACTER_PER_LINE: { QString o; for (QChar c : s.simplified()) if (!c.isSpace()) o += c, o += '\n'; s = o.trimmed(); break; }
        default: break;
        }
        if (s != was) rtf::toDocument(rtf::replaceText(QByteArray::fromStdString(t.rtf_data()), s), &doc);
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
    const QRectF area = box->area = r.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    if (area.width() <= 1 || area.height() <= 1) return false;

    box->chords = t.chord_pro().enabled() && !ctx.textOnly;
    if (box->sideways) {
        prepareText(&doc, t, 1e6, box->chords);
        doc.setTextWidth(std::ceil(doc.idealWidth()) + 1);
    } else prepareText(&doc, t, area.width(), box->chords);
    hideLines(&doc);
    double &scale = box->scale;
    const auto sb = ctx.scroll ? Graphics::Text::SCALE_BEHAVIOR_NONE : t.scale_behavior();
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
    const double contentH = doc.size().height() * scale;
    double y = area.top();
    if (t.vertical_alignment() == Graphics::Text::VERTICAL_ALIGNMENT_MIDDLE) y += (area.height() - contentH) / 2;
    else if (t.vertical_alignment() == Graphics::Text::VERTICAL_ALIGNMENT_BOTTOM) y += area.height() - contentH;
    box->at = {area.left(), y};
    return true;
}

double textScale(const Graphics::Element &e)
{
    TextBox box;
    const auto &s = e.bounds().size();
    return layoutBox(&box, e, QRectF(0, 0, s.width(), s.height()), {}, nullptr) ? box.scale : 1;
}

static QVector<QRectF> lineRects(const TextBox &box)   // in element coordinates
{
    QVector<QRectF> out;
    for (QTextBlock b = box.doc.begin(); b.isValid(); b = b.next()) {
        const QPointF at = box.doc.documentLayout()->blockBoundingRect(b).topLeft();
        for (int i = 0; i < b.layout()->lineCount(); ++i) {
            const QRectF n = b.layout()->lineAt(i).naturalTextRect().translated(at);
            out << QRectF(box.at + n.topLeft() * box.scale, n.size() * box.scale);
        }
    }
    return out;
}

bool textLeavesSlide(const Graphics::Element &e, QSizeF slide)
{
    TextBox box;
    const QRectF r(e.bounds().origin().x(), e.bounds().origin().y(), e.bounds().size().width(), e.bounds().size().height());
    if (!layoutBox(&box, e, QRectF(QPointF(), r.size()), {}, nullptr)) return false;
    QTransform t;
    t.translate(r.center().x(), r.center().y());
    t.rotate(e.rotation());
    t.translate(-r.width() / 2, -r.height() / 2);
    const QRectF room = QRectF(QPointF(), slide).adjusted(-2, -2, 2, 2);
    for (QRectF l : lineRects(box)) {
        l.adjust(0, l.height() * 0.2, 0, -l.height() * 0.2);   // a line is higher than its letters
        if (l.width() > 0 && !room.contains(t.mapRect(l))) return true;
    }
    return false;
}

// Line background: the fill of the object shows only behind the lines of its text.
static QPainterPath lineMask(const TextBox &box, const Graphics::Text::LineFillMask &m, const QRectF &r)
{
    using M = Graphics::Text::LineFillMask;
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    const auto lines = lineRects(box);
    double left = 1e9, right = -1e9;
    for (const QRectF &l : lines) if (l.width() > 0) { left = std::min(left, l.left()); right = std::max(right, l.right()); }
    for (QRectF l : lines) {
        if (l.width() <= 0) continue;
        if (m.mask_style() == M::LINE_MASK_STYLE_FULL_WIDTH) { l.setLeft(r.left()); l.setRight(r.right()); }
        else if (m.mask_style() == M::LINE_MASK_STYLE_MAX_LINE_WIDTH) { l.setLeft(left); l.setRight(right); }
        l.adjust(-m.width_offset() / 2, -m.height_offset() / 2, m.width_offset() / 2, m.height_offset() / 2);
        l.translate(m.horizontal_offset(), m.vertical_offset());
        if (l.isValid()) path.addRect(l);
    }
    return path;
}

// Where copies of a scrolling text are now, relative to its box.
static QVector<QPointF> scrollOffsets(const TextBox &box, const Slide::Element::TextScroller &s, double time)
{
    using Scroll = Slide::Element::TextScroller;
    // ponytail: ProPresenter's unit for the rate is unknown; 1.0 = 500 slide units a second. Tune here.
    const double v = std::clamp(s.scroll_rate(), 0.0, 100.0) * 500;
    const double view = box.sideways ? box.area.width() : box.area.height(), len = box.sideways ? box.size().width() : box.size().height();
    const double period = std::max(10.0, len + std::max(0.0, s.repeat_distance()));
    const double first = (s.starts_off_screen() ? view : 0) - std::max(0.0, time) * v;
    QVector<QPointF> out;
    int n = s.should_repeat() ? int(std::max(0.0, std::floor((-len - first) / period))) : 0;
    for (int copies = 0; copies < 200; ++copies, ++n) {
        const double u = first + n * period;
        if (u >= view && copies) break;
        const double x = s.scrolling_direction() == Scroll::DIRECTION_RIGHT || s.scrolling_direction() == Scroll::DIRECTION_DOWN ? view - len - u : u;
        out << (box.sideways ? QPointF(x, 0) : QPointF(0, x));
        if (!s.should_repeat()) break;
    }
    return out;
}

static void drawDoc(QPainter *p, const TextBox &box, QTextDocument &d, QPointF off)
{
    p->save();
    p->translate(box.at + off);
    p->scale(box.scale, box.scale);
    d.documentLayout()->draw(p, {});
    paintLines(p, d);
    p->restore();
}

static void paintText(QPainter *p, TextBox &box, const Graphics::Element &e, const Context &ctx)
{
    const auto &t = e.text();
    auto variant = [&](QColor ink) {
        QTextDocument *d = box.doc.clone();
        rtf::setSlideMetrics(d);
        d->setTextWidth(box.doc.textWidth());
        QTextCursor c(d);
        c.select(QTextCursor::Document);
        QTextCharFormat f;
        f.setForeground(ink);
        f.setBackground(Qt::NoBrush);
        f.setTextOutline(Qt::NoPen);
        f.setUnderlineColor(ink);
        f.setProperty(rtf::StrikeColor, ink);
        c.mergeCharFormat(f);
        return QSharedPointer<QTextDocument>(d);
    };
    const QRectF area = box.area;
    auto paintAt = [&](QPainter *q, QPointF off) {
        if (t.shadow().enable() && !ctx.textOnly) {
            const auto &s = t.shadow();
            QColor sc = pro::color(s.color(), true);
            sc.setAlphaF(std::clamp(sc.alphaF() * (s.opacity() > 0 ? s.opacity() : 1), 0.0, 1.0));
            const double a = qDegreesToRadians(s.angle()), blur = std::clamp(s.radius(), 0.0, 500.0);
            const auto d = variant(sc);
            const QPointF by = off + QPointF(std::cos(a), -std::sin(a)) * s.offset();
            if (blur < 1) drawDoc(q, box, *d, by);
            else {
                const QRectF all = QRectF(box.at, box.size()).united(area).adjusted(-blur, -blur, blur, blur);
                const QImage img = layer(q, all, [&](QPainter *l) { drawDoc(l, box, *d, {}); });
                if (!img.isNull()) q->drawImage(all.translated(by), fx::blurred(img, blur * img.width() / all.width()));
            }
        }
        const auto &at = t.attributes();
        const bool special = !ctx.textOnly && !ctx.textOverride.isValid() && (at.has_text_gradient_fill() || at.has_media_fill() || at.has_background_effect());
        if (special) {   // the glyphs cut the fill out of a picture; outline and highlight come from the document
            const QRectF all = QRectF(box.at, box.size()).united(area);
            QImage img;
            if (at.has_background_effect()) img = behind(q, at.background_effect(), all.translated(off));
            else img = layer(q, all, [&](QPainter *l) {
                if (at.has_media_fill()) { Graphics::Fill f; *f.mutable_media() = at.media_fill().media();
                    // ponytail: text always covers its box with the image (letters outside a fitted image would vanish)
                    auto *m = f.mutable_media();
                    if (auto *d = m->has_video() ? m->mutable_video()->mutable_drawing() : m->has_live_video() ? m->mutable_live_video()->mutable_drawing() : m->mutable_image()->mutable_drawing(); d->scale_behavior() == rv::data::Media::SCALE_BEHAVIOR_FIT) d->set_scale_behavior(rv::data::Media::SCALE_BEHAVIOR_FILL);
                    QPainterPath path; path.addRect(area); paintFill(l, f, path, area, ctx, q); return; }
                const auto &g = at.text_gradient_fill();
                if (g.stretch_to_document_bounds()) { l->fillRect(all, gradientBrush(g.gradient(), area)); return; }
                for (const QRectF &line : lineRects(box)) if (line.width() > 0) l->fillRect(line.adjusted(-line.height() / 4, 0, line.height() / 4, 0), gradientBrush(g.gradient(), line));
            });
            const auto ink = variant(Qt::black);
            const QImage glyphs = layer(q, all, [&](QPainter *l) { drawDoc(l, box, *ink, {}); });
            if (!img.isNull()) { compose(&img, glyphs, QPainter::CompositionMode_DestinationIn); q->drawImage(all.translated(off), img); }
            QSharedPointer<QTextDocument> rest(box.doc.clone());
            rtf::setSlideMetrics(rest.data());
            rest->setTextWidth(box.doc.textWidth());
            QTextCursor c(rest.data());
            c.select(QTextCursor::Document);
            QTextCharFormat f;
            f.setForeground(Qt::transparent);
            f.setBackground(Qt::NoBrush);
            f.setUnderlineColor(Qt::transparent);
            f.setProperty(rtf::StrikeColor, QColor(Qt::transparent));
            c.mergeCharFormat(f);
            drawDoc(q, box, *rest, off);
        } else drawDoc(q, box, box.doc, off);
        if (box.chords) {
            q->save();
            q->translate(box.at + off);
            q->scale(box.scale, box.scale);
            paintChords(q, box.doc, t.chord_pro(), ctx);
            q->restore();
        }
    };
    if (!ctx.scroll) { paintAt(p, {}); return; }
    const auto offsets = scrollOffsets(box, *ctx.scroll, ctx.time);
    auto all = [&](QPainter *q) { for (const QPointF &o : offsets) paintAt(q, o); };
    const double l = std::clamp(ctx.scroll->fade_left(), 0.0, 1.0), rr = std::clamp(ctx.scroll->fade_right(), 0.0, 1.0);
    if (l <= 0 && rr <= 0) {
        p->save();
        p->setClipRect(area, Qt::IntersectClip);
        all(p);
        p->restore();
        return;
    }
    QImage img = layer(p, area, all);
    if (img.isNull()) return;
    QLinearGradient ramp(0, 0, img.width(), 0);
    ramp.setColorAt(0, l > 0 ? Qt::transparent : Qt::black);
    ramp.setColorAt(std::min(l, 1 - rr), Qt::black);
    ramp.setColorAt(std::max(l, 1 - rr), Qt::black);
    ramp.setColorAt(1, rr > 0 ? Qt::transparent : Qt::black);
    QPainter q(&img);
    q.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    q.fillRect(img.rect(), ramp);
    q.end();
    p->drawImage(area, img);
}

// The text of a box cut into its letters, words or lines, in reading order. cut: the pieces side by side, with the room around
// them for shadows and outlines; ink: where the letters are, which a piece grows around.
struct Piece { QRectF cut, ink; };
static QVector<Piece> textPieces(const TextBox &box, int by, const QRectF &all)
{
    using By = Effect::EffectVariable::EffectGrouping;
    QVector<Piece> out;
    QVector<QPair<int, int>> lines;   // pieces of each line: from, to
    const auto rect = [&](const QRectF &n) { return QRectF(box.at + n.topLeft() * box.scale, n.size() * box.scale); };
    for (QTextBlock b = box.doc.begin(); b.isValid(); b = b.next()) {
        const QPointF at = box.doc.documentLayout()->blockBoundingRect(b).topLeft();
        const QString s = b.text();
        for (int i = 0; i < b.layout()->lineCount(); ++i) {
            const QTextLine l = b.layout()->lineAt(i);
            const int from = int(out.size()), end = l.textStart() + l.textLength();
            const auto add = [&](int a, int z) {
                const double x1 = l.cursorToX(a), x2 = l.cursorToX(z);
                const QRectF n = rect(QRectF(at.x() + std::min(x1, x2), at.y() + l.y(), std::abs(x2 - x1), l.height()));
                out.push_back({n, n});
            };
            if (by == By::EFFECT_GROUPING_LINE || by == By::EFFECT_GROUPING_ALL) { if (!s.mid(l.textStart(), l.textLength()).trimmed().isEmpty()) out.push_back({rect(l.naturalTextRect().translated(at)), rect(l.naturalTextRect().translated(at))}); }
            else for (int p = l.textStart(); p < end;) {
                if (s[p].isSpace()) { ++p; continue; }
                int z = p;
                if (by == By::EFFECT_GROUPING_CHARACTER) z = std::clamp(b.layout()->nextCursorPosition(p), p + 1, end);
                else while (z < end && !s[z].isSpace()) ++z;
                add(p, z);
                p = z;
            }
            if (out.size() > from) lines.push_back({from, int(out.size())});
        }
    }
    for (int i = 0; i < lines.size(); ++i) {
        const auto [from, to] = lines[i];
        const double top = i ? (out[lines[i - 1].first].ink.bottom() + out[from].ink.top()) / 2 : all.top();
        const double bottom = i + 1 < lines.size() ? (out[from].ink.bottom() + out[lines[i + 1].first].ink.top()) / 2 : all.bottom();
        QVector<int> row;
        for (int k = from; k < to; ++k) row << k;
        std::sort(row.begin(), row.end(), [&](int a, int b) { return out[a].ink.left() < out[b].ink.left(); });   // right to left too
        for (int k = 0; k < row.size(); ++k) {
            const QRectF &n = out[row[k]].ink;
            out[row[k]].cut = QRectF(QPointF(k ? (out[row[k - 1]].ink.right() + n.left()) / 2 : all.left(), top),
                                     QPointF(k + 1 < row.size() ? (n.right() + out[row[k + 1]].ink.left()) / 2 : all.right(), bottom));
        }
    }
    return out;
}

static void paintText(QPainter *p, TextBox &box, const Graphics::Element &e, const Context &ctx);
// The text on its way in or out, piece after piece. It is painted once and moved as a picture.
// ponytail: a letter that reaches over its neighbour (a slanted f) is cut there until it has arrived.
static void paintPieces(QPainter *p, TextBox &box, const Graphics::Element &e, const Context &ctx, const ElementAnim &a)
{
    const QRectF all = QRectF(box.at, box.size()).united(box.area).adjusted(-60, -60, 60, 60);
    const auto pieces = textPieces(box, a.textBy, all);
    // the picture stays the same while its pieces move, and a soft shadow takes long: the last few are kept
    struct Kept { QByteArray key; QImage image; };
    static thread_local QList<Kept> kept;
    const auto &look = e.text().attributes();
    const bool still = !look.has_media_fill() && !look.has_background_effect();   // those can change under it
    QByteArray key;
    if (still) {
        const QTransform to = p->deviceTransform();
        key = QByteArray::fromStdString(e.SerializeAsString()) + QStringLiteral("|%1|%2|%3|%4|%5|").arg(to.determinant()).arg(ctx.textOverride.isValid() ? ctx.textOverride.rgba() : 0u).arg(ctx.textOnly).arg(ctx.key, ctx.userKey).toUtf8();
        for (double r : a.reveal) key += QByteArray::number(r) + ',';
    }
    const auto known = std::find_if(kept.begin(), kept.end(), [&](const Kept &x) { return still && x.key == key; });
    const QImage whole = known != kept.end() ? known->image : layer(p, all, [&](QPainter *q) { paintText(q, box, e, ctx); });
    if (whole.isNull()) return;
    if (still && known == kept.end()) { kept.prepend({key, whole}); while (kept.size() > 4) kept.removeLast(); }
    QImage out(whole.size(), whole.format());
    out.fill(Qt::transparent);
    const double k = whole.width() / all.width();
    const int n = int(pieces.size());
    const double each = n < 2 ? 1 : a.text == "type" ? 0 : std::max(0.3, 1.0 / n);   // the part of the time one piece takes
    const QString d = a.textDirection;
    const int dx = d == "left" ? 1 : d == "right" ? -1 : 0, dy = dx ? 0 : d == "down" ? -1 : 1;   // it moves that way, so it starts on the other side
    {
        QPainter q(&out);
        q.setRenderHint(QPainter::SmoothPixmapTransform);
        for (int i = 0; i < n; ++i) {
            const int at = a.out ? n - 1 - i : i;   // the first ones leave first
            const double start = each > 0 ? (n < 2 ? 0 : (1 - each) * at / (n - 1)) : double(at + 1) / (n + 1);
            const double t = each > 0 ? std::clamp((a.shown - start) / each, 0.0, 1.0) : a.shown >= start ? 1 : 0;
            if (t <= 0) continue;
            const Piece &c = pieces[i];
            const auto px = [&](const QPointF &x) { return ((x - all.topLeft()) * k).toPoint(); };
            const QRect from(px(c.cut.topLeft()), px(c.cut.bottomRight()) - QPoint(1, 1));
            if (t >= 1) { q.setOpacity(1); q.resetTransform(); q.drawImage(from.topLeft(), whole, from); continue; }
            const double soft = QEasingCurve(QEasingCurve::OutCubic).valueForProgress(t);
            const QPointF mid = (c.ink.center() - all.topLeft()) * k;
            q.setOpacity(std::min(1.0, a.text == "bounce" ? t * 3 : soft));
            q.resetTransform();
            if (a.text == "slide") q.translate(QPointF(dx, dy) * c.ink.height() * 0.6 * k * (1 - soft));
            else if (a.text == "bounce") q.translate(QPointF(dx, dy) * c.ink.height() * 0.8 * k * (1 - QEasingCurve(QEasingCurve::OutBack).valueForProgress(t)));
            else if (a.text == "grow") { q.translate(mid); q.scale(0.4 + 0.6 * soft, 0.4 + 0.6 * soft); q.translate(-mid); }
            q.drawImage(from.topLeft(), whole, from);
        }
    }
    p->drawImage(all, out);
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
        const auto lasts = [](const Slide::Element::Build &b) { const auto &t = b.transition(); return t.has_text_animation() && t.text_animation().duration() > 0 ? t.text_animation().duration() : t.duration(); };
        const double in = lasts(se.build_in());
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
        if (se.has_build_out()) add(se.build_out().uuid(), {i, true, -1, int(se.build_out().start()), se.build_out().delaytime(), lasts(se.build_out())});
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
    const bool pieces = anim && anim->shown < 1 && !anim->text.isEmpty() && !ctx.scroll
        && !e.text().attributes().has_background_effect();   // inverted or blurred letters need what is behind them: they come in whole
    if (anim && anim->shown < 1 && !pieces) applyBuild(p, *anim, r, slide);
    // ponytail: opacity 0 is proto3's "absent"; treated as opaque because other tools omit the field
    p->setOpacity(p->opacity() * (e.opacity() > 0 ? e.opacity() : 1.0));
    p->translate(r.center());
    if (e.rotation() != 0) p->rotate(e.rotation());
    if (e.flipmode() == Graphics::Element::FLIP_MODE_HORIZONTAL || e.flipmode() == Graphics::Element::FLIP_MODE_BOTH) p->scale(-1, 1);
    if (e.flipmode() == Graphics::Element::FLIP_MODE_VERTICAL || e.flipmode() == Graphics::Element::FLIP_MODE_BOTH) p->scale(1, -1);
    QRectF local(-r.width() / 2, -r.height() / 2, r.width(), r.height());
    QPainterPath shape = shapePath(e.path(), local);
    TextBox box;
    const bool text = e.has_text() && !e.text().rtf_data().empty() && layoutBox(&box, e, local, ctx, anim);
    const bool cutOut = text && e.text().attributes().has_cut_out_fill() && !ctx.textOnly && !ctx.textOverride.isValid();
    if (e.has_text_line_mask() && e.text_line_mask().enabled()) shape = text ? lineMask(box, e.text_line_mask(), local) : QPainterPath();

    const double opacity = p->opacity();
    if (pieces) p->setOpacity(opacity * std::min(1.0, anim->shown * 3));   // the box is there soon, its text goes on
    if (!ctx.textOnly && (e.fill().enable() || e.stroke().enable())) {
        auto stroke = [&](QPainter *q, QColor c) {
            const auto &s = e.stroke();
            if (!s.enable() || s.width() <= 0) return;
            QPen pen(c, s.width());
            pen.setJoinStyle(Qt::MiterJoin);
            switch (s.style()) {
            case Graphics::Stroke::STYLE_SQUARE_DASH: pen.setDashPattern({1, 1}); break;
            case Graphics::Stroke::STYLE_SHORT_DASH: pen.setDashPattern({2, 2}); break;
            case Graphics::Stroke::STYLE_LONG_DASH: pen.setDashPattern({4, 2}); break;
            default: break;
            }
            q->strokePath(shape, pen);
        };
        const double edge = e.stroke().enable() ? std::clamp(e.stroke().width(), 0.0, 5000.0) : 0;
        const QRectF bounds = shape.boundingRect().adjusted(-edge, -edge, edge, edge);
        if (e.shadow().enable()) {
            const auto &s = e.shadow();
            QColor sc = pro::color(s.color(), true);
            sc.setAlphaF(std::clamp(sc.alphaF() * (s.opacity() > 0 ? s.opacity() : 1), 0.0, 1.0));
            const double a = qDegreesToRadians(s.angle()), blur = std::clamp(s.radius(), 0.0, 500.0);
            const QPointF by = QPointF(std::cos(a), -std::sin(a)) * s.offset();
            auto draw = [&](QPainter *q) { if (e.fill().enable()) q->fillPath(shape, sc); else stroke(q, sc); };
            if (blur < 1) { p->translate(by); draw(p); p->translate(-by); }
            else {
                const QRectF all = bounds.adjusted(-blur, -blur, blur, blur);
                if (const QImage img = layer(p, all, draw); !img.isNull()) p->drawImage(all.translated(by), fx::blurred(img, blur * img.width() / all.width()));
            }
        }
        // stored as a fraction of the shorter side; larger numbers are taken as slide units
        const double soft = !e.feather().enable() ? 0 : e.feather().radius() <= 1 ? e.feather().radius() * std::min(local.width(), local.height()) : std::min(e.feather().radius(), 2000.0);
        if (soft <= 0 && !cutOut) {
            if (e.fill().enable()) paintFill(p, e.fill(), shape, local, ctx, p);
            stroke(p, pro::color(e.stroke().color()));
        } else {
            const QRectF all = bounds.adjusted(-soft, -soft, soft, soft);
            QPainterPath whole;
            whole.addRect(all);
            QImage img = layer(p, all, [&](QPainter *q) {
                if (e.fill().enable()) paintFill(q, e.fill(), soft > 0 ? whole : shape, local, ctx, p);
                stroke(q, pro::color(e.stroke().color()));
            });
            if (soft > 0) {   // the edge fades over `soft`: inside the outline, across it or outside
                const auto style = e.feather().style();
                const QImage mask = layer(p, all, [&](QPainter *q) {
                    q->fillPath(shape, Qt::black);
                    if (style == Graphics::Feather::STYLE_CENTER) return;
                    if (style == Graphics::Feather::STYLE_INSIDE) q->setCompositionMode(QPainter::CompositionMode_Clear);
                    q->strokePath(shape, QPen(Qt::black, soft));
                });
                if (!img.isNull()) compose(&img, fx::blurred(mask, soft / 2 * mask.width() / all.width()), QPainter::CompositionMode_DestinationIn);
            }
            if (cutOut && !img.isNull()) compose(&img, layer(p, all, [&](QPainter *q) { drawDoc(q, box, box.doc, {}); }), QPainter::CompositionMode_DestinationOut);
            if (!img.isNull()) p->drawImage(all, img);
        }
    }
    p->setOpacity(opacity);
    if (text && !cutOut && pieces) paintPieces(p, box, e, ctx, *anim);
    else if (text && !cutOut) paintText(p, box, e, ctx);
    p->restore();
}

// A ticker without a scroller of its own runs right to left.
static Slide::Element::TextScroller tickerMotion(const Slide::Element::DataLink::Ticker &t)
{
    Slide::Element::TextScroller s;
    s.set_should_scroll(true);
    s.set_scroll_rate(t.play_rate() > 0 ? t.play_rate() : 0.5);
    s.set_should_repeat(t.should_loop());
    s.set_repeat_distance(200 + std::clamp(t.loop_delay(), 0.0, 3600.0) * s.scroll_rate() * 500);
    s.set_starts_off_screen(true);
    return s;
}

bool scrolls(const Slide &slide)
{
    for (const auto &e : slide.elements()) {
        if (e.text_scroller().should_scroll()) return true;
        for (const auto &l : e.data_links()) if (l.has_ticker()) return true;
    }
    return false;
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
        Context own = ctx;
        const auto &se = slide.elements(i);
        Slide::Element::TextScroller ticker;
        if (se.text_scroller().should_scroll()) own.scroll = &se.text_scroller();
        else for (const auto &l : se.data_links()) if (l.has_ticker()) { ticker = tickerMotion(l.ticker()); own.scroll = &ticker; }
        if (own.time < 0) {   // thumbnails and the editor show the text at rest
            if (own.scroll && own.scroll->starts_off_screen()) { if (own.scroll != &ticker) ticker = *own.scroll; ticker.set_starts_off_screen(false); own.scroll = &ticker; }
        }
        const auto it = ctx.anim ? ctx.anim->constFind(i) : QHash<int, ElementAnim>::const_iterator();
        paintElement(p, se.element(), own, ctx.anim && it != ctx.anim->constEnd() ? &*it : nullptr, size);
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

bool paintBackground(QPainter *p, const QRectF &r, const rv::data::Background &b)
{
    if (!b.is_enabled() || !(b.has_color() || b.has_gradient())) return false;
    p->fillRect(r, b.has_color() ? QBrush(pro::color(b.color())) : gradientBrush(b.gradient(), r));
    return true;
}

} // namespace render
