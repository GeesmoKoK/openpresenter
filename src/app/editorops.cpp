#include "editorops.h"
#include "ctlconfig.h"
#include "settings.h"
#include "docstore.h"
#include "mediathumbs.h"
#include "renderer.h"
#include "rtf.h"
#include "stage.h"
#include "timers.h"
#include "chords.h"
#include "transitions.h"
#include <QQuickWindow>
#include <QDateTime>
#include <QFileInfo>
#include <QClipboard>
#include <QGuiApplication>
#include <QImageReader>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickTextDocument>
#include <QScreen>
#include <QTextBlock>
#include <QTransform>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QMimeData>
#include <QUrl>
#include <numeric>

using namespace rv::data;
using GE = Graphics::Element;
using Shape = Graphics::Path::Shape;

namespace {

QString localFile(const QString &s) { QUrl u(s); return u.isLocalFile() ? u.toLocalFile() : s; }
bool isVideo(const QString &f)
{
    static const QStringList ext = {"mp4", "mov", "m4v", "avi", "mkv", "webm", "mpg", "mpeg", "wmv"};
    return ext.contains(QFileInfo(f).suffix().toLower());
}

QRectF rectOf(const GE &e) { const auto &b = e.bounds(); return {b.origin().x(), b.origin().y(), b.size().width(), b.size().height()}; }
// the upright box around a turned object
QRectF outerOf(const GE &e)
{
    const QRectF r = rectOf(e);
    QTransform t;
    t.translate(r.center().x(), r.center().y());
    t.rotate(e.rotation());
    t.translate(-r.center().x(), -r.center().y());
    return e.rotation() ? t.mapRect(r) : r;
}
void setRect(GE *e, const QRectF &r)
{
    auto *b = e->mutable_bounds();
    b->mutable_origin()->set_x(r.x()); b->mutable_origin()->set_y(r.y());
    b->mutable_size()->set_width(std::max(1.0, r.width())); b->mutable_size()->set_height(std::max(1.0, r.height()));
}
QByteArray rtfOf(const GE &e) { return QByteArray::fromStdString(e.text().rtf_data()); }

// Rich-text inspector values at a cursor
QVariantMap textProps(const QTextCursor &c, bool empty)
{
    QVariantMap p;
    QTextCharFormat cf = c.charFormat();
    QTextBlockFormat bf = c.blockFormat();
    p["font.family"] = empty ? QString("Arial") : cf.fontFamilies().toStringList().value(0);
    p["font.size"] = empty || cf.fontPointSize() <= 0 ? 72.0 : cf.fontPointSize();
    p["bold"] = cf.fontWeight() >= QFont::Bold;
    p["italic"] = cf.fontItalic();
    p["underline"] = cf.fontUnderline();
    p["strike"] = cf.fontStrikeOut();
    p["caps"] = cf.intProperty(rtf::Caps);
    p["superscript"] = cf.verticalAlignment() == QTextCharFormat::AlignSuperScript ? 1 : cf.verticalAlignment() == QTextCharFormat::AlignSubScript ? -1 : 0;
    const QColor fg = empty ? QColor(Qt::white) : cf.foreground().color();
    for (auto [pre, on, look, c] : {std::tuple{QStringLiteral("ul."), cf.fontUnderline(), cf.intProperty(rtf::UnderlineLook), cf.underlineColor()},
                                    std::tuple{QStringLiteral("st."), cf.fontStrikeOut(), cf.intProperty(rtf::StrikeLook), cf.colorProperty(rtf::StrikeColor)}}) {
        if (on && !look) look = 1;
        p[pre + "style"] = on ? look & 15 : 0;
        p[pre + "pattern"] = look >> 4 & 15;
        p[pre + "byWord"] = bool(look >> 8 & 1);
        p[pre + "color"] = c.isValid() ? c : fg;
    }
    p["color"] = empty ? QColor(Qt::white) : cf.foreground().color();
    p["highlight"] = cf.background().style() == Qt::NoBrush ? QColor(Qt::transparent) : cf.background().color();
    p["kerning"] = cf.fontLetterSpacingType() == QFont::AbsoluteSpacing ? cf.fontLetterSpacing() : 0.0;
    p["tstroke.enable"] = cf.textOutline().style() != Qt::NoPen;
    p["tstroke.width"] = cf.textOutline().style() != Qt::NoPen ? cf.textOutline().widthF() : 0.0;
    p["tstroke.color"] = cf.textOutline().style() != Qt::NoPen ? cf.textOutline().color() : QColor(Qt::black);
    Qt::Alignment a = bf.alignment();
    p["align"] = (a & Qt::AlignHCenter) ? 1 : (a & Qt::AlignRight) ? 2 : (a & Qt::AlignJustify) ? 3 : 0;
    p["lineMult"] = bf.lineHeightType() == QTextBlockFormat::ProportionalHeight ? bf.lineHeight() / 100.0 : 1.0;
    p["lineSpacing"] = bf.doubleProperty(rtf::LineLead);
    p["minLine"] = bf.doubleProperty(rtf::LineMin);
    p["maxLine"] = bf.doubleProperty(rtf::LineMax);
    p["spaceBefore"] = bf.topMargin();
    p["spaceAfter"] = bf.bottomMargin();
    p["firstIndent"] = bf.textIndent();
    p["headIndent"] = bf.leftMargin();
    p["tailIndent"] = bf.rightMargin();
    return p;
}

QVariantMap shadowMap(const Graphics::Shadow &s, const QString &pre)
{
    QColor c = pro::color(s.color(), true);
    return {{pre + "enable", s.enable()}, {pre + "color", c.isValid() ? c : QColor(Qt::black)}, {pre + "opacity", s.opacity()},
            {pre + "angle", s.angle()}, {pre + "offset", s.offset()}, {pre + "radius", s.radius()}};
}
bool setShadow(Graphics::Shadow *s, const QString &k, const QVariant &v)
{
    if (k == "enable") {
        s->set_enable(v.toBool());
        if (v.toBool() && s->offset() == 0 && s->radius() == 0) { s->set_opacity(0.75); s->set_angle(315); s->set_offset(5); s->set_radius(5); }
    }
    else if (k == "color") pro::setColor(s->mutable_color(), v.value<QColor>());
    else if (k == "opacity") s->set_opacity(v.toDouble());
    else if (k == "angle") s->set_angle(v.toDouble());
    else if (k == "offset") s->set_offset(v.toDouble());
    else if (k == "radius") s->set_radius(v.toDouble());
    else return false;
    return true;
}

// builds and slide/presentation transitions share the catalogue of Transitions
QVariantMap transitionMap(bool has, const Transition &t, const QString &pre)
{
    const QVariantMap m = has ? Transitions::toMap(t) : QVariantMap(), x = Transitions::textAnimation(has ? t : Transition());
    return {{pre + "enable", has}, {pre + "effect", m.value("type", "dissolve")}, {pre + "duration", has ? t.duration() : 1.0},
            {pre + "direction", m.value("direction")}, {pre + "text", x["type"]}, {pre + "textBy", x["by"]}, {pre + "textDirection", x["direction"]}};
}
void setTransition(Transition *t, const QString &k, const QVariant &v)
{
    if (k == "duration") { t->set_duration(std::max(0.0, v.toDouble())); if (t->has_text_animation()) t->mutable_text_animation()->set_duration(t->duration()); return; }
    if (k.startsWith("text")) {
        QVariantMap x = Transitions::textAnimation(*t);
        x[k == "text" ? "type" : k == "textBy" ? "by" : "direction"] = v;
        if (k == "text" && !t->has_text_animation()) t->set_duration(std::max(t->duration(), 1.5));   // piece after piece needs its time
        Transitions::setTextAnimation(t, x);
        return;
    }
    const Transition::TextAnimation text = t->text_animation();   // another effect for the box keeps the one of the text
    const bool had = t->has_text_animation();
    const QVariantMap m = Transitions::toMap(*t);
    const double d = t->duration() > 0 ? t->duration() : 1;
    Transitions::fromMap(k == "effect" ? Transitions::make(v.toString(), d) : Transitions::make(m.value("type").toString(), d, v.toString()), t);
    if (had) *t->mutable_text_animation() = text;
}
void initTransition(Transition *t) { Transitions::fromMap(Transitions::make("dissolve", 1), t); }

Media::DrawingProperties *drawingOf(Media *m)
{
    switch (m->TypeProperties_case()) {
    case Media::kVideo: return m->mutable_video()->mutable_drawing();
    case Media::kLiveVideo: return m->mutable_live_video()->mutable_drawing();
    case Media::kWebContent: return m->mutable_web_content()->mutable_drawing();
    case Media::kHlsStream: return m->mutable_hls_stream()->mutable_drawing();
    default: return m->mutable_image()->mutable_drawing();
    }
}
const Media::DrawingProperties &drawingOf(const Media &m)
{
    switch (m.TypeProperties_case()) {
    case Media::kVideo: return m.video().drawing();
    case Media::kLiveVideo: return m.live_video().drawing();
    case Media::kWebContent: return m.web_content().drawing();
    case Media::kHlsStream: return m.hls_stream().drawing();
    default: return m.image().drawing();
    }
}

QString fillType(const Graphics::Fill &f)
{
    switch (f.FillType_case()) {
    case Graphics::Fill::kGradient: return "gradient";
    case Graphics::Fill::kMedia: return "media";
    case Graphics::Fill::kBackgroundEffect: return f.backgroundeffect().has_backgroundinvert() ? "invert" : "blur";
    default: return "color";
    }
}

// Documents from newer versions carry a second build order that wins over the first one.
auto *buildOrder(Slide *s) { return s->element_build_order_v2_size() ? s->mutable_element_build_order_v2() : s->mutable_element_build_order(); }
void dropBuild(Slide *s, const UUID &id)
{
    for (auto *order : {s->mutable_element_build_order(), s->mutable_element_build_order_v2()})
        for (int i = order->size() - 1; i >= 0; --i) if (pro::uuid(order->Get(i)) == pro::uuid(id)) order->DeleteSubrange(i, 1);
}

void newElementUuids(Slide::Element &se)
{
    pro::newUuid(se.mutable_element()->mutable_uuid());
    se.clear_build_in();
    se.clear_build_out();
    se.clear_childbuilds();
    if (se.element().fill().has_media()) pro::newUuid(se.mutable_element()->mutable_fill()->mutable_media()->mutable_uuid());
}

// Fragments of [s,e) with their format; collected first because setCharFormat invalidates iterators.
template <class F> void eachFragment(QTextDocument *d, int s, int e, F fn)
{
    struct Piece { int a, z; QTextCharFormat f; };
    QVector<Piece> pieces;
    for (QTextBlock b = d->findBlock(s); b.isValid() && b.position() <= e; b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            QTextFragment fr = it.fragment();
            int a = std::max(s, fr.position()), z = std::min(e, fr.position() + fr.length());
            if (a < z) pieces.push_back({a, z, fr.charFormat()});
        }
    for (auto &p : pieces) {
        fn(p.f);
        QTextCursor c(d);
        c.setPosition(p.a);
        c.setPosition(p.z, QTextCursor::KeepAnchor);
        c.setCharFormat(p.f);
    }
}

// A chord starts on the character after `at` and lasts until the next one, as ProPresenter stores it.
bool setChord(QTextDocument *d, int at, const QString &chord)
{
    static int id = 1 << 20;   // ids only have to differ from their neighbours; store() drops them
    const int last = d->characterCount() - 1;
    if (at < 0 || at >= last) return false;
    QTextCursor c(d);
    auto idAt = [&](int pos) { c.setPosition(pos + 1); return c.charFormat().intProperty(rtf::ChordId); };
    const int here = idAt(at);
    int end = at + 1;
    while (end < last && idAt(end) == here) ++end;
    ++id;
    eachFragment(d, at, end, [&](QTextCharFormat &f) {
        if (chord.isEmpty()) { f.clearProperty(rtf::Chord); f.clearProperty(rtf::ChordId); }
        else { f.setProperty(rtf::Chord, chord); f.setProperty(rtf::ChordId, id); }
    });
    return true;
}

// Visibility conditions as {type, target}: type = kind * 10 + criterion.
using DL = Slide::Element::DataLink;
using Cond = DL::VisibilityLink::Condition;
QVariantMap conditionMap(const Cond &c)
{
    auto m = [](int type, const std::string &target = {}) { return QVariantMap{{"type", type}, {"target", QString::fromStdString(target)}}; };
    switch (c.ConditionType_case()) {
    case Cond::kElementVisibility: return m(10 + c.element_visibility().visibility_criterion(), c.element_visibility().other_element_name());
    case Cond::kTimerVisibility: return m(20 + c.timer_visibility().visibility_criterion(), c.timer_visibility().timer_name());
    case Cond::kVideoCountdownVisibility: return m(30 + c.video_countdown_visibility().visibility_criterion());
    case Cond::kAudioCountdownVisibility: return m(40 + c.audio_countdown_visibility().visibility_criterion());
    case Cond::kCaptureSessionVisibility: return m(50 + c.capture_session_visibility().visibility_criterion());
    case Cond::kVideoInputVisibility: return m(60 + c.video_input_visibility().visibility_criterion(), std::to_string(c.video_input_visibility().video_input_index()));
    default: return m(0);
    }
}
template <class T> void pointTo(const Slide &s, const QString &name, T *link)
{
    link->set_other_element_name(name.toStdString());
    link->clear_other_element_uuid();
    for (const auto &e : s.elements()) if (e.element().name() == name.toStdString()) { *link->mutable_other_element_uuid() = e.element().uuid(); break; }
}
void setCondition(const Slide &s, const QVariantMap &m, Cond *c)
{
    const int type = m.value("type").toInt(), k = type % 10;
    const QString target = m.value("target").toString();
    switch (type / 10) {
    case 2: {
        auto *t = c->mutable_timer_visibility();
        t->set_visibility_criterion(Cond::TimerVisibility::TimerVisibilityCriterion(k));
        t->set_timer_name(target.toStdString());
        if (const QString id = Timers::instance()->uuidByName(target); !id.isEmpty()) t->mutable_timer_uuid()->set_string(id.toStdString());
        break;
    }
    case 3: c->mutable_video_countdown_visibility()->set_visibility_criterion(Cond::VideoCountdownVisibility::VideoCountdownVisibilityCriterion(k)); break;
    case 4: c->mutable_audio_countdown_visibility()->set_visibility_criterion(Cond::AudioCountdownVisibility::AudioCountdownVisibilityCriterion(k)); break;
    case 5: c->mutable_capture_session_visibility()->set_visibility_criterion(Cond::CaptureSessionVisibility::CaptureSessionVisibilityCriterion(k)); break;
    case 6: c->mutable_video_input_visibility()->set_visibility_criterion(Cond::VideoInputVisibility::VideoInputVisibilityCriterion(k)); c->mutable_video_input_visibility()->set_video_input_index(target.toInt()); break;
    default: pointTo(s, target, c->mutable_element_visibility()); c->mutable_element_visibility()->set_visibility_criterion(Cond::ElementVisibility::ElementVisibilityCriterion(k)); break;
    }
}

const QStringList kCharKeys = {"font.family", "font.size", "font.grow", "font.scale", "bold", "italic", "underline", "strike", "caps", "superscript", "color",
                               "highlight", "kerning", "kerning.delta", "tstroke.enable", "tstroke.width", "tstroke.color",
                               "ul.style", "ul.pattern", "ul.byWord", "ul.color", "st.style", "st.pattern", "st.byWord", "st.color"};
const QStringList kBlockKeys = {"align", "lineMult", "lineSpacing", "minLine", "maxLine", "spaceBefore", "spaceAfter", "firstIndent", "headIndent", "tailIndent"};

// a look comes after what it belongs to: "tstroke.color" after "tstroke.enable". A map alone goes by the alphabet
QStringList inOrder(const QVariantMap &style)
{
    QStringList out = kCharKeys + kBlockKeys;
    out.removeIf([&](const QString &k) { return !style.contains(k); });
    for (auto i = style.begin(); i != style.end(); ++i) if (!out.contains(i.key())) out << i.key();
    return out;
}

} // namespace

