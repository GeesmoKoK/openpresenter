#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

// Backgrounds drawn while they are shown (src/shaders/backgrounds), so they never start again like a video loop does.
// One is kept as a PNG: a still picture of it, with how to draw it in a text of the file. So it is a media file like any
// other (bin, slides, playlists, bundles), and a program that does not know them shows the picture.
class Backgrounds : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList types READ types CONSTANT)         // [{type, name, colors, soft}]
    Q_PROPERTY(QVariantList palettes READ palettes CONSTANT)   // [{name, colors}]
    Q_PROPERTY(int revision READ revision NOTIFY changed)      // a file was written: read() may say something else
public:
    static Backgrounds *instance();
    static Backgrounds *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    QVariantList types() const;
    QVariantList palettes() const;
    int revision() const { return m_revision; }
    // {type, colors: [4], speed, size, amount, dim, seed}, all within their limits; {} if the file is a common picture
    Q_INVOKABLE QVariantMap read(const QString &fileOrUrl) const;
    static QVariantMap checked(const QVariantMap &recipe);
    // Writes it into Media/Backgrounds, or over `file`; returns the file, "" if it cannot be written
    Q_INVOKABLE QString save(const QString &name, const QVariantMap &recipe, const QVariant &picture, const QString &file = {});
    // The clock of all of them, so preview and outputs show the same moment. It starts again when none is shown.
    Q_INVOKABLE double seconds() const { return 60 + m_clock.elapsed() / 1000.0; }
    Q_INVOKABLE void use(bool on);

signals:
    void changed();

private:
    explicit Backgrounds(QObject *parent = nullptr) : QObject(parent) { m_clock.start(); }
    QElapsedTimer m_clock;
    int m_used = 0, m_revision = 0;
    struct Known { qint64 when, size; QVariantMap recipe; };
    mutable QHash<QString, Known> m_known;
};
