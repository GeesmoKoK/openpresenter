#pragma once
#include <QHash>
#include <QImage>
#include <QPainterPath>
#include <QRectF>
#include <QStringList>
#include <QVector>
#include <functional>
#include "slide.pb.h"
#include "background.pb.h"

class QPainter;
class QTextDocument;

namespace render {

// State of one element while its builds play. Effect names as in Transitions (dissolve, wipe, push...).
struct ElementAnim {
    double shown = 1;                               // 0 hidden .. 1 fully in
    QString effect, direction;
    QString text, textDirection;                    // the text comes letter by letter...: "fade", "slide", "grow", "bounce", "type"; "" = with its box
    int textBy = 0;                                 // Effect.EffectGrouping
    bool out = false;                               // it is leaving
    int revealType = 0;                             // Slide.Element.TextRevealType
    QVector<double> reveal;                         // 0..1 per bullet / blank; empty = everything visible
};

struct Context {
    QStringList mediaDirs;                          // where to look for media from other machines
    std::function<QImage(const QString &)> loadImage; // optional cache; default loads from disk
    std::function<QImage(const rv::data::Media &)> mediaImage; // optional: the picture of a video or video input now; null = load the file
    bool drawSlideBackground = true;
    bool textOnly = false;                          // stage/"text only" style rendering
    QColor textOverride;                            // forces all text to one colour if valid
    QString key, userKey;                           // of the song, for chords (chords.h)
    double time = -1;                               // seconds on air, for moving text; < 0 = at rest
    const rv::data::Slide::Element::TextScroller *scroll = nullptr; // set by paintSlide for the element being painted
    const QHash<int, ElementAnim> *anim = nullptr;  // by element index; elements not listed are drawn normally
};

// Builds of a slide in playing order (SPEC §3.2.4). Step 0 starts with the slide, every other step on a click.
struct BuildEvent {
    int element;
    bool out;
    int reveal;                                     // bullet / blank index, -1 = the whole element
    double start, duration;                         // seconds from the start of the step
};
QVector<QVector<BuildEvent>> buildSteps(const rv::data::Slide &slide);


// Paints a slide (in its own coordinate space, default 1920x1080) into target.
void paintSlide(QPainter *p, const QRectF &target, const rv::data::Slide &slide, const Context &ctx = {});
void paintElement(QPainter *p, const rv::data::Graphics::Element &e, const Context &ctx = {}, const ElementAnim *anim = nullptr, QSizeF slideSize = {1920, 1080});
bool scrolls(const rv::data::Slide &slide);         // has moving text
QImage slideImage(const rv::data::Slide &slide, QSize size, const Context &ctx = {}, QColor background = Qt::black);
QPainterPath shapePath(const rv::data::Graphics::Path &path, const QRectF &r);
// Loads and lays out a text as it is drawn (list markers, line heights, tab stops), in slide units.
void layoutText(const rv::data::Graphics::Text &t, QTextDocument *doc, double width);
bool textLeavesSlide(const rv::data::Graphics::Element &e, QSizeF slide);   // some letters are outside of it
double textScale(const rv::data::Graphics::Element &e);   // of a text that is fitted to its box; 1 = as it is
QSizeF slideSize(const rv::data::Slide &slide);
QRectF slideRect(const rv::data::Slide &slide, const QRectF &room);   // where it is drawn in there without being stretched
// A presentation background (colour or gradient) when enabled; returns false when nothing was painted.
bool paintBackground(QPainter *p, const QRectF &r, const rv::data::Background &b);

} // namespace render
