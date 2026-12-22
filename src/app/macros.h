#pragma once
#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include "macros.pb.h"

// Macros (SPEC §4.12). Document: <proRoot>/Configuration/Macros (rv.data.MacrosDocument).
class Macros : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList list READ list NOTIFY macrosChanged)         // macros of the current collection
    Q_PROPERTY(QVariantList allMacros READ allMacros NOTIFY macrosChanged)
    Q_PROPERTY(QVariantList collections READ collections NOTIFY macrosChanged)
    Q_PROPERTY(QString currentCollection READ currentCollection WRITE setCurrentCollection NOTIFY macrosChanged)
    Q_PROPERTY(QStringList iconNames READ iconNames CONSTANT)
public:
    static Macros *instance();
    static Macros *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    rv::data::MacrosDocument &document() { return m_doc; }   // raw access for imports, followed by commitDocument()
    void commitDocument() { changed(); }

    QVariantList list() const;
    QVariantList allMacros() const;
    QVariantList collections() const;
    QString currentCollection() const { return m_collection; }
    void setCurrentCollection(const QString &uuid) { m_collection = uuid.toUpper(); emit macrosChanged(); }
    QStringList iconNames() const;    // index = Macro.ImageType

    Q_INVOKABLE QString add(const QString &name = {});
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE QString duplicate(const QString &uuid);
    Q_INVOKABLE void rename(const QString &uuid, const QString &name);
    Q_INVOKABLE void setColor(const QString &uuid, const QColor &c);
    Q_INVOKABLE void setIcon(const QString &uuid, int imageType);
    Q_INVOKABLE void setTriggerOnStartup(const QString &uuid, bool on);
    Q_INVOKABLE QVariantList actions(const QString &uuid) const;
    Q_INVOKABLE void setActions(const QString &uuid, const QVariantList &actions);
    Q_INVOKABLE void addAction(const QString &uuid, const QVariantMap &action);
    Q_INVOKABLE void trigger(const QString &uuid);
    Q_INVOKABLE QString addCollection(const QString &name);
    Q_INVOKABLE void removeCollection(const QString &uuid);
    Q_INVOKABLE void renameCollection(const QString &uuid, const QString &name);
    Q_INVOKABLE void addToCollection(const QString &macro, const QString &collection);
    Q_INVOKABLE void removeFromCollection(const QString &macro, const QString &collection);
    Q_INVOKABLE void openEditor(const QString &uuid) { emit editorRequested(uuid); }
    // MIDI/DMX style: index relative to the selected collection
    Q_INVOKABLE void triggerIndex(int index);

    QString resolve(const rv::data::CollectionElementType &id) const;
    QVariantMap look(const rv::data::CollectionElementType &id) const;   // {uuid, color, kind (iconNames)}; {} = no such macro
    const rv::data::MacrosDocument &document() const { return m_doc; }

signals:
    void macrosChanged();
    void triggered(const QString &uuid);
    void editorRequested(const QString &uuid);

private:
    explicit Macros(QObject *parent = nullptr);
    rv::data::MacrosDocument::Macro *mfind(const QString &uuid);
    rv::data::MacrosDocument::MacroCollection *mcollection(const QString &uuid);
    QVariantMap entry(const rv::data::MacrosDocument::Macro &m) const;
    void changed();
    rv::data::MacrosDocument m_doc;
    QString m_collection;
};