bool EditorOps::applyTextFormat(QTextDocument *d, int s, int e, const QString &key, const QVariant &v)
{
    if (key == "chord") return setChord(d, s, v.toString().trimmed());
    if (s >= e) { s = 0; e = d->characterCount(); }
    if (kCharKeys.contains(key)) {
        eachFragment(d, s, e, [&](QTextCharFormat &f) {
            const QString ps = f.property(rtf::PsFontName).toString();
            if (key == "font.family") f.setFontFamilies(QStringList{v.toString()});
            else if (key == "font.size") f.setFontPointSize(std::max(1.0, v.toDouble()));
            else if (key == "font.scale") { if (f.fontPointSize() > 0) f.setFontPointSize(std::max(1.0, f.fontPointSize() * v.toDouble())); if (f.fontLetterSpacing() != 0) f.setFontLetterSpacing(f.fontLetterSpacing() * v.toDouble()); }
            else if (key == "font.grow") f.setFontPointSize(std::max(1.0, f.fontPointSize() + v.toDouble()));
            else if (key == "bold") {
                f.setFontWeight(v.toBool() ? QFont::Bold : QFont::Normal);
                if (!v.toBool() && (ps.contains("Bold") || ps.contains("Black"))) f.clearProperty(rtf::PsFontName);
            } else if (key == "italic") {
                f.setFontItalic(v.toBool());
                if (!v.toBool() && (ps.contains("Italic") || ps.contains("Oblique"))) f.clearProperty(rtf::PsFontName);
            } else if (key == "underline") { f.setFontUnderline(v.toBool()); f.clearProperty(rtf::UnderlineLook); }
            else if (key == "strike") { f.setFontStrikeOut(v.toBool()); f.clearProperty(rtf::StrikeLook); }
            else if (key == "caps") {
                const int k = std::clamp(v.toInt(), 0, 4);
                f.setProperty(rtf::Caps, k);
                f.setFontCapitalization(k == 1 ? QFont::AllUppercase : k == 2 ? QFont::SmallCaps : QFont::MixedCase);
            } else if (key == "superscript") {
                f.setVerticalAlignment(v.toInt() > 0 ? QTextCharFormat::AlignSuperScript : v.toInt() < 0 ? QTextCharFormat::AlignSubScript : QTextCharFormat::AlignNormal);
                f.clearProperty(QTextFormat::TextBaselineOffset);
            } else if (key.startsWith("ul.") || key.startsWith("st.")) {
                const bool ul = key.startsWith("ul.");
                if (key.endsWith("color")) { ul ? f.setUnderlineColor(v.value<QColor>()) : f.setProperty(rtf::StrikeColor, v.value<QColor>()); return; }
                const int prop = ul ? rtf::UnderlineLook : rtf::StrikeLook;
                int look = (ul ? f.fontUnderline() : f.fontStrikeOut()) ? std::max(1, f.intProperty(prop)) : 0;
                if (key.endsWith("style")) look = (look & ~15) | std::clamp(v.toInt(), 0, 3);
                else if (!look) return;  // pattern of a line that is not there
                else if (key.endsWith("pattern")) look = (look & ~0xf0) | std::clamp(v.toInt(), 0, 4) << 4;
                else look = (look & 0xff) | int(v.toBool()) << 8;
                const bool on = look & 15;
                ul ? f.setFontUnderline(on) : f.setFontStrikeOut(on);
                if (on && look > 1) f.setProperty(prop, look); else f.clearProperty(prop);
            }
            else if (key == "color") {
                QColor c = v.value<QColor>();
                f.setForeground(c);
                if (f.textOutline().style() != Qt::NoPen) f.setForeground(c); // fill + stroke
            } else if (key == "highlight") {
                QColor c = v.value<QColor>();
                if (c.alpha() == 0) f.clearBackground(); else f.setBackground(c);
            } else if (key == "kerning" || key == "kerning.delta") {
                f.setFontLetterSpacingType(QFont::AbsoluteSpacing);
                f.setFontLetterSpacing(key == "kerning" ? v.toDouble() : f.fontLetterSpacing() + v.toDouble());
            } else if (key == "tstroke.enable") {
                if (v.toBool()) f.setTextOutline(QPen(Qt::black, std::max(1.0, f.fontPointSize() * 0.03)));
                else f.setTextOutline(Qt::NoPen);
            } else if (key == "tstroke.width") {
                QPen p = f.textOutline();
                if (p.style() == Qt::NoPen) p = QPen(Qt::black);
                p.setWidthF(v.toDouble());
                f.setTextOutline(v.toDouble() > 0 ? p : QPen(Qt::NoPen));
            } else if (key == "tstroke.color") {
                QPen p = f.textOutline();
                if (p.style() == Qt::NoPen) p = QPen(Qt::black, std::max(1.0, f.fontPointSize() * 0.03));
                p.setColor(v.value<QColor>());
                f.setTextOutline(p);
            }
        });
        return true;
    }
    if (kBlockKeys.contains(key)) {
        for (QTextBlock b = d->findBlock(s); b.isValid() && b.position() <= e; b = b.next()) {
            QTextBlockFormat bf = b.blockFormat();
            if (key == "align") {
                static const Qt::Alignment al[] = {Qt::AlignLeft, Qt::AlignHCenter, Qt::AlignRight, Qt::AlignJustify};
                bf.setAlignment(al[std::clamp(v.toInt(), 0, 3)]);
            } else if (key == "lineMult") bf.setLineHeight(v.toDouble() * 100, QTextBlockFormat::ProportionalHeight);
            else if (key == "lineSpacing" || key == "minLine" || key == "maxLine") {
                const int prop = key == "lineSpacing" ? rtf::LineLead : key == "minLine" ? rtf::LineMin : rtf::LineMax;
                if (v.toDouble() != 0) bf.setProperty(prop, v.toDouble()); else bf.clearProperty(prop);
            }
            else if (key == "spaceBefore") bf.setTopMargin(v.toDouble());
            else if (key == "spaceAfter") bf.setBottomMargin(v.toDouble());
            else if (key == "firstIndent") bf.setTextIndent(v.toDouble());
            else if (key == "headIndent") bf.setLeftMargin(v.toDouble());
            else if (key == "tailIndent") bf.setRightMargin(v.toDouble());
            QTextCursor c(d);
            c.setPosition(b.position());
            c.setBlockFormat(bf);
        }
        return true;
    }
    return false;
}

EditorOps *EditorOps::instance()
{
    static EditorOps *s = new EditorOps;
    return s;
}

EditorOps::EditorOps(QObject *parent) : QObject(parent)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(400);
    connect(&m_saveTimer, &QTimer::timeout, this, &EditorOps::flush);
    connect(DocStore::instance(), &DocStore::documentRenamed, this, [this](const QString &from, const QString &to) {
        if (m_pending.remove(from)) m_pending.insert(to);
        if (m_known.contains(from)) m_known[to] = m_known.take(from);
        for (auto *l : {&m_undo, &m_redo}) for (Snap &s : *l) if (s.path == from) s.path = to;   // documentChanged drops them: they have the old name
        if (m_path == from) { m_path = to; emit targetChanged(); }
    });
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) {
        if (!m_own) changedElsewhere(p);
        else if (m_known.contains(p)) m_known[p] = stateOf(p);
        if (p == m_path) refresh();
    });
    connect(qGuiApp, &QGuiApplication::aboutToQuit, this, [this] { endText(true); flush(); });
    qGuiApp->installEventFilter(this);
}

// A field that is being typed in; of a number box the whole box, which has the focus again when only its text gives it away.
// Not one in a popup: a dialog minds its own fields. Text on a slide (TextEdit) keeps its selection for the inspector, and so
// do the blocks of Reflow (keepsTyping).
static QQuickItem *typedField(QQuickWindow *w)
{
    auto *f = w ? w->activeFocusItem() : nullptr;
    if (!f || !(f->inherits("QQuickTextInput") || f->inherits("QQuickTextArea") || f->inherits("QQuickSpinBox")) || f->property("keepsTyping").toBool()) return nullptr;
    for (auto *i = f; i; i = i->parentItem()) if (i->inherits("QQuickOverlay")) return nullptr;
    if (auto *box = f->parentItem(); box && box->inherits("QQuickSpinBox")) return box;
    return f;
}

// Fields save when they lose the focus, and while they have it the keys are theirs. Rows and slides take no focus when they
// are clicked, so a click anywhere else in the window ends the typing first; so does closing the window.
// On aboutToQuit the windows are closed already and have no focus to lose.
bool EditorOps::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Quit && o == qGuiApp) {
        const auto windows = QGuiApplication::allWindows();
        for (QWindow *w : windows)
            if (auto *q = qobject_cast<QQuickWindow *>(w); q && q->activeFocusItem() && q->activeFocusItem()->property("cursorPosition").isValid()) q->contentItem()->forceActiveFocus();
    } else if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::Close) {
        auto *w = qobject_cast<QQuickWindow *>(o);
        auto *f = typedField(w);
        if (!f) return false;
        if (e->type() == QEvent::MouseButtonPress) {
            const QPointF at = static_cast<QMouseEvent *>(e)->scenePosition();
            auto in = [&](QQuickItem *i) { return i && i->isVisible() && i->contains(i->mapFromScene(at)); };
            if (in(f) || in(w->property("menuBar").value<QQuickItem *>())) return false;   // Edit ▸ Paste is for the field
        }
        f->setFocus(false, Qt::MouseFocusReason);   // the root item would hand it back to the field
    }
    return false;
}

qreal EditorOps::dpi() const
{
    auto *s = QGuiApplication::primaryScreen();
    return s ? s->logicalDotsPerInchY() : 96;
}

void EditorOps::setPath(const QString &p)
{
    if (p == m_path) return;
    endText(true);
    flush();
    if (lastOf(m_undo, m_path) < 0 && lastOf(m_redo, m_path) < 0) m_known.remove(m_path);
    m_path = p;
    if (!p.isEmpty() && !m_known.contains(p)) m_known.insert(p, stateOf(p));
    m_cue = -1;
    m_sel.clear();
    emit targetChanged();
    emit selectionChanged();
    emit undoChanged();
    refresh();
}

void EditorOps::setCue(int c)
{
    if (c == m_cue) return;
    endText(true);
    m_cue = c;
    m_sel.clear();
    emit targetChanged();
    emit selectionChanged();
    refresh();
}

void EditorOps::setSelection(const QVariantList &s)
{
    if (s == m_sel) return;
    if (m_editIndex >= 0 && !s.contains(m_editIndex)) endText(true);
    m_sel = s;
    emit selectionChanged();
    refresh();
}

