#include "appcontroller.h"
#include "docstore.h"
#include "rtf.h"
#include "screens.h"
#include <QDir>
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
    m_root = qEnvironmentVariableIsSet("AMBON_ROOT") ? qEnvironmentVariable("AMBON_ROOT") : s.value("library/root", def).toString();
    m_library = s.value("library/current", "Default").toString();
    QDir().mkpath(libraryDir());
    QDir().mkpath(QDir(proRoot()).filePath("Media"));   // MediaBin lists the cwd if this is missing
    DocStore::instance()->setMediaDirs({QDir(m_root).filePath("Media"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)});
    refreshLibrary();
    loadPlaylists();
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { if (p == m_livePath) emit liveChanged(); });
}

// ---------------------------------------------------------------- library

void AppController::setProRoot(const QString &r)
{
    m_root = toLocalFile(r);
    QSettings().setValue("library/root", m_root);
    QDir().mkpath(libraryDir());
    QDir().mkpath(QDir(proRoot()).filePath("Media"));   // MediaBin lists the cwd if this is missing
    emit librariesChanged();
    refreshLibrary();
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
}

QString AppController::libraryDir(const QString &library) const
{
    return QDir(m_root).filePath("Libraries/" + (library.isEmpty() ? m_library : library));
}

bool AppController::createLibrary(const QString &name)
{
    bool ok = QDir().mkpath(libraryDir(name));
    emit librariesChanged();
    return ok;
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
    QString safe = base;
    safe.replace(QRegularExpression("[/\\\\:*?\"<>|]"), "-");
    QString p = QDir(dir).filePath(safe + ".pro");
    for (int i = 2; QFileInfo::exists(p); ++i) p = QDir(dir).filePath(QString("%1 %2.pro").arg(safe).arg(i));
    return p;
}

