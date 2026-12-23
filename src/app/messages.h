#pragma once
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <functional>
#include "effects.pb.h"
#include "messages.pb.h"
#include "slide.pb.h"
#include "collectionElementType.pb.h"

namespace msgtext {
using Values = google::protobuf::RepeatedPtrField<rv::data::Message::TokenValue>;
using Dynamic = std::function<QString(const rv::data::Message::Token &, const rv::data::Message::TokenValue *)>;
QString tokenName(const rv::data::Message::Token &t);
// Value for a token: overrides first (by token id, then name), then the message's own values.
const rv::data::Message::TokenValue *valueFor(const rv::data::Message &m, const rv::data::Message::Token &t, const Values *overrides);
// Replaces every {Token Name} in message_text. Text tokens use their value; timer/clock tokens ask dyn.
QString substitute(const rv::data::Message &m, const Values *overrides, const Dynamic &dyn);
// Rebuilds the token list from {Name} references: timers by name -> timer token, "Clock" -> clock token,
// anything else -> text token. Existing tokens (and their values) are kept.
void syncTokens(rv::data::Message &m, const std::function<QString(const QString &)> &timerUuidByName);
// Theme slide with its first text box replaced by text, or a default lower third.
rv::data::Slide buildSlide(const QString &text, const rv::data::Slide *theme);
}

// Messages (SPEC §4.8). Document: <proRoot>/Configuration/Messages (rv.data.MessageDocument).
class Messages : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList list READ list NOTIFY messagesChanged)
    Q_PROPERTY(QVariantList activeIndices READ activeIndices NOTIFY activeChanged)
    Q_PROPERTY(bool anyActive READ anyActive NOTIFY activeChanged)
    Q_PROPERTY(QString renderPath READ renderPath CONSTANT)
    Q_PROPERTY(double transitionDuration READ transitionDuration WRITE setTransitionDuration NOTIFY messagesChanged)
    Q_PROPERTY(QVariantMap transition READ transition WRITE setTransition NOTIFY messagesChanged)   // see Transitions; {} = default
    Q_PROPERTY(QStringList themes READ themes NOTIFY messagesChanged)
public:
    static Messages *instance();
    static Messages *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    rv::data::MessageDocument &document() { return m_doc; }   // raw access for imports, followed by commitDocument()
    void commitDocument() { changed(); }

    QVariantList list() const;
    QVariantList activeIndices() const;
    bool anyActive() const { return !m_active.isEmpty(); }
    QString renderPath() const;
    double transitionDuration() const { return transition().value("duration").toDouble(); }
    void setTransitionDuration(double d);
    QVariantMap transition() const;
    void setTransition(const QVariantMap &t);
    static rv::data::Transition savedTransition();   // from the settings; older ones only have the seconds of a dissolve
    QStringList themes() const;

    Q_INVOKABLE QString add(const QString &title = {});
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE void rename(const QString &uuid, const QString &title);
    Q_INVOKABLE void setText(const QString &uuid, const QString &text);
    Q_INVOKABLE void setTokenValue(const QString &uuid, const QString &token, const QString &value);
    Q_INVOKABLE void setTokenFormat(const QString &uuid, const QString &token, const QString &unit, int style);   // see timermath::setFormatUnit
    Q_INVOKABLE void setClearType(const QString &uuid, int type);   // 0 manual, 1 after time, 2 after timers
    Q_INVOKABLE void setTimeToRemove(const QString &uuid, double seconds);
    Q_INVOKABLE void setVisibleOnNetwork(const QString &uuid, bool on);
    void themeRenamed(const QString &was, const QString &now);
    Q_INVOKABLE void setTheme(const QString &uuid, const QString &theme, int slideIndex = 0);
    Q_INVOKABLE int themeSlideIndex(const QString &uuid) const;   // where the theme slide of the message is now
    Q_INVOKABLE QStringList tokenSuggestions() const;            // timer names + Clock
    Q_INVOKABLE QString preview(const QString &uuid) const;
    Q_INVOKABLE void show(const QString &uuid);
    Q_INVOKABLE void hide(const QString &uuid);
    Q_INVOKABLE void toggle(const QString &uuid) { isActive(uuid) ? hide(uuid) : show(uuid); }
    Q_INVOKABLE bool isActive(const QString &uuid) const { return m_active.contains(uuid.toUpper()); }
    Q_INVOKABLE void clearAll();

    void show(const QString &uuid, const msgtext::Values &overrides);
    QString resolve(const rv::data::CollectionElementType &id) const;
    const rv::data::MessageDocument &document() const { return m_doc; }

signals:
    void messagesChanged();
    void activeChanged();
    void shown(const QString &uuid, const QString &name);   // timeline recording

private:
    explicit Messages(QObject *parent = nullptr);
    rv::data::Message *mfind(const QString &uuid);
    int indexOf(const QString &uuid) const;
    void changed();
    void rebuild();            // regenerates the render document
    void refresh(bool force);  // updates slides of active messages
    QString textFor(const rv::data::Message &m) const;
    void onTimerExpired(const QString &timer);
    rv::data::MessageDocument m_doc;
    QHash<QString, msgtext::Values> m_active;   // active message uuid -> token overrides
    QHash<QString, QString> m_rendered;         // uuid -> last rendered text
    void armRemoval(const rv::data::Message &m);
    QHash<QString, int> m_gen;                  // auto-clear generation
    void saveTransition();
    rv::data::Transition m_transition;          // MessageDocument has no field for it: kept in the settings
};
