#include "zip.h"
#include <QDateTime>
#include <QFile>
#include <QSaveFile>
#include <QtEndian>
#include <algorithm>
#include <climits>
#include <zlib.h>

namespace zip {

static quint16 u16(const QByteArray &b, qint64 p) { return p >= 0 && p + 2 <= b.size() ? qFromLittleEndian<quint16>(b.constData() + p) : 0; }
static quint32 u32(const QByteArray &b, qint64 p) { return p >= 0 && p + 4 <= b.size() ? qFromLittleEndian<quint32>(b.constData() + p) : 0; }
static quint64 u64(const QByteArray &b, qint64 p) { return p >= 0 && p + 8 <= b.size() ? qFromLittleEndian<quint64>(b.constData() + p) : 0; }

static QByteArray inflateRaw(const char *src, qint64 len, qint64 expected, qint64 cap)
{
    if (len < 0 || len > qint64(UINT_MAX) || cap <= 0) return {};
    QByteArray out;
    out.resize(qMin(cap, qBound<qint64>(qint64(1024), expected, qint64(64) << 20)));
    z_stream z{};
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return {};
    z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(src));
    z.avail_in = uInt(len);
    int rc = Z_OK;
    while (rc == Z_OK) {
        if (z.total_out >= uLong(out.size())) {
            if (out.size() >= cap) { rc = Z_MEM_ERROR; break; }
            out.resize(qMin<qint64>(out.size() * 2, cap));
        }
        z.next_out = reinterpret_cast<Bytef *>(out.data() + z.total_out);
        z.avail_out = uInt(out.size() - z.total_out);
        rc = inflate(&z, Z_NO_FLUSH);
    }
    out.resize(rc == Z_STREAM_END ? qint64(z.total_out) : 0);
    out.squeeze(); // do not keep the claimed size reserved
    inflateEnd(&z);
    return out;
}

static bool extract(const QByteArray &a, qint64 local, quint16 method, qint64 csize, qint64 usize, Entry &e, qint64 &budget)
{
    if (u32(a, local) != 0x04034b50) return false;
    qint64 data = local + 30 + u16(a, local + 26) + u16(a, local + 28);
    if (data < 0 || csize < 0 || csize > a.size() - data) return false;
    if (method == 0) e.data = a.mid(data, csize);
    else if (method == 8) {
        e.data = inflateRaw(a.constData() + data, csize, usize, budget);
        budget -= e.data.size();
        return usize == 0 || !e.data.isEmpty();
    } else return false;
    return true;
}

QList<Entry> read(const QByteArray &a, bool *ok, qint64 maxInflated)
{
    qint64 budget = maxInflated;
    QList<Entry> out;
    if (ok) *ok = false;
    qint64 eocd = -1;
    for (qint64 p = a.size() - 22; p >= qMax<qint64>(0, a.size() - 65557); --p)
        if (u32(a, p) == 0x06054b50) { eocd = p; break; }
    qint64 count = -1, cdSize = 0, cdOff = 0, end = eocd;
    if (eocd >= 0) {
        count = u16(a, eocd + 10); cdSize = u32(a, eocd + 12); cdOff = u32(a, eocd + 16);
        if (count == 0xFFFF || cdSize == 0xFFFFFFFF || cdOff == 0xFFFFFFFF) {
            // ZIP64: find the record by signature instead of trusting the locator
            for (qint64 p = eocd - 56; p >= 0 && p > eocd - 4096; --p)
                if (u32(a, p) == 0x06064b50) { count = qint64(u64(a, p + 32)); cdSize = qint64(u64(a, p + 40)); cdOff = qint64(u64(a, p + 48)); end = p; break; }
        }
    }
    qint64 cd = -1;
    for (qint64 c : {cdOff, end - cdSize})
        if (eocd >= 0 && c >= 0 && u32(a, c) == 0x02014b50) { cd = c; break; }

    if (cd >= 0) {
        struct Item { Entry e; quint16 method; qint64 local, csize, usize; };
        QList<Item> items;
        for (qint64 p = cd, i = 0; i < count && u32(a, p) == 0x02014b50; ++i) {
            quint16 method = u16(a, p + 10), nl = u16(a, p + 28), xl = u16(a, p + 30), cl = u16(a, p + 32);
            qint64 csize = u32(a, p + 20), usize = u32(a, p + 24), local = u32(a, p + 42);
            for (qint64 x = p + 46 + nl; x + 4 <= p + 46 + nl + xl;) { // zip64 extra field
                quint16 id = u16(a, x), sz = u16(a, x + 2);
                if (id == 1) {
                    qint64 q = x + 4;
                    if (usize == 0xFFFFFFFF) { usize = qint64(u64(a, q)); q += 8; }
                    if (csize == 0xFFFFFFFF) { csize = qint64(u64(a, q)); q += 8; }
                    if (local == 0xFFFFFFFF) local = qint64(u64(a, q));
                }
                x += 4 + sz;
            }
            if (local < 0 || csize < 0 || usize < 0 || local > a.size()) return out;
            Entry e{QString::fromUtf8(a.mid(p + 46, nl)), {}};
            if (!e.name.endsWith('/')) items << Item{e, method, local, csize, usize};
            p += 46 + nl + xl + cl;
        }
        // entries sharing bytes would multiply memory use: refuse before extracting anything
        QList<QPair<qint64, qint64>> ranges;
        for (const Item &i : items) {
            const qint64 data = i.local + 30 + u16(a, i.local + 26) + u16(a, i.local + 28);
            if (data > a.size() || i.csize > a.size() - data) return out;
            ranges << qMakePair(i.local, data + i.csize);
        }
        std::sort(ranges.begin(), ranges.end());
        for (int i = 1; i < ranges.size(); ++i)
            if (ranges[i].first < ranges[i - 1].second) return out;
        for (Item &i : items) {
            if (!extract(a, i.local, i.method, i.csize, i.usize, i.e, budget)) return out;
            out << i.e;
        }
    } else if (eocd >= 0) { // central directory offsets unusable: walk local headers
        for (qint64 p = 0; u32(a, p) == 0x04034b50;) {
            quint16 flags = u16(a, p + 6), method = u16(a, p + 8), nl = u16(a, p + 26), xl = u16(a, p + 28);
            qint64 csize = u32(a, p + 18), usize = u32(a, p + 22);
            if ((flags & 8) && csize == 0) return out;
            Entry e{QString::fromUtf8(a.mid(p + 30, nl)), {}};
            if (!extract(a, p, method, csize, usize, e, budget)) return out;
            if (!e.name.endsWith('/')) out << e;
            p += 30 + nl + xl + csize;
        }
        if (out.isEmpty()) return out;
    } else return out; // truncated: no end of central directory
    if (ok) *ok = true;
    return out;
}