Presentation *EditorOps::doc() const { return DocStore::instance()->get(m_path); }
PresentationSlide *EditorOps::pslide() const
{
    auto *p = doc();
    if (!p || m_cue < 0 || m_cue >= p->cues_size()) return nullptr;
    return pro::mutableSlideOf(p->mutable_cues(m_cue));
}
Slide *EditorOps::slide() const { auto *ps = pslide(); return ps ? ps->mutable_base_slide() : nullptr; }

QSizeF EditorOps::slideSize() const
{
    auto *s = slide();
    return s ? render::slideSize(*s) : QSizeF(1920, 1080);
}

QList<int> EditorOps::selIdx() const
{
    QList<int> r;
    auto *s = slide();
    for (const auto &v : m_sel)
        if (s && v.toInt() >= 0 && v.toInt() < s->elements_size()) r << v.toInt();
    std::sort(r.begin(), r.end());
    return r;
}

void EditorOps::snap(const QString &merge)
{
    auto *p = doc();
    if (!p) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!merge.isEmpty() && merge == m_lastMerge && (m_gesture || now - m_lastTime < 1500)) { m_lastTime = now; return; }
    m_lastMerge = merge;
    m_lastTime = now;
    Snap s{m_path, m_cue, {}};
    p->SerializeToString(&s.data);
    m_undo.push_back(std::move(s));
    // ponytail: whole-document snapshots, 60 deep; switch to per-slide diffs if documents get huge
    if (m_undo.size() > 60) m_undo.removeFirst();
    m_redo.removeIf([&](const Snap &r) { return r.path == m_path; });
    emit undoChanged();
}

std::string EditorOps::stateOf(const QString &path)
{
    std::string out;
    auto *p = DocStore::instance()->get(path);
    if (!p) return out;
    const auto date = std::exchange(*p->mutable_last_modified_date(), {});   // every save changes it
    p->SerializeToString(&out);
    *p->mutable_last_modified_date() = date;
    return out;
}

// An action, a transition, an arrangement...: changed by other code than this. It becomes a step like ours, since our
// whole-document snapshots would revert it unseen.
// ponytail: an edit of ours less than 400 ms before (not flushed yet) goes into the same step
void EditorOps::changedElsewhere(const QString &path)
{
    const auto known = m_known.find(path);
    if (known == m_known.end() || ctl::isScratch(path) || !DocStore::instance()->isDirty(path)) {   // drawn or read again: another document
        auto stale = [&](const Snap &s) { return s.path == path; };
        m_undo.removeIf(stale);
        m_redo.removeIf(stale);
        m_lastMerge.clear();
        if (known != m_known.end()) *known = stateOf(path);
        emit undoChanged();
        return;
    }
    std::string now = stateOf(path);
    if (now == *known) return;
    const QString merge = "elsewhere:" + path;
    const qint64 time = QDateTime::currentMSecsSinceEpoch();
    if (m_lastMerge != merge || time - m_lastTime >= 300) {   // a slider that is dragged is one step
        m_undo.push_back({path, path == m_path ? m_cue : -1, std::move(*known)});
        if (m_undo.size() > 60) m_undo.removeFirst();
    }
    m_lastMerge = merge;
    m_lastTime = time;
    *known = std::move(now);
    m_redo.removeIf([&](const Snap &r) { return r.path == path; });
    emit undoChanged();
}

void EditorOps::edited()
{
    m_pending.insert(m_path);
    m_saveTimer.start();
    refresh();
    emit slideEdited(m_path);
}

void EditorOps::flush()
{
    m_saveTimer.stop();
    const auto pending = m_pending;
    m_pending.clear();
    m_own = true;
    for (const QString &p : pending) {
        DocStore::instance()->touch(p);
        DocStore::instance()->save(p);
    }
    m_own = false;
}

void EditorOps::editDocument(const QString &path, const QString &merge, const std::function<void(Presentation &)> &fn)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return;
    endText(true);
    const QString keep = std::exchange(m_path, path);   // snap() records the document it is pointed at
    snap(merge);
    m_path = keep;
    fn(*p);
    m_pending.insert(path);
    m_saveTimer.start();
    refresh();
    emit slideEdited(path);
}

void EditorOps::beginSlideOp(const QString &path)
{
    endText(true);
    const QString keep = m_path;
    if (!path.isEmpty()) m_path = path;
    m_ops.push_back({m_path, stateOf(m_path), m_redo});
    snap();
    m_path = keep;
    m_own = true;
    DocStore::instance()->hold();
}

void EditorOps::endSlideOp()
{
    DocStore::instance()->release();
    m_own = false;
    if (m_ops.isEmpty()) return;
    const SlideOp op = m_ops.takeLast();
    if (op.state.empty() || m_undo.isEmpty() || m_undo.last().path != op.path || stateOf(op.path) != op.state) return;
    m_undo.removeLast();   // nothing was changed (a field left as it was): no step that undoes nothing
    m_redo = op.redo;
    emit undoChanged();
}

QString EditorOps::env(const QString &name) const
{
    return name.startsWith("OPENPRESENTER_") ? Prefs::env(name.mid(14)) : qEnvironmentVariable(qPrintable(name));
}

int EditorOps::formatSlides(const QString &path, const QVariantList &cues, const QVariantMap &style)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || style.isEmpty()) return 0;
    endText(true);
    m_lastMerge.clear();
    const QString keep = std::exchange(m_path, path);   // snap() records the document it is pointed at
    snap();
    m_path = keep;
    QList<int> which;
    for (const QVariant &c : cues) which << c.toInt();
    if (which.isEmpty()) for (int i = 0; i < p->cues_size(); ++i) which << i;
    int n = 0;
    for (int i : which) {
        if (i < 0 || i >= p->cues_size()) continue;
        auto *ps = pro::mutableSlideOf(p->mutable_cues(i));
        if (!ps) continue;
        auto *s = ps->mutable_base_slide();
        for (auto &se : *s->mutable_elements()) {
            if (!se.element().has_text()) continue;
            for (const QString &k : inOrder(style)) setElementProp(*s, se, k, style[k]);
            ++n;
        }
    }
    m_pending.insert(path);
    m_saveTimer.start();
    refresh();
    emit slideEdited(path);
    return n;
}

QVariantMap EditorOps::slideTextStyle(const QString &path, int cue) const
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return {};
    for (int i = std::max(0, cue); i < p->cues_size(); ++i) {
        if (auto *ps = pro::mutableSlideOf(p->mutable_cues(i)))
            for (const auto &se : ps->base_slide().elements())
                if (se.element().has_text()) return elementProps(se);
        if (cue >= 0) break;
    }
    return {};
}

// Only the document in view: an undo that changes another one, perhaps on air, goes unseen.
qsizetype EditorOps::lastOf(const QVector<Snap> &l, const QString &path) const
{
    const QString &p = path.isEmpty() ? m_path : path;
    for (qsizetype i = l.size() - 1; i >= 0; --i) if (p.isEmpty() || l[i].path == p) return i;
    return -1;
}

void EditorOps::restore(QVector<Snap> &from, QVector<Snap> &to, const QString &path)
{
    endText(true);
    const qsizetype i = lastOf(from, path);
    if (i < 0) return;
    const Snap s = from.takeAt(i);
    auto *p = DocStore::instance()->get(s.path);
    if (!p) return;
    Snap cur{s.path, s.cue, {}};
    p->SerializeToString(&cur.data);
    to.push_back(std::move(cur));
    p->ParseFromString(s.data);
    m_lastMerge.clear();
    emit undoChanged();
    if (s.path == m_path && s.cue >= 0 && s.cue != m_cue) { m_cue = s.cue; m_sel.clear(); emit targetChanged(); emit selectionChanged(); }
    m_pending.insert(s.path);
    refresh();
    emit slideEdited(s.path);
    m_own = true;
    DocStore::instance()->touch(s.path);   // the slide view follows at once: its next command must not work on the old order
    m_own = false;
    m_saveTimer.start();
}

// ------------------------------------------------------------------ reading

void EditorOps::refresh()
{
    m_elements.clear();
    auto *s = slide();
    if (s) {
        for (int i = 0; i < s->elements_size(); ++i) {
            const GE &e = s->elements(i).element();
            QRectF r = rectOf(e);
            bool hasText = e.has_text() && !rtf::toPlainText(rtfOf(e)).isEmpty();
            QString kind = hasText ? "text" : e.fill().has_media() ? "media" : "shape";
            bool overflow = false;
            if (hasText && e.text().scale_behavior() == Graphics::Text::SCALE_BEHAVIOR_NONE) {
                QTextDocument d;
                const auto &m = e.text().margins();
                render::layoutText(e.text(), &d, std::max(1.0, r.width() - m.left() - m.right()));
                overflow = d.size().height() > r.height() - m.top() - m.bottom() + 1;
            }
            m_elements << QVariantMap{{"x", r.x()}, {"y", r.y()}, {"w", r.width()}, {"h", r.height()}, {"rotation", e.rotation()},
                                      {"name", QString::fromStdString(e.name())}, {"locked", e.locked()}, {"hidden", e.hidden()},
                                      {"kind", kind}, {"overflow", overflow}, {"aspectLock", e.aspect_ratio_locked()}};
        }
    }
    // drop selection entries that no longer exist
    QVariantList sel;
    for (const auto &v : m_sel) if (v.toInt() >= 0 && v.toInt() < m_elements.size()) sel << v;
    if (sel != m_sel) { m_sel = sel; emit selectionChanged(); }
    emit elementsChanged();

    QVariantMap p;
    auto idx = selIdx();
    if (s && !idx.isEmpty()) p = elementProps(s->elements(idx.first()));
    p["selected"] = idx.size();
    if (auto *ps = pslide()) {
        const Slide &b = ps->base_slide();
        QSizeF sz = render::slideSize(b);
        p["slide.bg.enable"] = b.draws_background_color();
        p["slide.bg.color"] = b.has_background_color() ? pro::color(b.background_color()) : QColor(Qt::black);
        p["slide.w"] = sz.width();
        p["slide.h"] = sz.height();
        p["slide.notes"] = rtf::toPlainText(QByteArray::fromStdString(ps->notes().rtf_data()));
        QString label;
        for (const auto &a : doc()->cues(m_cue).actions()) if (a.has_slide()) label = QString::fromStdString(a.label().text());
        p["slide.label"] = label;
        p.insert(transitionMap(ps->has_transition(), ps->transition(), "slide.trans."));
        QVariantList guides;
        for (const auto &g : b.guidelines())
            guides << QVariantMap{{"vertical", g.orientation() == AlignmentGuide::GUIDELINE_ORIENTATION_VERTICAL}, {"location", g.location()}};
        p["slide.guides"] = guides;
        QVariantList order;
        for (const auto &id : *buildOrder(ps->mutable_base_slide()))
            for (const auto &se : b.elements()) {
                const bool in = pro::uuid(se.build_in().uuid()) == pro::uuid(id), out = pro::uuid(se.build_out().uuid()) == pro::uuid(id);
                if ((in && se.has_build_in()) || (out && se.has_build_out()))
                    order << QVariantMap{{"name", QString::fromStdString(se.element().name())}, {"dir", in ? tr("In") : tr("Out")},
                                         {"effect", QString::fromStdString((in ? se.build_in() : se.build_out()).transition().effect().name())}};
            }
        p["slide.buildOrder"] = order;
    }
    if (auto *d = doc()) {
        p["pres.bg.enable"] = d->background().is_enabled();
        p["pres.bg.color"] = d->background().has_color() ? pro::color(d->background().color()) : QColor(Qt::black);
        if (const auto &g = d->background().gradient(); d->background().has_gradient()) {
            p["pres.bg.type"] = 1;
            p["pres.bg.angle"] = g.angle();
            p["pres.bg.c0"] = g.stops_size() ? pro::color(g.stops(0).color()) : QColor(Qt::black);
            p["pres.bg.c1"] = g.stops_size() > 1 ? pro::color(g.stops(g.stops_size() - 1).color()) : QColor(Qt::black);
        } else p["pres.bg.type"] = 0;
        p["pres.category"] = QString::fromStdString(d->category());
        p["pres.notes"] = QString::fromStdString(d->notes());
        const auto &c = d->ccli();
        p["pres.ccli.author"] = QString::fromStdString(c.author());
        p["pres.ccli.artist"] = QString::fromStdString(c.artist_credits());
        p["pres.ccli.title"] = QString::fromStdString(c.song_title());
        p["pres.ccli.publisher"] = QString::fromStdString(c.publisher());
        p["pres.ccli.year"] = c.copyright_year();
        p["pres.ccli.number"] = c.song_number();
        p["pres.ccli.display"] = c.display();
        p["pres.ccli.album"] = QString::fromStdString(c.album());
        p["pres.key.original"] = chords::keyName(d->music(), false);
        p["pres.key.user"] = chords::keyName(d->music(), true);
        p["pres.dest"] = int(d->content_destination());
        p["pres.duration"] = d->slide_show_duration();
        p["pres.chordChart"] = pro::resolveUrl(d->chord_chart());
        p.insert(transitionMap(d->has_transition(), d->transition(), "pres.trans."));
        QSizeF sz(1920, 1080);
        for (const auto &cue : d->cues()) if (auto *ps = pro::slideOf(cue)) { sz = render::slideSize(ps->base_slide()); break; }
        p["pres.w"] = sz.width();
        p["pres.h"] = sz.height();
    }
    m_props = p;
    emit propsChanged();
}

