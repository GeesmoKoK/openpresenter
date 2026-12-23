#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include "slide.pb.h"

// Themes of the workspace: <root>/Themes/<name>/Theme, plain files directly in Themes are read too (SPEC §4.19).
class Themes : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList themes READ themes NOTIFY changed)              // {name, path, slides: [name]}
    Q_PROPERTY(QString defaultTheme READ defaultTheme NOTIFY changed)      // "path#slide" used for new presentations, or ""
public:
    static Themes *instance();
    static Themes *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QVariantList themes() const;
    QString defaultTheme() const;
    // "file#slide" of a setting, following its slide when others are added or taken out before it; "" when that slide is gone
    static QString followed(const QString &setting, const QString &ref);
    static QString nameOf(const QString &path);

    Q_INVOKABLE void refresh() { emit changed(); }                          // the folder may have changed
    Q_INVOKABLE QString add(const QString &name, const QString &copyOf = {}); // new or duplicated theme; returns its path
    Q_INVOKABLE QString rename(const QString &path, const QString &name);
    Q_INVOKABLE bool remove(const QString &path);                             // to the trash
    // Applies theme slide `slide` to one cue, or to every slide with cue -1. media: also put its media actions on the slides.
    Q_INVOKABLE void apply(const QString &path, int cue, const QString &theme, int slide, bool media);
    Q_INVOKABLE void setDefaultTheme(const QString &theme, int slide);
    void styleNew(rv::data::Slide *s) const;                                  // first slide of a new presentation

signals:
    void changed();
private:
    explicit Themes(QObject *parent = nullptr);
};
