#pragma once
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QUrl>
#include <QVersionNumber>

class QNetworkReply;

// Looks for a newer release on GitHub and, only when the user says so, downloads and installs it.
// The one request sent on its own carries nothing about the user, the computer or the library.
class Updates : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString state READ state NOTIFY changed)   // "" | checking | current | available | downloading | failed
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString notes READ notes NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool canInstall READ canInstall NOTIFY changed)   // else the button opens the release page
public:
    struct Asset { QString name; QUrl url; QByteArray sha256; qint64 size = 0; };
    struct Release { QVersionNumber version; QString notes; QList<Asset> assets; };

    explicit Updates(const QUrl &api, const QString &downloads, const QString &package, QObject *parent = nullptr);
    static Updates *instance();
    static Updates *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    Q_INVOKABLE void check(bool manual);   // a silent check reports only a new version that was not skipped
    Q_INVOKABLE void install();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void skip();               // do not offer this version again on its own
    Q_INVOKABLE void openPage() const;
    void checkAtStartup();                 // Settings ▸ General ▸ Automatically check for updates

    QString state() const { return m_state; }
    QString version() const { return m_release.version.toString(); }
    QString notes() const { return m_release.notes; }
    QString error() const { return m_error; }
    double progress() const { return m_progress; }
    bool canInstall() const { return !m_asset.name.isEmpty(); }

    // Only assets under `downloads` that carry a checksum are kept. An invalid answer gives a null version.
    static Release parse(const QByteArray &json, const QString &downloads);
    static QString packageKind();          // appimage | rpm | deb | setup, or empty: built from source

signals:
    void changed();
    void progressChanged();
    void offered();                        // show the window
    void ready(const QString &file);       // downloaded and verified

private:
    void set(const QString &state, const QString &error = {});
    void finishDownload(QNetworkReply *r);
    void launch(const QString &file);

    QNetworkAccessManager m_net;
    QUrl m_api;
    QString m_downloads, m_package, m_state, m_error;
    Release m_release;
    Asset m_asset;
    QPointer<QNetworkReply> m_reply;
    QFile m_file;
    double m_progress = 0;
};
