#include "appcontroller.h"
#include "notifications.h"
#include "docstore.h"
#include "editorops.h"
#include "mediacue.h"
#include "mediaengine.h"
#include "mediaplaylists.h"
#include "pp22.h"
#include "actions.h"
#include "keymap.h"
#include "rtf.h"
#include "screens.h"
#include "settings.h"
#include "slideview.h"
#include "themes.h"
#include <QImageReader>
#include <QDir>
#include <QDirIterator>
#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QRegularExpression>

AppController *AppController::instance()
{
    static AppController *s = new AppController;
    return s;
}

AppController::AppController(QObject *parent) : QObject(parent)
{
    QSettings s;
    QString def = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath("ProPresenter");
    const QString envRoot = Prefs::env("ROOT");
    m_root = !envRoot.isEmpty() ? envRoot : s.value("library/root", def).toString();
    m_library = s.value("library/current", "Default").toString();
    setupRoot();
    m_rescan.setSingleShot(true);
    m_rescan.setInterval(300);
    connect(&m_rescan, &QTimer::timeout, this, &AppController::foldersChanged);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_rescan, qOverload<>(&QTimer::start));
    connect(Prefs::instance(), &Prefs::changed, this, [this](const QString &k) { if (k.isEmpty() || k.startsWith("ccli/")) emit liveChanged(); });
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) {
        if (p != m_live.path) return;
        m_live.follow();
        emit liveChanged();
    });
    // edits that are saved (and notified) a moment later: the next slide must be right at once
    connect(EditorOps::instance(), &EditorOps::slideEdited, this, [this](const QString &p) { if (p == m_live.path && m_live.follow()) emit liveChanged(); });
    connect(this, &AppController::liveChanged, this, &AppController::followItems);
    connect(this, &AppController::playlistsChanged, this, &AppController::followItems);
}

// ---------------------------------------------------------------- library

void AppController::setupRoot()
{
    QDir().mkpath(libraryDir());
    QImageReader::setAllocationLimit(1024);   // MB: a graphic of 12000 x 9000 takes 412
    QDir().mkpath(QDir(m_root).filePath("Playlists"));
    QDir().mkpath(QDir(m_root).filePath("Media"));   // MediaBin lists the cwd if this is missing
    QDir().mkpath(QDir(m_root).filePath("Content"));   // toolbar Content: the Media Bin lists it (FolderListModel shows the cwd if missing)
    const QStringList own = Prefs::instance()->value("media/searchPaths").toStringList();
    DocStore::instance()->setMediaDirs(!own.isEmpty() ? own : QStringList{QDir(m_root).filePath("Media"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)});
    refreshLibrary();
    loadPlaylists();
    watchFolders();
}

void AppController::setProRoot(const QString &r)
{
    m_root = toLocalFile(r);
    QSettings().setValue("library/root", m_root);
    m_playlist.clear();
    m_selectedItem = -1;
    setupRoot();
    emit librariesChanged();
}

void AppController::watchFolders()
{
    if (const QStringList old = m_watcher.directories(); !old.isEmpty()) m_watcher.removePaths(old);
    m_watcher.addPaths({libraryDir(), QDir(m_root).filePath("Libraries"), QDir(m_root).filePath("Playlists")});
}

void AppController::foldersChanged()
{
    const QStringList reloaded = DocStore::instance()->reloadChanged();
    auto paths = [this] { QStringList l; for (const auto &d : m_documents) l << d.toMap()["path"].toString(); return l; };
    const QStringList before = paths();
    const QVariantList old = m_documents;
    QSignalBlocker quiet(this);
    refreshLibrary();
    quiet.unblock();
    if (paths() != before || !reloaded.isEmpty()) emit documentsChanged();
    else m_documents = old;      // our own save: leave the list (and its scroll position) alone
    emit librariesChanged();
    if (const QFileInfo f(playlistFile()); f.exists() && f.lastModified() != m_playlistTime) loadPlaylists();
}

