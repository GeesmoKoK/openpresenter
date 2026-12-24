#pragma once
#include <QFileInfo>
#include <QFile>
#include <QUrl>
#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QCoreApplication>
#include <QTimer>
#include <functional>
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

    // kind: "media" | "import" | "output" | "capture" | "network" | "video" | "save" | "export"; safe to call from property getters (queued)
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
    // After every attempt to save a file: says so when it starts to fail, not at each try.
    // again: writes it as it was; tried until it works, and once more on quitting.
    bool saved(const QString &file, bool ok, const std::function<bool()> &again = {})
    {
        const bool known = m_unsaved.contains(file);
        if (ok) m_unsaved.remove(file);
        else m_unsaved[file] = again;
        if (!ok && again && !m_retry.isActive()) m_retry.start(10000);
        if (!ok && !known) {
            post("save", tr("Could not save %1. Check the disk and the permissions of its folder: until it is saved, its changes are lost when the program closes.").arg(QDir::toNativeSeparators(file)));
        }
        return ok;
    }
    // After reading a file that will be written again: one that cannot be read is copied aside first, what is saved in its place would end it.
    bool loaded(const QString &file, bool ok)
    {
        const QFileInfo f(file);
        if (ok || !f.size()) return ok;
        const QString copy = file + f.lastModified().toString(".'damaged'-yyyyMMdd-HHmmss");
        if (QFileInfo::exists(copy) || QFile::copy(file, copy))
            post("save", tr("%1 is damaged and was not read. It was kept as %2.").arg(QDir::toNativeSeparators(file), QFileInfo(copy).fileName()));
        else post("save", tr("%1 cannot be read, and it could not be copied either.").arg(QDir::toNativeSeparators(file)));
        return ok;
    }
    void saveAgain()
    {
        bool left = false;
        for (const QString &f : m_unsaved.keys()) if (const auto again = m_unsaved[f]) { if (again()) m_unsaved.remove(f); else left = true; }
        if (!left) m_retry.stop();
    }
    bool created(const QString &file, bool ok)
    {
        if (!ok) post("save", tr("Could not create %1. Check the disk and the permissions of its folder.").arg(QDir::toNativeSeparators(file)));
        return ok;
    }
    Q_INVOKABLE void unreadablePicture(const QUrl &url)
    {
        const QString file = url.toLocalFile();
        if (QFileInfo::exists(file)) post("media", tr("The picture %1 cannot be shown: it is damaged or too large.").arg(QDir::toNativeSeparators(file)));
    }
    Q_INVOKABLE void markRead() { if (std::exchange(m_unread, 0)) emit changed(); }
    Q_INVOKABLE void clear() { m_items.clear(); m_unread = 0; emit changed(); }
    QVariantList items() const { return m_items; }
    int unread() const { return m_unread; }

signals:
    void changed();

private:
    Notifications()
    {
        connect(&m_retry, &QTimer::timeout, this, &Notifications::saveAgain);
        connect(qApp, &QCoreApplication::aboutToQuit, this, &Notifications::saveAgain);
    }   // one instance: QML gets it through create()
    QVariantList m_items;
    QHash<QString, std::function<bool()>> m_unsaved;
    QTimer m_retry;
    int m_unread = 0;
};
