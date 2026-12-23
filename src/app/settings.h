#pragma once
#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QVariant>
#include "presentation.pb.h"

// Settings window backing store (SPEC §4.22). Scalar options live in QSettings under "prefs/";
// global groups and labels are ProPresenter ProGroupsDocument / ProLabelsDocument files in
// <root>/Configuration so they stay compatible with the original's workspace layout.
class Prefs : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList groups READ groups WRITE setGroups NOTIFY groupsChanged)
    Q_PROPERTY(QVariantList labels READ labels WRITE setLabels NOTIFY labelsChanged)
    Q_PROPERTY(QString copyrightTemplate READ copyrightTemplate CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
public:
    static Prefs *instance();
    static Prefs *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    Q_INVOKABLE QVariant value(const QString &key, const QVariant &def = {}) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &v);
    Q_INVOKABLE void resetAll();
    QVariantList groups() const;   // [{uuid, name, color, hotKey}]
    void setGroups(const QVariantList &g);
    QVariantList labels() const;   // [{name, color}]
    void setLabels(const QVariantList &l);
    // hot key of a presentation group: its own, else that of the global group with the same name
    rv::data::KeyCode groupHotKey(const rv::data::Presentation &p, const QString &groupName) const;
    Q_INVOKABLE QColor groupColor(const QString &name) const; // invalid if not a global group
    // Settings ▸ Sync: mirrors Libraries/Playlists/Media with a folder; direction "up" | "down" | "both".
    // Newer file wins; returns the number of files copied.
    Q_INVOKABLE int syncNow();
    void syncInBackground();      // at startup, when enabled in Settings
    static int syncDirs(const QString &from, const QString &to, bool replaceNewer);
    // OPENPRESENTER_<suffix>; the pre-rename AMBON_<suffix> is still read for one release
    static QString env(const QString &suffix)
    {
        const QByteArray now = "OPENPRESENTER_" + suffix.toLatin1();
        return qEnvironmentVariableIsSet(now) ? qEnvironmentVariable(now) : qEnvironmentVariable("AMBON_" + suffix.toLatin1());
    }
    // first start after the rename: copy (never move) the settings and config/data folders of the old name
    static bool migrateSettings(const QString &oldOrg = QStringLiteral("Ambon"), const QString &oldApp = QStringLiteral("Ambon"));
    static void useInterfaceFont();   // the typeface of the interface; slides name their own
    static QString copyrightTemplate() { return QStringLiteral("“{title}” {artist} © {year} {publisher}  CCLI #{license}"); }
    QString version() const { return QStringLiteral(OPENPRESENTER_VERSION); }

signals:
    void changed(const QString &key);
    void groupsChanged();
    void labelsChanged();

private:
    explicit Prefs(QObject *parent = nullptr) : QObject(parent) {}
    struct SyncStep { QString from, to; bool replace; };
    QList<SyncStep> syncPlan() const;
    static int runPlan(const QList<SyncStep> &plan);
    void synced();
    QString file(const char *name) const;
};
