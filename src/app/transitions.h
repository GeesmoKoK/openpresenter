#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include "effects.pb.h"

// Slide & media transitions (SPEC §3.7). A transition is exposed to QML as
// {type, name, duration (s), direction, color (fade)}. Types: see kTypes in transitions.cpp.
// direction: left right up down topLeft topRight bottomLeft bottomRight (movement direction).
// Hierarchy: slide transition > presentation transition > global slide transition; media: global.
// Props, messages and Bible slides have one of their own each and never follow the global ones.
class Transitions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantMap slide READ slide NOTIFY changed)
    Q_PROPERTY(QVariantMap media READ media NOTIFY changed)
    Q_PROPERTY(QVariantList types READ types CONSTANT)
    Q_PROPERTY(QVariantList favorites READ favorites NOTIFY changed)
    Q_PROPERTY(int revision MEMBER m_rev NOTIFY changed)
public:
    static Transitions *instance();
    static Transitions *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QVariantMap slide() const { return m_slide; }
    QVariantMap media() const { return m_media; }
    QVariantList types() const;
    QVariantList favorites() const { return m_favorites; }

    Q_INVOKABLE void setGlobal(const QString &which, const QVariantMap &t); // which: slide | media
    Q_INVOKABLE QVariantMap forSlide(const QString &path, int cue) const;   // effective transition
    Q_INVOKABLE QVariantMap slideTransition(const QString &path, int cue) const;   // {} = none (follows presentation)
    Q_INVOKABLE QVariantMap presentationTransition(const QString &path) const;     // {} = none (follows global)
    Q_INVOKABLE void setSlideTransition(const QString &path, int cue, const QVariantMap &t);   // {} clears
    Q_INVOKABLE void setPresentationTransition(const QString &path, const QVariantMap &t);     // {} clears
    Q_INVOKABLE void addFavorite(const QString &name, const QVariantMap &t);
    Q_INVOKABLE void removeFavorite(int index);
    Q_INVOKABLE QString label(const QVariantMap &t) const;  // "Dissolve 0.5s"

    static QVariantMap toMap(const rv::data::Transition &t);
    static void fromMap(const QVariantMap &m, rv::data::Transition *t);
    // the text of an object that builds, letter by letter...: {type "" = none, by (Effect.EffectGrouping), direction}
    static QVariantMap textAnimation(const rv::data::Transition &t);
    static void setTextAnimation(rv::data::Transition *t, const QVariantMap &m);
    Q_INVOKABLE static QVariantList textAnimations();   // [{type, name}]
    static QVariantMap make(const QString &type, double duration, const QString &direction = {});
    static QVariantMap normalized(const QVariantMap &t);   // known type, sane duration, colour for "fade"
    // the ones that do not follow a global transition
    static void setOwn(rv::data::Transition *t, const QVariantMap &m);       // {} = back to Dissolve 0.5 s
    static void setOwnDuration(rv::data::Transition *t, double seconds);     // keeps the effect; a Cut becomes a Dissolve
    static void upgradeOwn(rv::data::Transition *t, double seconds);         // only a duration was stored: that was a Dissolve

signals:
    void changed();

private:
    explicit Transitions(QObject *parent = nullptr);
    void store();
    QVariantMap m_slide, m_media;
    QVariantList m_favorites;
    int m_rev = 0;
};
