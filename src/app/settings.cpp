#include "settings.h"
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJSValue>
#include <QStandardPaths>
#include "appcontroller.h"
#include "ctlconfig.h"
#include "groups.pb.h"
#include "keymap.h"
#include "labels.pb.h"
#include "prodoc.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QSaveFile>
#include <QCoreApplication>
#include <QSettings>
#include <QThread>

Prefs *Prefs::instance()
{
    static Prefs *s = new Prefs;
    return s;
}

QVariant Prefs::value(const QString &key, const QVariant &def) const 
{
    const QVariant v = QSettings().value("prefs/" + key, def);
    // ini files give text back; "false" would be true in QML
    return v.typeId() == QMetaType::QString && (v == "true" || v == "false") ? QVariant(v == "true") : v;
}

void Prefs::setValue(const QString &key, const QVariant &value_)
{
    // a JS object or array from QML arrives as QJSValue, which QSettings cannot store
    const QVariant v = value_.metaType() == QMetaType::fromType<QJSValue>() ? value_.value<QJSValue>().toVariant() : value_;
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
    Msg old;
    Notifications::instance()->loaded(path, readMsg(path, old));   // a damaged one is kept aside
    QDir().mkpath(QFileInfo(path).absolutePath());
    const bool ok = ctl::saveFile(path, m);
    Notifications::instance()->saved(path, ok, ok ? std::function<bool()>() : [path, m] { return ctl::saveFile(path, m); });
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
                           {"hotKey", hotkey::name(g.hotkey().code())}};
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
        if (const auto code = hotkey::code(m.value("hotKey").toString()); code != rv::data::KEY_CODE_UNKNOWN)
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

rv::data::KeyCode Prefs::groupHotKey(const rv::data::Presentation &p, const QString &name) const
{
    for (const auto &g : p.cue_groups())
        if (g.group().hotkey().code() && QString::fromStdString(g.group().name()) == name) return g.group().hotkey().code();
    for (const QVariant &v : groups())
        if (v.toMap()["name"].toString().compare(name, Qt::CaseInsensitive) == 0) return hotkey::code(v.toMap()["hotKey"].toString());
    return rv::data::KEY_CODE_UNKNOWN;
}

QColor Prefs::groupColor(const QString &name) const
{
    for (const QVariant &v : groups())
        if (v.toMap().value("name").toString().compare(name, Qt::CaseInsensitive) == 0) return v.toMap().value("color").value<QColor>();
    return {};
}

void Prefs::useInterfaceFont()
{
    const QString name = QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFont(":/qt/qml/OpenPresenter/src/fonts/HankenGrotesk-wght.ttf")).value(0);
    QFont ui = QGuiApplication::font();
    if (!name.isEmpty()) ui.setFamily(name);
    ui.setPixelSize(12);   // Theme.body: texts without a size of their own are the same on every system
    QGuiApplication::setFont(ui);
}

bool Prefs::migrateSettings(const QString &oldOrg, const QString &oldApp)
{
    bool copied = false;
    QSettings now;
    if (now.allKeys().isEmpty()) {
        QSettings old(QSettings::NativeFormat, QSettings::UserScope, oldOrg, oldApp);
        const QStringList keys = old.allKeys();
        for (const QString &k : keys) now.setValue(k, old.value(k));
        now.sync();
        copied = !keys.isEmpty();
    }
    const QString org = QCoreApplication::organizationName(), app = QCoreApplication::applicationName();
    for (const auto loc : {QStandardPaths::AppConfigLocation, QStandardPaths::AppDataLocation}) {
        const QString to = QStandardPaths::writableLocation(loc);
        QCoreApplication::setOrganizationName(oldOrg);   // the same location under the old names
        QCoreApplication::setApplicationName(oldApp);
        const QString from = QStandardPaths::writableLocation(loc);
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        if (from == to || !QDir(from).exists() || !QDir(to).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) continue;
        copied |= syncDirs(from, to, false) > 0;
    }
    return copied;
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
        out.flush();
        out.setFileTime(it.fileInfo().lastModified(), QFileDevice::FileModificationTime);   // the time of the edit: with that of the copy an old version would win over a newer one elsewhere
        n += out.commit();
    }
    return n;
}

void Prefs::syncInBackground()
{
    if (!value("sync/enabled").toBool()) return;
    auto *t = QThread::create([this, plan = syncPlan()] { runPlan(plan); QMetaObject::invokeMethod(this, &Prefs::synced); });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    connect(qApp, &QCoreApplication::aboutToQuit, t, [t] { t->wait(); });
    t->start(QThread::LowPriority);
}

void Prefs::synced() { AppController::instance()->refreshLibrary(); emit AppController::instance()->librariesChanged(); }

int Prefs::syncNow()
{
    const auto plan = syncPlan();
    if (plan.isEmpty()) return -1;
    const int n = runPlan(plan);
    if (n) synced();
    return n;
}

int Prefs::runPlan(const QList<SyncStep> &plan)
{
    int n = 0;
    for (const auto &s : plan) n += syncDirs(s.from, s.to, s.replace);
    return n;
}

QList<Prefs::SyncStep> Prefs::syncPlan() const
{
    const QString folder = value("sync/folder").toString();
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) return {};
    const QString root = AppController::instance()->proRoot(), dir = value("sync/direction", "both").toString();
    const bool replace = value("sync/replace", true).toBool();
    QList<SyncStep> out;
    for (const char *what : {"Libraries", "Playlists", "Media", "Templates"}) {
        if (!value(QString("sync/") + what, true).toBool()) continue;
        if (dir != "down") out << SyncStep{QDir(root).filePath(what), QDir(folder).filePath(what), replace};
        if (dir != "up") out << SyncStep{QDir(folder).filePath(what), QDir(root).filePath(what), replace};
    }
    return out;
}
