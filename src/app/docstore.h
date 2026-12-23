#pragma once
#include <QTimer>
#include <QCache>
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QQmlEngine>
#include <memory>
#include "prodoc.h"
#include "renderer.h"

// A slide on air has a number of its own, above every cue index. DocStore::cue() and slide() take it like an index and find that
// slide wherever it moved in its document; when it was deleted they give its last version, so its picture stays.
struct Pin {
    static constexpr int First = 1 << 30;
    int id = -1;
    QString path;
    std::string uuid;
    int index = -1;          // -1 = deleted
    rv::data::Cue copy;
};
using PinRef = std::shared_ptr<Pin>;

// What a layer (Slide, Announcements) shows, and its place in the play order.
class OnAir {
public:
    QString path, arrangement;
    PinRef slide;            // null = nothing shown; the place stays, Next goes on from it
    void show(const QString &path, int cue, int row, const QString &arrangement);
    bool follow();           // the document or the arrangement changed: the same slide stays. True when its cue index or row is another one
    void rewind() { m_place = {}; }                 // the next slide is the first one
    int id() const { return slide ? slide->id : -1; }
    int cue() const { return slide ? m_cue : -1; }  // index in the document; -1 also when the slide on air was deleted
    int row() const { return slide && m_place.there ? m_place.row : -1; }
    QVector<int> order() const;                     // cue indexes in play order
    int step(int dir) const;                        // next or previous enabled row, or -1
    bool first() const { return m_place.row == 0; }
    bool last() const { return m_place.row == m_order.size() - m_place.there; }
private:
    QStringList m_order;     // cue uuids, as of the last follow()
    QString m_id;
    pro::Place m_place;
    int m_cue = -1;
};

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
    bool isOpen(const QString &path) const { return m_docs.contains(path); }
    void renamed(const QString &from, const QString &to);   // the file has a new path: what is open and on air goes on under it
    Q_INVOKABLE QStringList cueIds(const QString &path);   // of all slides, in the order of the file: an index may be another slide after an edit
    Q_INVOKABLE int revision(const QString &path) const { return m_rev.value(path); }
    Q_INVOKABLE QString name(const QString &path);

    // cue: an index, or the number of a pin
    const rv::data::Cue *cue(const QString &path, int cue);
    const rv::data::PresentationSlide *slide(const QString &path, int cue);
    PinRef pin(const QString &path, int cue);   // the same slide keeps its number while it is in use
    void followPins(const QString &path);       // after an edit that is not notified yet
    render::Context renderContext(const QString &path = {});   // path: whose song key applies
    QImage image(const QString &file);

    QStringList mediaDirs() const { return m_mediaDirs; }
    void setMediaDirs(const QStringList &d) { m_mediaDirs = d; emit mediaDirsChanged(); }

signals:
    void documentChanged(const QString &path);
    void documentRenamed(const QString &from, const QString &to);   // before documentChanged(to)
    void mediaDirsChanged();

private:
    explicit DocStore(QObject *parent = nullptr);
    void changed(const QString &path) { followPins(path); emit documentChanged(path); }
    QHash<QString, std::shared_ptr<rv::data::Presentation>> m_docs;
    QList<std::weak_ptr<Pin>> m_pins;
    QList<PinRef> m_recent;             // a slide that goes off air is still seen during its transition
    int m_nextPin = Pin::First;
    QHash<QString, int> m_rev;
    QSet<QString> m_dirty, m_heldTouch, m_heldSave, m_unsaved;   // unsaved: writing them failed
    QTimer m_retry;
    bool m_held = false;
    QHash<QString, QDateTime> m_time;   // file time of the version in memory
    QStringList m_mediaDirs;
    QCache<QString, QImage> m_images{256 * 1024}; // cost in KiB (~256 MiB)
};
