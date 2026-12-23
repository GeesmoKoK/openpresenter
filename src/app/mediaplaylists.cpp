#include "mediaplaylists.h"
#include "actions.h"
#include "ctlconfig.h"
#include "docstore.h"
#include "mediacue.h"
#include "mediaeffects.h"
#include "mediaengine.h"
#include "mediathumbs.h"
#include "editorops.h"
#include "notifications.h"
#include "slideops.h"
#include "prodoc.h"
#include "settings.h"
#include <QCollator>
#include <QFileInfo>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

using rv::data::Playlist;

MediaPlaylists *MediaPlaylists::instance()
{
    static MediaPlaylists *s = new MediaPlaylists;
    return s;
}

static bool isMediaFile(const QString &f)
{
    static const QStringList img = {"jpg", "jpeg", "png", "gif", "bmp", "webp", "tif", "tiff", "heic", "svg"};
    return AppController::isVideoFile(f) || img.contains(QFileInfo(f).suffix().toLower());
}

bool sameContent(const QString &a, const QString &b)
{
    QFile fa(a), fb(b);
    if (fa.size() != fb.size() || !fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly)) return false;
    while (!fa.atEnd()) if (fa.read(1 << 20) != fb.read(1 << 20)) return false;
    return true;
}

static QStringList mediaIn(const QString &dir)
{
    QStringList out;
    for (const auto &fi : QDir(dir).entryInfoList(QDir::Files | QDir::Readable)) if (isMediaFile(fi.fileName())) out << fi.absoluteFilePath();
    QCollator c;
    c.setNumericMode(true);
    std::sort(out.begin(), out.end(), [&](const QString &a, const QString &b) { return c.compare(a, b) < 0; });
    return out;
}

