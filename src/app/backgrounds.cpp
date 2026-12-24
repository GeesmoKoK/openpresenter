#include "backgrounds.h"
#include "appcontroller.h"
#include "mediathumbs.h"
#include <QBuffer>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <cmath>

static const char *const kKey = "OpenPresenter-Background";

namespace {
struct Palette { const char *id, *name; const char *colors[4]; };   // from the ground to the light
const Palette kPalettes[] = {
    {"dusk", QT_TRANSLATE_NOOP("Backgrounds", "Dusk"), {"#1B1C4B", "#4B49B0", "#F0807A", "#FFCF9E"}},
    {"clay", QT_TRANSLATE_NOOP("Backgrounds", "Clay"), {"#3A1210", "#A33A24", "#F0834A", "#FFD9A8"}},
    {"sage", QT_TRANSLATE_NOOP("Backgrounds", "Sage"), {"#06302A", "#0F7A5F", "#5CC78F", "#E4F5B8"}},
    {"sea", QT_TRANSLATE_NOOP("Backgrounds", "Sea"), {"#062B45", "#0A6E9A", "#2FBFC4", "#D8FBEA"}},
    {"sand", QT_TRANSLATE_NOOP("Backgrounds", "Sand"), {"#4A2412", "#C06A2B", "#F7B65A", "#FFEDC2"}},
    {"rose", QT_TRANSLATE_NOOP("Backgrounds", "Rose"), {"#3D0F33", "#B0315F", "#FF8686", "#FFD8C2"}},
    {"ember", QT_TRANSLATE_NOOP("Backgrounds", "Ember"), {"#2E0B14", "#B52A1E", "#FF8A3A", "#FFDE96"}},
    {"olive", QT_TRANSLATE_NOOP("Backgrounds", "Olive"), {"#1E2B0C", "#5C7A18", "#D3C23C", "#FFF3B0"}},
    {"plum", QT_TRANSLATE_NOOP("Backgrounds", "Plum"), {"#220F45", "#6A35B5", "#E07BC0", "#FFD6DC"}},
    {"prism", QT_TRANSLATE_NOOP("Backgrounds", "Prism"), {"#0B0C22", "#2F62F5", "#EE3F82", "#FFB840"}},
    {"night", QT_TRANSLATE_NOOP("Backgrounds", "Night"), {"#070F33", "#1D3F9E", "#5C9DFF", "#E2F0FF"}},
    {"stone", QT_TRANSLATE_NOOP("Backgrounds", "Stone"), {"#1C2230", "#4C5C78", "#9DB2CC", "#F5F1E6"}}};
struct Type { const char *id, *name, *palette; bool soft; };   // soft: nothing sharp in it, drawn at half the size
const Type kTypes[] = {
    {"fluid", QT_TRANSLATE_NOOP("Backgrounds", "Fluid"), "prism", false},
    {"haze", QT_TRANSLATE_NOOP("Backgrounds", "Haze"), "dusk", false},
    {"dunes", QT_TRANSLATE_NOOP("Backgrounds", "Dunes"), "clay", false},
    {"drape", QT_TRANSLATE_NOOP("Backgrounds", "Drape"), "sage", false},
    {"orb", QT_TRANSLATE_NOOP("Backgrounds", "Orb"), "ember", false},
    {"halo", QT_TRANSLATE_NOOP("Backgrounds", "Halo"), "night", false},
    {"paper", QT_TRANSLATE_NOOP("Backgrounds", "Cut Paper"), "sea", false},
    {"petals", QT_TRANSLATE_NOOP("Backgrounds", "Petals"), "rose", false},
    {"leaves", QT_TRANSLATE_NOOP("Backgrounds", "Window Light"), "sand", false},
    {"hills", QT_TRANSLATE_NOOP("Backgrounds", "Hills"), "dusk", false},
    {"water", QT_TRANSLATE_NOOP("Backgrounds", "Water"), "sea", false},
    {"motes", QT_TRANSLATE_NOOP("Backgrounds", "Soft Lights"), "rose", false},
    {"dust", QT_TRANSLATE_NOOP("Backgrounds", "Dust in the Light"), "sand", false},
    {"ink", QT_TRANSLATE_NOOP("Backgrounds", "Ink"), "plum", true},
    {"smoke", QT_TRANSLATE_NOOP("Backgrounds", "Smoke"), "dusk", true},
    {"lines", QT_TRANSLATE_NOOP("Backgrounds", "Contours"), "sage", false},
    {"ripples", QT_TRANSLATE_NOOP("Backgrounds", "Ripples"), "night", false},
    {"clouds", QT_TRANSLATE_NOOP("Backgrounds", "Sky"), "rose", true},
    {"reeds", QT_TRANSLATE_NOOP("Backgrounds", "Ribbed Glass"), "clay", false}};

QVariantList colorsOf(const Palette &p) { QVariantList l; for (const char *c : p.colors) l << QString(c); return l; }
}