QVariantMap EditorOps::elementProps(const Slide::Element &se)
{
    const GE &e = se.element();
    QRectF r = rectOf(e);
    QVariantMap p{{"name", QString::fromStdString(e.name())}, {"x", r.x()}, {"y", r.y()}, {"w", r.width()}, {"h", r.height()},
                  {"rotation", e.rotation()}, {"opacity", e.opacity() > 0 ? e.opacity() : 1.0}, {"locked", e.locked()},
                  {"hidden", e.hidden()}, {"aspectLock", e.aspect_ratio_locked()}, {"flip", int(e.flipmode())}};
    const auto &sh = e.path().shape();
    p["shape"] = int(sh.type() == Shape::TYPE_UNKNOWN ? Shape::TYPE_RECTANGLE : sh.type());
    p["roundness"] = sh.rounded_rectangle().roundness();
    p["sides"] = sh.polygon().number_sides() ? sh.polygon().number_sides() : 6u;
    p["points"] = sh.star().number_points() ? sh.star().number_points() : 5u;
    p["inner"] = sh.star().inner_radius() > 0 ? sh.star().inner_radius() : 0.4;
    // fill
    const auto &f = e.fill();
    p["fill.enable"] = f.enable();
    p["fill.type"] = fillType(f);
    p["fill.color"] = f.has_color() ? pro::color(f.color()) : QColor(Qt::white);
    const auto &g = f.gradient();
    p["grad.type"] = int(g.type());
    p["grad.angle"] = g.angle();
    p["grad.length"] = g.length() > 0 ? g.length() : 1.0;
    p["grad.c0"] = g.stops_size() ? pro::color(g.stops(0).color()) : QColor(Qt::black);
    p["grad.c1"] = g.stops_size() > 1 ? pro::color(g.stops(g.stops_size() - 1).color()) : QColor(Qt::white);
    p["grad.count"] = std::max(2, g.stops_size());
    for (int i = 0; i < g.stops_size(); ++i) { p[QString("grad.s%1").arg(i)] = pro::color(g.stops(i).color()); p[QString("grad.p%1").arg(i)] = g.stops(i).position(); }
    p["blur.amount"] = f.backgroundeffect().backgroundblur().blur_amount();
    p["blur.saturation"] = f.backgroundeffect().backgroundblur().saturation();
    const auto &dr = drawingOf(f.media());
    p["media.file"] = f.has_media() ? pro::resolveUrl(f.media().url(), DocStore::instance()->mediaDirs()) : QString();
    p["media.kind"] = f.media().has_video() ? "video" : f.media().has_live_video() ? "liveVideo" : f.media().has_web_content() ? "web" : "image";
    p["media.web"] = QString::fromStdString(f.media().web_content().url().absolute_string());
    p["media.input"] = f.media().live_video().live_video().live_video_index();
    p["media.scale"] = int(dr.scale_behavior());
    p["media.align"] = int(dr.scale_alignment());
    p["media.flipH"] = dr.flipped_horizontally();
    p["media.flipV"] = dr.flipped_vertically();
    p["media.blur"] = dr.is_blurred();
    p["media.rotation"] = int(dr.native_rotation());
    p["media.crop"] = dr.crop_enable();
    p["media.cropL"] = dr.crop_insets().left();
    p["media.cropR"] = dr.crop_insets().right();
    p["media.cropT"] = dr.crop_insets().top();
    p["media.cropB"] = dr.crop_insets().bottom();
    p["media.invert"] = dr.alpha_inverted();
    // stroke / shadow / feather
    const auto &st = e.stroke();
    p["stroke.enable"] = st.enable();
    p["stroke.style"] = int(st.style());
    p["stroke.width"] = st.width();
    p["stroke.color"] = st.has_color() ? pro::color(st.color()) : QColor(Qt::white);
    p.insert(shadowMap(e.shadow(), "shadow."));
    p["feather.enable"] = e.feather().enable();
    p["feather.style"] = int(e.feather().style());
    p["feather.radius"] = e.feather().radius();
    // text (rich text from the RTF, the rest from Graphics.Text)
    const auto &t = e.text();
    p["hasText"] = e.has_text();
    QTextDocument d;
    rtf::load(t, &d);
    QTextCursor c(&d);
    c.movePosition(QTextCursor::End);
    p.insert(textProps(c, d.isEmpty()));
    const auto &at = t.attributes();
    p["ligature"] = int(at.ligature_style());
    const auto &para = at.paragraph_style();
    p["tabInterval"] = para.default_tab_interval();
    p["list.enable"] = para.text_list().is_enabled();
    p["list.type"] = int(para.text_list().number_type());
    p["list.prefix"] = QString::fromStdString(para.text_list().prefix());
    p["list.suffix"] = QString::fromStdString(para.text_list().postfix());
    p["list.start"] = para.text_list().starting_number();
    int fc = at.fill_case();
    p["tfill.type"] = fc == Graphics::Text::Attributes::kTextGradientFill ? "gradient" : fc == Graphics::Text::Attributes::kCutOutFill ? "cutout"
                    : fc == Graphics::Text::Attributes::kMediaFill ? "media"
                    : fc == Graphics::Text::Attributes::kBackgroundEffect ? (at.background_effect().has_backgroundinvert() ? "invert" : "blur") : "color";
    p["tgrad.c0"] = at.text_gradient_fill().gradient().stops_size() ? pro::color(at.text_gradient_fill().gradient().stops(0).color()) : QColor(Qt::white);
    p["tgrad.c1"] = at.text_gradient_fill().gradient().stops_size() > 1 ? pro::color(at.text_gradient_fill().gradient().stops(1).color()) : QColor(Qt::black);
    p["tgrad.angle"] = at.text_gradient_fill().gradient().angle();
    p["tgrad.stretch"] = at.text_gradient_fill().stretch_to_document_bounds();
    p["valign"] = int(t.vertical_alignment());
    p["scale"] = int(t.scale_behavior());
    p["ml"] = t.margins().left();
    p["mr"] = t.margins().right();
    p["mt"] = t.margins().top();
    p["mb"] = t.margins().bottom();
    p["transform"] = int(t.transform());
    p["delim"] = QString::fromStdString(t.transformdelimiter());
    p.insert(shadowMap(t.shadow(), "tshadow."));
    p["chord.enable"] = t.chord_pro().enabled();
    p["chord.notation"] = int(t.chord_pro().notation());
    p["chord.color"] = t.chord_pro().has_color() ? pro::color(t.chord_pro().color()) : QColor(Qt::white);
    const auto &lm = e.text_line_mask();
    p["lmask.enable"] = lm.enabled();
    p["lmask.style"] = int(lm.mask_style());
    p["lmask.height"] = lm.height_offset();
    p["lmask.vertical"] = lm.vertical_offset();
    p["lmask.width"] = lm.width_offset();
    p["lmask.horizontal"] = lm.horizontal_offset();
    // Slide.Element
    const auto &sc = se.text_scroller();
    p["scroll.enable"] = sc.should_scroll();
    p["scroll.rate"] = sc.scroll_rate();
    p["scroll.repeat"] = sc.should_repeat();
    p["scroll.distance"] = sc.repeat_distance();
    p["scroll.dir"] = int(sc.scrolling_direction());
    p["scroll.offscreen"] = sc.starts_off_screen();
    p["scroll.fadeL"] = sc.fade_left();
    p["scroll.fadeR"] = sc.fade_right();
    for (auto [pre, has, b] : {std::tuple{QStringLiteral("buildIn."), se.has_build_in(), &se.build_in()},
                               std::tuple{QStringLiteral("buildOut."), se.has_build_out(), &se.build_out()}}) {
        p.insert(transitionMap(has, b->transition(), pre));
        p[pre + "start"] = int(b->start());
        p[pre + "delay"] = b->delaytime();
    }
    p["reveal"] = int(se.reveal_type());
    p["revealFrom"] = se.reveal_from_index();
    QString ticker;
    for (const auto &dl : se.data_links()) if (dl.has_ticker()) ticker = QString::fromStdString(dl.ticker().text_type().text());
    p["ticker"] = ticker;
    const QString kind = StageLayouts::kindOf(se);
    if (const QVariantMap f = StageLayouts::timerFormat(se); !f.isEmpty()) p["link.timerFormat"] = f;
    if (const QVariantList l = StageLayouts::linkOptions(se); !l.isEmpty()) p["link.options"] = l;
    p["link"] = kind == "text" || kind == "shape" ? QString() : kind;
    QVariantList conditions;
    for (const auto &dl : se.data_links()) {
        if (dl.has_timer_text()) p["link.timer"] = QString::fromStdString(dl.timer_text().timer_name());
        if (dl.has_timer_text()) p["link.triggers"] = timermath::triggersText(dl.timer_text().color_triggers());
        if (dl.has_video_countdown()) p["link.triggers"] = timermath::triggersText(dl.video_countdown().color_triggers());
        if (dl.has_audio_countdown()) p["link.triggers"] = timermath::triggersText(dl.audio_countdown().color_triggers());
        if (dl.has_clock_text()) p["link.format"] = QString::fromStdString(dl.clock_text().clock_format_string());
        if (dl.has_alternate_text()) { p["link.element"] = QString::fromStdString(dl.alternate_text().other_element_name()); p["link.transform"] = int(dl.alternate_text().text_transform()); }
        if (dl.has_file_feed()) p["link.file"] = pro::resolveUrl(dl.file_feed().url());
        if (!dl.has_visibility_link()) continue;
        p["vis.mode"] = int(dl.visibility_link().visibility_criterion());
        for (const auto &c : dl.visibility_link().conditions()) conditions << conditionMap(c);
    }
    p["vis"] = conditions;
    return p;
}

// ------------------------------------------------------------------ writing

QVariantMap EditorOps::textStyle() const
{
    const QVariantMap p = props();
    QVariantMap out;
    for (const QString &k : kCharKeys + kBlockKeys) if (p.contains(k) && p[k].isValid() && !p[k].isNull()) out[k] = p[k];
    return out;
}

// What is drawn has a paragraph's extra line height above its letters, the field below them: how much lower to put the field.
// ponytail: by the first line; paragraphs with different line heights in one box still move a little
double EditorOps::textShift(QQuickTextDocument *qd)
{
    const QTextBlock b = qd ? qd->textDocument()->begin() : QTextBlock();
    if (!b.isValid() || !b.layout()->lineCount() || b.blockFormat().lineHeightType() != QTextBlockFormat::ProportionalHeight || b.blockFormat().lineHeight() == 100) return 0;
    const QTextLine line = b.layout()->lineAt(0);
    return line.height() * b.blockFormat().lineHeight() / 100 * 0.8 - line.ascent() - std::max(0.0, line.leading());   // as Qt places a line of fixed height
}

// the field's own paste drops the paragraph's alignment, and for plain text the font and size
void EditorOps::pasteText(QQuickTextDocument *qd, int start, int end)
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!qd || !mime || !(mime->hasHtml() || mime->hasText())) return;
    QTextCursor c(qd->textDocument());
    const int last = qd->textDocument()->characterCount() - 1;
    start = std::clamp(start, 0, last);
    end = std::clamp(end, start, last);
    c.setPosition(end > start ? start + 1 : start);        // the format of the first letter that is replaced
    const QTextCharFormat letters = c.charFormat();
    c.setPosition(start);
    const QTextBlockFormat paragraph = c.blockFormat();
    c.setPosition(end, QTextCursor::KeepAnchor);
    c.beginEditBlock();
    if (mime->hasHtml()) c.insertFragment(QTextDocumentFragment::fromHtml(mime->html()));
    else c.insertText(mime->text(), letters);
    QTextCursor first(qd->textDocument());
    first.setPosition(start);
    if (mime->hasHtml()) {
        first.setBlockFormat(paragraph);
        // what it does not say comes from its place: without a colour it would be stored black
        eachFragment(qd->textDocument(), start, c.position(), [&](QTextCharFormat &f) {
            if (f.foreground().style() == Qt::NoBrush) f.setForeground(letters.foreground().style() == Qt::NoBrush ? QBrush(Qt::white) : letters.foreground());
            if (f.fontPointSize() <= 0 && letters.fontPointSize() > 0) f.setFontPointSize(letters.fontPointSize());
            if (f.fontFamilies().toStringList().isEmpty() && !letters.fontFamilies().toStringList().isEmpty()) f.setFontFamilies(letters.fontFamilies().toStringList());
        });
    }
    else {
        first.setPosition(c.position(), QTextCursor::KeepAnchor);
        first.setBlockFormat(paragraph);
    }
    c.endEditBlock();
}

void EditorOps::pastePlain()
{
    if (!m_editDoc || m_editIndex < 0) return;
    QTextCursor c(m_editDoc->textDocument());
    const int last = m_editDoc->textDocument()->characterCount() - 1;
    c.setPosition(std::clamp(m_selStart, 0, last));
    c.setPosition(std::clamp(m_selEnd, 0, last), QTextCursor::KeepAnchor);
    c.insertText(QGuiApplication::clipboard()->text());
}

