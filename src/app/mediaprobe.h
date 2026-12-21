#pragma once
#include <QHash>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QPointer>
#include <QQueue>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <functional>

// Length and artist of audio/video files, read one file at a time and remembered. An unreadable file has 0 ms.
class MediaProbe : public QObject {
public:
    struct Info { qint64 ms = 0; QString artist; };
    using Fn = std::function<void(const Info &)>;
    static MediaProbe *instance() { static MediaProbe *s = new MediaProbe; return s; }

    const Info *cached(const QString &file) const { auto it = m_done.constFind(file); return it == m_done.constEnd() ? nullptr : &*it; }
    bool queued(const QString &file) const { return std::any_of(m_queue.begin(), m_queue.end(), [&](const Job &j) { return j.file == file; }); }
    void get(const QString &file, QObject *ctx, Fn fn)
    {
        if (const Info *i = cached(file)) { fn(*i); return; }
        m_queue.enqueue({file, ctx, std::move(fn)});
        if (m_queue.size() == 1) next();
    }

private:
    struct Job { QString file; QPointer<QObject> ctx; Fn fn; };
    MediaProbe()
    {
        m_timeout.setSingleShot(true);
        m_timeout.setInterval(5000);
        connect(&m_timeout, &QTimer::timeout, this, [this] { finish({}); });
        connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
            if (s == QMediaPlayer::LoadedMedia) finish({m_player.duration(), m_player.metaData().stringValue(QMediaMetaData::ContributingArtist)});
            else if (s == QMediaPlayer::InvalidMedia) finish({});
        });
    }
    void next()
    {
        if (m_queue.isEmpty()) return;
        m_file = m_queue.head().file;
        m_timeout.start();
        m_player.setSource(QUrl::fromLocalFile(m_file));
    }
    void finish(const Info &info)
    {
        if (m_file.isEmpty()) return;
        m_timeout.stop();
        const QString file = std::exchange(m_file, {});
        m_done.insert(file, info);
        QQueue<Job> rest, mine;
        for (const Job &j : m_queue) (j.file == file ? mine : rest).enqueue(j);
        m_queue = rest;
        for (const Job &j : mine) if (j.ctx) j.fn(info);
        QTimer::singleShot(0, this, [this] { m_player.setSource({}); if (m_file.isEmpty()) next(); }); // not from inside the player's own signal
    }
    QMediaPlayer m_player;
    QTimer m_timeout;
    QQueue<Job> m_queue;
    QHash<QString, Info> m_done;
    QString m_file;
};
