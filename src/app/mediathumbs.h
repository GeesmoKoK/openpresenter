#pragma once
#include <QHash>
#include <QMediaPlayer>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>
#include <QVideoSink>

// Posters and technical data of media files. One file is probed at a time, in the background; posters are cached
// as PNG in the user's cache folder, keyed by path + size + modification time.
class MediaThumbs : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int revision READ revision NOTIFY changed)   // use in bindings: thumb()/info() answer when a file is ready
public:
    static MediaThumbs *instance();
    static MediaThumbs *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    int revision() const { return m_rev; }

    void forget(const QString &file);   // written again: its picture and data are read again
    Q_INVOKABLE QUrl thumb(const QString &file);          // empty until ready (or if the file has no picture)
    // {width, height, duration (s), fps, codec, audio, size (bytes)}; asks for the probe if not known yet
    Q_INVOKABLE QVariantMap info(const QString &file);

signals:
    void changed();
    void probed(const QString &file);

private:
    explicit MediaThumbs(QObject *parent = nullptr);
    struct Entry { QUrl thumb; QVariantMap info; };
    static QString cacheFile(const QString &file);
    const Entry *entry(const QString &file);
    void next();
    void done(const QImage &poster);
    QHash<QString, Entry> m_known;
    QStringList m_queue;
    QString m_file;       // being probed
    QMediaPlayer m_player;
    QVideoSink m_sink;
    QTimer m_timeout;
    QVariantMap m_info;
    bool m_seeked = false;
    int m_rev = 0;
};
