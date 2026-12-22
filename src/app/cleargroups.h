#pragma once
#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include "clearGroups.pb.h"
#include "collectionElementType.pb.h"

// Clear Groups (SPEC §4.4). Document: <proRoot>/Configuration/ClearGroups (rv.data.ClearGroupsDocument).
// Element keys: music, effects, messages, props, announcements, presentation, media, videoInput,
// plus timeline flags stopPresentationTimeline / stopAnnouncementsTimeline.
class ClearGroups : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList list READ list NOTIFY groupsChanged)
    Q_PROPERTY(QStringList iconNames READ iconNames CONSTANT)
public:
    static ClearGroups *instance();
    static ClearGroups *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    rv::data::ClearGroupsDocument &document() { return m_doc; }   // raw access for imports, followed by commitDocument()
    void commitDocument() { changed(); }

    QVariantList list() const;
    QStringList iconNames() const;   // index = ClearGroup.ImageType
    static QStringList elementKeys();

    Q_INVOKABLE QString add(const QString &name = {});
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE void move(int from, int to);
    Q_INVOKABLE void rename(const QString &uuid, const QString &name);
    Q_INVOKABLE void setIcon(const QString &uuid, int imageType);
    Q_INVOKABLE void setTint(const QString &uuid, bool on, const QColor &c);
    Q_INVOKABLE void setHidden(const QString &uuid, bool hidden);
    Q_INVOKABLE void setNextSlide(const QString &uuid, bool on);
    Q_INVOKABLE void setElement(const QString &uuid, const QString &key, bool on);
    Q_INVOKABLE void trigger(const QString &uuid);
    Q_INVOKABLE void configure() { emit configureRequested(); }   // opens the Configure Clear Groups window

    static bool hasElement(const rv::data::ClearGroupsDocument::ClearGroup &g, const QString &key);
    static void setElement(rv::data::ClearGroupsDocument::ClearGroup &g, const QString &key, bool on);
    static rv::data::ClearGroupsDocument::ClearGroup defaultGroup();
    QString resolve(const rv::data::CollectionElementType &id) const;

signals:
    void groupsChanged();
    void triggered(const QString &uuid);
    void configureRequested();

private:
    explicit ClearGroups(QObject *parent = nullptr);
    rv::data::ClearGroupsDocument::ClearGroup *mfind(const QString &uuid);
    void changed();
    rv::data::ClearGroupsDocument m_doc;
};
