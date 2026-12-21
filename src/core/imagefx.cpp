#include "imagefx.h"
#include <QVector>
#include <algorithm>
#include <cmath>

namespace fx {

// One box pass along the rows, written transposed: two calls blur both directions.
static QImage boxPass(const QImage &in, int r)
{
    const int w = in.width(), h = in.height(), n = 2 * r + 1;
    QImage out(h, w, in.format());
    QVector<QRgb> col(w);
    QVector<QRgb *> rows(w);
    for (int x = 0; x < w; ++x) rows[x] = reinterpret_cast<QRgb *>(out.scanLine(x));
    for (int y = 0; y < h; ++y) {
        const auto *s = reinterpret_cast<const QRgb *>(in.constScanLine(y));
        int a = 0, rr = 0, g = 0, b = 0;
        auto add = [&](int x, int sign) {
            const QRgb c = s[std::clamp(x, 0, w - 1)];
            a += sign * qAlpha(c); rr += sign * qRed(c); g += sign * qGreen(c); b += sign * qBlue(c);
        };
        for (int x = -r; x <= r; ++x) add(x, 1);
        for (int x = 0; x < w; ++x) {
            rows[x][y] = qRgba(rr / n, g / n, b / n, a / n);
            add(x + r + 1, 1);
            add(x - r, -1);
        }
    }
    return out;
}

QImage blurred(const QImage &img, double radius)
{
    if (img.isNull() || radius < 1) return img;
    // big radii work on a smaller picture; nobody sees the difference
    const double f = std::max(1.0, radius / 12);
    QImage s = f > 1 ? img.scaled(std::max(1, int(img.width() / f)), std::max(1, int(img.height() / f)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : img;
    s = s.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int r = std::max(1, int(std::lround(radius / f / 3)));
    for (int i = 0; i < 3; ++i) s = boxPass(boxPass(s, r), r);
    return f > 1 ? s.scaled(img.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : s;
}

QImage adjusted(QImage img, double saturation, bool invert)
{
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    saturation = std::clamp(saturation, 0.0, 4.0);
    for (int y = 0; y < img.height(); ++y) {
        auto *s = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int a = qAlpha(s[x]);
            int c[3] = {qRed(s[x]), qGreen(s[x]), qBlue(s[x])};
            const double grey = 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2];
            for (int &v : c) {
                if (saturation != 1) v = std::clamp(int(grey + (v - grey) * saturation), 0, a);
                if (invert) v = a - v;
            }
            s[x] = qRgba(c[0], c[1], c[2], a);
        }
    }
    return img;
}

QImage alphaInverted(const QImage &in)
{
    QImage img = in.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        auto *s = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) s[x] = (s[x] & 0xffffff) | uint(255 - qAlpha(s[x])) << 24;
    }
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

} // namespace fx
