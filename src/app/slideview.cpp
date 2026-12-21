#include "slideview.h"
#include "docstore.h"
#include "themedoc.h"
#include "transitions.h"
#include <QPainter>

Builds *Builds::instance()
{
    static Builds *s = new Builds;
    return s;
}

Builds::Builds(QObject *parent) : QObject(parent)
{
    m_tick.setInterval(16);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        bool busy = false;
        QStringList paths;
        for (const Play &p : m_plays) {
            const double t = p.clock.elapsed() / 1000.0 - p.offset, len = lengthOf(p);
            if (t <= len + 0.05) { busy = true; paths << p.path; }
        }
        if (!busy) m_tick.stop();
        paths.removeDuplicates();
        for (const QString &p : paths) emit changed(p);
    });
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &path) {
        for (Play &p : m_plays)
            if (p.path == path) {
                const auto *s = DocStore::instance()->slide(path, p.cue);
                p.steps = s ? render::buildSteps(s->base_slide()) : QVector<QVector<render::BuildEvent>>(1);
                p.step = std::min<int>(p.step, p.steps.size() - 1);
            }
    });
}

double Builds::lengthOf(const Play &p)
{
    double len = 0;
    for (const auto &e : p.steps[p.step]) len = std::max(len, e.start + e.duration);
    return len;
}

int Builds::find(const QString &path, int cue) const
{
    for (int i = 0; i < m_plays.size(); ++i) if (m_plays[i].cue == cue && m_plays[i].path == path) return i;
    return -1;
}

void Builds::run(Play &p, bool animate)
{
    p.clock.start();
    p.offset = !animate ? -1e9 : p.step == 0 ? Transitions::instance()->forSlide(p.path, p.cue).value("duration").toDouble() : 0; // "After Transition"
    if (animate) m_tick.start();
    emit changed(p.path);
}

void Builds::start(const QString &path, int cue)
{
    const auto *s = DocStore::instance()->slide(path, cue);
    if (!s) return;
    if (int i = find(path, cue); i >= 0) m_plays.removeAt(i);
    m_plays.prepend({path, cue, 0, 0, {}, render::buildSteps(s->base_slide())});
    if (m_plays.size() > 6) m_plays.removeLast();
    run(m_plays.first(), true);
}

bool Builds::next(const QString &path, int cue)
{
    const int i = find(path, cue);
    if (i < 0 || m_plays[i].step + 1 >= m_plays[i].steps.size()) return false;
    ++m_plays[i].step;
    run(m_plays[i], true);
    return true;
}

bool Builds::previous(const QString &path, int cue)
{
    const int i = find(path, cue);
    if (i < 0 || m_plays[i].step == 0) return false;
    --m_plays[i].step;
    run(m_plays[i], false);
    return true;
}

bool Builds::frame(const QString &path, int cue, QHash<int, render::ElementAnim> *out) const
{
    const int i = find(path, cue);
    const auto *ps = DocStore::instance()->slide(path, cue);
    if (i < 0 || !ps) return false;
    const auto &s = ps->base_slide();
    const Play &p = m_plays[i];
    const double t = p.clock.elapsed() / 1000.0 - p.offset;
    auto look = [&](render::ElementAnim &a, const rv::data::Slide::Element::Build &b) {
        const QVariantMap m = Transitions::toMap(b.transition());
        a.effect = m.value("type").toString();
        a.direction = m.value("direction").toString();
    };
    for (int k = 0; k < p.steps.size(); ++k)
        for (const auto &e : p.steps[k]) {
            if (e.element >= s.elements_size()) continue;
            const double done = k < p.step ? 1 : k > p.step || t < e.start ? 0 : e.duration <= 0 ? 1 : std::min(1.0, (t - e.start) / e.duration);
            const auto &se = s.elements(e.element);
            auto &a = (*out)[e.element];
            if (e.reveal >= 0) {
                a.revealType = se.reveal_type();
                while (a.reveal.size() <= e.reveal) a.reveal.push_back(1);
                a.reveal[e.reveal] = done;
            } else if (!e.out) { a.shown = done; look(a, se.build_in()); }
            else if (done > 0) { a.shown = 1 - done; look(a, se.build_out()); }
        }
    return true;
}

SlideView::SlideView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &SlideView::changed, this, [this] { update(); });
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { if (p == m_path || (!m_theme.isEmpty() && m_theme.startsWith(p + "#"))) update(); });
    connect(Builds::instance(), &Builds::changed, this, [this](const QString &p) { if (m_live && p == m_path) update(); });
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
    render::Context ctx = store->renderContext(m_path);
    ctx.textOnly = m_textOnly;
    ctx.textOverride = m_textColor;
    ctx.drawSlideBackground = m_showBackground;
    QHash<int, render::ElementAnim> anim;
    if (m_live && Builds::instance()->frame(m_path, m_cue, &anim)) ctx.anim = &anim;
    const auto *look = m_theme.isEmpty() ? nullptr : store->slide(m_theme.section('#', 0, -2), m_theme.section('#', -1).toInt());
    if (!look) { render::paintSlide(p, r, s->base_slide(), ctx); return; }
    // alternate theme: the document stays as it is; builds follow their objects to the new positions
    rv::data::Slide styled = s->base_slide();
    theme::apply(look->base_slide(), &styled);
    QHash<int, render::ElementAnim> moved;
    for (int i = 0; ctx.anim && i < styled.elements_size(); ++i)
        for (auto it = anim.cbegin(); it != anim.cend(); ++it)
            if (it.key() < s->base_slide().elements_size() && s->base_slide().elements(it.key()).element().uuid().string() == styled.elements(i).element().uuid().string()) moved[i] = *it;
    if (ctx.anim) ctx.anim = &moved;
    render::paintSlide(p, r, styled, ctx);
}
