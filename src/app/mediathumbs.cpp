#include "mediathumbs.h"
#include "appcontroller.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMediaMetaData>
#include <QStandardPaths>
#include <QVideoFrame>

MediaThumbs *MediaThumbs::instance()
{
    static MediaThumbs *s = new MediaThumbs;
    return s;
}

MediaThumbs::MediaThumbs(QObject *parent) : QObject(parent)
{
    m_player.setVideoSink(&m_sink);   // no audio output: probing is silent
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(5000);
    connect(&m_timeout, &QTimer::timeout, this, [this] { done({}); });
    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus st) {
        if (m_file.isEmpty()) return;
        if (st == QMediaPlayer::InvalidMedia) { done({}); return; }
        if (st != QMediaPlayer::LoadedMedia || m_seeked) return;
        const auto md = m_player.metaData();
        const QSize px = md.value(QMediaMetaData::Resolution).toSize();
        m_info["duration"] = m_player.duration() / 1000.0;
        m_info["width"] = px.width();
        m_info["height"] = px.height();
        m_info["fps"] = md.value(QMediaMetaData::VideoFrameRate).toDouble();
        m_info["codec"] = md.stringValue(QMediaMetaData::VideoCodec);
        m_info["audio"] = m_player.hasAudio();
        if (!m_player.hasVideo()) { done({}); return; }
        m_seeked = true;
        m_player.setPosition(std::min<qint64>(1000, m_player.duration() / 3));
        m_player.play();
    });
    connect(&m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &f) {
        if (m_file.isEmpty() || !m_seeked || !f.isValid()) return;
        if (m_info["width"].toInt() <= 0) { m_info["width"] = f.width(); m_info["height"] = f.height(); }
        done(f.toImage());
    });
}

QString MediaThumbs::cacheFile(const QString &file)
{
    const QFileInfo fi(file);
    const QByteArray key = (fi.absoluteFilePath() + '|' + QString::number(fi.size()) + '|' + QString::number(fi.lastModified().toMSecsSinceEpoch())).toUtf8();
    return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath("thumbs/" + QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex() + ".png");
}

const MediaThumbs::Entry *MediaThumbs::entry(const QString &fileOrUrl)
{
    const QString file = AppController::toLocalFile(fileOrUrl);
    if (file.isEmpty() || file.startsWith("//")) return nullptr;
    if (auto it = m_known.constFind(file); it != m_known.cend()) return &*it;
    if (!AppController::isVideoFile(file)) {
        if (!QFileInfo(file).isFile()) return nullptr;
        QImageReader r(file);
        r.setAutoTransform(true);
        QSize s = r.size();
        if (r.transformation() & QImageIOHandler::TransformationRotate90) s.transpose();
        return &(m_known[file] = {QUrl::fromLocalFile(file), {{"width", s.width()}, {"height", s.height()}, {"duration", 0.0},
                                  {"codec", QString::fromLatin1(r.format()).toUpper()}, {"size", QFileInfo(file).size()}}});
    }
    if (!m_queue.contains(file) && m_file != file && QFileInfo(file).isFile()) {
        m_queue << file;
        QTimer::singleShot(0, this, &MediaThumbs::next);
    }
    return nullptr;
}

void MediaThumbs::forget(const QString &file)
{
    if (!m_known.contains(file)) return;
    m_known.remove(file);
    if (const auto *e = entry(file)) {
        QUrl u = e->thumb;
        u.setQuery(QString::number(QFileInfo(file).lastModified().toMSecsSinceEpoch()));   // Image keeps pictures by their address
        m_known[file].thumb = u;
    }
    ++m_rev;
    emit changed();
}

QUrl MediaThumbs::thumb(const QString &file) { const auto *e = entry(file); return e ? e->thumb : QUrl(); }
QVariantMap MediaThumbs::info(const QString &file) { const auto *e = entry(file); return e ? e->info : QVariantMap(); }

void MediaThumbs::next()
{
    while (m_file.isEmpty() && !m_queue.isEmpty()) {
        const QString file = m_queue.takeFirst();
        if (m_known.contains(file)) continue;
        m_file = file;
        m_info = {{"size", QFileInfo(file).size()}};
        const QString cached = cacheFile(file);
        if (QImageReader r(cached); r.canRead() && !r.text("info").isEmpty()) {
            const QStringList v = r.text("info").split('|');   // duration|width|height|fps|audio|codec
            m_info["duration"] = v.value(0).toDouble(); m_info["width"] = v.value(1).toInt(); m_info["height"] = v.value(2).toInt();
            m_info["fps"] = v.value(3).toDouble(); m_info["audio"] = v.value(4) == "1"; m_info["codec"] = v.value(5);
            m_known[file] = {QUrl::fromLocalFile(cached), m_info};
            m_file.clear();
            ++m_rev;
            emit changed();
            emit probed(file);
            continue;
        }
        m_seeked = false;
        m_timeout.start();
        m_player.setSource(QUrl::fromLocalFile(file));
    }
}

void MediaThumbs::done(const QImage &poster)
{
    m_timeout.stop();
    const QString file = m_file;
    m_file.clear();
    Entry e{{}, m_info};
    if (!poster.isNull()) {
        QImage img = poster.scaled(480, 270, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        img.setText("info", QStringList{m_info["duration"].toString(), m_info["width"].toString(), m_info["height"].toString(), m_info["fps"].toString(),
                                        m_info["audio"].toBool() ? "1" : "0", m_info["codec"].toString().remove('|')}.join('|'));
        const QString cached = cacheFile(file);
        QDir().mkpath(QFileInfo(cached).path());
        if (img.save(cached, "PNG")) e.thumb = QUrl::fromLocalFile(cached);
    }
    m_known[file] = e;
    ++m_rev;
    emit changed();
    emit probed(file);
    // not from inside the player's own signal
    QTimer::singleShot(0, this, [this] { if (m_file.isEmpty()) { m_player.stop(); m_player.setSource({}); next(); } });
}
