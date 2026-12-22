#include "updates.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cstdio>
#include "settings.h"

namespace {
constexpr auto kApi = "https://api.github.com/repos/GeesmoKoK/openpresenter/releases/latest";
constexpr auto kDownloads = "https://github.com/GeesmoKoK/openpresenter/releases/download/";
constexpr auto kPage = "https://github.com/GeesmoKoK/openpresenter/releases/latest";
constexpr qint64 kMaxAnswer = 4 << 20, kMaxDownload = qint64(1) << 30;

QString suffix(const QString &package)
{
    return package == "appimage" ? ".AppImage" : package == "rpm" ? ".rpm" : package == "deb" ? ".deb" : package == "setup" ? "-setup.exe" : QString();
}

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::UserAgentHeader, "OpenPresenter");
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setTransferTimeout(30000);   // without any data, not in total
    return r;
}
}

Updates::Updates(const QUrl &api, const QString &downloads, const QString &package, QObject *parent)
    : QObject(parent), m_api(api), m_downloads(downloads), m_package(package) {}

Updates *Updates::instance()
{
    static auto *u = [] {
        auto *n = new Updates(QUrl(kApi), kDownloads, packageKind(), qApp);
        connect(n, &Updates::ready, n, &Updates::launch);
        return n;
    }();
    return u;
}

QString Updates::packageKind()
{
#if defined(Q_OS_WIN)
    // written by the installer; a copy built from source has none
    return QFileInfo::exists(QCoreApplication::applicationDirPath() + "/unins000.exe") ? "setup" : "";
#elif defined(Q_OS_LINUX)
    if (qEnvironmentVariableIsSet("APPIMAGE")) return "appimage";
    QFile f(QCoreApplication::applicationDirPath() + "/../package-type");   // written by the .rpm and .deb
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.read(16)).trimmed() : QString();
#else
    return {};
#endif
}

Updates::Release Updates::parse(const QByteArray &json, const QString &downloads)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    static const QRegularExpression tag("^v?(\\d{1,5}\\.\\d{1,5}(?:\\.\\d{1,5})?)$");
    const auto m = tag.match(o["tag_name"].toString());
    if (!m.hasMatch() || o["draft"].toBool() || o["prerelease"].toBool()) return {};
    Release r{QVersionNumber::fromString(m.captured(1)), o["body"].toString().left(20000), {}};
    static const QRegularExpression safeName("^[A-Za-z0-9][A-Za-z0-9._-]{0,120}$"), sha("^sha256:([0-9a-f]{64})$");
    for (const QJsonValue &v : o["assets"].toArray()) {
        const Asset a{v["name"].toString(), QUrl(v["browser_download_url"].toString()),
                      QByteArray::fromHex(sha.match(v["digest"].toString()).captured(1).toLatin1()), v["size"].toInteger()};
        // the name becomes a file name, the address must be this project's own
        if (safeName.match(a.name).hasMatch() && a.sha256.size() == 32 && a.size > 0 && a.size <= kMaxDownload
            && a.url.toString(QUrl::FullyEncoded | QUrl::NormalizePathSegments).startsWith(downloads))
            r.assets << a;
    }
    return r;
}

void Updates::set(const QString &state, const QString &error)
{
    m_state = state;
    m_error = error;
    emit changed();
}

void Updates::checkAtStartup()
{
    if (Prefs::instance()->value("updates/auto", true).toBool()) check(false);
}