MediaPlaylists::MediaPlaylists(QObject *parent) : QObject(parent)
{
    load();
    connect(AppController::instance(), &AppController::librariesChanged, this, [this] { if (AppController::instance()->proRoot() != m_root) load(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &dir) {
        bool any = false;
        std::function<void(Playlist *)> walk = [&](Playlist *n) {
            if (n->type() == Playlist::TYPE_SMART && QDir(pro::resolveUrl(n->smart_directory().smart_directory())) == QDir(dir)) any |= rescan(n);
            if (n->has_playlists()) for (auto &c : *n->mutable_playlists()->mutable_playlists()) walk(&c);
        };
        walk(m_doc.mutable_root_node());
        if (any) save();
    });
    // crop insets are pixels of the file: store its size as soon as it is known
    connect(MediaThumbs::instance(), &MediaThumbs::probed, this, [this](const QString &file) {
        const QVariantMap info = MediaThumbs::instance()->info(file);
        bool any = false;
        if (auto *pl = find(m_current))
            for (auto &it : *pl->mutable_items()->mutable_items())
                if (auto *a = mediaAction(&it); a && info["width"].toInt() > 0) {
                    const QVariantMap m = mediacue::toMap(*a);
                    if (m["naturalW"].toDouble() > 0 || m["file"] != file) continue;
                    mediacue::setNaturalSize(a, info["width"].toInt(), info["height"].toInt());
                    any = true;
                }
        if (any) save();
    });
    QTimer::singleShot(0, this, [this] {
        connect(Actions::instance(), &Actions::externalAction, this, [this](const QString &t, const QVariantMap &m) {
            if (t != "mediaBinPlaylist") return;
            QString pl = m["playlist"].toString();
            if (!find(pl))
                for (const auto &p : playlists()) if (p.toMap()["name"] == m["playlistName"]) pl = p.toMap()["uuid"].toString();
            if (!find(pl)) { Actions::notFound(m); return; }
            if (m["selectPlaylist"].toBool()) setCurrent(pl);
            playPlaylist(pl, m["item"].toString(), m["onAnnouncements"].toBool());
        });
    });
}

void MediaPlaylists::load()
{
    m_root = AppController::instance()->proRoot();
    m_doc.Clear();
    m_current.clear();
    if (!ctl::load("Media", m_doc) || !m_doc.has_root_node()) {
        m_doc.Clear();
        m_doc.set_type(rv::data::PlaylistDocument::TYPE_MEDIA);
        auto *root = m_doc.mutable_root_node();
        pro::newUuid(root->mutable_uuid());
        root->set_name("Media");
        root->set_type(Playlist::TYPE_ROOT);
        // the workspace's own media folder, as a smart playlist
        auto *pl = root->mutable_playlists()->add_playlists();
        pro::newUuid(pl->mutable_uuid());
        pl->set_name(tr("All Media").toStdString());
        pl->set_type(Playlist::TYPE_SMART);
        pro::setFileUrl(pl->mutable_smart_directory()->mutable_smart_directory(), QDir(m_root).filePath("Media"));
        pl->mutable_items();
    }
    bool any = false;
    std::function<void(Playlist *)> walk = [&](Playlist *n) {
        if (n->type() == Playlist::TYPE_SMART) any |= rescan(n);
        if (n->type() != Playlist::TYPE_GROUP && n->type() != Playlist::TYPE_ROOT && m_current.isEmpty()) m_current = pro::uuid(n->uuid());
        if (n->has_playlists()) for (auto &c : *n->mutable_playlists()->mutable_playlists()) walk(&c);
    };
    walk(m_doc.mutable_root_node());
    if (any) save(); else { watch(); emit changed(); }
}

void MediaPlaylists::save()
{
    ctl::save("Media", m_doc);
    watch();
    emit changed();
}

void MediaPlaylists::watch()
{
    QStringList want;
    std::function<void(const Playlist &)> walk = [&](const Playlist &n) {
        if (n.type() == Playlist::TYPE_SMART)
            if (const QString d = pro::resolveUrl(n.smart_directory().smart_directory()); QFileInfo(d).isDir()) want << QDir(d).absolutePath();
        for (const auto &c : n.playlists().playlists()) walk(c);
    };
    walk(m_doc.root_node());
    for (const QString &d : m_watcher.directories()) if (!want.contains(d)) m_watcher.removePath(d);
    for (const QString &d : std::as_const(want)) if (!m_watcher.directories().contains(d)) m_watcher.addPath(d);
}

Playlist *MediaPlaylists::find(const QString &uuid, Playlist *node)
{
    if (uuid.isEmpty()) return nullptr;
    if (!node) node = m_doc.mutable_root_node();
    if (pro::uuid(node->uuid()) == uuid.toUpper()) return node;
    if (node->has_playlists())
        for (auto &c : *node->mutable_playlists()->mutable_playlists())
            if (auto *f = find(uuid, &c)) return f;
    return nullptr;
}

rv::data::Action *MediaPlaylists::mediaAction(rv::data::PlaylistItem *it)
{
    if (it && it->has_cue()) for (auto &a : *it->mutable_cue()->mutable_actions()) if (a.has_media()) return &a;
    return nullptr;
}

void MediaPlaylists::fillItem(rv::data::PlaylistItem *it, const rv::data::Action &a)
{
    pro::newUuid(it->mutable_uuid());
    it->set_name(a.name());
    auto *c = it->mutable_cue();
    pro::newUuid(c->mutable_uuid());
    c->set_name(a.name());
    c->set_isenabled(true);
    *c->add_actions() = a;
}

rv::data::PlaylistItem *MediaPlaylists::item(int index)
{
    auto *pl = find(m_current);
    return pl && index >= 0 && index < pl->items().items_size() ? pl->mutable_items()->mutable_items(index) : nullptr;
}

bool MediaPlaylists::rescan(Playlist *pl)
{
    const auto &sd = pl->smart_directory();
    const QString dir = pro::resolveUrl(sd.smart_directory());
    if (dir.isEmpty()) return false; // unplugged drive: keep what is known
    const QStringList files = mediaIn(dir);
    QHash<QString, rv::data::PlaylistItem> old;
    QStringList before;
    for (const auto &it : pl->items().items()) {
        auto copy = it;
        const auto *a = mediaAction(&copy);
        const QString f = a ? pro::resolveUrl(a->media().element().url()) : QString();
        before << f;
        old.insert(f, it);
    }
    if (before == files) return false;
    rv::data::Playlist::PlaylistItems items;
    for (const QString &f : files) {
        auto *it = items.add_items();
        if (old.contains(f)) *it = old[f];
        else fillItem(it, mediacue::make(f, sd.import_behavior() == Playlist::FolderDirectory::IMPORT_BEHAVIOR_FOREGROUND));
    }
    pl->mutable_items()->Swap(&items);
    return true;
}

QVariantList MediaPlaylists::list(bool all) const
{
    QVariantList out;
    std::function<void(const Playlist &, int)> walk = [&](const Playlist &n, int depth) {
        for (const auto &c : n.playlists().playlists()) {
            const bool folder = c.type() == Playlist::TYPE_GROUP;
            if (!all || !folder) out << QVariantMap{{"uuid", pro::uuid(c.uuid())}, {"name", QString::fromStdString(c.name())}, {"depth", depth}, {"folder", folder},
                               {"smart", c.type() == Playlist::TYPE_SMART}, {"expanded", c.expanded()}, {"count", c.items().items_size()}};
            if (folder && (all || c.expanded())) walk(c, depth + 1);
        }
    };
    walk(m_doc.root_node(), 0);
    return out;
}

QVariantList MediaPlaylists::effectTypes() const { return mediafx::types(); }

void MediaPlaylists::setCurrent(const QString &uuid)
{
    if (const auto *pl = find(uuid); !pl || pl->type() == Playlist::TYPE_GROUP) return;
    m_current = uuid.toUpper();
    emit changed();
}

QVariantList MediaPlaylists::items() const
{
    QVariantList out;
    auto *pl = const_cast<MediaPlaylists *>(this)->find(m_current);
    if (!pl) return out;
    for (int i = 0; i < pl->items().items_size(); ++i) {
        auto *a = mediaAction(pl->mutable_items()->mutable_items(i));
        QVariantMap m = a ? mediacue::toMap(*a) : QVariantMap{{"missing", true}};
        m["name"] = QString::fromStdString(pl->items().items(i).name());
        m["index"] = i;
        m["id"] = pro::uuid(pl->items().items(i).uuid());
        out << m;
    }
    return out;
}

QString MediaPlaylists::createPlaylist(const QString &name, const QString &kind, const QString &parentUuid, const QUrl &dir)
{
    if (kind == "smart" && !QFileInfo(dir.toLocalFile()).isDir()) return {};
    auto *parent = find(parentUuid);
    if (!parent || parent->type() != Playlist::TYPE_GROUP) parent = m_doc.mutable_root_node();
    else parent->set_expanded(true);
    auto *pl = parent->mutable_playlists()->add_playlists();
    pro::newUuid(pl->mutable_uuid());
    const QString id = pro::uuid(pl->uuid());
    if (kind == "folder") { pl->set_type(Playlist::TYPE_GROUP); pl->set_expanded(true); pl->mutable_playlists(); }
    else { pl->set_type(kind == "smart" ? Playlist::TYPE_SMART : Playlist::TYPE_PLAYLIST); pl->mutable_items(); m_current = id; }
    QString n = name;
    if (kind == "smart") {
        pro::setFileUrl(pl->mutable_smart_directory()->mutable_smart_directory(), dir.toLocalFile());
        if (n.isEmpty()) n = QFileInfo(dir.toLocalFile()).fileName();
        rescan(pl);
    }
    pl->set_name((n.isEmpty() ? kind == "folder" ? tr("New Folder") : tr("New Playlist") : n).toStdString());
    save();
    return id;
}

void MediaPlaylists::renamePlaylist(const QString &uuid, const QString &name)
{
    if (auto *pl = find(uuid); pl && !name.trimmed().isEmpty()) { pl->set_name(name.trimmed().toStdString()); save(); }
}

bool MediaPlaylists::movePlaylist(const QString &uuid, const QString &folder)
{
    auto *src = find(uuid);
    auto *dst = folder.isEmpty() ? m_doc.mutable_root_node() : find(folder);
    if (!src || !dst || src == m_doc.mutable_root_node() || find(folder, src) || (!folder.isEmpty() && dst->type() != Playlist::TYPE_GROUP)) return false;   // nor into itself
    const Playlist moving = *src;
    std::function<bool(Playlist *)> take = [&](Playlist *n) {
        if (!n->has_playlists()) return false;
        auto *arr = n->mutable_playlists()->mutable_playlists();
        for (int i = 0; i < arr->size(); ++i) {
            if (arr->Mutable(i) == src) { arr->DeleteSubrange(i, 1); return true; }
            if (take(arr->Mutable(i))) return true;
        }
        return false;
    };
    if (!take(m_doc.mutable_root_node())) return false;
    dst = folder.isEmpty() ? m_doc.mutable_root_node() : find(folder);   // it may have moved up a place
    dst->set_expanded(true);
    *dst->mutable_playlists()->add_playlists() = moving;
    save();
    return true;
}

void MediaPlaylists::deletePlaylist(const QString &uuid)
{
    std::function<bool(Playlist *)> rm = [&](Playlist *n) {
        if (!n->has_playlists()) return false;
        auto *arr = n->mutable_playlists()->mutable_playlists();
        for (int i = 0; i < arr->size(); ++i) {
            if (pro::uuid(arr->Get(i).uuid()) == uuid.toUpper()) { arr->DeleteSubrange(i, 1); return true; }
            if (rm(arr->Mutable(i))) return true;
        }
        return false;
    };
    if (!rm(m_doc.mutable_root_node())) return;
    if (!find(m_current)) {
        m_current.clear();
        for (const auto &p : playlists()) if (!p.toMap()["folder"].toBool()) { m_current = p.toMap()["uuid"].toString(); break; }
    }
    save();
}

void MediaPlaylists::toggleExpanded(const QString &uuid)
{
    if (auto *pl = find(uuid)) { pl->set_expanded(!pl->expanded()); save(); }
}

void MediaPlaylists::addFiles(const QVariantList &urls, int index, bool foreground)
{
    QStringList files;
    for (const auto &u : urls) {
        const QString f = AppController::toLocalFile(u.toString());
        if (f.startsWith("//")) continue;
        if (QFileInfo(f).isDir()) files << mediaIn(f);
        else if (isMediaFile(f) && QFileInfo(f).isFile()) files << QFileInfo(f).absoluteFilePath();
    }
    if (files.isEmpty()) return;
    auto *pl = find(m_current);
    const bool smart = pl && pl->type() == Playlist::TYPE_SMART;
    if (!pl) createPlaylist({});
    const QString target = m_current;
    // files dropped on a smart playlist go into its folder and show up through the watcher
    const QString dir = smart ? pro::resolveUrl(pl->smart_directory().smart_directory()) : QDir(m_root).filePath("Media");
    if (dir.isEmpty() || (!smart && !Prefs::instance()->value("media/manage", true).toBool())) { if (!smart) insert(files, target, index, foreground); return; }
    copyInto(dir, files, [this, target, index, foreground, smart](const QStringList &placed) { if (!smart) insert(placed, target, index, foreground); });
}

void MediaPlaylists::copyInto(const QString &dir, const QStringList &files, const std::function<void(const QStringList &)> &done)
{
    m_importing += int(files.size());
    emit importingChanged();
    QThreadPool::globalInstance()->start([this, files, dir, done] {
        QStringList placed;
        const QDir d(dir);
        d.mkpath(".");
        for (const QString &f : files) {
            const QFileInfo fi(f);
            if (fi.absoluteFilePath().startsWith(d.absolutePath() + '/')) { placed << f; continue; }
            QString to = d.filePath(fi.fileName());
            for (int n = 2; QFileInfo::exists(to); ++n) {
                if (sameContent(f, to)) break; // imported before
                to = d.filePath(QStringLiteral("%1 %2.%3").arg(fi.completeBaseName()).arg(n).arg(fi.suffix()));
            }
            if (!QFileInfo::exists(to)) {
                const QString part = to + ".part"; // the watcher must not list half a video
                QFile::remove(part);
                if (!QFile::copy(f, part) || !QFile::rename(part, to)) {
                    QFile::remove(part);
                    Notifications::instance()->post("import", tr("Could not copy %1").arg(f));
                    continue;
                }
            }
            placed << to;
        }
        QMetaObject::invokeMethod(this, [this, placed, n = int(files.size()), done] {
            m_importing -= n;
            emit importingChanged();
            done(placed);
        });
    });
}

static rv::data::Action fileCue(const QString &f, bool foreground)
{
    auto a = mediacue::make(f, foreground);
    const QVariantMap info = MediaThumbs::instance()->info(f); // starts the probe for videos
    if (info["width"].toInt() > 0) mediacue::setNaturalSize(&a, info["width"].toInt(), info["height"].toInt());
    return a;
}

void MediaPlaylists::insert(const QStringList &files, const QString &playlist, int index, bool foreground)
{
    auto *pl = find(playlist);
    if (!pl || files.isEmpty()) return;
    auto *items = pl->mutable_items()->mutable_items();
    for (const QString &f : files) {
        const char *layerPref = AppController::isVideoFile(f) ? "import/videoLayer" : "import/imageLayer";
        fillItem(items->Add(), fileCue(f, foreground || Prefs::instance()->value(layerPref) == "Foreground"));
        if (index >= 0 && index < items->size()) {
            for (int k = items->size() - 1; k > index; --k) items->SwapElements(k, k - 1);
            ++index;
        }
    }
    save();
}

QList<int> MediaPlaylists::valid(QList<int> l)
{
    l.removeIf([this](int i) { return !item(i); });
    std::sort(l.begin(), l.end());
    l.erase(std::unique(l.begin(), l.end()), l.end());
    return l;
}

void MediaPlaylists::removeItems(const QList<int> &indexes)
{
    const auto l = valid(indexes);
    auto *pl = find(m_current);
    if (l.isEmpty() || pl->type() == Playlist::TYPE_SMART) return; // a smart one follows the folder
    const QString live = MediaEngine::instance()->current().value("uuid").toString();
    Removed gone{m_current, {}};
    for (int i : l) gone.items.append({i, pl->items().items(i)});
    m_removed << gone;
    if (m_removed.size() > 20) m_removed.removeFirst();
    connect(EditorOps::instance(), &EditorOps::undoChanged, this, &MediaPlaylists::forgetRemoved, Qt::UniqueConnection);   // then Undo is for the slides
    for (auto i = l.crbegin(); i != l.crend(); ++i) {
        if (const auto *a = mediaAction(item(*i)); a && !live.isEmpty() && pro::uuid(a->uuid()) == live) m_gone = {live, m_current, *i};
        else if (m_gone.playlist == m_current && *i < m_gone.at) --m_gone.at;
        pl->mutable_items()->mutable_items()->DeleteSubrange(*i, 1);
    }
    save();
}

bool MediaPlaylists::undoRemove()
{
    while (!m_removed.isEmpty()) {
        const Removed gone = m_removed.takeLast();
        auto *pl = find(gone.playlist);
        if (!pl) continue;
        auto *items = pl->mutable_items()->mutable_items();
        for (const auto &[at, it] : gone.items) {   // the lowest place first: each lands where it was
            *items->Add() = it;
            for (int k = items->size() - 1; k > at; --k) items->SwapElements(k, k - 1);
        }
        m_current = gone.playlist;
        save();
        return true;
    }
    return false;
}

void MediaPlaylists::moveItems(const QList<int> &indexes, int to)
{
    const auto l = valid(indexes);
    auto *pl = find(m_current);
    if (l.isEmpty() || !item(to) || l.contains(to) || pl->type() == Playlist::TYPE_SMART) return;
    auto *items = pl->mutable_items()->mutable_items();
    QList<int> order;
    for (int i = 0; i < items->size(); ++i) if (!l.contains(i)) order << i;
    int at = int(order.indexOf(to)) + (l.first() < to ? 1 : 0);
    for (int i : l) order.insert(at++, i);
    Playlist::PlaylistItems moved;
    for (int i : std::as_const(order)) moved.add_items()->Swap(items->Mutable(i));
    items->Swap(moved.mutable_items());
    save();
}

void MediaPlaylists::duplicateItems(const QList<int> &indexes)
{
    const auto l = valid(indexes);
    auto *pl = find(m_current);
    if (l.isEmpty() || pl->type() == Playlist::TYPE_SMART) return;
    auto *items = pl->mutable_items()->mutable_items();
    int at = l.last() + 1;
    for (int i : l) {
        const auto *a = mediaAction(items->Mutable(i));
        if (!a) continue;
        rv::data::Action copy = *a;
        pro::newUuid(copy.mutable_uuid());
        fillItem(items->Add(), copy);
        for (int k = items->size() - 1; k > at; --k) items->SwapElements(k, k - 1);
        ++at;
    }
    save();
}

void MediaPlaylists::moveToPlaylist(const QList<int> &indexes, const QString &playlist)
{
    const auto l = valid(indexes);
    auto *from = find(m_current), *to = find(playlist);
    if (l.isEmpty() || !to || to->type() != Playlist::TYPE_PLAYLIST || to == from) return;
    const bool move = from->type() == Playlist::TYPE_PLAYLIST;
    for (int i : l) {
        auto *copy = to->mutable_items()->add_items();
        *copy = from->items().items(i);
        if (move) continue;
        pro::newUuid(copy->mutable_uuid());
        if (auto *a = mediaAction(copy)) pro::newUuid(a->mutable_uuid());
    }
    if (move) for (auto i = l.crbegin(); i != l.crend(); ++i) from->mutable_items()->mutable_items()->DeleteSubrange(*i, 1);
    save();
}

void MediaPlaylists::setItems(const QList<int> &indexes, const QVariantMap &values)
{
    bool any = false;
    for (int i : valid(indexes)) for (const auto &[k, v] : values.asKeyValueRange()) any |= setOne(i, k, v);
    if (any) save();
}

void MediaPlaylists::setItem(int index, const QString &key, const QVariant &value) { if (setOne(index, key, value)) save(); }

bool MediaPlaylists::setOne(int index, const QString &key, const QVariant &value)
{
    auto *it = item(index);
    auto *a = mediaAction(it);
    if (!a) return false;
    if (key == "file") {
        const QString f = AppController::toLocalFile(value.toString());
        if (!isMediaFile(f) || !QFileInfo(f).isFile()) return false;
        pro::setFileUrl(a->mutable_media()->mutable_element()->mutable_url(), f);
        mediacue::setNaturalSize(a, 0, 0);
    } else if (!mediacue::set(a, key, value)) return false;
    if (key == "name") { it->set_name(a->name()); it->mutable_cue()->set_name(a->name()); }
    MediaEngine::instance()->refreshCue(*a);
    return true;
}

void MediaPlaylists::trigger(int index) { fire(item(index)); }

void MediaPlaylists::fire(rv::data::PlaylistItem *it)
{
    const auto *a = mediaAction(it);
    if (!a) return;
    const rv::data::Action copy = *a;
    emit triggered(copy);
    Actions::instance()->run(copy);
}

void MediaPlaylists::playPlaylist(const QString &playlist, const QString &uuid, bool announcement)
{
    auto *pl = find(playlist);
    if (!pl) return;
    for (auto &it : *pl->mutable_items()->mutable_items())
        if (uuid.isEmpty() || pro::uuid(it.uuid()) == uuid.toUpper())
            if (const auto *a = mediaAction(&it)) { const rv::data::Action copy = *a; Actions::instance()->run(copy, announcement); return; }
}

void MediaPlaylists::step(int delta)
{
    const QString live = MediaEngine::instance()->current().value("uuid").toString();
    auto fireAt = [&](Playlist *pl, int i) { const int n = pl->items().items_size(); if (n) fire(pl->mutable_items()->mutable_items((i % n + n) % n)); };
    if (!live.isEmpty()) {
        for (const auto &v : list(true))   // another playlist may be in view
            if (auto *pl = find(v.toMap()["uuid"].toString()))
                for (int i = 0; i < pl->items().items_size(); ++i)
                    if (const auto *a = mediaAction(pl->mutable_items()->mutable_items(i)); a && pro::uuid(a->uuid()) == live) { fireAt(pl, i + delta); return; }
        if (auto *pl = m_gone.cue == live ? find(m_gone.playlist) : nullptr) { fireAt(pl, delta > 0 ? m_gone.at + delta - 1 : m_gone.at + delta); return; }
    }
    if (auto *pl = find(m_current)) fireAt(pl, delta > 0 ? 0 : -1);
}

void MediaPlaylists::addToSlide(const QString &path, int cue, int index)
{
    const auto *a = mediaAction(item(index));
    auto *doc = DocStore::instance()->get(path);
    if (!a || !doc || cue < 0 || cue >= doc->cues_size()) return;
    setSlideLayer(doc->mutable_cues(cue), *a);
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
}

void MediaPlaylists::setSlideLayer(rv::data::Cue *cue, const rv::data::Action &a)
{
    auto *acts = cue->mutable_actions();
    for (int i = acts->size() - 1; i >= 0; --i) {
        const auto &o = acts->Get(i);
        if (o.has_media() && !o.media().has_audio() && !o.media().has_live_video() && o.media().layer_type() == a.media().layer_type()) acts->DeleteSubrange(i, 1);
    }
    auto *added = acts->Add();
    *added = a;
    pro::newUuid(added->mutable_uuid());
}

static QString cueId(const QString &path, int cue)
{
    const auto *doc = DocStore::instance()->get(path);
    return doc && cue >= 0 && cue < doc->cues_size() ? pro::uuid(doc->cues(cue).uuid()) : QString();
}

// The slide is named by its uuid: files take time to copy, and the presentation may change meanwhile.
void MediaPlaylists::placeOnSlides(const QString &path, const QString &cueUuid, int side, const QList<rv::data::Action> &media)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc || media.isEmpty()) return;
    int at = -1;
    for (int i = 0; i < doc->cues_size() && !cueUuid.isEmpty(); ++i) if (pro::uuid(doc->cues(i).uuid()) == cueUuid) at = i;
    if (!side && at < 0) return; // deleted meanwhile
    QVariantList added;
    EditorOps::instance()->beginSlideOp(path);
    if (!side) {
        setSlideLayer(doc->mutable_cues(at), media.first());
        DocStore::instance()->touch(path);
        DocStore::instance()->save(path);
    } else for (const auto &a : media) {
        at = SlideOps::insertCue(path, SlideOps::mediaCue(a), at, side < 0 && added.isEmpty());
        added << at;
    }
    EditorOps::instance()->endSlideOp();
    if (!added.isEmpty()) emit slidesAdded(path, added);
}

