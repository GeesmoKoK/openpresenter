#include "renderer.h"
#include "prodoc.h"
#include "rtf.h"
#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QRegularExpression>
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

static void paintText(QPainter *p, const Graphics::Element &e, const QRectF &r, const Context &ctx)
{
    const auto &t = e.text();
    QTextDocument doc;
    rtf::toDocument(QByteArray::fromStdString(t.rtf_data()), &doc);
    if (doc.isEmpty()) return;
    doc.setDocumentMargin(0);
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
        doc.setDocumentMargin(0);
    }
    if (ctx.textOverride.isValid()) {
        QTextCursor c(&doc);
        c.select(QTextCursor::Document);
        QTextCharFormat f;
        f.setForeground(ctx.textOverride);
        c.mergeCharFormat(f);
    }
    const auto &m = t.margins();
    QRectF area = r.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    if (area.width() <= 1 || area.height() <= 1) return;

    double scale = 1.0;
    doc.setTextWidth(area.width());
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

    auto drawDoc = [&](QTextDocument &d, QPointF off) {
        p->save();
        p->translate(area.left() + off.x(), y + off.y());
        p->scale(scale, scale);
        QAbstractTextDocumentLayout::PaintContext pc;
        d.documentLayout()->draw(p, pc);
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
        c.mergeCharFormat(f);
        double a = qDegreesToRadians(s.angle());
        // ponytail: no blur on text shadows; add a blurred layer if it looks too hard
        drawDoc(*sd, QPointF(std::cos(a) * s.offset(), -std::sin(a) * s.offset()));
    }
    drawDoc(doc, {});
}

void paintElement(QPainter *p, const Graphics::Element &e, const Context &ctx)
{
    if (e.hidden()) return;
    QRectF r = rectOf(e.bounds());
    p->save();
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
    if (e.has_text() && !e.text().rtf_data().empty()) paintText(p, e, local, ctx);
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
    for (const auto &el : slide.elements()) paintElement(p, el.element(), ctx);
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
