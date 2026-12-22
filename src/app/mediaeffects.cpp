#include "mediaeffects.h"
#include "prodoc.h"
#include <QUuid>
#include <cmath>

namespace mediafx {

// mode < 20: colour effects, applied in stack order; mode >= 20: these move or blend pixels and are applied first.
static const struct Type { const char *id, *name; int mode; double amount; const char *color; } kTypes[] = {
    {"brightness", "Brightness", 1, 0.5, nullptr}, {"contrast", "Contrast", 2, 0.5, nullptr}, {"saturation", "Saturation", 3, 0.5, nullptr},
    {"hue", "Hue", 4, 0.0, nullptr}, {"gamma", "Gamma", 5, 0.5, nullptr}, {"sepia", "Sepia", 6, 1.0, nullptr},
    {"mono", "Monochrome", 7, 1.0, nullptr}, {"invert", "Invert", 8, 1.0, nullptr}, {"tint", "Color Tint", 9, 0.5, "#3D8EF7"},
    {"posterize", "Posterize", 10, 0.5, nullptr}, {"vignette", "Vignette", 11, 0.5, nullptr}, {"chromaKey", "Chroma Key", 12, 0.4, "#00FF00"},
    {"lumaKey", "Luma Key", 13, 0.2, nullptr}, {"scanlines", "Scanlines", 14, 0.5, nullptr},
    {"blur", "Blur", 20, 0.3, nullptr}, {"pixelate", "Pixelate", 21, 0.3, nullptr}, {"mirror", "Mirror", 22, 1.0, nullptr},
    {"kaleidoscope", "Kaleidoscope", 23, 0.4, nullptr}, {"edges", "Edges", 24, 0.5, nullptr}, {"sharpen", "Sharpen", 25, 0.5, nullptr},
    {"zoomBlur", "Zoom Blur", 26, 0.4, nullptr},
};

static QString renderId(const Type &t) // stable id of our own: the original's effect ids are not published
{
    return QUuid::createUuidV5(QUuid("6ba7b811-9dad-11d1-80b4-00c04fd430c8"), QString("ambon.effect.") /* seed of ids already written in files: must not change */ + t.id).toString(QUuid::WithoutBraces).toUpper();
}

QVariantList types()
{
    QVariantList l;
    for (const auto &t : kTypes)
        l << QVariantMap{{"id", t.id}, {"name", t.name}, {"mode", t.mode}, {"amount", t.amount}, {"color", QColor(t.color ? t.color : "white")}, {"hasColor", t.color != nullptr}};
    return l;
}

QVariantList toList(const Effects &effects)
{
    QVariantList l;
    for (const auto &e : effects) {
        const Type *t = nullptr;
        for (const auto &k : kTypes) if (renderId(k) == QString::fromStdString(e.render_id()).toUpper()) t = &k;
        std::string raw = e.SerializeAsString();
        QVariantMap m{{"id", t ? QString(t->id) : QString()}, {"name", QString::fromStdString(e.name())}, {"mode", t ? t->mode : 0},
                      {"enabled", e.enabled()}, {"amount", t ? t->amount : 0.0}, {"color", QColor(t && t->color ? t->color : "white")}, {"hasColor", t && t->color}};
        for (const auto &v : e.variables()) {
            if (v.has_float_()) m["amount"] = std::isfinite(v.float_().value()) ? std::clamp(double(v.float_().value()), 0.0, 1.0) : 0.0;
            if (v.has_color()) m["color"] = pro::color(v.color().color());
        }
        if (!t) m["raw"] = QString::fromLatin1(QByteArray::fromStdString(raw).toBase64());
        l << m;
    }
    return l;
}

void fromList(const QVariantList &l, Effects *out)
{
    Effects made;
    for (const auto &item : l) {
        const QVariantMap m = item.toMap();
        const Type *t = nullptr;
        for (const auto &k : kTypes) if (m["id"].toString() == k.id) t = &k;
        rv::data::Effect e;
        if (!t) { // made by another program: written back as it was
            const QByteArray raw = QByteArray::fromBase64(m["raw"].toString().toLatin1());
            if (raw.isEmpty() || !e.ParseFromArray(raw.constData(), int(raw.size()))) continue;
            e.set_enabled(m.value("enabled", true).toBool());
            *made.Add() = e;
            continue;
        }
        pro::newUuid(e.mutable_uuid());
        e.set_name(t->name);
        e.set_render_id(renderId(*t).toStdString());
        e.set_category("Media");
        e.set_enabled(m.value("enabled", true).toBool());
        auto *v = e.add_variables();
        v->set_name("Amount");
        v->mutable_float_()->set_value(float(std::clamp(m.value("amount", t->amount).toDouble(), 0.0, 1.0)));
        v->mutable_float_()->set_default_value(float(t->amount));
        v->mutable_float_()->set_max(1);
        if (t->color) {
            auto *c = e.add_variables();
            c->set_name("Color");
            pro::setColor(c->mutable_color()->mutable_color(), m.value("color", QColor(t->color)).value<QColor>());
            pro::setColor(c->mutable_color()->mutable_default_color(), QColor(t->color));
        }
        *made.Add() = e;
    }
    out->Swap(&made);
}

} // namespace mediafx
