#pragma once
#include "notifications.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QCoreApplication>
#include "appcontroller.h"

// Show-controls documents live in <proRoot>/Configuration/<Name>, each one a ProPresenter
// protobuf message (TimersDocument, MessageDocument, PropDocument, MacrosDocument, ...).
namespace ctl {

inline QString configPath(const QString &name)
{
    QDir d(QDir(AppController::instance()->proRoot()).filePath("Configuration"));
    d.mkpath(".");
    return d.filePath(name);
}

template <class M> bool loadFile(const QString &path, M &m)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray b = f.readAll();
    return m.ParseFromArray(b.constData(), int(b.size()));
}

template <class M> bool saveFile(const QString &path, const M &m)
{
    std::string bytes;
    if (!m.SerializeToString(&bytes)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(bytes.data(), qint64(bytes.size()));
    return f.commit();
}

template <class M> bool load(const QString &name, M &m) { return Notifications::instance()->loaded(configPath(name), loadFile(configPath(name), m)); }
template <class M> bool save(const QString &name, const M &m) 
{
    const QString file = configPath(name);
    const bool ok = saveFile(file, m);
    return Notifications::instance()->saved(file, ok, ok ? std::function<bool()>() : [file, m] { return saveFile(file, m); });
}

// Path of an in-memory presentation (held by DocStore, never saved by us) used to render
// and edit prop/message slides with the regular SlideView / editor.
inline QString scratchPath(const QString &name)
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .filePath(QStringLiteral("openpresenter-%1-%2.pro").arg(name).arg(QCoreApplication::applicationPid()));
}
inline bool isScratch(const QString &path) { return path.startsWith(scratchPath(QString()).section('-', 0, -3)) && path.endsWith(QStringLiteral("-%1.pro").arg(QCoreApplication::applicationPid())); }

} // namespace ctl