QStringList AppController::libraries() const
{
    return QDir(QDir(m_root).filePath("Libraries")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

void AppController::setCurrentLibrary(const QString &l)
{
    if (l == m_library) return;
    m_library = l;
    QSettings().setValue("library/current", l);
    emit librariesChanged();
    refreshLibrary();
    watchFolders();
}

QString AppController::libraryDir(const QString &library) const
{
    return QDir(m_root).filePath("Libraries/" + (library.isEmpty() ? m_library : library));
}

// Names are compared, never made into a path: they come from files. The uuid decides between equal names, and finds a renamed one.
QString AppController::findPresentation(const QString &name, const QString &uuid) const
{
    QStringList libs = libraries(), all, named;
    libs.removeAll(m_library);
    libs.prepend(m_library);
    for (const QString &l : std::as_const(libs))
        for (const QFileInfo &fi : QDir(libraryDir(l)).entryInfoList({"*.pro"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
            all << fi.absoluteFilePath();
            if (fi.completeBaseName() == name) named << fi.absoluteFilePath();
        }
    if (!uuid.isEmpty() && named.size() != 1) {
        QStringList same;
        for (const QString &f : std::as_const(named.isEmpty() ? all : named))
            if (rv::data::Presentation p; pro::loadPresentation(f, p) && pro::uuid(p.uuid()) == uuid.toUpper()) same << f;
        if (same.size() == 1 || (!named.isEmpty() && !same.isEmpty())) return same[0];   // copies share a uuid: without the name it could be any
    }
    return named.value(0);
}

QString AppController::createLibrary(const QString &wanted)
{
    const QString name = pp22::cleanName(wanted);
    const bool ok = QDir().mkpath(libraryDir(name));
    emit librariesChanged();
    return ok ? name : QString();
}

void AppController::refreshLibrary()
{
    m_documents.clear();
    QDir d(libraryDir());
    for (const QFileInfo &fi : d.entryInfoList({"*.pro"}, QDir::Files, QDir::Name | QDir::IgnoreCase))
        m_documents << QVariantMap{{"name", fi.completeBaseName()}, {"path", fi.absoluteFilePath()}, {"modified", fi.lastModified()}};
    emit documentsChanged();
}

static QString uniquePath(const QString &dir, const QString &base)
{
    const QString safe = pp22::cleanName(base);   // not hidden, on no system
    QString p = QDir(dir).filePath(safe + ".pro");
    for (int i = 2; QFileInfo::exists(p); ++i) p = QDir(dir).filePath(QString("%1 %2.pro").arg(safe).arg(i));
    return p;
}

QString AppController::newPresentation(const QString &name)
{
    QString path = uniquePath(libraryDir(), name.isEmpty() ? tr("Untitled") : name);
    auto p = pro::newPresentation(QFileInfo(path).completeBaseName());
    Themes::instance()->styleNew(pro::mutableSlideOf(p.mutable_cues(pro::addTextSlide(p, QString())))->mutable_base_slide());
    if (!Notifications::instance()->created(path, pro::savePresentation(path, p))) return {};
    refreshLibrary();
    return path;
}

QString AppController::importFile(const QString &fileOrUrl)
{
    QString src = toLocalFile(fileOrUrl);
    QFileInfo fi(src);
    if (fi.suffix().compare("pro", Qt::CaseInsensitive)) return {};
    rv::data::Presentation p;
    if (!pro::loadPresentation(src, p)) return {};
    QString dst = uniquePath(libraryDir(), fi.completeBaseName());
    if (!QFile::copy(src, dst)) return {};
    refreshLibrary();
    return dst;
}

// The document of a playlist item; "" = it is gone. One from another computer is looked for by name. One of this workspace is
// not: a song of the same name in another library is another song.
QString AppController::documentOf(const rv::data::URL &url) const
{
    const QString own = QDir::cleanPath(QDir(m_root).filePath("Libraries")), stored = pro::storedPath(url);
    if (stored.startsWith(own + '/', Qt::CaseInsensitive)) return pro::resolveUrl(url, {libraryDir(stored.mid(own.size() + 1).section('/', 0, 0))});
    QStringList dirs{libraryDir(), own};
    if (const int at = stored.lastIndexOf("/Libraries/"); at >= 0) dirs.prepend(libraryDir(stored.mid(at + 11).section('/', 0, 0)));
    return pro::resolveUrl(url, dirs);
}

// Playlists and their templates that name a file under folder from: under folder to.
void AppController::folderRenamed(const QString &from, const QString &to)
{
    const QString base = QDir::cleanPath(from) + '/';
    std::function<bool(rv::data::Playlist &)> move = [&](rv::data::Playlist &n) {
        bool any = false;
        if (n.has_items())
            for (auto &it : *n.mutable_items()->mutable_items())
                if (it.has_presentation())
                    if (const QString f = pro::storedPath(it.presentation().document_path()); f.startsWith(base)) {
                        pro::setFileUrl(it.mutable_presentation()->mutable_document_path(), QDir(to).filePath(f.mid(base.size())));
                        any = true;
                    }
        if (n.has_playlists()) for (auto &c : *n.mutable_playlists()->mutable_playlists()) any |= move(c);
        return any;
    };
    const bool listed = move(*m_playlists.mutable_root_node());
    for (const QFileInfo &fi : QDir(QDir(m_root).filePath("Templates/Playlists")).entryInfoList({"*.plt"}, QDir::Files)) {
        QFile f(fi.filePath());
        rv::data::Playlist pl;
        if (!f.open(QIODevice::ReadOnly) || !pl.ParseFromString(f.readAll().toStdString()) || !move(pl)) continue;
        f.close();
        QSaveFile out(fi.filePath());
        if (out.open(QIODevice::WriteOnly)) { out.write(QByteArray::fromStdString(pl.SerializeAsString())); out.commit(); }
    }
    for (QString *open : {&m_selectedPath, &m_live.path}) if (open->startsWith(base)) *open = QDir(to).filePath(open->mid(base.size()));
    for (QDirIterator it(to, {"*.pro"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QString now = it.next(), old = base + QDir(to).relativeFilePath(now);
        if (DocStore::instance()->isOpen(old)) DocStore::instance()->renamed(old, now);
    }
    if (listed) playlistEdited();
    emit selectionChanged();
}

// Playlists and their templates point to the file by its path: they go along.
bool AppController::renamePresentation(const QString &path, const QString &newName)
{
    auto *store = DocStore::instance();
    auto *p = store->get(path);
    const QString name = newName.trimmed();
    if (!p || name.isEmpty()) return false;
    const QString old = store->name(path), oldFile = QFileInfo(path).completeBaseName();

    QVector<rv::data::PlaylistItem *> items;
    std::function<bool(rv::data::Playlist &)> collect = [&](rv::data::Playlist &n) {
        const auto before = items.size();
        if (n.has_items())
            for (auto &it : *n.mutable_items()->mutable_items())
                if (it.has_presentation() && documentOf(it.presentation().document_path()) == path) items << &it;
        if (n.has_playlists()) for (auto &c : *n.mutable_playlists()->mutable_playlists()) collect(c);
        return items.size() > before;
    };
    const bool listed = collect(*m_playlists.mutable_root_node());
    std::vector<std::pair<QString, std::unique_ptr<rv::data::Playlist>>> templates;
    for (const QFileInfo &fi : QDir(QDir(m_root).filePath("Templates/Playlists")).entryInfoList({"*.plt"}, QDir::Files)) {
        QFile f(fi.filePath());
        auto pl = std::make_unique<rv::data::Playlist>();
        if (f.open(QIODevice::ReadOnly) && pl->ParseFromString(f.readAll().toStdString()) && collect(*pl)) templates.emplace_back(fi.filePath(), std::move(pl));
    }

    const QString same = QDir(QFileInfo(path).absolutePath()).filePath(pp22::cleanName(name) + ".pro");   // the same name, or only other capitals
    const QString dst = same.compare(path, Qt::CaseInsensitive) ? uniquePath(QFileInfo(path).absolutePath(), name) : same;
    if (dst != path && !QFile::rename(path, dst)) return false;
    for (auto *it : std::as_const(items)) {
        pro::setFileUrl(it->mutable_presentation()->mutable_document_path(), dst);
        if (const QString n = QString::fromStdString(it->name()); n == old || n == oldFile) it->set_name(name.toStdString());
    }
    for (const auto &[file, pl] : templates) {
        QSaveFile f(file);
        if (f.open(QIODevice::WriteOnly)) { f.write(QByteArray::fromStdString(pl->SerializeAsString())); f.commit(); }
    }
    p->set_name(name.toStdString());
    if (m_selectedPath == path) m_selectedPath = dst;
    if (m_live.path == path) m_live.path = dst;
    store->renamed(path, dst);
    const bool saved = store->save(dst);
    refreshLibrary();
    if (listed) playlistEdited();
    emit selectionChanged();
    return saved;
}

bool AppController::deletePresentation(const QString &path)
{
    if (!pro::trash(path)) return false; // the caller shows the error
    DocStore::instance()->forget(path);
    if (m_selectedPath == path) { m_selectedPath.clear(); emit selectionChanged(); }
    refreshLibrary();
    emit playlistsChanged();   // its items are marked as missing
    return true;
}

QString AppController::duplicatePresentation(const QString &path)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return {};
    rv::data::Presentation copy = *p;
    pro::newUuid(copy.mutable_uuid());
    QString dst = uniquePath(QFileInfo(path).absolutePath(), QFileInfo(path).completeBaseName() + " " + tr("copy"));
    copy.set_name(QFileInfo(dst).completeBaseName().toStdString());
    if (!Notifications::instance()->created(dst, pro::savePresentation(dst, copy))) return {};
    refreshLibrary();
    return dst;
}

// ---------------------------------------------------------------- playlists

void AppController::loadPlaylists()
{
    m_playlists.Clear();
    m_playlistTime = QFileInfo(playlistFile()).lastModified();
    // earlier OpenPresenter versions named the file after the library
    const QString file = QFileInfo::exists(playlistFile()) ? playlistFile() : QDir(m_root).filePath("Playlists/" + m_library);
    if (!Notifications::instance()->loaded(file, pro::loadPlaylist(file, m_playlists)) || !m_playlists.has_root_node()) {
        m_playlists.Clear();
        m_playlists.set_type(rv::data::PlaylistDocument::TYPE_PRESENTATION);
        auto *root = m_playlists.mutable_root_node();
        pro::newUuid(root->mutable_uuid());
        root->set_name("PRESENTATIONS");
        root->set_type(rv::data::Playlist::TYPE_ROOT);
        root->mutable_playlists();
    }
    emit playlistsChanged();
}

bool AppController::savePlaylists()
{
    QDir().mkpath(QFileInfo(playlistFile()).absolutePath());
    const bool ok = Notifications::instance()->saved(playlistFile(), pro::savePlaylist(playlistFile(), m_playlists), [this, file = playlistFile()] {
        if (file != playlistFile() || !pro::savePlaylist(file, m_playlists)) return file != playlistFile();   // another workspace is open: nothing to write
        m_playlistTime = QFileInfo(file).lastModified();
        return true;
    });
    m_playlistTime = QFileInfo(playlistFile()).lastModified();
    return ok;
}

void AppController::playlistEdited()
{
    savePlaylists();
    emit playlistsChanged();
}

rv::data::Playlist *AppController::findPlaylist(const QString &uuid, rv::data::Playlist *node)
{
    if (!node) node = m_playlists.mutable_root_node();
    if (pro::uuid(node->uuid()) == uuid.toUpper()) return node;
    if (node->has_playlists())
        for (auto &c : *node->mutable_playlists()->mutable_playlists())
            if (auto *f = findPlaylist(uuid, &c)) return f;
    return nullptr;
}

QVariantList AppController::playlists() const
{
    QVariantList out;
    std::function<void(const rv::data::Playlist &, int)> walk = [&](const rv::data::Playlist &n, int depth) {
        for (const auto &c : n.playlists().playlists()) {
            bool folder = c.type() == rv::data::Playlist::TYPE_GROUP;
            out << QVariantMap{{"uuid", pro::uuid(c.uuid())}, {"name", QString::fromStdString(c.name())}, {"depth", depth},
                               {"folder", folder}, {"count", c.items().items_size()}, {"hotKey", hotkey::name(c.hot_key().code())}};
            if (folder) walk(c, depth + 1);
        }
    };
    walk(m_playlists.root_node(), 0);
    return out;
}

void AppController::setCurrentPlaylist(const QString &uuid)
{
    m_playlist = uuid;
    m_selectedItem = -1;
    m_selectedUuid.clear();
    m_cueNext = false;
    if (!uuid.isEmpty()) m_selectedPath.clear();   // nothing of this playlist is selected yet
    emit playlistsChanged();
    emit selectionChanged();
}

QVariantList AppController::itemsOf(const QString &uuid) const
{
    QVariantList out;
    auto *pl = const_cast<AppController *>(this)->findPlaylist(uuid);
    if (!pl || uuid.isEmpty()) return out;
    for (const auto &it : pl->items().items()) {
        QVariantMap m{{"uuid", pro::uuid(it.uuid())}, {"name", QString::fromStdString(it.name())}};
        if (it.has_header()) { 
            m["kind"] = "header"; m["color"] = pro::color(it.header().color(), true);
            QVariantList actions;
            for (const auto &a : it.header().actions()) actions << Actions::toMap(a);
            m["actions"] = actions;
        }
        else if (it.has_presentation()) {
            m["kind"] = "presentation";
            QString path = documentOf(it.presentation().document_path());
            m["path"] = path;
            m["missing"] = path.isEmpty();
            if (path.isEmpty()) Notifications::instance()->post("media", tr("Missing presentation in playlist: %1").arg(m["name"].toString()));
            m["arrangement"] = pro::uuid(it.presentation().arrangement());
            m["arrangementName"] = QString::fromStdString(it.presentation().arrangement_name());
            m["announcements"] = it.presentation().content_destination() == rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS;
        } else if (it.has_cue()) {
            m["kind"] = "cue";
            for (const auto &a : it.cue().actions())
                if (a.has_media()) { m["file"] = pro::resolveUrl(a.media().element().url(), DocStore::instance()->mediaDirs()); m["missing"] = m["file"].toString().isEmpty();
                    if (m["missing"].toBool()) Notifications::instance()->post("media", tr("Missing media in playlist: %1").arg(m["name"].toString()));
                    break; }
        }
        else if (it.has_placeholder()) m["kind"] = "placeholder";
        else if (it.has_planning_center()) m["kind"] = "planningCenter";
        out << m;
    }
    return out;
}

QString AppController::createPlaylist(const QString &name, bool folder, const QString &parentUuid)
{
    auto *parent = parentUuid.isEmpty() ? m_playlists.mutable_root_node() : findPlaylist(parentUuid);
    if (!parent) parent = m_playlists.mutable_root_node();
    auto *pl = parent->mutable_playlists()->add_playlists();
    pro::newUuid(pl->mutable_uuid());
    pl->set_name(name.toStdString());
    pl->set_type(folder ? rv::data::Playlist::TYPE_GROUP : rv::data::Playlist::TYPE_PLAYLIST);
    if (folder) pl->mutable_playlists();
    else pl->mutable_items();
    playlistEdited();
    return pro::uuid(pl->uuid());
}

void AppController::renamePlaylist(const QString &uuid, const QString &name)
{
    if (auto *pl = findPlaylist(uuid)) { pl->set_name(name.toStdString()); playlistEdited(); }
}

void AppController::setPlaylistHotKey(const QString &uuid, const QString &key)
{
    auto *pl = findPlaylist(uuid);
    if (!pl) return;
    if (const auto code = hotkey::code(key)) pl->mutable_hot_key()->set_code(code);
    else pl->clear_hot_key();
    playlistEdited();
}

void AppController::deletePlaylist(const QString &uuid)
{
    std::function<bool(rv::data::Playlist *)> rm = [&](rv::data::Playlist *n) {
        if (!n->has_playlists()) return false;
        auto *arr = n->mutable_playlists()->mutable_playlists();
        for (int i = 0; i < arr->size(); ++i) {
            if (pro::uuid(arr->Get(i).uuid()) == uuid.toUpper()) { arr->DeleteSubrange(i, 1); return true; }
            if (rm(arr->Mutable(i))) return true;
        }
        return false;
    };
    rm(m_playlists.mutable_root_node());
    if (m_playlist == uuid) m_playlist.clear();
    playlistEdited();
}

static rv::data::PlaylistItem *insertItem(rv::data::Playlist *pl, int index)
{
    auto *items = pl->mutable_items()->mutable_items();
    items->Add();
    if (index < 0 || index >= items->size()) index = items->size() - 1;
    for (int i = items->size() - 1; i > index; --i) items->SwapElements(i, i - 1);
    auto *it = items->Mutable(index);
    pro::newUuid(it->mutable_uuid());
    return it;
}

void AppController::addToPlaylist(const QString &docPath, int index, const QString &playlistUuid)
{
    auto *pl = findPlaylist(playlistUuid.isEmpty() ? m_playlist : playlistUuid);
    if (!pl || pl->type() == rv::data::Playlist::TYPE_GROUP) return;
    auto *it = insertItem(pl, index);
    it->set_name(DocStore::instance()->name(docPath).toStdString());
    pro::setFileUrl(it->mutable_presentation()->mutable_document_path(), toLocalFile(docPath));
    if (auto *p = DocStore::instance()->get(docPath); p && p->has_selected_arrangement())
        *it->mutable_presentation()->mutable_arrangement() = p->selected_arrangement();
    playlistEdited();
}

void AppController::addMediaToPlaylist(const QVariantList &media, int index, const QString &playlistUuid)
{
    auto *pl = findPlaylist(playlistUuid.isEmpty() ? m_playlist : playlistUuid);
    if (!pl || pl->type() == rv::data::Playlist::TYPE_GROUP) return;
    bool any = false;
    for (const auto &u : media) {
        const bool number = u.typeId() == QMetaType::Int || u.typeId() == QMetaType::Double;
        const auto *bin = number ? MediaPlaylists::instance()->action(u.toInt()) : nullptr;   // keeps its name, layer and settings
        const QString f = number ? QString() : toLocalFile(u.toString());
        const bool audio = isAudioFile(f);
        if (!bin && !audio && !isVideoFile(f) && !isImageFile(f)) continue;
        auto *it = insertItem(pl, index);
        if (index >= 0) ++index;
        it->set_name(bin ? MediaPlaylists::instance()->items()[u.toInt()].toMap()["name"].toString().toStdString() : QFileInfo(f).completeBaseName().toStdString());
        auto *c = it->mutable_cue();
        pro::newUuid(c->mutable_uuid());
        c->set_name(it->name());
        c->set_isenabled(true);
        auto *a = c->add_actions();
        *a = bin ? *bin : audio ? Actions::fromMap({{"type", "audio"}, {"name", QFileInfo(f).completeBaseName()}, {"file", f}}) : mediacue::make(f);
        if (bin) pro::newUuid(a->mutable_uuid());
        any = true;
    }
    if (any) playlistEdited();
}

void AppController::runMedia(const QString &playlist, int index)
{
    const auto *pl = findPlaylist(playlist);
    if (!pl || index < 0 || index >= pl->items().items_size() || !pl->items().items(index).has_cue()) return;
    const auto actions = pl->items().items(index).cue().actions();
    Actions::instance()->runList(actions);
}

void AppController::triggerItem(int index)
{
    auto *pl = findPlaylist(m_playlist);
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    const auto &it = pl->items().items(index);
    if (!it.has_cue() && !it.has_header()) return;
    const auto actions = it.has_cue() ? it.cue().actions() : it.header().actions();
    if (it.has_cue()) m_startedUuid = pro::uuid(it.uuid());
    setSelectedItem(index);
    m_cueNext = false;
    Actions::instance()->runList(actions);
}

void AppController::addHeader(const QString &name, const QColor &color, int index)
{
    auto *pl = findPlaylist(m_playlist);
    if (!pl) return;
    auto *it = insertItem(pl, index);
    it->set_name(name.toStdString());
    pro::setColor(it->mutable_header()->mutable_color(), color);
    playlistEdited();
}

void AppController::renamePlaylistItem(int index, const QString &name)
{
    if (!itemAt(index) || name.trimmed().isEmpty()) return;
    findPlaylist(m_playlist)->mutable_items()->mutable_items(index)->set_name(name.trimmed().toStdString());
    playlistEdited();
}

void AppController::setHeaderColor(int index, const QColor &color)
{
    if (const auto *it = itemAt(index); !it || !it->has_header() || !color.isValid()) return;
    pro::setColor(findPlaylist(m_playlist)->mutable_items()->mutable_items(index)->mutable_header()->mutable_color(), color);
    playlistEdited();
}

void AppController::setHeaderTimer(int index, const QVariantMap &action)
{
    if (const auto *it = itemAt(index); !it || !it->has_header()) return;
    auto *list = findPlaylist(m_playlist)->mutable_items()->mutable_items(index)->mutable_header()->mutable_actions();
    int at = 0;
    while (at < list->size() && !list->Get(at).has_timer()) ++at;
    if (action.isEmpty()) { if (at == list->size()) return; list->DeleteSubrange(at, 1); }
    else *(at < list->size() ? list->Mutable(at) : list->Add()) = Actions::fromMap(action);
    playlistEdited();
}

void AppController::addPlaceholder(const QString &name, int index)
{
    auto *pl = findPlaylist(m_playlist);
    if (!pl) return;
    auto *it = insertItem(pl, index);
    it->set_name(name.toStdString());
    it->mutable_placeholder();
    playlistEdited();
}

void AppController::removePlaylistItem(int index)
{
    auto *pl = findPlaylist(m_playlist);
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    const QString gone = pro::uuid(pl->items().items(index).uuid());
    if (!gone.isEmpty() && (gone == m_liveUuid || gone == m_afterLive)) m_afterLive = index + 1 < pl->items().items_size() ? pro::uuid(pl->items().items(index + 1).uuid()) : QString();
    pl->mutable_items()->mutable_items()->DeleteSubrange(index, 1);
    playlistEdited();
}

void AppController::copyPlaylistItem(int index, const QString &playlist)
{
    auto *from = findPlaylist(m_playlist), *to = findPlaylist(playlist);
    if (!from || !to || from == to || to->type() == rv::data::Playlist::TYPE_GROUP || index < 0 || index >= from->items().items_size()) return;
    auto *it = insertItem(to, -1);
    *it = from->items().items(index);
    pro::newUuid(it->mutable_uuid());
    if (it->has_cue()) pro::newUuid(it->mutable_cue()->mutable_uuid());
    playlistEdited();
}

void AppController::movePlaylistItem(int from, int to)
{
    auto *pl = findPlaylist(m_playlist);
    if (!pl) return;
    auto *items = pl->mutable_items()->mutable_items();
    if (from < 0 || from >= items->size() || to < 0 || to >= items->size() || from == to) return;
    for (int i = from; i != to; i += (to > from ? 1 : -1)) items->SwapElements(i, i + (to > from ? 1 : -1));
    playlistEdited();
}

void AppController::setPlaylistItemArrangement(int index, const QString &arr)
{
    auto *pl = findPlaylist(m_playlist);
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    auto *p = pl->mutable_items()->mutable_items(index)->mutable_presentation();
    p->clear_arrangement_name();
    if (arr.isEmpty()) p->clear_arrangement();
    else p->mutable_arrangement()->set_string(arr.toStdString());
    if (auto *doc = DocStore::instance()->get(documentOf(p->document_path())))
        for (const auto &a : doc->arrangements())
            if (pro::uuid(a.uuid()) == arr.toUpper()) p->set_arrangement_name(a.name());
    if (pro::uuid(pl->items().items(index).uuid()) == m_liveUuid) {   // what is on air keeps its slide, at its place in the new order
        m_live.arrangement = itemArrangement(index);
        m_live.follow();
        emit liveChanged();
    }
    playlistEdited();
}

bool AppController::importPlaylistFile(const QString &file)
{
    rv::data::PlaylistDocument doc;
    if (!pro::loadPlaylist(toLocalFile(file), doc)) return false;
    pp22::Documents d;
    d.library = doc;
    pp22::add(d);
    return true;
}

// ---------------------------------------------------------------- selection

void AppController::setSelectedPath(const QString &p)
{
    m_selectedPath = toLocalFile(p);
    m_selectedItem = -1;
    m_selectedUuid.clear();
    m_cueNext = false;
    m_selectionMoved = true;
    emit selectionChanged();
}

void AppController::setSelectedItem(int i)
{
    const QVariantMap m = playlistItems().value(i).toMap();
    m_selectedItem = m.isEmpty() ? -1 : i;
    m_selectedUuid = m["uuid"].toString();
    m_selectionMoved = true;
    if (!m.isEmpty()) m_selectedPath = m["path"].toString();   // empty for headers, media and placeholders: they have no slides
    m_cueNext = m["kind"] == "cue";
    emit selectionChanged();
}

const rv::data::PlaylistItem *AppController::itemAt(int index) const
{
    const auto *pl = m_playlist.isEmpty() ? nullptr : const_cast<AppController *>(this)->findPlaylist(m_playlist);
    return pl && index >= 0 && index < pl->items().items_size() ? &pl->items().items(index) : nullptr;
}

QString AppController::itemArrangement(int index) const
{
    const auto *it = itemAt(index);
    if (!it || !it->has_presentation()) return {};
    const QString a = pro::uuid(it->presentation().arrangement());
    return a.isEmpty() ? QStringLiteral("-") : a;
}

QString AppController::arrangementOf(const QString &path) const
{
    return path == m_selectedPath ? itemArrangement(m_selectedItem) : path == m_live.path ? m_live.arrangement : QString();
}

std::pair<const rv::data::Playlist *, int> AppController::startedItem() const
{
    const auto *pl = m_playlist.isEmpty() ? nullptr : const_cast<AppController *>(this)->findPlaylist(m_playlist);
    int at = m_live.path.isEmpty() ? m_selectedItem : m_liveItem;   // m_liveItem: what was started from the library, if it is in this playlist
    if (!m_startedUuid.isEmpty()) {
        std::function<bool(const rv::data::Playlist &)> look = [&](const rv::data::Playlist &n) {
            for (int i = 0; i < n.items().items_size(); ++i)
                if (pro::uuid(n.items().items(i).uuid()) == m_startedUuid) { pl = &n; at = i; return true; }
            for (const auto &c : n.playlists().playlists()) if (look(c)) return true;
            return false;
        };
        // the open playlist first: an imported copy has the same ids
        if ((!pl || !look(*pl)) && !look(m_playlists.root_node()) && m_startedUuid != m_liveUuid) return {nullptr, -1};
    }
    return {pl, at < 0 || !pl || at >= pl->items().items_size() ? -1 : at};
}

QString AppController::itemName(int offset) const
{
    const auto [pl, at] = startedItem();
    return at >= 0 && at + offset < pl->items().items_size() ? QString::fromStdString(pl->items().items(at + offset).name()) : QString();
}

QString AppController::headerName(bool next) const
{
    const auto [pl, at] = startedItem();
    for (int i = next ? at + 1 : at; at >= 0 && i >= 0 && i < pl->items().items_size(); i += next ? 1 : -1)
        if (pl->items().items(i).has_header()) return QString::fromStdString(pl->items().items(i).name());
    return {};
}

void AppController::followItems()
{
    int sel = -1, live = -1;
    for (int i = 0; const auto *it = itemAt(i); ++i) {
        const QString id = pro::uuid(it->uuid());
        if (!m_selectedUuid.isEmpty() && id == m_selectedUuid) sel = i;
        if (!m_liveUuid.isEmpty() && id == m_liveUuid) live = i;
    }
    // started from the library or another playlist: mark its first occurrence
    for (int i = 0; live < 0 && !m_live.path.isEmpty() && itemAt(i); ++i)
        if (const auto &it = *itemAt(i); it.has_presentation() && documentOf(it.presentation().document_path()) == m_live.path) live = i;
    if (live != m_liveItem) { m_liveItem = live; emit liveItemChanged(); }
    if (m_selectedUuid.isEmpty() || sel == m_selectedItem) return;
    m_selectedItem = sel;
    if (sel < 0) { m_selectedUuid.clear(); m_selectedPath.clear(); m_cueNext = false; }
    emit selectionChanged();
}

// ---------------------------------------------------------------- live

// Non-slide actions (media, audio, clear, timers, props...) run in the Actions engine, which listens to cueTriggered.
void AppController::trigger(const QString &path, int cue, int row, int item)
{
    if (item < 0 && path == m_selectedPath) item = m_selectedItem;
    const auto *it = itemAt(item);
    triggerAs(path, cue, row, it ? pro::uuid(it->uuid()) : QString(), itemArrangement(item));
}

void AppController::arrangementRenamed(const QString &path, const QString &arrangement, const QString &name)
{
    bool any = false;
    const std::function<void(rv::data::Playlist &)> walk = [&](rv::data::Playlist &n) {
        if (n.has_items())
            for (auto &it : *n.mutable_items()->mutable_items()) {
                if (!it.has_presentation() || pro::uuid(it.presentation().arrangement()) != arrangement.toUpper() || documentOf(it.presentation().document_path()) != path) continue;
                it.mutable_presentation()->set_arrangement_name(name.toStdString());
                any = true;
            }
        if (n.has_playlists()) for (auto &c : *n.mutable_playlists()->mutable_playlists()) walk(c);
    };
    walk(*m_playlists.mutable_root_node());
    if (any) playlistEdited();
}

std::pair<QString, QString> AppController::itemFor(const QString &path) const
{
    if (path == m_selectedPath) if (const auto *it = itemAt(m_selectedItem)) return {pro::uuid(it->uuid()), itemArrangement(m_selectedItem)};
    if (path == m_live.path) return {m_liveUuid, m_live.arrangement};
    return {};
}

bool AppController::announces(const QString &path, const QString &itemUuid) const
{
    if (Screens::instance()->isAnnouncement(path)) return true;
    std::function<bool(const rv::data::Playlist &)> look = [&](const rv::data::Playlist &n) {
        for (const auto &it : n.items().items())
            if (it.has_presentation() && it.presentation().content_destination() == rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS && pro::uuid(it.uuid()) == itemUuid) return true;
        return std::any_of(n.playlists().playlists().begin(), n.playlists().playlists().end(), look);
    };
    return !itemUuid.isEmpty() && look(m_playlists.root_node());
}

bool AppController::movesAnnouncement() const
{
    return announces(m_selectedPath, m_selectedUuid) && (m_live.path != m_selectedPath || (!m_selectedUuid.isEmpty() && m_liveUuid != m_selectedUuid));
}

void AppController::startSelected()
{
    const auto *doc = DocStore::instance()->get(m_selectedPath);
    const auto order = doc ? pro::slidesInOrder(*doc, itemArrangement(m_selectedItem)) : QVector<pro::SlideRef>();
    if (!order.isEmpty()) trigger(m_selectedPath, order.first().cueIndex, 0);
}

void AppController::triggerAs(const QString &path, int cue, int row, const QString &itemUuid, const QString &arrangement)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc || cue < 0 || cue >= doc->cues_size()) return;
    m_selectionMoved = false;
    const PinRef slide = DocStore::instance()->pin(path, cue);
    Builds::instance()->start(path, slide->id);
    m_announced = announces(path, itemUuid);
    if (m_announced) { // own layer (SPEC §4.6)
        Screens::instance()->triggerAnnouncement(path, cue, itemUuid, arrangement, row);
        emit cueTriggered(path, cue);
        return;
    }
    m_liveUuid = m_startedUuid = itemUuid;
    m_afterLive.clear();
    m_cueNext = false;
    m_live.show(path, cue, row, arrangement);
    // a Foreground leaves with the next slide, unless that brings its own media: then there is a transition between both
    auto brings = [](const rv::data::Action &a) {
        return a.isenabled() && a.has_media() && !a.media().has_audio() && a.delay_time() <= 0 && QFileInfo::exists(mediacue::toMap(a)["file"].toString());
    };
    if (const auto &actions = doc->cues(cue).actions(); MediaEngine::instance()->foreground() && std::none_of(actions.begin(), actions.end(), brings)) m_mediaSource.clear();
    doc->mutable_last_date_used()->set_seconds(QDateTime::currentSecsSinceEpoch());
    emit liveChanged();
    emit layersChanged();
    emit cueTriggered(path, cue);
}

int AppController::nextCue() const
{
    return m_live.order().value(m_live.step(1), -1);
}

void AppController::next(bool within)
{
    if (!within && m_cueNext) { triggerItem(m_selectedItem); return; }
    bool passed = false;   // the last slide of an announcement of the playlist: the next item follows
    if (auto *scr = Screens::instance(); !within && movesAnnouncement()) {
        if (scr->announcementPath() != m_selectedPath || scr->announcementSlide() < 0 || (!m_selectedUuid.isEmpty() && !scr->announcementItem().isEmpty() && scr->announcementItem() != m_selectedUuid)) { startSelected(); return; }
        if (scr->nextAnnouncement() || m_selectedItem < 0) return;
        passed = true;
    }
    // nothing live, or another item was selected (Up/Down, click): start the selected one at its first slide
    if (!passed && !within && !m_selectedPath.isEmpty() && (m_live.path.isEmpty() || (m_selectionMoved && (m_live.path != m_selectedPath || (m_selectedItem >= 0 && !m_liveUuid.isEmpty() && m_liveUuid != m_selectedUuid))))) {
        startSelected();
        return;
    }
    if (!passed) {
        m_live.follow();   // a file that was replaced is read again without a signal
        if (m_live.slide && Builds::instance()->next(m_live.path, m_live.id())) return; // On Click builds come before the next slide
        if (int row = m_live.step(1); row >= 0) { triggerLive(m_live.order().at(row), row); return; }
    }
    if (within) return;
    // end of presentation: continue with the next presentation of the playlist; of the one it was started in, when another is only looked at
    int from = m_selectedItem >= 0 ? m_selectedItem : m_liveItem;
    QString other;
    if (m_selectedItem < 0 && !m_startedUuid.isEmpty())
        if (const auto [pl, at] = startedItem(); pl && at >= 0 && pro::uuid(pl->uuid()) != m_playlist) { other = pro::uuid(pl->uuid()); from = at; }
    const QVariantList items = itemsOf(other.isEmpty() ? m_playlist : other);
    if (from < 0 && !m_live.path.isEmpty()) {   // the item on air was removed: what followed it. Started elsewhere: nothing follows
        for (int i = 0; from < 0 && i < items.size(); ++i) if (!m_afterLive.isEmpty() && items[i].toMap()["uuid"].toString() == m_afterLive) from = i - 1;
        if (m_afterLive.isEmpty() || (from < 0 && items.value(0).toMap()["uuid"].toString() != m_afterLive)) return;
    }
    for (int i = from + 1; i < items.size(); ++i) {
        QVariantMap m = items[i].toMap();
        if (!other.isEmpty() && ((m["kind"] == "cue" && !m["missing"].toBool()) || (m["kind"] == "presentation" && !m["path"].toString().isEmpty()))) setCurrentPlaylist(other);   // shown there
        if (m["kind"] == "cue" && !m["missing"].toBool()) { triggerItem(i); return; }
        if (m["kind"] != "presentation" || m["path"].toString().isEmpty()) continue;
        setSelectedItem(i);
        startSelected();
        return;
    }
}

void AppController::previous(bool within)
{
    if (auto *scr = Screens::instance(); !within && movesAnnouncement()) {   // the layer that next() moves
        if (scr->announcementPath() == m_selectedPath) scr->previousAnnouncement();
        return;
    }
    m_live.follow();
    if (m_live.slide && Builds::instance()->previous(m_live.path, m_live.id())) return;
    if (int row = m_live.step(-1); row >= 0) triggerLive(m_live.order().at(row), row);
}

QString AppController::liveText() const
{
    auto *s = DocStore::instance()->slide(m_live.path, m_live.id());
    return s ? pro::slideText(s->base_slide()) : QString();
}

QString AppController::nextText() const
{
    auto *s = DocStore::instance()->slide(m_live.path, nextCue());
    return s ? pro::slideText(s->base_slide()) : QString();
}

QString AppController::liveNotes() const
{
    auto *s = DocStore::instance()->slide(m_live.path, m_live.id());
    return s ? rtf::toPlainText(QByteArray::fromStdString(s->notes().rtf_data())) : QString();
}

QString AppController::copyrightText() const
{
    auto *prefs = Prefs::instance();
    auto *doc = DocStore::instance()->get(m_live.path);
    if (!m_live.slide || !doc || !doc->has_ccli() || !doc->ccli().display() || !prefs->value("ccli/display").toBool()) return {};
    const QString when = prefs->value("ccli/when", "First Slide").toString();
    const bool first = m_live.first(), last = m_live.last();
    if (!(when == "All Slides" || (when.contains("First") && first) || (when.contains("Last") && last))) return {};
    const auto &c = doc->ccli();
    auto q = [](const std::string &s) { return QString::fromStdString(s); };
    QString t = prefs->value("ccli/template", Prefs::copyrightTemplate()).toString();
    const std::pair<const char *, QString> tokens[] = {
        {"{title}", c.song_title().empty() ? DocStore::instance()->name(m_live.path) : q(c.song_title())}, {"{author}", q(c.author())},
        {"{artist}", q(c.artist_credits().empty() ? c.author() : c.artist_credits())}, {"{publisher}", q(c.publisher())},
        {"{year}", c.copyright_year() ? QString::number(c.copyright_year()) : QString()},
        {"{song}", c.song_number() ? QString::number(c.song_number()) : QString()}, {"{license}", prefs->value("ccli/license").toString()}};
    for (const auto &[k, v] : tokens) t.replace(k, v);
    return t.simplified();
}

void AppController::triggerMedia(const QString &file, bool loop)
{
    QString f = toLocalFile(file);
    m_mediaSource = QUrl::fromLocalFile(f).toString();
    m_mediaIsVideo = isVideoFile(f);
    m_mediaLoop = loop;
    emit layersChanged();
}

void AppController::triggerAudio(const QString &file)
{
    m_audioSource = QUrl::fromLocalFile(toLocalFile(file)).toString();
    emit layersChanged();
}

void AppController::clearSlide()
{
    m_live.slide.reset();
    emit liveChanged();
    emit layersChanged();
    emit clearRequested("slide");
}

void AppController::clearMedia(bool byItself)
{
    m_mediaSource.clear();
    emit layersChanged();
    if (!byItself) emit clearRequested("media");
}

void AppController::clearAudio()
{
    m_audioSource.clear();
    emit layersChanged();
    emit clearRequested("audio");
}

void AppController::clearAll()
{
    m_live.slide.reset();
    m_mediaSource.clear();
    m_audioSource.clear();
    emit liveChanged();
    emit layersChanged();
    emit clearRequested("all");
}

bool AppController::isVideoFile(const QString &f)
{
    static const QStringList ext = {"mp4", "mov", "m4v", "avi", "mkv", "webm", "mpg", "mpeg", "wmv", "mts", "m2ts"};
    return ext.contains(QFileInfo(toLocalFile(f)).suffix().toLower());
}

bool AppController::isImageFile(const QString &f)
{
    static const QStringList ext = {"png", "jpg", "jpeg", "gif", "bmp", "webp", "tif", "tiff", "svg", "heic"};
    return ext.contains(QFileInfo(toLocalFile(f)).suffix().toLower());
}

bool AppController::isAudioFile(const QString &f)
{
    static const QStringList ext = {"mp3", "wav", "aac", "m4a", "flac", "ogg", "aif", "aiff", "wma", "opus"};
    return ext.contains(QFileInfo(toLocalFile(f)).suffix().toLower());
}

QString AppController::toLocalFile(const QString &f)
{
    if (f.startsWith("file:")) return QUrl(f).toLocalFile();
    return f;
}