void Updates::check(bool manual)
{
    if (m_reply) {   // busy: a manual check only brings the window up
        if (manual) emit offered();
        return;
    }
    set("checking");
    if (manual) emit offered();
    QNetworkRequest q = request(m_api);
    q.setRawHeader("Accept", "application/vnd.github+json");
    auto *r = m_net.get(q);
    m_reply = r;
    connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 got) { if (got > kMaxAnswer) r->abort(); });
    connect(r, &QNetworkReply::finished, this, [this, r, manual] {
        r->deleteLater();
        m_reply = nullptr;
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() == QNetworkReply::OperationCanceledError) return set("");
        if (status == 404) return set("current");   // nothing published yet
        m_release = r->error() ? Release{} : parse(r->readAll(), m_downloads);
        if (m_release.version.isNull()) return set("failed", tr("Could not check for updates. Is this computer online?"));
        if (m_release.version <= QVersionNumber::fromString(Prefs::instance()->version())) return set("current");
        m_asset = {};
        for (const Asset &a : std::as_const(m_release.assets))
            if (!m_package.isEmpty() && a.name.endsWith(suffix(m_package))) m_asset = a;
        set("available");
        if (!manual && Prefs::instance()->value("updates/skipped").toString() != version()) emit offered();
    });
}

void Updates::skip() { Prefs::instance()->setValue("updates/skipped", version()); }
void Updates::openPage() const { QDesktopServices::openUrl(QUrl(kPage)); }
void Updates::cancel() { if (m_reply) m_reply->abort(); }

void Updates::install()
{
    if (m_reply || m_state != "available") return;
    if (!canInstall()) return openPage();
    // an AppImage is replaced by a rename, so the download must be on the same disk
    const QString dir = m_package == "appimage" ? QFileInfo(qEnvironmentVariable("APPIMAGE")).absolutePath()
                                                : QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/updates";
    QDir().mkpath(dir);
    m_file.setFileName(dir + "/" + m_asset.name + ".part");
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return set("failed", tr("Cannot write to %1.").arg(dir));
    m_progress = 0;
    set("downloading");
    auto *r = m_net.get(request(m_asset.url));
    m_reply = r;
    connect(r, &QNetworkReply::readyRead, this, [this, r] {
        if (m_file.write(r->readAll()) < 0 || m_file.size() > m_asset.size) r->abort();
        m_progress = double(m_file.size()) / m_asset.size;
        emit progressChanged();
    });
    connect(r, &QNetworkReply::finished, this, [this, r] { finishDownload(r); });
}

void Updates::finishDownload(QNetworkReply *r)
{
    r->deleteLater();
    m_reply = nullptr;
    const bool ok = !r->error() && m_file.write(r->readAll()) >= 0 && m_file.flush();
    m_file.close();
    QCryptographicHash h(QCryptographicHash::Sha256);
    const bool good = ok && m_file.open(QIODevice::ReadOnly) && h.addData(&m_file) && h.result() == m_asset.sha256;
    m_file.close();
    if (!good) {
        m_file.remove();   // our own partial download
        if (r->error() == QNetworkReply::OperationCanceledError) return set("available");
        return set("failed", r->error() ? tr("The download failed.") : tr("The downloaded file is damaged. Nothing was installed."));
    }
    const QString file = m_file.fileName().chopped(5);   // without ".part"
    // never the running AppImage itself: that one is replaced in launch()
    if (file != qEnvironmentVariable("APPIMAGE")) {
        QFile::remove(file);
        if (!m_file.rename(file)) return set("failed", tr("Cannot write to %1.").arg(QFileInfo(file).path()));
    }
    set("available");
    emit ready(m_file.fileName());
}

// Connected to ready() in the application only, so tests never start an installer.
void Updates::launch(const QString &file)
{
    bool started = false;
    if (m_package == "appimage") {
        const QString self = qEnvironmentVariable("APPIMAGE");
        QFile::setPermissions(file, QFile::permissions(self) | QFile::ExeOwner);
        // rename() over the running file is atomic and the running copy keeps its own data
        if (file == self || std::rename(QFile::encodeName(file).constData(), QFile::encodeName(self).constData()) == 0)
            started = QProcess::startDetached(self, {});
    } else if (m_package == "setup") {
        started = QProcess::startDetached(file, {"/SILENT", "/CLOSEAPPLICATIONS"});
    } else {   // the system's own software installer asks for the administrator password
        if (QDesktopServices::openUrl(QUrl::fromLocalFile(file))) return;
    }
    if (started) QCoreApplication::quit();
    else set("failed", tr("Could not start the installer: %1").arg(file));
}
