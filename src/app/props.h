#pragma once
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include "propDocument.pb.h"
#include "collectionElementType.pb.h"

// Props (SPEC §4.7). Document: <proRoot>/Configuration/Props (rv.data.PropDocument).
// Prop slides are mirrored into an in-memory presentation (renderPath, cue i = prop i) so the
// regular SlideView renders them and the slide editor can edit them (Props Editor).
class Props : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList list READ list NOTIFY propsChanged)            // props of the current collection
    Q_PROPERTY(QVariantList allProps READ allProps NOTIFY propsChanged)
    Q_PROPERTY(QVariantList collections READ collections NOTIFY propsChanged)
    Q_PROPERTY(QString currentCollection READ currentCollection WRITE setCurrentCollection NOTIFY propsChanged)
    Q_PROPERTY(QVariantList activeIndices READ activeIndices NOTIFY activeChanged)
    Q_PROPERTY(bool anyActive READ anyActive NOTIFY activeChanged)
    Q_PROPERTY(QString renderPath READ renderPath CONSTANT)
    Q_PROPERTY(double transitionDuration READ transitionDuration WRITE setTransitionDuration NOTIFY propsChanged)
    Q_PROPERTY(QVariantMap transition READ transition WRITE setTransition NOTIFY propsChanged)   // see Transitions; {} = default
public:
    static Props *instance();
    static Props *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    rv::data::PropDocument &document() { return m_doc; }   // raw access for imports, followed by commitDocument()
    void commitDocument() { changed(); }

    QVariantList list() const;
    QVariantList allProps() const;
    QVariantList collections() const;
    QString currentCollection() const { return m_collection; }
    void setCurrentCollection(const QString &uuid) { m_collection = uuid.toUpper(); emit propsChanged(); }
    QVariantList activeIndices() const;
    bool anyActive() const { return !m_active.isEmpty(); }
    QString renderPath() const;
    double transitionDuration() const { return transition().value("duration").toDouble(); }
    void setTransitionDuration(double d);
    QVariantMap transition() const;
    void setTransition(const QVariantMap &t);

    Q_INVOKABLE QString add(const QString &name = {});
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE QString duplicate(const QString &uuid);
    Q_INVOKABLE void rename(const QString &uuid, const QString &name);
    Q_INVOKABLE void setAutoClear(const QString &uuid, bool enabled, double seconds);
    Q_INVOKABLE int indexOf(const QString &uuid) const;
    Q_INVOKABLE void show(const QString &uuid) { show(uuid, -1); }
    Q_INVOKABLE void hide(const QString &uuid);
    Q_INVOKABLE void toggle(const QString &uuid) { isActive(uuid) ? hide(uuid) : show(uuid); }
    Q_INVOKABLE bool isActive(const QString &uuid) const { return m_active.contains(uuid.toUpper()); }
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE QString addCollection(const QString &name);
    Q_INVOKABLE void removeCollection(const QString &uuid);
    Q_INVOKABLE void renameCollection(const QString &uuid, const QString &name);
    Q_INVOKABLE void setSingleProp(const QString &collection, bool on);
    Q_INVOKABLE void addToCollection(const QString &prop, const QString &collection);
    Q_INVOKABLE void removeFromCollection(const QString &prop, const QString &collection);
    Q_INVOKABLE void openEditor(const QString &uuid = {}) { emit editorRequested(uuid); }

    static constexpr double OwnAutoClear = -1, VideoLength = -2;
    // autoClear < 0: see above; OwnAutoClear: use the prop's own setting; 0: never; > 0 seconds
    void show(const QString &uuid, double autoClear);
    QString resolve(const rv::data::CollectionElementType &id) const;
    const rv::data::PropDocument &document() const { return m_doc; }

signals:
    void propsChanged();
    void activeChanged();
    void shown(const QString &uuid, const QString &name);   // timeline recording
    void editorRequested(const QString &uuid);

private:
    explicit Props(QObject *parent = nullptr);
    rv::data::PropSlide *propSlide(rv::data::Cue &c);
    rv::data::PropDocument::PropCollection *mcollection(const QString &uuid);
    QVariantMap entry(int i) const;
    void changed();
    void rebuild();
    void pullEdits();
    rv::data::PropDocument m_doc;
    QString m_collection;
    QHash<QString, int> m_active;   // uuid -> which showing it is: the timer of an earlier one does nothing
    int m_showing = 0;
    bool m_adopting = false;
};