QList<Entry> readFile(const QString &path, bool *ok)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { if (ok) *ok = false; return {}; }
    return read(f.readAll(), ok);
}

static void put16(QByteArray &b, quint16 v) { char c[2]; qToLittleEndian(v, c); b.append(c, 2); }
static void put32(QByteArray &b, quint32 v) { char c[4]; qToLittleEndian(v, c); b.append(c, 4); }

static QByteArray deflateRaw(const QByteArray &in)
{
    QByteArray out;
    out.resize(qint64(compressBound(uLong(in.size()))) + 64);
    z_stream z{};
    deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.constData()));
    z.avail_in = uInt(in.size());
    z.next_out = reinterpret_cast<Bytef *>(out.data());
    z.avail_out = uInt(out.size());
    deflate(&z, Z_FINISH);
    out.resize(qint64(z.total_out));
    deflateEnd(&z);
    return out;
}

QByteArray write(const QList<Entry> &entries, bool deflate)
{
    QByteArray a, cd;
    const QDateTime now = QDateTime::currentDateTime();
    const quint16 dosTime = quint16((now.time().hour() << 11) | (now.time().minute() << 5) | (now.time().second() / 2));
    const quint16 dosDate = quint16(((now.date().year() - 1980) << 9) | (now.date().month() << 5) | now.date().day());
    for (const Entry &e : entries) {
        const QByteArray name = e.name.toUtf8();
        const quint32 crc = quint32(crc32(0, reinterpret_cast<const Bytef *>(e.data.constData()), uInt(e.data.size())));
        // big or barely compressible files (video, images) are stored, which also keeps our own
        // bundles under the reader's inflate limit
        const bool pack = deflate && e.data.size() <= (qint64(64) << 20);
        QByteArray body = pack ? deflateRaw(e.data) : e.data;
        const quint16 method = pack && body.size() < e.data.size() / 10 * 9 ? 8 : 0;
        if (!method) body = e.data;
        if (entries.size() > 65535 || a.size() + body.size() + cd.size() > qint64(UINT_MAX) - (1 << 20)) return {};
        const quint32 offset = quint32(a.size());
        auto header = [&](QByteArray &b, bool central) {
            put32(b, central ? 0x02014b50 : 0x04034b50);
            if (central) put16(b, 20);
            put16(b, 20); put16(b, 0x0800); put16(b, method); put16(b, dosTime); put16(b, dosDate);
            put32(b, crc); put32(b, quint32(body.size())); put32(b, quint32(e.data.size()));
            put16(b, quint16(name.size())); put16(b, 0);
            if (central) { put16(b, 0); put16(b, 0); put16(b, 0); put32(b, 0x81A40000); put32(b, offset); }
            b += name;
        };
        header(a, false);
        a += body;
        header(cd, true);
    }
    const quint32 cdOff = quint32(a.size());
    a += cd;
    put32(a, 0x06054b50); put16(a, 0); put16(a, 0);
    put16(a, quint16(entries.size())); put16(a, quint16(entries.size()));
    put32(a, quint32(cd.size())); put32(a, cdOff); put16(a, 0);
    return a;
}

bool writeFile(const QString &path, const QList<Entry> &entries, bool deflate)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray data = write(entries, deflate);
    return !data.isEmpty() && f.write(data) == data.size() && f.commit();
}

} // namespace zip