void MediaPlaylists::addSlides(const QString &path, int cue, int side, const QList<int> &indexes)
{
    QList<rv::data::Action> media;
    for (int i : valid(indexes)) if (const auto *a = mediaAction(item(i))) { media << *a; mediacue::set(&media.last(), "foreground", true); }
    placeOnSlides(path, cueId(path, cue), side, media);
}

QStringList MediaPlaylists::localMedia(const QVariantList &urls)
{
    QStringList out;
    for (const auto &u : urls) {
        const QString f = u.toUrl().isLocalFile() ? u.toUrl().toLocalFile() : QString();
        if (!f.isEmpty() && !f.startsWith("//") && isMediaFile(f) && QFileInfo(f).isFile()) out << QFileInfo(f).absoluteFilePath();
    }
    return out;
}

void MediaPlaylists::dropFiles(const QString &path, int cue, int side, const QVariantList &urls)
{
    const QStringList files = localMedia(urls);
    if (files.isEmpty()) return;
    auto done = [this, path, side, id = cueId(path, cue)](const QStringList &placed) {
        QList<rv::data::Action> media;
        for (const QString &f : placed) media << fileCue(f, side != 0);
        placeOnSlides(path, id, side, media);
    };
    if (Prefs::instance()->value("media/manage", true).toBool()) copyInto(QDir(m_root).filePath("Media"), side ? files : files.first(1), done);
    else done(files);
}

