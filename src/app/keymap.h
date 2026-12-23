#pragma once
#include <QKeySequence>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTimer>
#include <QVariantList>
#include "hotKey.pb.h"
#include "keymapping.pb.h"

// Hot keys (SPEC §3.1.3) as the original stores them: one key code, no modifiers.
namespace hotkey {
QString name(rv::data::KeyCode c);               // "A", "F8", "KEYPAD_1"; empty for none
rv::data::KeyCode code(const QString &name);     // KEY_CODE_UNKNOWN when it is not a key
rv::data::KeyCode fromQt(int key, Qt::KeyboardModifiers mods);
}

// Key Mappings (SPEC §4.22): <proRoot>/Configuration/KeyMappings (rv.data.KeyMappingDocument).
// kind: menu (id = "File/Print…") | clearGroup | macro | prop | timer | group | cue | look (id = uuid) | stageLayout (id = "screen.layout").
// The format has no field for the last two: they are menu items "@look/<id>/<name>" and "@stageLayout/<id>/<name>".
// Menu shortcuts are applied by MainMenu; everything else is handled here, from the main window's key presses.
class KeyMap : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(bool hotKeysEnabled MEMBER m_hotKeys NOTIFY enabledChanged)     // Show mode, focus not in a text field
    Q_PROPERTY(bool commandsEnabled MEMBER m_commands NOTIFY enabledChanged)   // focus not in a text field
    Q_PROPERTY(QString number READ number NOTIFY numberChanged)                // slide number being typed: Enter goes to it
    Q_PROPERTY(bool peek MEMBER m_peek NOTIFY peekChanged)                     // ~ held down: Easy view
    // The keyboard is on the main window, not on a tool window (whose `active` says the same for both: one belongs to the other)
    Q_PROPERTY(bool message MEMBER m_message NOTIFY messageChanged)   // a box with nothing but OK is open: Return is for it
    Q_PROPERTY(bool mainFocused READ mainFocused NOTIFY mainFocusedChanged)
    Q_PROPERTY(QObject *focusWindow READ focusWindow NOTIFY mainFocusedChanged)   // a tool window with editCommand(c) gets the edit commands of the menu bar
    // The keyboard is on an output window: a clicker has to work there too
    Q_PROPERTY(bool outputFocused READ outputFocused NOTIFY mainFocusedChanged)
public:
    static KeyMap *instance();
    static KeyMap *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    int revision() const { return m_rev; }
    Q_INVOKABLE void attach(QQuickWindow *w);
    Q_INVOKABLE void attachOutput(QQuickWindow *w);
    // Portable text ("Ctrl+Shift+K"); undefined when not mapped, "" when the default was removed.
    Q_INVOKABLE QVariant sequence(const QString &kind, const QString &id) const;
    Q_INVOKABLE void assign(const QString &kind, const QString &id, const QString &name, const QString &sequence);
    Q_INVOKABLE void reset(const QString &kind, const QString &id);
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE QVariantList targets() const;    // everything mappable besides menu items, and what has a key but is gone: [{kind, id, name, missing}]
    Q_INVOKABLE static QString sequenceOf(int key, int modifiers);   // "" for a lone modifier
    Q_INVOKABLE static QString normalized(const QString &s) { return QKeySequence(s).toString(QKeySequence::PortableText); }
    Q_INVOKABLE static QString hotKeyOf(int key, int modifiers) { return hotkey::name(hotkey::fromQt(key, Qt::KeyboardModifiers(modifiers))); }

    QString number() const { return m_number; }
    Q_INVOKABLE int takeNumber();   // on Enter: the number typed (0 = no slide has it), -1 = none

    Q_INVOKABLE bool asking() const;   // a modal dialog is open in the main window: its keys are not for the show
    Q_INVOKABLE bool closeFocused();   // Close Window on another window than the main one: closes a tool window, leaves an output alone

    bool mainFocused() const;
    QObject *focusWindow() const;
    bool outputFocused() const;
    bool handle(int key, Qt::KeyboardModifiers mods);   // true if something was triggered
    bool eventFilter(QObject *o, QEvent *e) override;

signals:
    void pressed(QPointF scene);   // any mouse press on the main window, before the item under it gets it
    void mainFocusedChanged();
    void messageChanged();
    void changed();
    void enabledChanged();
    void peekChanged();
    void numberChanged();

private:
    explicit KeyMap(QObject *parent = nullptr);
    google::protobuf::RepeatedPtrField<rv::data::KeyMapping> *list();
    rv::data::KeyMapping *find(const QString &kind, const QString &id);
    void save();
    bool trigger(const QString &kind, const QString &id);
    rv::data::KeyMappingDocument m_doc;
    QPointer<QQuickWindow> m_window;
    QList<QPointer<QQuickWindow>> m_outputs;
    void setNumber(const QString &n);
    QString m_number;
    QTimer m_numberTimer;
    int m_rev = 0;
    bool m_hotKeys = true, m_commands = true, m_peek = false, m_message = false;
};
