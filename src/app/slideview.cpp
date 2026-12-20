#include "slideview.h"
#include "docstore.h"
#include <QPainter>

SlideView::SlideView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &SlideView::changed, this, [this] { update(); });
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { if (p == m_path) update(); });
}

void SlideView::paint(QPainter *p)
{
    const QRectF r(0, 0, width(), height());
    if (!m_transparent) p->fillRect(r, Qt::black);
    auto *store = DocStore::instance();
    auto *doc = store->get(m_path);
    auto *s = store->slide(m_path, m_cue);
    if (!s) return;
    if (m_showBackground && !m_textOnly && doc->background().is_enabled() && doc->background().has_color())
        p->fillRect(r, pro::color(doc->background().color()));
    render::Context ctx = store->renderContext();
    ctx.textOnly = m_textOnly;
    ctx.textOverride = m_textColor;
    ctx.drawSlideBackground = m_showBackground;
    render::paintSlide(p, r, s->base_slide(), ctx);
}
