#pragma once
#include <QByteArray>
#include <QList>
#include <QString>

// Minimal ZIP reader/writer (store + deflate via zlib) for .probundle / .proPlaylist / .pptx.
// Reader tolerates ProPresenter's ZIP64 exports whose EOCD locator/CD offsets are off.
namespace zip {
struct Entry {
    QString name;
    QByteArray data;
};
// Limit on the inflated bytes of one archive (zip-bomb guard). Stored entries are not counted:
// overlapping entries are refused, so they stay bounded by the archive size.
constexpr qint64 MaxInflated = qint64(1) << 30;
QList<Entry> read(const QByteArray &archive, bool *ok = nullptr, qint64 maxInflated = MaxInflated);
QList<Entry> readFile(const QString &path, bool *ok = nullptr);
// Empty if the archive would need ZIP64 (about 4 GiB or over 65535 entries).
QByteArray write(const QList<Entry> &entries, bool deflate);
bool writeFile(const QString &path, const QList<Entry> &entries, bool deflate);
}