void EditorOps::setProp(const QString &key, const QVariant &value)
{
    if (key == "textStyle" && m_editDoc && m_editIndex >= 0) { const auto m = value.toMap(); for (const QString &k : inOrder(m)) setProp(k, m[k]); return; }
    if (key.startsWith("slide.")) { if (!slide()) return; snap(key); setSlideProp(key.mid(6), value); edited(); return; }
    if (key.startsWith("pres.")) { if (!doc()) return; snap(key); setPresProp(key.mid(5), value); edited(); return; }
    if (m_editDoc && m_editIndex >= 0 && (key == "chord" || kCharKeys.contains(key) || kBlockKeys.contains(key))) {
        applyTextFormat(m_editDoc->textDocument(), m_selStart, m_selEnd, key, value);
        setTextSelection(m_selStart, m_selEnd); // refresh the inspector
        return;
    }
    auto *s = slide();
    auto idx = selIdx();
    if (!s || idx.isEmpty()) return;
    static const QSet<QString> place = {"x", "y", "w", "h", "rotation"};
    if (place.contains(key)) {
        const QPointF from = rectOf(s->elements(idx.first()).element()).topLeft();   // the values in the inspector
        const bool several = idx.size() > 1;
        idx.removeIf([&](int i) { return s->elements(i).element().locked(); });
        if (idx.isEmpty()) return;
        if (several && (key == "x" || key == "y")) {   // together, as they stand
            const double d = value.toDouble() - (key == "x" ? from.x() : from.y());
            snap(key + QString::number(m_cue));
            for (int i : idx) { auto *e = s->mutable_elements(i)->mutable_element(); setRect(e, rectOf(*e).translated(key == "x" ? d : 0, key == "y" ? d : 0)); }
            edited();
            return;
        }
    }
    snap(key + QString::number(m_cue));
    const QVariantMap all = key == "textStyle" ? value.toMap() : QVariantMap{{key, value}};
    for (int i : idx) for (const QString &k : inOrder(all)) setElementProp(*s, *s->mutable_elements(i), k, all[k]);
    edited();
}

void EditorOps::setElementProp(Slide &s, Slide::Element &se, const QString &k, const QVariant &v)
{
    GE &e = *se.mutable_element();
    QRectF r = rectOf(e);
    // geometry & transform
    if (k == "name") e.set_name(v.toString().toStdString());
    else if (k == "x") { r.moveLeft(v.toDouble()); setRect(&e, r); }
    else if (k == "y") { r.moveTop(v.toDouble()); setRect(&e, r); }
    else if (k == "w") { double nw = v.toDouble(); if (e.aspect_ratio_locked() && r.width() > 0) r.setHeight(r.height() * nw / r.width()); r.setWidth(nw); setRect(&e, r); }
    else if (k == "h") { double nh = v.toDouble(); if (e.aspect_ratio_locked() && r.height() > 0) r.setWidth(r.width() * nh / r.height()); r.setHeight(nh); setRect(&e, r); }
    else if (k == "rotation") e.set_rotation(v.toDouble());
    else if (k == "opacity") e.set_opacity(std::max(0.001, v.toDouble())); // 0 reads as "unset" in PP files
    else if (k == "locked") e.set_locked(v.toBool());
    else if (k == "hidden") e.set_hidden(v.toBool());
    else if (k == "aspectLock") e.set_aspect_ratio_locked(v.toBool());
    else if (k == "flip") e.set_flipmode(GE::FlipMode(std::clamp(v.toInt(), 0, 3)));
    // shape
    else if (k == "shape") {
        auto *sh = e.mutable_path()->mutable_shape();
        sh->set_type(Shape::Type(v.toInt()));
        if (v.toInt() == Shape::TYPE_ROUNDED_RECTANGLE && !sh->has_rounded_rectangle()) sh->mutable_rounded_rectangle()->set_roundness(0.2);
        if (v.toInt() == Shape::TYPE_POLYGON && !sh->has_polygon()) sh->mutable_polygon()->set_number_sides(6);
        if (v.toInt() == Shape::TYPE_STAR && !sh->has_star()) { sh->mutable_star()->set_number_points(5); sh->mutable_star()->set_inner_radius(0.4); }
        if ((v.toInt() == Shape::TYPE_RIGHT_ARROW || v.toInt() == Shape::TYPE_DOUBLE_ARROW) && !sh->has_arrow()) {
            sh->mutable_arrow()->mutable_corner()->set_x(0.6); sh->mutable_arrow()->mutable_corner()->set_y(0.25);
        }
    }
    else if (k == "roundness") e.mutable_path()->mutable_shape()->mutable_rounded_rectangle()->set_roundness(v.toDouble());
    else if (k == "sides") e.mutable_path()->mutable_shape()->mutable_polygon()->set_number_sides(std::clamp(v.toInt(), 3, 64));
    else if (k == "points") e.mutable_path()->mutable_shape()->mutable_star()->set_number_points(std::clamp(v.toInt(), 3, 64));
    else if (k == "inner") e.mutable_path()->mutable_shape()->mutable_star()->set_inner_radius(v.toDouble());
    // fill
    else if (k == "fill.enable") e.mutable_fill()->set_enable(v.toBool());
    else if (k == "fill.type") {
        auto *f = e.mutable_fill();
        f->set_enable(true);
        const QString t = v.toString();
        if (t == "color" && !f->has_color()) pro::setColor(f->mutable_color(), Qt::white);
        else if (t == "gradient" && !f->has_gradient()) {
            for (auto [c, pos] : {std::pair{QColor(Qt::black), 0.0}, {QColor(Qt::white), 1.0}}) {
                auto *st = f->mutable_gradient()->add_stops();
                pro::setColor(st->mutable_color(), c); st->set_position(pos); st->set_blend_point(0.5);
            }
            f->mutable_gradient()->set_length(1);
        } else if (t == "media" && !f->has_media()) pro::newUuid(f->mutable_media()->mutable_uuid());
        else if (t == "blur") f->mutable_backgroundeffect()->mutable_backgroundblur()->set_blur_amount(f->backgroundeffect().backgroundblur().blur_amount() > 0 ? f->backgroundeffect().backgroundblur().blur_amount() : 0.5);
        else if (t == "invert") f->mutable_backgroundeffect()->mutable_backgroundinvert();
    }
    else if (k == "fill.color") { e.mutable_fill()->set_enable(true); pro::setColor(e.mutable_fill()->mutable_color(), v.value<QColor>()); }
    else if (k.startsWith("grad.")) {
        auto *g = e.mutable_fill()->mutable_gradient();
        if (k == "grad.type") g->set_type(Graphics::Gradient::Type(v.toInt()));
        else if (k == "grad.angle") g->set_angle(v.toDouble());
        else if (k == "grad.length") g->set_length(v.toDouble());
        else if (k == "grad.c0" || k == "grad.c1") {
            while (g->stops_size() < 2) { auto *st = g->add_stops(); st->set_position(g->stops_size() - 1); st->set_blend_point(0.5); }
            pro::setColor(g->mutable_stops(k == "grad.c0" ? 0 : g->stops_size() - 1)->mutable_color(), v.value<QColor>());
        }
        else if (k == "grad.add") {   // a new stop halfway between the last two
            while (g->stops_size() < 2) { auto *st = g->add_stops(); st->set_position(g->stops_size() - 1); st->set_blend_point(0.5); }
            auto *st = g->mutable_stops()->Add();
            *st = g->stops(g->stops_size() - 2);
            st->set_position((g->stops(g->stops_size() - 3).position() + st->position()) / 2);
            g->mutable_stops()->SwapElements(g->stops_size() - 1, g->stops_size() - 2);
        }
        else if (k == "grad.remove" && g->stops_size() > 2 && v.toInt() > 0 && v.toInt() < g->stops_size()) g->mutable_stops()->erase(g->mutable_stops()->begin() + v.toInt());
        else if (const int i = k.mid(6).toInt(); k.size() > 6 && (k[5] == 's' || k[5] == 'p') && i >= 0 && i < g->stops_size()) {
            if (k[5] == 's') pro::setColor(g->mutable_stops(i)->mutable_color(), v.value<QColor>());
            else g->mutable_stops(i)->set_position(std::clamp(v.toDouble(), 0.0, 1.0));
        }
    }
    else if (k == "blur.amount") e.mutable_fill()->mutable_backgroundeffect()->mutable_backgroundblur()->set_blur_amount(v.toDouble());
    else if (k == "blur.saturation") e.mutable_fill()->mutable_backgroundeffect()->mutable_backgroundblur()->set_saturation(v.toDouble());
    else if (k.startsWith("media.")) {
        auto *m = e.mutable_fill()->mutable_media();
        if (k == "media.file") {
            const QString file = localFile(v.toString());
            const bool video = isVideo(file);
            if (video && !m->has_video()) {
                auto *t = m->mutable_video()->mutable_transport();
                t->set_play_rate(1);
                t->set_playback_behavior(Media::TransportProperties::PLAYBACK_BEHAVIOR_LOOP);
                m->mutable_video()->mutable_audio()->set_volume(1);
            }
            if (!video && !m->has_image()) m->mutable_image();
            pro::setFileUrl(m->mutable_url(), file);
            pro::newUuid(m->mutable_uuid());
            e.mutable_fill()->set_enable(true);
        } else if (k == "media.web") {
            auto *w = m->mutable_web_content();
            w->mutable_url()->set_absolute_string(v.toString().toStdString());
            *m->mutable_url() = w->url();
        } else if (k == "media.input") m->mutable_live_video()->mutable_live_video()->set_live_video_index(v.toInt());
        else {
            auto *d = drawingOf(m);
            if (k == "media.scale") d->set_scale_behavior(Media::ScaleBehavior(v.toInt()));
            else if (k == "media.align") d->set_scale_alignment(Media::ScaleAlignment(v.toInt()));
            else if (k == "media.flipH") d->set_flipped_horizontally(v.toBool());
            else if (k == "media.flipV") d->set_flipped_vertically(v.toBool());
            else if (k == "media.blur") d->set_is_blurred(v.toBool());
            else if (k == "media.rotation") d->set_native_rotation(Media::DrawingProperties::NativeRotationType(v.toInt()));
            else if (k == "media.crop") d->set_crop_enable(v.toBool());
            else if (k == "media.cropL") d->mutable_crop_insets()->set_left(v.toDouble());
            else if (k == "media.cropR") d->mutable_crop_insets()->set_right(v.toDouble());
            else if (k == "media.cropT") d->mutable_crop_insets()->set_top(v.toDouble());
            else if (k == "media.cropB") d->mutable_crop_insets()->set_bottom(v.toDouble());
            else if (k == "media.invert") d->set_alpha_inverted(v.toBool());
        }
    }
    // stroke / shadow / feather
    else if (k == "stroke.enable") { e.mutable_stroke()->set_enable(v.toBool()); if (v.toBool() && e.stroke().width() <= 0) e.mutable_stroke()->set_width(3); }
    else if (k == "stroke.style") e.mutable_stroke()->set_style(Graphics::Stroke::Style(v.toInt()));
    else if (k == "stroke.width") e.mutable_stroke()->set_width(v.toDouble());
    else if (k == "stroke.color") pro::setColor(e.mutable_stroke()->mutable_color(), v.value<QColor>());
    else if (k.startsWith("shadow.")) setShadow(e.mutable_shadow(), k.mid(7), v);
    else if (k == "feather.enable") e.mutable_feather()->set_enable(v.toBool());
    else if (k == "feather.style") e.mutable_feather()->set_style(Graphics::Feather::Style(v.toInt()));
    else if (k == "feather.radius") e.mutable_feather()->set_radius(v.toDouble());
    // rich text (RTF) + mirrored default attributes
    else if (kCharKeys.contains(k) || kBlockKeys.contains(k)) {
        auto *t = e.mutable_text();
        QTextDocument d;
        rtf::load(*t, &d);
        if (d.isEmpty()) return;
        applyTextFormat(&d, 0, d.characterCount(), k, v);
        rtf::store(&d, t);
        auto *at = t->mutable_attributes();
        if (k == "font.family") { at->mutable_font()->set_family(v.toString().toStdString()); at->mutable_font()->set_name(v.toString().toStdString()); }
        else if (k == "font.size") at->mutable_font()->set_size(v.toDouble());
        else if (k == "bold") at->mutable_font()->set_bold(v.toBool());
        else if (k == "italic") at->mutable_font()->set_italic(v.toBool());
        else if (k == "color") pro::setColor(at->mutable_text_solid_fill(), v.value<QColor>());
        else if (k == "kerning") at->set_kerning(v.toDouble());
        else if (k == "highlight") pro::setColor(at->mutable_background_color(), v.value<QColor>());
        else if (k == "tstroke.width") at->set_stroke_width(v.toDouble());
        else if (k == "tstroke.color") pro::setColor(at->mutable_stroke_color(), v.value<QColor>());
        else if (k == "align") {
            static const Graphics::Text::Attributes::Alignment al[] = {Graphics::Text::Attributes::ALIGNMENT_LEFT, Graphics::Text::Attributes::ALIGNMENT_CENTER,
                                                                      Graphics::Text::Attributes::ALIGNMENT_RIGHT, Graphics::Text::Attributes::ALIGNMENT_JUSTIFIED};
            at->mutable_paragraph_style()->set_alignment(al[std::clamp(v.toInt(), 0, 3)]);
        } else if (k == "lineMult") at->mutable_paragraph_style()->set_line_height_multiple(v.toDouble());
        else if (k == "spaceBefore") at->mutable_paragraph_style()->set_paragraph_spacing_before(v.toDouble());
        else if (k == "spaceAfter") at->mutable_paragraph_style()->set_paragraph_spacing(v.toDouble());
        else if (k == "firstIndent") at->mutable_paragraph_style()->set_first_line_head_indent(v.toDouble());
        else if (k == "headIndent") at->mutable_paragraph_style()->set_head_indent(v.toDouble());
        else if (k == "tailIndent") at->mutable_paragraph_style()->set_tail_indent(v.toDouble());
        else if (k == "lineSpacing") at->mutable_paragraph_style()->set_line_spacing(v.toDouble());
        else if (k == "minLine") at->mutable_paragraph_style()->set_minimum_line_height(v.toDouble());
        else if (k == "maxLine") at->mutable_paragraph_style()->set_maximum_line_height(v.toDouble());
        else if (k == "superscript") at->set_superscript(v.toInt());
        else if (k.startsWith("ul.") || k.startsWith("st.")) {
            const bool ul = k.startsWith("ul.");
            auto *u = ul ? at->mutable_underline_style() : at->mutable_strikethrough_style();
            if (k.endsWith("style")) u->set_style(Graphics::Text::Attributes::Underline::Style(std::clamp(v.toInt(), 0, 3)));
            else if (k.endsWith("pattern")) u->set_pattern(Graphics::Text::Attributes::Underline::Pattern(std::clamp(v.toInt(), 0, 4)));
            else if (k.endsWith("byWord")) u->set_by_word(v.toBool());
            else pro::setColor(ul ? at->mutable_underline_color() : at->mutable_strikethrough_color(), v.value<QColor>());
        }
    }
    // Graphics.Text attributes the RTF can't carry
    else if (k == "ligature") e.mutable_text()->mutable_attributes()->set_ligature_style(Graphics::Text::Attributes::LigatureStyle(v.toInt()));
    else if (k == "tabInterval") e.mutable_text()->mutable_attributes()->mutable_paragraph_style()->set_default_tab_interval(v.toDouble());
    else if (k.startsWith("list.")) {
        auto *l = e.mutable_text()->mutable_attributes()->mutable_paragraph_style()->mutable_text_list();
        if (k == "list.enable") l->set_is_enabled(v.toBool());
        else if (k == "list.type") l->set_number_type(Graphics::Text::Attributes::Paragraph::TextList::NumberType(v.toInt()));
        else if (k == "list.prefix") l->set_prefix(v.toString().toStdString());
        else if (k == "list.suffix") l->set_postfix(v.toString().toStdString());
        else if (k == "list.start") l->set_starting_number(v.toInt());
    }
    else if (k == "tfill.type") {
        auto *at = e.mutable_text()->mutable_attributes();
        const QString t = v.toString();
        if (t == "color") {
            QTextDocument d;
            rtf::toDocument(rtfOf(e), &d);
            QTextCursor c(&d);
            c.movePosition(QTextCursor::End);
            pro::setColor(at->mutable_text_solid_fill(), d.isEmpty() ? QColor(Qt::white) : c.charFormat().foreground().color());
        }
        else if (t == "gradient" && !at->has_text_gradient_fill()) {
            for (auto [c, pos] : {std::pair{QColor(Qt::white), 0.0}, {QColor(Qt::gray), 1.0}}) {
                auto *st = at->mutable_text_gradient_fill()->mutable_gradient()->add_stops();
                pro::setColor(st->mutable_color(), c); st->set_position(pos); st->set_blend_point(0.5);
            }
        } else if (t == "cutout") at->mutable_cut_out_fill();
        else if (t == "media") at->mutable_media_fill();
        else if (t == "blur") at->mutable_background_effect()->mutable_backgroundblur()->set_blur_amount(0.5);
        else if (t == "invert") at->mutable_background_effect()->mutable_backgroundinvert();
    }
    else if (k.startsWith("tgrad.")) {
        auto *gf = e.mutable_text()->mutable_attributes()->mutable_text_gradient_fill();
        auto *g = gf->mutable_gradient();
        while (g->stops_size() < 2) { auto *st = g->add_stops(); st->set_position(g->stops_size() - 1); }
        if (k == "tgrad.c0") pro::setColor(g->mutable_stops(0)->mutable_color(), v.value<QColor>());
        else if (k == "tgrad.c1") pro::setColor(g->mutable_stops(1)->mutable_color(), v.value<QColor>());
        else if (k == "tgrad.angle") g->set_angle(v.toDouble());
        else if (k == "tgrad.stretch") gf->set_stretch_to_document_bounds(v.toBool());
    }
    else if (k == "valign") e.mutable_text()->set_vertical_alignment(Graphics::Text::VerticalAlignment(v.toInt()));
    else if (k == "scale") e.mutable_text()->set_scale_behavior(Graphics::Text::ScaleBehavior(v.toInt()));
    else if (k == "ml") e.mutable_text()->mutable_margins()->set_left(v.toDouble());
    else if (k == "mr") e.mutable_text()->mutable_margins()->set_right(v.toDouble());
    else if (k == "mt") e.mutable_text()->mutable_margins()->set_top(v.toDouble());
    else if (k == "mb") e.mutable_text()->mutable_margins()->set_bottom(v.toDouble());
    else if (k == "transform") e.mutable_text()->set_transform(Graphics::Text::Transform(v.toInt()));
    else if (k == "delim") e.mutable_text()->set_transformdelimiter(v.toString().toStdString());
    else if (k.startsWith("tshadow.")) setShadow(e.mutable_text()->mutable_shadow(), k.mid(8), v);
    else if (k == "chord.enable") e.mutable_text()->mutable_chord_pro()->set_enabled(v.toBool());
    else if (k == "chord.notation") e.mutable_text()->mutable_chord_pro()->set_notation(Graphics::Text::ChordPro::Notation(v.toInt()));
    else if (k == "chord.color") pro::setColor(e.mutable_text()->mutable_chord_pro()->mutable_color(), v.value<QColor>());
    else if (k.startsWith("lmask.")) {
        auto *lm = e.mutable_text_line_mask();
        if (k == "lmask.enable") lm->set_enabled(v.toBool());
        else if (k == "lmask.style") lm->set_mask_style(Graphics::Text::LineFillMask::LineMaskStyle(v.toInt()));
        else if (k == "lmask.height") lm->set_height_offset(v.toDouble());
        else if (k == "lmask.vertical") lm->set_vertical_offset(v.toDouble());
        else if (k == "lmask.width") lm->set_width_offset(v.toDouble());
        else if (k == "lmask.horizontal") lm->set_horizontal_offset(v.toDouble());
    }
    else if (k.startsWith("scroll.")) {
        auto *sc = se.mutable_text_scroller();
        if (k == "scroll.enable") { sc->set_should_scroll(v.toBool()); if (sc->scroll_rate() <= 0) sc->set_scroll_rate(0.5); }
        else if (k == "scroll.rate") sc->set_scroll_rate(v.toDouble());
        else if (k == "scroll.repeat") sc->set_should_repeat(v.toBool());
        else if (k == "scroll.distance") sc->set_repeat_distance(v.toDouble());
        else if (k == "scroll.dir") sc->set_scrolling_direction(Slide::Element::TextScroller::Direction(v.toInt()));
        else if (k == "scroll.offscreen") sc->set_starts_off_screen(v.toBool());
        else if (k == "scroll.fadeL") sc->set_fade_left(v.toDouble());
        else if (k == "scroll.fadeR") sc->set_fade_right(v.toDouble());
    }
    else if (k == "link") StageLayouts::link(&se, v.toString());
    else if (k.startsWith("link.")) {
        const QString o = k.mid(5);
        if (StageLayouts::setLinkOption(&se, o, v)) return;
        for (auto &dl : *se.mutable_data_links()) {
            if (dl.has_file_feed() && o == "file") pro::setFileUrl(dl.mutable_file_feed()->mutable_url(), localFile(v.toString()));
            if (dl.has_alternate_text() && o == "element") pointTo(s, v.toString(), dl.mutable_alternate_text());
            if (dl.has_alternate_text() && o == "transform") dl.mutable_alternate_text()->set_text_transform(DL::AlternateElementText::TextTransformOption(std::clamp(v.toInt(), 0, 3)));
        }
    }
    else if (k == "vis" || k == "vis.mode") {
        DL::VisibilityLink *link = nullptr;
        for (auto &dl : *se.mutable_data_links()) if (dl.has_visibility_link()) { link = dl.mutable_visibility_link(); break; }
        if (!link) link = se.add_data_links()->mutable_visibility_link();
        if (k == "vis.mode") link->set_visibility_criterion(DL::VisibilityLink::VisibilityCriterion(std::clamp(v.toInt(), 0, 2)));
        else {
            link->clear_conditions();
            for (const auto &c : v.toList()) setCondition(s, c.toMap(), link->add_conditions());
        }
        for (int i = se.data_links_size() - 1; i >= 0; --i)   // no conditions: no link
            if (se.data_links(i).has_visibility_link() && !se.data_links(i).visibility_link().conditions_size()) se.mutable_data_links()->DeleteSubrange(i, 1);
    }
    else if (k == "ticker") {
        for (auto &dl : *se.mutable_data_links()) if (dl.has_ticker()) dl.mutable_ticker()->mutable_text_type()->set_text(v.toString().toStdString());
        auto *t = e.mutable_text();
        t->set_rtf_data(rtf::replaceText(rtfOf(e), v.toString()).toStdString());
    }
    // builds
    else if (k.startsWith("buildIn.") || k.startsWith("buildOut.")) {
        const bool in = k.startsWith("buildIn.");
        const QString f = k.mid(in ? 8 : 9);
        if (f == "enable") {
            const bool has = in ? se.has_build_in() : se.has_build_out();
            if (v.toBool() && !has) {
                auto *b = in ? se.mutable_build_in() : se.mutable_build_out();
                pro::newUuid(b->mutable_uuid());
                *b->mutable_elementuuid() = e.uuid();
                initTransition(b->mutable_transition());
                *s.add_element_build_order() = b->uuid();
                if (s.element_build_order_v2_size()) *s.add_element_build_order_v2() = b->uuid();
            } else if (!v.toBool() && has) {
                dropBuild(&s, UUID((in ? se.build_in() : se.build_out()).uuid()));
                in ? se.clear_build_in() : se.clear_build_out();
            }
            return;
        }
        if (!(in ? se.has_build_in() : se.has_build_out())) setElementProp(s, se, (in ? "buildIn." : "buildOut.") + QString("enable"), true);
        auto *b = in ? se.mutable_build_in() : se.mutable_build_out();
        if (f == "effect" || f == "duration" || f == "direction" || f.startsWith("text")) setTransition(b->mutable_transition(), f, v);
        else if (f == "start") b->set_start(Slide::Element::Build::Start(v.toInt()));
        else if (f == "delay") b->set_delaytime(v.toDouble());
    }
    else if (k == "reveal") se.set_reveal_type(Slide::Element::TextRevealType(v.toInt()));
    else if (k == "revealFrom") se.set_reveal_from_index(v.toUInt());
}