Backgrounds *Backgrounds::instance()
{
    static auto *one = new Backgrounds(AppController::instance());
    return one;
}

QVariantList Backgrounds::types() const
{
    QVariantList l;
    for (const Type &t : kTypes)
        for (const Palette &p : kPalettes)
            if (qstrcmp(p.id, t.palette) == 0) l << QVariantMap{{"type", t.id}, {"name", tr(t.name)}, {"colors", colorsOf(p)}, {"soft", t.soft}};
    return l;
}

QVariantList Backgrounds::palettes() const
{
    QVariantList l;
    for (const Palette &p : kPalettes) l << QVariantMap{{"name", tr(p.name)}, {"colors", colorsOf(p)}};
    return l;
}

QVariantMap Backgrounds::checked(const QVariantMap &r)
{
    const QString type = r["type"].toString();
    const Type *t = std::find_if(std::begin(kTypes), std::end(kTypes), [&](const Type &x) { return type == QLatin1String(x.id); });
    if (t == std::end(kTypes)) return {};   // also keeps names of files out of the path of the shader
    auto number = [&](const char *k, double normal, double lowest, double highest) {
        bool ok = false;
        const double v = r.value(k).toDouble(&ok);
        return ok && std::isfinite(v) ? std::clamp(v, lowest, highest) : normal;
    };
    const Palette *p = std::find_if(std::begin(kPalettes), std::end(kPalettes), [&](const Palette &x) { return qstrcmp(x.id, t->palette) == 0; });
    QVariantList colors = colorsOf(*p);
    const QVariantList own = r["colors"].toList();
    for (int i = 0; i < 4 && i < own.size(); ++i) if (const QColor c(own[i].toString()); c.isValid()) colors[i] = c.name();
    return {{"type", type}, {"colors", colors}, {"soft", t->soft}, {"speed", number("speed", 1, 0, 4)}, {"size", number("size", 0.5, 0, 1)},
            {"amount", number("amount", 0.5, 0, 1)}, {"dim", number("dim", 0, 0, 1)}, {"seed", number("seed", 0, 0, 100)}};
}

QVariantMap Backgrounds::read(const QString &fileOrUrl) const
{
    const QString file = AppController::toLocalFile(fileOrUrl);
    if (!file.endsWith(".png", Qt::CaseInsensitive)) return {};
    const QFileInfo fi(file);
    const qint64 when = fi.lastModified().toMSecsSinceEpoch(), size = fi.size();
    if (const auto it = m_known.constFind(file); it != m_known.constEnd() && it->when == when && it->size == size) return it->recipe;
    QVariantMap recipe;
    if (const QByteArray text = QImageReader(file, "png").text(kKey).toUtf8(); !text.isEmpty() && text.size() < 4096) recipe = checked(QJsonDocument::fromJson(text).object().toVariantMap());
    m_known.insert(file, {when, size, recipe});
    return recipe;
}

QString Backgrounds::save(const QString &name, const QVariantMap &wanted, const QVariant &picture, const QString &over)
{
    QVariantMap recipe = checked(wanted);
    if (recipe.isEmpty() || (!over.isEmpty() && read(over).isEmpty())) return {};
    QImage image = picture.value<QImage>();
    if (image.isNull() || image.pixelColor(image.rect().center()).alpha() == 0) {   // no graphics card to draw it with
        image = QImage(1920, 1080, QImage::Format_RGB32);
        QLinearGradient g(0, 0, 0, image.height());
        const QVariantList c = recipe["colors"].toList();
        g.setColorAt(0, QColor(c[1].toString())); g.setColorAt(1, QColor(c[0].toString()));
        QPainter(&image).fillRect(image.rect(), g);
    }
    image = image.convertToFormat(QImage::Format_RGB32);
    recipe.remove("soft");
    QString file = over;
    if (file.isEmpty()) {
        const QDir dir(AppController::instance()->proRoot() + "/Media/Backgrounds");
        if (!dir.mkpath(".")) return {};
        QString base = name.simplified().left(80);
        base.remove(QRegularExpression("[/\\\\:*?\"<>|\\x00-\\x1f]"));
        while (base.startsWith('.')) base.remove(0, 1);
        if (base.isEmpty()) base = tr("Background");
        file = dir.filePath(base + ".png");
        for (int i = 2; QFileInfo::exists(file); ++i) file = dir.filePath(QStringLiteral("%1 %2.png").arg(base).arg(i));
    }
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly)) return {};
    QImageWriter w(&out, "png");
    w.setText(kKey, QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(recipe)).toJson(QJsonDocument::Compact)));
    if (!w.write(image) || !out.commit()) return {};
    m_known.remove(file);
    MediaThumbs::instance()->forget(file);
    ++m_revision;
    emit changed();
    return file;
}

void Backgrounds::use(bool on)
{
    if (on && m_used == 0) m_clock.restart();
    m_used += on ? 1 : -1;
}