static rv::data::Action *slideMediaAction(const QString &path, int cue)
{
    auto *doc = DocStore::instance()->get(path);
    if (!doc || cue < 0 || cue >= doc->cues_size()) return nullptr;
    for (auto &a : *doc->mutable_cues(cue)->mutable_actions())
        if (a.has_media() && !a.media().has_audio() && !a.media().has_live_video()) return &a;
    return nullptr;
}

QVariantMap MediaPlaylists::slideMedia(const QString &path, int cue) const
{
    const auto *a = slideMediaAction(path, cue);
    return a ? mediacue::toMap(*a) : QVariantMap();
}

static bool isMissing(const rv::data::Action &a)
{
    if (!a.has_media() || a.media().has_live_video() || !a.media().has_element()) return false;
    const auto &u = a.media().element().url();
    return !(u.absolute_string().empty() && u.local().path().empty()) && pro::resolveUrl(u, DocStore::instance()->mediaDirs()).isEmpty();
}

static QString kindOf(const rv::data::Action &a)
{
    return a.media().has_audio() ? "audio" : a.media().has_video() || a.media().element().has_video() ? "video" : "image";
}

QVariantList MediaPlaylists::missingMedia(const QString &path, int cue)
{
    QVariantList out;
    const auto *c = DocStore::instance()->cue(path, cue);
    for (int i = 0; c && i < c->actions_size(); ++i) {
        const auto &a = c->actions(i);
        if (!isMissing(a)) continue;
        const auto &u = a.media().element().url();
        const QString file = u.absolute_string().empty() ? QString::fromStdString(u.local().path()) : QUrl(QString::fromStdString(u.absolute_string())).path(QUrl::FullyDecoded);
        out << QVariantMap{{"name", file.section('/', -1)}, {"kind", kindOf(a)}};
    }
    return out;
}