void EditorOps::setSlideProp(const QString &k, const QVariant &v)
{
    auto *ps = pslide();
    Slide *s = ps->mutable_base_slide();
    if (k == "bg.enable") s->set_draws_background_color(v.toBool());
    else if (k == "bg.color") { s->set_draws_background_color(true); pro::setColor(s->mutable_background_color(), v.value<QColor>()); }
    else if (k == "w") s->mutable_size()->set_width(std::max(16.0, v.toDouble()));
    else if (k == "h") s->mutable_size()->set_height(std::max(16.0, v.toDouble()));
    else if (k == "notes") ps->mutable_notes()->set_rtf_data(rtf::replaceText(ps->notes().rtf_data().empty() ? QByteArray("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil Helvetica;}\\f0\\fs24 x}")   // else the text has size 0
                                                                                         : QByteArray::fromStdString(ps->notes().rtf_data()), v.toString()).toStdString());
    else if (k == "label") { for (auto &a : *doc()->mutable_cues(m_cue)->mutable_actions()) if (a.has_slide()) a.mutable_label()->set_text(v.toString().toStdString()); }
    else if (k == "trans.enable") { if (v.toBool()) initTransition(ps->mutable_transition()); else ps->clear_transition(); }
    else if (k.startsWith("trans.")) setTransition(ps->mutable_transition(), k.mid(6), v);
}

// An object on a slide that gets another size: the same place, and nothing in it is distorted.
// ponytail: spaces between lines and paragraphs that are set in points stay as they are
static void resize(GE &e, double sx, double sy)
{
    const double k = std::min(sx, sy);
    if (sx == 1 && sy == 1) return;
    const QRectF was = rectOf(e);
    QRectF r(QPointF(), e.aspect_ratio_locked() ? was.size() * k : QSizeF(was.width() * sx, was.height() * sy));
    r.moveCenter(QPointF(was.center().x() * sx, was.center().y() * sy));
    setRect(&e, r);
    if (e.has_stroke()) e.mutable_stroke()->set_width(e.stroke().width() * k);
    if (e.has_shadow()) { e.mutable_shadow()->set_offset(e.shadow().offset() * k); e.mutable_shadow()->set_radius(e.shadow().radius() * k); }
    if (e.has_feather()) e.mutable_feather()->set_radius(e.feather().radius() * k);
    if (!e.has_text()) return;
    if (e.text().has_margins()) {
        auto *m = e.mutable_text()->mutable_margins();
        m->set_left(m->left() * k); m->set_right(m->right() * k); m->set_top(m->top() * k); m->set_bottom(m->bottom() * k);
    }
    auto *t = e.mutable_text();
    QTextDocument d;
    rtf::load(*t, &d);
    if (!d.isEmpty()) { EditorOps::applyTextFormat(&d, 0, d.characterCount(), "font.scale", k); rtf::store(&d, t); }
    if (t->attributes().has_font()) t->mutable_attributes()->mutable_font()->set_size(t->attributes().font().size() * k);
}

