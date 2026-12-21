#pragma once
#include <QImage>

// Pixel effects for slide objects. Images are ARGB32_Premultiplied.
namespace fx {

QImage blurred(const QImage &img, double radius);          // pixels; reaches `radius` beyond an edge
QImage adjusted(QImage img, double saturation, bool invert);
QImage alphaInverted(const QImage &img);

} // namespace fx
