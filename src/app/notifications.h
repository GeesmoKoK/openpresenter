#pragma once
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Toolbar ▸ Notifications (SPEC §1.2 #10): what went wrong while running, newest first.
// Modules post missing media, failed imports, capture/output/network errors; the same text is kept once.
class Notifications : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)   // [{kind, text, time}]
    Q_PROPERTY(int unread READ unread NOTIFY changed)
public:
    static Notifications *instance() { static Notifications n; return &n; }
    static Notifications *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    // kind: "media" | "import" | "output" | "capture" | "network" | "video"; safe to call from property getters (queued)
    Q_INVOKABLE void post(const QString &kind, const QString &text)
    {
        if (text.isEmpty()) return;
        QMetaObject::invokeMethod(this, [this, kind, text] {
            for (const QVariant &v : std::as_const(m_items))
                if (v.toMap().value("text") == text) return;
            m_items.prepend(QVariantMap{{"kind", kind}, {"text", text}, {"time", QDateTime::currentDateTime()}});
            if (m_items.size() > 200) m_items.removeLast();
            ++m_unread;
            emit changed();
        }, Qt::QueuedConnection);
    }
    Q_INVOKABLE void markRead() { if (std::exchange(m_unread, 0)) emit changed(); }
    Q_INVOKABLE void clear() { m_items.clear(); m_unread = 0; emit changed(); }
    QVariantList items() const { return m_items; }
    int unread() const { return m_unread; }

signals:
    void changed();

private:
    Notifications() = default;   // one instance: QML gets it through create()
    QVariantList m_items;
    int m_unread = 0;
};