void EditorOps::setPresProp(const QString &k, const QVariant &v)
{
    auto *d = doc();
    auto str = [&] { return v.toString().toStdString(); };
    if (k == "bg.enable") d->mutable_background()->set_is_enabled(v.toBool());
    else if (k == "bg.type") {
        auto *b = d->mutable_background();
        if (v.toInt() == 1 && !b->has_gradient()) {   // colour to black
            const auto c = b->has_color() ? b->color() : rv::data::Color();
            auto *g = b->mutable_gradient();
            g->set_type(Graphics::Gradient::TYPE_LINEAR);
            g->set_angle(90);
            g->set_length(1);
            for (int i = 0; i < 2; ++i) { auto *st = g->add_stops(); st->set_position(i); st->set_blend_point(0.5); st->mutable_color()->set_alpha(1); }
            *g->mutable_stops(0)->mutable_color() = c;
            g->mutable_stops(0)->mutable_color()->set_alpha(1);
        } else if (v.toInt() == 0 && !b->has_color()) pro::setColor(b->mutable_color(), b->gradient().stops_size() ? pro::color(b->gradient().stops(0).color()) : QColor(Qt::black));
    }
    else if (k == "bg.angle") d->mutable_background()->mutable_gradient()->set_angle(v.toDouble());
    else if (k == "bg.c0" || k == "bg.c1") {
        auto *g = d->mutable_background()->mutable_gradient();
        while (g->stops_size() < 2) { auto *st = g->add_stops(); st->set_position(g->stops_size() - 1); st->set_blend_point(0.5); }
        pro::setColor(g->mutable_stops(k == "bg.c0" ? 0 : g->stops_size() - 1)->mutable_color(), v.value<QColor>());
    }
    else if (k == "bg.color") { d->mutable_background()->set_is_enabled(true); pro::setColor(d->mutable_background()->mutable_color(), v.value<QColor>()); }
    else if (k == "category") d->set_category(str());
    else if (k == "notes") d->set_notes(str());
    else if (k == "ccli.author") d->mutable_ccli()->set_author(str());
    else if (k == "ccli.artist") d->mutable_ccli()->set_artist_credits(str());
    else if (k == "ccli.title") d->mutable_ccli()->set_song_title(str());
    else if (k == "ccli.publisher") d->mutable_ccli()->set_publisher(str());
    else if (k == "ccli.year") d->mutable_ccli()->set_copyright_year(v.toUInt());
    else if (k == "ccli.number") d->mutable_ccli()->set_song_number(v.toUInt());
    else if (k == "ccli.display") d->mutable_ccli()->set_display(v.toBool());
    else if (k == "ccli.album") d->mutable_ccli()->set_album(str());
    else if (k == "key.original") chords::setKey(d->mutable_music(), false, v.toString());
    else if (k == "key.user") chords::setKey(d->mutable_music(), true, v.toString());
    else if (k == "dest") d->set_content_destination(Action::ContentDestination(v.toInt()));
    else if (k == "duration") d->set_slide_show_duration(v.toDouble());
    else if (k == "chordChart") pro::setFileUrl(d->mutable_chord_chart(), localFile(v.toString()));
    else if (k == "trans.enable") { if (v.toBool()) initTransition(d->mutable_transition()); else d->clear_transition(); }
    else if (k.startsWith("trans.")) setTransition(d->mutable_transition(), k.mid(6), v);
    else if (k == "size") {
        const QSizeF sz = v.toSizeF();
        if (!(sz.width() >= 1 && sz.height() >= 1)) return;
        for (auto &c : *d->mutable_cues())
            if (auto *ps = pro::mutableSlideOf(&c)) {
                const QSizeF was = render::slideSize(ps->base_slide());
                for (auto &e : *ps->mutable_base_slide()->mutable_elements()) resize(*e.mutable_element(), sz.width() / was.width(), sz.height() / was.height());
                ps->mutable_base_slide()->mutable_size()->set_width(sz.width());
                ps->mutable_base_slide()->mutable_size()->set_height(sz.height());
            }
    }
}

void EditorOps::setGeometry(int i, double x, double y, double w, double h)
{
    auto *s = slide();
    if (!s || i < 0 || i >= s->elements_size()) return;
    snap("geometry");
    setRect(s->mutable_elements(i)->mutable_element(), QRectF(x, y, w, h));
    edited();
}

void EditorOps::setRotation(int i, double deg)
{
    auto *s = slide();
    if (!s || i < 0 || i >= s->elements_size()) return;
    snap("geometry");
    s->mutable_elements(i)->mutable_element()->set_rotation(std::fmod(deg + 360.0, 360.0));
    edited();
}

void EditorOps::nudge(double dx, double dy)
{
    auto *s = slide();
    auto idx = selIdx();
    if (!s || idx.isEmpty()) return;
    snap("nudge");
    for (int i : idx) {
        GE *e = s->mutable_elements(i)->mutable_element();
        if (!e->locked()) setRect(e, rectOf(*e).translated(dx, dy));
    }
    edited();
}

int EditorOps::addElement(const GE &e)
{
    auto *s = slide();
    auto *se = s->add_elements();
    *se->mutable_element() = e;
    if (e.has_text()) se->set_info(Slide::Element::INFO_IS_TEXT_ELEMENT);
    int i = s->elements_size() - 1;
    m_sel = {i};
    emit selectionChanged();
    return i;
}

int EditorOps::insert(const QString &kind, const QVariant &arg)
{
    auto *s = slide();
    if (!s) return -1;
    snap();
    const QSizeF sz = render::slideSize(*s);
    GE e = pro::defaultTextElement(tr("Text"), sz.width(), sz.height());
    if (kind == "text" || kind == "ticker") {
        setRect(&e, QRectF(sz.width() * 0.25, sz.height() * 0.4, sz.width() * 0.5, sz.height() * 0.2));
        e.mutable_stroke()->set_enable(false);
        if (kind == "ticker") {
            e.set_name(tr("Ticker").toStdString());
            setRect(&e, QRectF(0, sz.height() * 0.85, sz.width(), sz.height() * 0.1));
            e.mutable_text()->set_rtf_data(rtf::replaceText(rtfOf(e), tr("Ticker text")).toStdString());
            int i = addElement(e);
            auto *se = s->mutable_elements(i);
            se->set_info(Slide::Element::INFO_IS_TEXT_ELEMENT | Slide::Element::INFO_IS_TEXT_TICKER);
            auto *t = se->add_data_links()->mutable_ticker();
            t->mutable_text_type()->set_text(tr("Ticker text").toStdString());
            t->set_play_rate(0.5);
            t->set_should_loop(true);
            edited();
            return i;
        }
        int i = addElement(e);
        edited();
        return i;
    }
    e.clear_text();
    e.mutable_stroke()->set_enable(false);
    auto *f = e.mutable_fill();
    f->set_enable(true);
    double w = sz.width() * 0.25, h = w;
    if (kind == "shape") {
        static const QStringList names = {"", "Rectangle", "Ellipse", "Isosceles Triangle", "Right Triangle", "Rhombus", "Star", "Polygon",
                                          "Custom Shape", "Right Arrow", "Double Arrow", "Rounded Rectangle"};
        const int type = std::clamp(arg.toInt(), 1, 11);
        e.set_name(tr(qPrintable(names[type])).toStdString());
        pro::setColor(f->mutable_color(), QColor(200, 200, 200));
        if (type == Shape::TYPE_RIGHT_ARROW || type == Shape::TYPE_DOUBLE_ARROW) h = w / 2;
    } else if (kind == "media") {
        const QString file = localFile(arg.toString());
        e.set_name(QFileInfo(file).completeBaseName().toStdString());
        QSize natural = QImageReader(file).size();
        if (natural.isValid() && natural.width() > 0) {
            QSizeF fit = QSizeF(natural).scaled(sz * 0.6, Qt::KeepAspectRatio);
            w = fit.width(); h = fit.height();
        } else { w = sz.width() * 0.5; h = sz.height() * 0.5; }
    } else if (kind == "web") {
        e.set_name(tr("Web").toStdString());
        w = sz.width() * 0.5; h = sz.height() * 0.5;
    } else if (kind == "videoInput") {
        e.set_name(tr("Video Input").toStdString());
        w = sz.width() * 0.5; h = sz.height() * 0.5;
        pro::newUuid(f->mutable_media()->mutable_uuid());
        f->mutable_media()->mutable_live_video()->mutable_live_video()->set_live_video_index(arg.toInt());
        drawingOf(f->mutable_media())->set_scale_behavior(Media::SCALE_BEHAVIOR_FILL);
    } else return -1;
    setRect(&e, QRectF((sz.width() - w) / 2, (sz.height() - h) / 2, w, h));
    int i = addElement(e);
    auto &se = *s->mutable_elements(i);
    if (kind == "shape") setElementProp(*s, se, "shape", std::clamp(arg.toInt(), 1, 11));
    else if (kind == "media") {
        setElementProp(*s, se, "media.file", arg);
        drawingOf(se.mutable_element()->mutable_fill()->mutable_media())->set_scale_behavior(Media::SCALE_BEHAVIOR_FIT);
    } else if (kind == "web") {
        pro::newUuid(se.mutable_element()->mutable_fill()->mutable_media()->mutable_uuid());
        setElementProp(*s, se, "media.web", arg.toString().isEmpty() ? QStringLiteral("https://") : arg.toString());
    }
    edited();
    return i;
}

void EditorOps::removeSelected()
{
    auto *s = slide();
    auto idx = selIdx();
    if (!s) return;
    idx.removeIf([&](int i) { return s->elements(i).element().locked(); });
    if (idx.isEmpty()) return;
    endText(false);
    snap();
    for (int k = idx.size() - 1; k >= 0; --k) {
        const auto &se = s->elements(idx[k]);
        if (se.has_build_in()) dropBuild(s, se.build_in().uuid());
        if (se.has_build_out()) dropBuild(s, se.build_out().uuid());
        s->mutable_elements()->DeleteSubrange(idx[k], 1);
    }
    m_sel.clear();
    emit selectionChanged();
    edited();
}

void EditorOps::copySelected()
{
    auto *s = slide();
    auto idx = selIdx();
    if (!s || idx.isEmpty()) return;
    m_clip.clear();
    for (int i : idx) m_clip << s->elements(i).SerializeAsString();
    emit clipboardChanged();
}

void EditorOps::paste()
{
    auto *s = slide();
    if (!s || m_clip.isEmpty()) return;
    snap();
    QSet<QString> ids;
    for (const auto &se : s->elements()) ids << pro::uuid(se.element().uuid());
    QVariantList sel;
    for (const auto &bytes : m_clip) {
        Slide::Element se;
        if (!se.ParseFromString(bytes)) continue;
        if (ids.contains(pro::uuid(se.element().uuid()))) setRect(se.mutable_element(), rectOf(se.element()).translated(20, 20));
        newElementUuids(se);
        *s->add_elements() = se;
        sel << s->elements_size() - 1;
    }
    m_sel = sel;
    emit selectionChanged();
    edited();
}

void EditorOps::duplicateSelected()
{
    const auto keep = m_clip;
    copySelected();
    paste();
    m_clip = keep;
    emit clipboardChanged();
}

void EditorOps::selectAll()
{
    QVariantList all;
    for (int i = 0; i < m_elements.size(); ++i) all << i;
    setSelection(all);
}

static void reorder(Slide *s, const QVector<int> &order)
{
    QVector<Slide::Element> copy;
    for (int i : order) copy << s->elements(i);
    for (int i = 0; i < copy.size(); ++i) s->mutable_elements(i)->Swap(&copy[i]);
}

void EditorOps::arrange(const QString &op)
{
    auto *s = slide();
    auto idx = selIdx();
    if (!s || idx.isEmpty()) return;
    snap();
    const int n = s->elements_size();
    QVector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    QSet<int> sel(idx.begin(), idx.end());
    if (op == "front" || op == "back") {
        QVector<int> a, b;
        for (int i : order) (sel.contains(i) ? a : b) << i;
        order = op == "front" ? b + a : a + b;
    } else if (op == "forward") {
        for (int i = n - 2; i >= 0; --i) if (sel.contains(order[i]) && !sel.contains(order[i + 1])) std::swap(order[i], order[i + 1]);
    } else if (op == "backward") {
        for (int i = 1; i < n; ++i) if (sel.contains(order[i]) && !sel.contains(order[i - 1])) std::swap(order[i], order[i - 1]);
    }
    reorder(s, order);
    QVariantList ns;
    for (int i = 0; i < n; ++i) if (sel.contains(order[i])) ns << i;
    m_sel = ns;
    emit selectionChanged();
    edited();
}

void EditorOps::moveElement(int from, int to)
{
    auto *s = slide();
    if (!s || from == to || from < 0 || to < 0 || from >= s->elements_size() || to >= s->elements_size()) return;
    snap();
    QVector<int> order(s->elements_size());
    std::iota(order.begin(), order.end(), 0);
    order.move(from, to);
    reorder(s, order);
    m_sel = {to};
    emit selectionChanged();
    edited();
}

