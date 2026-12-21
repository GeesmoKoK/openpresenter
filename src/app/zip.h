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
QList<Entry> read(const QByteArray &archive, bool *ok = nullptr);
QList<Entry> readFile(const QString &path, bool *ok = nullptr);
QByteArray write(const QList<Entry> &entries, bool deflate);
bool writeFile(const QString &path, const QList<Entry> &entries, bool deflate);
}
