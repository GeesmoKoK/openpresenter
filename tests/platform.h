#pragma once
#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <filesystem>

// A real symbolic link: QFile::link() would make a shortcut (.lnk) file on Windows.
inline bool symlink(const QString &target, const QString &link)
{
    std::error_code e;
    std::filesystem::create_symlink(target.toStdWString(), link.toStdWString(), e);
    return !e;
}

// Linux tests point XDG_* to a temporary folder. Elsewhere settings live in the registry or in ~/Library:
// use the test locations and a name of their own (never the settings of the installed program), and empty what an earlier run left.
inline void cleanStart()
{
#ifndef Q_OS_LINUX
    QCoreApplication::setOrganizationName("OpenPresenterTest");
    QStandardPaths::setTestModeEnabled(true);
    QSettings().clear();
    for (const auto l : {QStandardPaths::AppConfigLocation, QStandardPaths::AppDataLocation, QStandardPaths::CacheLocation})
        if (const QString d = QStandardPaths::writableLocation(l); d.contains("test", Qt::CaseInsensitive)) QDir(d).removeRecursively();
#endif
}
