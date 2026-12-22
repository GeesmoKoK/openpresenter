#pragma once
#include <QCache>
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QQmlEngine>
#include <memory>
#include "prodoc.h"
#include "renderer.h"

// Open presentation documents, shared by every view. Documents are keyed by file path.
class DocStore : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList mediaDirs READ mediaDirs WRITE setMediaDirs NOTIFY mediaDirsChanged)
public:
    static DocStore *instance();
    static DocStore *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    rv::data::Presentation *get(const QString &path); // loads on demand, nullptr if unreadable
    void adopt(const QString &path, const rv::data::Presentation &p);
    Q_INVOKABLE void touch(const QString &path);        // after an in-memory edit
    Q_INVOKABLE bool save(const QString &path);
    Q_INVOKABLE bool isDirty(const QString &path) const { return m_dirty.contains(path); }
    // between hold() and release() touch() and save() are only noted, so an edit of many slides saves and notifies once
    void hold() { m_held = true; }
    void release();
    Q_INVOKABLE void reload(const QString &path);
    QStringList reloadChanged();   // documents without unsaved edits that another program rewrote
    Q_INVOKABLE void forget(const QString &path);
    Q_INVOKABLE int revision(const QString &path) const { return m_rev.value(path); }
    Q_INVOKABLE QString name(const QString &path);

    const rv::data::PresentationSlide *slide(const QString &path, int cue);
    render::Context renderContext(const QString &path = {});   // path: whose song key applies
    QImage image(const QString &file);

    QStringList mediaDirs() const { return m_mediaDirs; }
    void setMediaDirs(const QStringList &d) { m_mediaDirs = d; emit mediaDirsChanged(); }

signals:
    void documentChanged(const QString &path);
    void mediaDirsChanged();

private:
    explicit DocStore(QObject *parent = nullptr) : QObject(parent) {}
    QHash<QString, std::shared_ptr<rv::data::Presentation>> m_docs;
    QHash<QString, int> m_rev;
    QSet<QString> m_dirty, m_heldTouch, m_heldSave;
    bool m_held = false;
    QHash<QString, QDateTime> m_time;   // file time of the version in memory
    QStringList m_mediaDirs;
    QCache<QString, QImage> m_images{256 * 1024}; // cost in KiB (~256 MiB)
};