bool MediaPlaylists::relinkMedia(const QString &path, int cue, const QString &fileOrUrl)
{
    auto *doc = DocStore::instance()->get(path);
    const QString file = AppController::toLocalFile(fileOrUrl);
    if (!doc || cue < 0 || cue >= doc->cues_size() || !QFileInfo(file).isFile()) return false;
    const auto &acts = doc->cues(cue).actions();
    const auto first = std::find_if(acts.begin(), acts.end(), isMissing);
    if (first == acts.end()) return false;
    const QString kind = kindOf(*first);
    if (kind != (AppController::isAudioFile(file) ? "audio" : AppController::isVideoFile(file) ? "video" : AppController::isImageFile(file) ? "image" : "")) return false;
    const std::string lost = first->media().element().url().SerializeAsString();
    for (auto &c : *doc->mutable_cues())
        for (auto &a : *c.mutable_actions()) {
            if (!isMissing(a) || kindOf(a) != kind || a.media().element().url().SerializeAsString() != lost) continue;
            auto *el = a.mutable_media()->mutable_element();
            pro::setFileUrl(el->mutable_url(), file);
            if (el->has_audio()) *el->mutable_audio()->mutable_file()->mutable_local_url() = el->url();
            else if (el->has_video()) *el->mutable_video()->mutable_file()->mutable_local_url() = el->url();
            else if (el->has_image()) *el->mutable_image()->mutable_file()->mutable_local_url() = el->url();
            if (kind != "audio") mediacue::setNaturalSize(&a, 0, 0);
            MediaEngine::instance()->refreshCue(a);
        }
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
    return true;
}

void MediaPlaylists::setSlideMedia(const QString &path, int cue, const QString &key, const QVariant &value)
{
    auto *a = slideMediaAction(path, cue);
    if (!a || !mediacue::set(a, key, value)) return;
    MediaEngine::instance()->refreshCue(*a);
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
}
