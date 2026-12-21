#include "midi.h"
#include <QDir>
#include <QFile>
#include <QVariantMap>
#include <algorithm>
#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <unistd.h>
#endif

QVariantList midi::devices()
{
    QVariantList out;
#ifdef Q_OS_LINUX
    for (const QString &f : QDir("/dev/snd").entryList({"midiC*D*"}, QDir::System | QDir::Files)) {
        QFile id("/proc/asound/card" + f.mid(5).section('D', 0, 0) + "/id");
        const QString card = id.open(QIODevice::ReadOnly) ? QString::fromUtf8(id.readAll()).trimmed() : f;
        out << QVariantMap{{"uuid", "/dev/snd/" + f}, {"name", card + " " + f.section('D', 1)}};
    }
#endif
    return out;
}

QByteArray midi::note(bool on, int channel, int note, int velocity)
{
    const char b[3] = {char((on ? 0x90 : 0x80) | (std::clamp(channel, 1, 16) - 1)), char(std::clamp(note, 0, 127)), char(std::clamp(velocity, 0, 127))};
    return QByteArray(b, 3);
}

bool midi::send(const QString &device, const QByteArray &bytes)
{
#ifdef Q_OS_LINUX
    for (const auto &v : devices()) {
        const QVariantMap d = v.toMap();
        if (d["uuid"] != device && d["name"] != device) continue;
        const int fd = ::open(QFile::encodeName(d["uuid"].toString()).constData(), O_WRONLY | O_NONBLOCK | O_CLOEXEC); // never wait for a busy port in the middle of a show
        if (fd < 0) return false;
        const bool ok = ::write(fd, bytes.constData(), size_t(bytes.size())) == bytes.size();
        ::close(fd);
        return ok;
    }
#else
    Q_UNUSED(device) Q_UNUSED(bytes)
#endif
    return false;
}
