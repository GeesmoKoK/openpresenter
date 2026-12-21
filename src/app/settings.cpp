#include "settings.h"
#include "appcontroller.h"
#include "groups.pb.h"
#include "labels.pb.h"
#include "prodoc.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QSaveFile>
#include <QSettings>

Prefs *Prefs::instance()
{
    static Prefs *s = new Prefs;
    return s;
}

QVariant Prefs::value(const QString &key, const QVariant &def) const { return QSettings().value("prefs/" + key, def); }

void Prefs::setValue(const QString &key, const QVariant &v)
{
    if (value(key) == v) return;
    QSettings().setValue("prefs/" + key, v);
    emit changed(key);
}

void Prefs::resetAll()
{
    QSettings().remove("prefs");
    emit changed({});
}

QString Prefs::file(const char *name) const { return QDir(AppController::instance()->proRoot()).filePath(QString("Configuration/") + name); }

template <class Msg> static bool readMsg(const QString &path, Msg &m)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) && m.ParseFromString(f.readAll().toStdString());
}
template <class Msg> static void writeMsg(const QString &path, const Msg &m)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) { f.write(QByteArray::fromStdString(m.SerializeAsString())); f.commit(); }
}

QVariantList Prefs::groups() const
{
    rv::data::ProGroupsDocument d;
    QVariantList out;
    if (!readMsg(file("Groups"), d) || d.groups_size() == 0) {
        static const std::pair<const char *, const char *> defs[] = {
            {"Verse 1", "#3E90DF"}, {"Verse 2", "#3E90DF"}, {"Verse 3", "#3E90DF"}, {"Verse 4", "#3E90DF"}, {"Pre-Chorus", "#C9A23A"},
            {"Chorus", "#C93A3A"}, {"Bridge", "#7D3AC9"}, {"Tag", "#C93A8E"}, {"Intro", "#3AC96B"}, {"Outro", "#3AC9C2"},
            {"Ending", "#3AC9C2"}, {"Blank", "#555555"}};
        for (auto [n, c] : defs) out << QVariantMap{{"uuid", QString()}, {"name", n}, {"color", QColor(c)}, {"hotKey", QString()}};
        return out;
    }
    for (const auto &g : d.groups())
        out << QVariantMap{{"uuid", pro::uuid(g.uuid())}, {"name", QString::fromStdString(g.name())}, {"color", pro::color(g.color(), true)},
                           {"hotKey", g.hotkey().code() ? QString::fromStdString(rv::data::KeyCode_Name(g.hotkey().code())).remove("KEY_CODE_").remove("ANSI_") : QString()}};
    return out;
}

void Prefs::setGroups(const QVariantList &list)
{
    rv::data::ProGroupsDocument d;
    for (const QVariant &v : list) {
        const QVariantMap m = v.toMap();
        auto *g = d.add_groups();
        if (m.value("uuid").toString().isEmpty()) pro::newUuid(g->mutable_uuid());
        else g->mutable_uuid()->set_string(m.value("uuid").toString().toStdString());
        g->set_name(m.value("name").toString().toStdString());
        pro::setColor(g->mutable_color(), m.value("color").value<QColor>());
        rv::data::KeyCode code;
        const QString key = m.value("hotKey").toString().toUpper();
        if (!key.isEmpty() && (rv::data::KeyCode_Parse(("KEY_CODE_ANSI_" + key).toStdString(), &code) || rv::data::KeyCode_Parse(("KEY_CODE_" + key).toStdString(), &code)))
            g->mutable_hotkey()->set_code(code);
    }
    writeMsg(file("Groups"), d);
    emit groupsChanged();
}

QVariantList Prefs::labels() const
{
    rv::data::ProLabelsDocument d;
    QVariantList out;
    if (readMsg(file("Labels"), d))
        for (const auto &l : d.labels()) out << QVariantMap{{"name", QString::fromStdString(l.text())}, {"color", pro::color(l.color(), true)}};
    return out;
}

void Prefs::setLabels(const QVariantList &list)
{
    rv::data::ProLabelsDocument d;
    for (const QVariant &v : list) {
        auto *l = d.add_labels();
        l->set_text(v.toMap().value("name").toString().toStdString());
        pro::setColor(l->mutable_color(), v.toMap().value("color").value<QColor>());
    }
    writeMsg(file("Labels"), d);
    emit labelsChanged();
}

QColor Prefs::groupColor(const QString &name) const
{
    for (const QVariant &v : groups())
        if (v.toMap().value("name").toString().compare(name, Qt::CaseInsensitive) == 0) return v.toMap().value("color").value<QColor>();
    return {};
}

int Prefs::syncDirs(const QString &from, const QString &to, bool replaceNewer)
{
    int n = 0;
    QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString dst = QDir(to).filePath(QDir(from).relativeFilePath(src));
        const QFileInfo d(dst);
        if (d.exists() && !(replaceNewer && it.fileInfo().lastModified() > d.lastModified())) continue;
        QDir().mkpath(d.absolutePath());
        QFile in(src);
        QSaveFile out(dst); // atomic: a failed copy never destroys the existing file
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) continue;
        bool ok = true;
        while (ok && !in.atEnd()) {
            const QByteArray b = in.read(1 << 20);
            ok = !b.isEmpty() && out.write(b) == b.size();
        }
        if (!ok) out.cancelWriting();
        n += out.commit();
    }
    return n;
}

int Prefs::syncNow()
{
    const QString folder = value("sync/folder").toString();
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) return -1;
    const QString root = AppController::instance()->proRoot(), dir = value("sync/direction", "both").toString();
    const bool replace = value("sync/replace", true).toBool();
    int n = 0;
    for (const char *what : {"Libraries", "Playlists", "Media", "Templates"}) {
        if (!value(QString("sync/") + what, true).toBool()) continue;
        if (dir != "down") n += syncDirs(QDir(root).filePath(what), QDir(folder).filePath(what), replace);
        if (dir != "up") n += syncDirs(QDir(folder).filePath(what), QDir(root).filePath(what), replace);
    }
    if (n) { AppController::instance()->refreshLibrary(); emit AppController::instance()->librariesChanged(); }
    return n;
}