QString AppController::newPresentation(const QString &name)
{
    QString path = uniquePath(libraryDir(), name.isEmpty() ? tr("Untitled") : name);
    auto p = pro::newPresentation(QFileInfo(path).completeBaseName());
    pro::addTextSlide(p, QString());
    if (!pro::savePresentation(path, p)) return {};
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

bool AppController::renamePresentation(const QString &path, const QString &name)
{
    auto *p = DocStore::instance()->get(path);
    if (!p || name.trimmed().isEmpty()) return false;
    p->set_name(name.toStdString());
    DocStore::instance()->save(path);
    QString dst = uniquePath(QFileInfo(path).absolutePath(), name);
    if (!QFile::rename(path, dst)) return false;
    DocStore::instance()->forget(path);
    if (m_selectedPath == path) m_selectedPath = dst;
    refreshLibrary();
    emit selectionChanged();
    return true;
}

bool AppController::deletePresentation(const QString &path)
{
    if (!QFile::moveToTrash(path)) return false; // never delete permanently: the caller shows the error
    DocStore::instance()->forget(path);
    if (m_selectedPath == path) { m_selectedPath.clear(); emit selectionChanged(); }
    refreshLibrary();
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
    if (!pro::savePresentation(dst, copy)) return {};
    refreshLibrary();
    return dst;
}

// ---------------------------------------------------------------- playlists

QString AppController::playlistFile() const
{
    return QDir(m_root).filePath("Playlists/" + m_library);
}

void AppController::loadPlaylists()
{
    m_playlists.Clear();
    if (!pro::loadPlaylist(playlistFile(), m_playlists) || !m_playlists.has_root_node()) {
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
    return pro::savePlaylist(playlistFile(), m_playlists);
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
                               {"folder", folder}, {"count", c.items().items_size()}};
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
    emit playlistsChanged();
    emit selectionChanged();
}

QVariantList AppController::playlistItems() const
{
    QVariantList out;
    auto *pl = const_cast<AppController *>(this)->findPlaylist(m_playlist);
    if (!pl || m_playlist.isEmpty()) return out;
    for (const auto &it : pl->items().items()) {
        QVariantMap m{{"uuid", pro::uuid(it.uuid())}, {"name", QString::fromStdString(it.name())}};
        if (it.has_header()) { m["kind"] = "header"; m["color"] = pro::color(it.header().color(), true); }
        else if (it.has_presentation()) {
            m["kind"] = "presentation";
            QString path = pro::resolveUrl(it.presentation().document_path(), {libraryDir(), QDir(m_root).filePath("Libraries")});
            m["path"] = path;
            m["missing"] = path.isEmpty();
            m["arrangement"] = pro::uuid(it.presentation().arrangement());
            m["arrangementName"] = QString::fromStdString(it.presentation().arrangement_name());
            m["announcements"] = it.presentation().content_destination() == rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS;
        } else if (it.has_cue()) m["kind"] = "cue";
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

void AppController::addHeader(const QString &name, const QColor &color, int index)
{
    auto *pl = findPlaylist(m_playlist);
    if (!pl) return;
    auto *it = insertItem(pl, index);
    it->set_name(name.toStdString());
    pro::setColor(it->mutable_header()->mutable_color(), color);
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
    pl->mutable_items()->mutable_items()->DeleteSubrange(index, 1);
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
    if (auto *doc = DocStore::instance()->get(pro::resolveUrl(p->document_path(), {libraryDir(), QDir(m_root).filePath("Libraries")})))
        for (const auto &a : doc->arrangements())
            if (pro::uuid(a.uuid()) == arr.toUpper()) p->set_arrangement_name(a.name());
    playlistEdited();
}

bool AppController::importPlaylistFile(const QString &file)
{
    rv::data::PlaylistDocument doc;
    if (!pro::loadPlaylist(toLocalFile(file), doc)) return false;
    auto *dst = m_playlists.mutable_root_node()->mutable_playlists();
    for (const auto &c : doc.root_node().playlists().playlists()) *dst->add_playlists() = c;
    playlistEdited();
    return true;
}

// ---------------------------------------------------------------- selection

void AppController::setSelectedPath(const QString &p)
{
    m_selectedPath = toLocalFile(p);
    m_selectedItem = -1;
    emit selectionChanged();
}

void AppController::setSelectedItem(int i)
{
    QVariantList items = playlistItems();
    m_selectedItem = i;
    if (i >= 0 && i < items.size()) {
        QVariantMap m = items[i].toMap();
        if (m["kind"] == "presentation") m_selectedPath = m["path"].toString();
    }
    emit selectionChanged();
}

// ---------------------------------------------------------------- live

QVector<int> AppController::liveOrder() const
{
    QVector<int> out;
    if (auto *doc = DocStore::instance()->get(m_livePath))
        for (const auto &r : pro::slidesInOrder(*doc)) out << r.cueIndex;
    return out;
}

void AppController::runCueActions(const rv::data::Cue &cue)
{
    // Non-slide actions (media, audio, clear, timers, props, ...) run in the Actions engine
    // (src/app/actions.cpp), which listens to cueTriggered and honours each action's delay.
    Q_UNUSED(cue)
}

void AppController::trigger(const QString &path, int cue)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc || cue < 0 || cue >= doc->cues_size()) return;
    if (doc->content_destination() == rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS) { // own layer (SPEC §4.6)
        Screens::instance()->triggerAnnouncement(path, cue);
        emit cueTriggered(path, cue);
        return;
    }
    m_livePath = path;
    m_liveCue = cue;
    doc->mutable_last_date_used()->set_seconds(QDateTime::currentSecsSinceEpoch());
    runCueActions(doc->cues(cue));
    emit liveChanged();
    emit layersChanged();
    emit cueTriggered(path, cue);
}

int AppController::nextCue() const
{
    QVector<int> order = liveOrder();
    int i = order.indexOf(m_liveCue);
    return (i >= 0 && i + 1 < order.size()) ? order[i + 1] : -1;
}

void AppController::next()
{
    if (auto *scr = Screens::instance(); scr->isAnnouncement(m_selectedPath) && m_livePath != m_selectedPath) {
        if (scr->announcementPath() == m_selectedPath && scr->announcementCue() >= 0) scr->nextAnnouncement();
        else if (auto order = pro::slidesInOrder(*DocStore::instance()->get(m_selectedPath)); !order.isEmpty()) trigger(m_selectedPath, order.first().cueIndex);
        return;
    }
    if (m_livePath.isEmpty() && !m_selectedPath.isEmpty()) {
        m_livePath = m_selectedPath;
        QVector<int> order = liveOrder();
        if (!order.isEmpty()) trigger(m_selectedPath, order.first());
        return;
    }
    int n = nextCue();
    if (n >= 0) { trigger(m_livePath, n); return; }
    // end of presentation: continue with the next presentation of the playlist
    QVariantList items = playlistItems();
    for (int i = m_selectedItem + 1; i < items.size(); ++i) {
        QVariantMap m = items[i].toMap();
        if (m["kind"] != "presentation" || m["path"].toString().isEmpty()) continue;
        setSelectedItem(i);
        m_livePath = m["path"].toString();
        QVector<int> order = liveOrder();
        if (!order.isEmpty()) trigger(m_livePath, order.first());
        return;
    }
}

void AppController::previous()
{
    QVector<int> order = liveOrder();
    int i = order.indexOf(m_liveCue);
    if (i > 0) trigger(m_livePath, order[i - 1]);
}

QString AppController::liveText() const
{
    auto *s = DocStore::instance()->slide(m_livePath, m_liveCue);
    return s ? pro::slideText(s->base_slide()) : QString();
}

QString AppController::nextText() const
{
    auto *s = DocStore::instance()->slide(m_livePath, nextCue());
    return s ? pro::slideText(s->base_slide()) : QString();
}

QString AppController::liveNotes() const
{
    auto *s = DocStore::instance()->slide(m_livePath, m_liveCue);
    return s ? rtf::toPlainText(QByteArray::fromStdString(s->notes().rtf_data())) : QString();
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
    m_liveCue = -1;
    emit liveChanged();
    emit layersChanged();
    emit clearRequested("slide");
}

void AppController::clearMedia()
{
    m_mediaSource.clear();
    emit layersChanged();
    emit clearRequested("media");
}

void AppController::clearAudio()
{
    m_audioSource.clear();
    emit layersChanged();
    emit clearRequested("audio");
}

void AppController::clearAll()
{
    m_liveCue = -1;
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
