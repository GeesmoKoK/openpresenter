#pragma once
#include <QImage>
#include <QPainterPath>
#include <QRectF>
#include <QStringList>
#include <functional>
#include "slide.pb.h"

class QPainter;

namespace render {

struct Context {
    QStringList mediaDirs;                          // where to look for media from other machines
    std::function<QImage(const QString &)> loadImage; // optional cache; default loads from disk
    bool drawSlideBackground = true;
    bool textOnly = false;                          // stage/"text only" style rendering
    QColor textOverride;                            // forces all text to one colour if valid
};

// Paints a slide (in its own coordinate space, default 1920x1080) into target.
void paintSlide(QPainter *p, const QRectF &target, const rv::data::Slide &slide, const Context &ctx = {});
void paintElement(QPainter *p, const rv::data::Graphics::Element &e, const Context &ctx = {});
QImage slideImage(const rv::data::Slide &slide, QSize size, const Context &ctx = {}, QColor background = Qt::black);
QPainterPath shapePath(const rv::data::Graphics::Path &path, const QRectF &r);
QSizeF slideSize(const rv::data::Slide &slide);

} // namespace render