void EditorOps::align(const QString &op)
{
    auto *s = slide();
    auto idx = selIdx();
    if (!s) return;
    const bool distribute = op.startsWith("dist");
    if (distribute) idx.removeIf([&](int i) { return s->elements(i).element().locked(); });   // they neither move nor count
    if (idx.size() < (distribute ? 3 : 1)) return;
    snap();
    QRectF box;
    if (idx.size() == 1) box = QRectF(QPointF(), render::slideSize(*s));
    else for (int i : idx) box |= outerOf(s->elements(i).element());
    if (distribute) {
        const bool h = op == "distH";
        std::sort(idx.begin(), idx.end(), [&](int a, int b) {
            QRectF ra = outerOf(s->elements(a).element()), rb = outerOf(s->elements(b).element());
            return h ? ra.left() < rb.left() : ra.top() < rb.top();
        });
        double total = 0;
        for (int i : idx) total += h ? outerOf(s->elements(i).element()).width() : outerOf(s->elements(i).element()).height();
        double gap = ((h ? box.width() : box.height()) - total) / (idx.size() - 1), pos = h ? box.left() : box.top();
        for (int i : idx) {
            GE *e = s->mutable_elements(i)->mutable_element();
            QRectF r = outerOf(*e);
            h ? r.moveLeft(pos) : r.moveTop(pos);
            pos += (h ? r.width() : r.height()) + gap;
            setRect(e, rectOf(*e).translated(r.topLeft() - outerOf(*e).topLeft()));
        }
    } else {
        for (int i : idx) {
            GE *e = s->mutable_elements(i)->mutable_element();
            if (e->locked()) continue;
            QRectF r = outerOf(*e);
            if (op == "left") r.moveLeft(box.left());
            else if (op == "hcenter") r.moveLeft(box.center().x() - r.width() / 2);
            else if (op == "right") r.moveRight(box.right());
            else if (op == "top") r.moveTop(box.top());
            else if (op == "vcenter") r.moveTop(box.center().y() - r.height() / 2);
            else if (op == "bottom") r.moveBottom(box.bottom());
            setRect(e, rectOf(*e).translated(r.topLeft() - outerOf(*e).topLeft()));
        }
    }
    edited();
}

void EditorOps::setElementFlag(int index, const QString &key, const QVariant &v)
{
    auto *s = slide();
    if (!s || index < 0 || index >= s->elements_size()) return;
    snap();
    setElementProp(*s, *s->mutable_elements(index), key, v);
    edited();
}

void EditorOps::fitTextHeight(int index)
{
    auto *s = slide();
    if (!s || index < 0 || index >= s->elements_size()) return;
    GE *e = s->mutable_elements(index)->mutable_element();
    QTextDocument d;
    const auto &m = e->text().margins();
    QRectF r = rectOf(*e);
    render::layoutText(e->text(), &d, std::max(1.0, r.width() - m.left() - m.right()));
    snap();
    r.setHeight(std::ceil(d.size().height() + m.top() + m.bottom()));
    setRect(e, r);
    edited();
}

void EditorOps::moveBuild(int from, int to)
{
    auto *s = slide();
    if (!s) return;
    auto *order = buildOrder(s);
    if (from < 0 || to < 0 || from >= order->size() || to >= order->size() || from == to) return;
    snap();
    for (int i = from; i != to; i += (to > from ? 1 : -1)) order->SwapElements(i, i + (to > from ? 1 : -1));
    edited();
}

void EditorOps::addGuide(bool vertical, double location)
{
    auto *s = slide();
    if (!s) return;
    snap();
    auto *g = s->add_guidelines();
    pro::newUuid(g->mutable_uuid());
    g->set_orientation(vertical ? AlignmentGuide::GUIDELINE_ORIENTATION_VERTICAL : AlignmentGuide::GUIDELINE_ORIENTATION_HORIZONTAL);
    g->set_location(location);
    edited();
}

void EditorOps::removeGuide(int i)
{
    auto *s = slide();
    if (!s || i < 0 || i >= s->guidelines_size()) return;
    snap();
    s->mutable_guidelines()->DeleteSubrange(i, 1);
    edited();
}

// ------------------------------------------------------------------ on-canvas text editing

// copied block by block: a fragment insert drops the first block's format and keeps the 72 dpi device out
static void fillText(const Graphics::Text &text, QTextDocument *d)
{
    QTextDocument src;
    rtf::load(text, &src);
    d->clear();
    d->setDocumentMargin(0);
    QTextCursor c(d);
    for (QTextBlock b = src.begin(); b.isValid(); b = b.next()) {
        if (b != src.begin()) c.insertBlock(b.blockFormat(), b.charFormat());
        else { c.setBlockFormat(b.blockFormat()); c.setBlockCharFormat(b.charFormat()); }
        for (auto it = b.begin(); !it.atEnd(); ++it) c.insertText(it.fragment().text(), it.fragment().charFormat());
    }
    if (src.isEmpty()) {
        QTextCharFormat f;
        f.setFontFamilies(QStringList{"Arial"});
        f.setFontPointSize(72);
        f.setForeground(Qt::white);
        c.setCharFormat(f);
        QTextBlockFormat bf;
        bf.setAlignment(Qt::AlignHCenter);
        c.setBlockFormat(bf);
    }
    d->clearUndoRedoStacks();   // Ctrl+Z takes back what is typed, never the slide's own text
}

static Graphics::Text storedText(QTextDocument *d, Graphics::Text t)
{
    rtf::store(d, &t);
    return t;
}

// typed text always gets a font and a size
static void completeFormats(QTextDocument *d)
{
    eachFragment(d, 0, d->characterCount(), [](QTextCharFormat &f) {
        if (f.fontPointSize() <= 0) f.setFontPointSize(72);
        if (f.fontFamilies().toStringList().isEmpty()) f.setFontFamilies(QStringList{"Arial"});
    });
}

void EditorOps::beginText(QQuickTextDocument *qd, int index)
{
    auto *s = slide();
    if (!qd || !s || index < 0 || index >= s->elements_size()) return;
    if (m_editIndex >= 0) endText(true);
    fillText(s->elements(index).element().text(), qd->textDocument());
    m_editDoc = qd;
    m_editIndex = index;
    m_selStart = m_selEnd = 0;
    m_editBaseline = storedText(qd->textDocument(), s->elements(index).element().text()).SerializeAsString();
    emit editingChanged();
}

// ------------------------------------------------------------------ Quick Edit

// the element a quickTexts() map stands for; by uuid, the slide may have moved while the window was open
static GE *quickTarget(Presentation *p, const QVariantMap &text)
{
    if (!p) return nullptr;
    for (auto &c : *p->mutable_cues())
        if (auto *ps = pro::uuid(c.uuid()) == text["cueUuid"].toString() ? pro::mutableSlideOf(&c) : nullptr)
            for (auto &se : *ps->mutable_base_slide()->mutable_elements())
                if (pro::uuid(se.element().uuid()) == text["uuid"].toString()) return se.mutable_element();
    return nullptr;
}

static double fitOf(GE e, QTextDocument *d)
{
    if (e.text().scale_behavior() == Graphics::Text::SCALE_BEHAVIOR_NONE) return 1;
    *e.mutable_text() = storedText(d, e.text());
    return std::max(0.01, render::textScale(e));
}

double EditorOps::textFit(QQuickTextDocument *qd) const
{
    auto *s = slide();
    return qd && s && m_editIndex >= 0 && m_editIndex < s->elements_size() ? fitOf(s->elements(m_editIndex).element(), qd->textDocument()) : 1;
}

double EditorOps::quickFit(QQuickTextDocument *qd, const QString &path, const QVariantMap &text) const
{
    const auto *e = quickTarget(DocStore::instance()->get(path), text);
    return qd && e ? fitOf(*e, qd->textDocument()) : 1;
}

QVariantList EditorOps::quickTexts(const QString &path, int cue) const
{
    QVariantList out;
    auto *p = DocStore::instance()->get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return out;
    if (const auto *ps = pro::mutableSlideOf(p->mutable_cues(cue)))
        for (const auto &se : ps->base_slide().elements()) {
            if (!se.element().has_text() || se.element().hidden()) continue;
            QVariantMap m = elementProps(se);
            m["uuid"] = pro::uuid(se.element().uuid());
            m["cueUuid"] = pro::uuid(p->cues(cue).uuid());
            m["slideW"] = render::slideSize(ps->base_slide()).width();
            m["slideH"] = render::slideSize(ps->base_slide()).height();
            out << m;
        }
    return out;
}

QString EditorOps::quickLoad(QQuickTextDocument *qd, const QString &path, const QVariantMap &text) const
{
    const auto *e = quickTarget(DocStore::instance()->get(path), text);
    if (!qd || !e) return {};
    fillText(e->text(), qd->textDocument());
    return QString::fromLatin1(QByteArray::fromStdString(storedText(qd->textDocument(), e->text()).SerializeAsString()).toBase64());
}

bool EditorOps::quickSave(const QString &path, const QVariantList &texts)
{
    auto *p = DocStore::instance()->get(path);
    QList<std::pair<GE *, Graphics::Text>> changed;
    for (const QVariant &v : texts) {
        const QVariantMap m = v.toMap();
        auto *qd = m["doc"].value<QQuickTextDocument *>();
        auto *e = quickTarget(p, m);
        if (!qd || !e) continue;
        completeFormats(qd->textDocument());
        Graphics::Text before;
        before.ParseFromString(QByteArray::fromBase64(m["baseline"].toString().toLatin1()).toStdString());
        if (storedText(qd->textDocument(), before).SerializeAsString() != before.SerializeAsString()) changed.push_back({e, storedText(qd->textDocument(), e->text())});
    }
    if (changed.isEmpty()) return false;
    m_lastMerge.clear();
    beginSlideOp(path);
    for (auto &[e, t] : changed) *e->mutable_text() = t;
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
    endSlideOp();
    return true;
}

void EditorOps::setTextSelection(int start, int end)
{
    m_selStart = start;
    m_selEnd = end;
    if (!m_editDoc || m_editIndex < 0) return;
    QTextDocument *d = m_editDoc->textDocument();
    if (d->isEmpty()) return;
    QTextCursor c(d);
    c.setPosition(std::min(end > start ? start + 1 : start, d->characterCount() - 1));
    m_props.insert(textProps(c, false));
    c.setPosition(std::min(start + 1, d->characterCount() - 1));
    m_props["chord"] = c.charFormat().stringProperty(rtf::Chord);
    emit propsChanged();
}

void EditorOps::endText(bool commit)
{
    if (m_editIndex < 0) return;
    const int index = m_editIndex;
    m_editIndex = -1;
    auto *s = slide();
    if (commit && m_editDoc && s && index < s->elements_size()) {
        QTextDocument *d = m_editDoc->textDocument();
        completeFormats(d);
        GE *e = s->mutable_elements(index)->mutable_element();
        const Graphics::Text t = storedText(d, e->text());
        if (t.SerializeAsString() != m_editBaseline) {
            snap();
            const bool hadText = e->has_text();
            *e->mutable_text() = t;
            if (!hadText) // text typed into a plain shape
                e->mutable_text()->set_vertical_alignment(Graphics::Text::VERTICAL_ALIGNMENT_MIDDLE);
            edited();
        }
    }
    m_editDoc = nullptr;
    emit editingChanged();
    refresh();
}

// ------------------------------------------------------------------ canvas painter

EditorSlideView::EditorSlideView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    auto *ops = EditorOps::instance();
    connect(this, &EditorSlideView::changed, this, [this] { update(); });
    connect(ops, &EditorOps::slideEdited, this, [this] { update(); });
    connect(ops, &EditorOps::targetChanged, this, [this] { update(); });
    connect(ops, &EditorOps::elementsChanged, this, [this] { update(); });
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this] { update(); });
    connect(MediaThumbs::instance(), &MediaThumbs::probed, this, [this] { update(); }); // posters of videos
}

void EditorSlideView::paint(QPainter *p)
{
    auto *ops = EditorOps::instance();
    auto *store = DocStore::instance();
    auto *doc = store->get(ops->path());
    auto *ps = store->slide(ops->path(), ops->cue());
    const QRectF r(0, 0, width(), height());
    p->fillRect(r, Qt::black);
    if (!ps) return;
    Slide shown = ps->base_slide();
    if (StageLayouts::linked(shown)) StageLayouts::resolve(&shown, false, true);
    const Slide &s = shown;
    render::paintBackground(p, r, doc->background());
    const QSizeF size = render::slideSize(s);
    render::Context ctx = store->renderContext(ops->path());
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    p->scale(width() / size.width(), height() / size.height());
    p->setClipRect(QRectF(QPointF(), size));
    if (s.draws_background_color()) p->fillRect(QRectF(QPointF(), size), pro::color(s.background_color()));
    Slide::Element::TextScroller still;   // moving text is edited at rest
    for (int i = 0; i < s.elements_size(); ++i) {
        if (i == m_skip) {
            // keep the box look (fill/stroke) while its text is open in the editor
            GE e = s.elements(i).element();
            e.clear_text();
            render::paintElement(p, e, ctx);
            continue;
        }
        render::Context own = ctx;
        if (s.elements(i).text_scroller().should_scroll()) { still = s.elements(i).text_scroller(); still.set_starts_off_screen(false); own.scroll = &still; }
        render::paintElement(p, s.elements(i).element(), own);
    }
    p->restore();
}
