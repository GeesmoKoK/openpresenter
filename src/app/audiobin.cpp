#include "audiobin.h"
#include "ctlconfig.h"
#include "docstore.h"
#include "mediacue.h"
#include "mediaengine.h"
#include "prodoc.h"
#include "settings.h"
#include <QMediaDevices>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QUrl>

using MT = rv::data::Action::MediaType;

AudioPlaylists *AudioPlaylists::instance()
{
    static AudioPlaylists *s = new AudioPlaylists;
    return s;
}

AudioPlaylists::AudioPlaylists(QObject *parent) : QObject(parent)
{
    if (!ctl::load("Audio", m_doc) || !m_doc.has_root_node()) {
        m_doc.Clear();
        m_doc.set_type(rv::data::PlaylistDocument::TYPE_AUDIO);
        auto *root = m_doc.mutable_root_node();
        pro::newUuid(root->mutable_uuid());
        root->set_name("Audio");
        root->set_type(rv::data::Playlist::TYPE_ROOT);
        root->mutable_playlists();
    }
    for (const auto &p : m_doc.root_node().playlists().playlists())
        if (p.type() != rv::data::Playlist::TYPE_GROUP) { m_current = pro::uuid(p.uuid()); break; }
    connect(MediaEngine::instance(), &MediaEngine::effectChanged, this, &AudioPlaylists::playingChanged);
    applyOutput();
    m_probed.setSingleShot(true);
    m_probed.setInterval(100);
    connect(&m_probed, &QTimer::timeout, this, &AudioPlaylists::playlistsChanged);
    connect(Prefs::instance(), &Prefs::changed, this, [this](const QString &k) { if (k.isEmpty() || k == "audio/output") applyOutput(); });
    // Settings > Audio: what the audio layer does while foreground media plays (SPEC §4.13)
    connect(MediaEngine::instance(), &MediaEngine::currentChanged, this, [this] {
        auto *me = MediaEngine::instance();
        const QVariantMap cue = me->current();
        const QString b = Prefs::instance()->value("audio/foregroundMedia", "Ignore").toString();
        const bool hit = cue["foreground"].toBool() && (b.endsWith("All Media") || (b.endsWith("Videos") && cue["video"].toBool()));
        if (hit && b.startsWith("Clear")) AppController::instance()->clearAudio();
        else if (hit && b.startsWith("Pause") && me->audioPlaying()) { me->togglePlay("audio"); m_ducked = true; }
        else if (!hit && m_ducked) { m_ducked = false; if (!me->audioPlaying() && !AppController::instance()->audioSource().isEmpty()) me->togglePlay("audio"); }
    });
    connect(MediaEngine::instance(), &MediaEngine::audioEnded, this, &AudioPlaylists::onEnded);
    connect(AppController::instance(), &AppController::clearRequested, this, [this](const QString &l) {
        if (l == "all" || l == "audio") { ++m_wait[0]; m_playingItem.clear(); m_playingFile.clear(); emit playingChanged(); }
        if (l == "all" || l == "audioEffects") stopEffects();
    });
}

void AudioPlaylists::applyOutput()
{
    const QString name = Prefs::instance()->value("audio/output").toString();
    QAudioDevice dev = QMediaDevices::defaultAudioOutput();
    for (const auto &d : QMediaDevices::audioOutputs()) if (!name.isEmpty() && d.description() == name) dev = d;
    MediaEngine::instance()->setAudioDevice(dev);
}

void AudioPlaylists::changed()
{
    ctl::save("Audio", m_doc);
    // edits reach a track that is playing
    if (const auto *pl = current()) for (const auto &it : pl->items().items()) if (const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr) MediaEngine::instance()->refreshCue(*a);
    emit playlistsChanged();
}

rv::data::Playlist *AudioPlaylists::find(const QString &uuid, rv::data::Playlist *node)
{
    if (!node) node = m_doc.mutable_root_node();
    if (pro::uuid(node->uuid()) == uuid.toUpper() && !uuid.isEmpty()) return node;
    if (node->has_playlists())
        for (auto &c : *node->mutable_playlists()->mutable_playlists())
            if (auto *f = find(uuid, &c)) return f;
    return nullptr;
}

const rv::data::Action *AudioPlaylists::audioAction(const rv::data::Cue &c) const
{
    for (const auto &a : c.actions()) if (a.has_media()) return &a;
    return nullptr;
}

// The length of a file, null while it is not known: it is read in the background, then the lists are told.
const MediaProbe::Info *AudioPlaylists::probe(const QString &file) const
{
    auto *p = MediaProbe::instance();
    const auto *info = p->cached(file);
    if (!info && !p->queued(file)) p->get(file, &m_probed, [this](const MediaProbe::Info &) { if (!m_probed.isActive()) m_probed.start(); });
    return info;
}

// What is heard of a file of `ms`: from the in to the out point, at the play rate of the cue.
qint64 AudioPlaylists::heard(const QVariantMap &cue, qint64 ms)
{
    const double in = cue["in"].toDouble() * 1000, out = cue["out"].toDouble() * 1000;
    return qint64(std::max(0.0, (out > in && out < ms ? out : ms) - in) / std::max(0.1, cue["rate"].toDouble()));
}

QVariantList AudioPlaylists::playlists() const
{
    QVariantList out;
    std::function<void(const rv::data::Playlist &, int)> walk = [&](const rv::data::Playlist &n, int depth) {
        for (const auto &c : n.playlists().playlists()) {
            bool folder = c.type() == rv::data::Playlist::TYPE_GROUP, known = true;
            qint64 total = 0;
            for (const auto &it : c.items().items()) {
                const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr;
                const QVariantMap cue = a ? mediacue::toMap(*a) : QVariantMap();
                if (cue["file"].toString().isEmpty()) continue;
                if (const auto *info = probe(cue["file"].toString())) total += heard(cue, info->ms);
                else known = false;
            }
            out << QVariantMap{{"uuid", pro::uuid(c.uuid())}, {"name", QString::fromStdString(c.name())}, {"depth", depth},
                               {"folder", folder}, {"count", c.items().items_size()}, {"duration", total}, {"known", known}};
            if (folder) walk(c, depth + 1);
        }
    };
    walk(m_doc.root_node(), 0);
    return out;
}

QVariantList AudioPlaylists::tracks() const
{
    static const char *const kPlayback[] = {"stop", "loop", "count", "time"};
    QVariantList out;
    auto *pl = const_cast<AudioPlaylists *>(this)->find(m_current);
    if (!pl) return out;
    int i = 0;
    for (const auto &it : pl->items().items()) {
        const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr;
        QVariantMap m = a ? mediacue::toMap(*a) : QVariantMap{{"missing", true}, {"rate", 1.0}, {"file", QString()}};
        const QString file = m["file"].toString(), id = pro::uuid(it.uuid());
        const auto *info = file.isEmpty() ? nullptr : probe(file);
        const int beh = m["behavior"].toInt();
        m["duration"] = info ? heard(m, info->ms) : 0;   // ms; length: of the whole file, in seconds like the points
        m["length"] = info ? info->ms / 1000.0 : 0.0;
        m["artist"] = info ? info->artist : QString();
        m["playback"] = kPlayback[std::clamp(beh, 0, 3)];
        m["amount"] = beh == MT::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT ? m["loopCount"].toDouble() : beh == MT::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME ? m["loopTime"].toDouble() : 0.0;
        m["index"] = i++;
        m["uuid"] = id;
        m["name"] = QString::fromStdString(it.name());
        m["playing"] = id == m_playingItem;
        out << m;
    }
    return out;
}

QString AudioPlaylists::playingName() const
{
    return m_playingFile.isEmpty() ? QString() : QFileInfo(m_playingFile).completeBaseName();
}

QString AudioPlaylists::behavior() const
{
    auto *pl = const_cast<AudioPlaylists *>(this)->find(m_current);
    if (!pl || !pl->items().items_size() || !pl->items().items(0).has_cue()) return "stop";
    const auto &c = pl->items().items(0).cue();
    const auto *a = audioAction(c);
    if (a && a->media().audio().playback_behavior() == MT::PLAYBACK_BEHAVIOR_LOOP) return "loop";
    switch (c.completion_target_type()) {
    case rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT: return "next";
    case rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM: return "random";
    case rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST: return "repeat";
    default: return "stop";
    }
}

static void setItemBehavior(rv::data::PlaylistItem &it, const QString &b)
{
    if (!it.has_cue()) return;
    auto *c = it.mutable_cue();
    c->set_completion_target_type(b == "next" ? rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT : b == "random" ? rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM
                                  : b == "repeat" ? rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST : rv::data::Cue::COMPLETION_TARGET_TYPE_NONE);
    c->set_completion_action_type(rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_ACTION);
    for (auto &a : *c->mutable_actions()) mediacue::set(&a, "behavior", int(b == "loop" ? MT::PLAYBACK_BEHAVIOR_LOOP : MT::PLAYBACK_BEHAVIOR_STOP));
}

void AudioPlaylists::setBehavior(const QString &b)
{
    auto *pl = current();
    if (!pl) return;
    for (auto &it : *pl->mutable_items()->mutable_items()) setItemBehavior(it, b);
    changed();
}

QString AudioPlaylists::createPlaylist(const QString &name, bool folder, const QString &parentUuid)
{
    auto *parent = find(parentUuid);
    if (!parent) parent = m_doc.mutable_root_node();
    auto *pl = parent->mutable_playlists()->add_playlists();
    pro::newUuid(pl->mutable_uuid());
    pl->set_name((name.isEmpty() ? tr("Audio Playlist") : name).toStdString());
    pl->set_type(folder ? rv::data::Playlist::TYPE_GROUP : rv::data::Playlist::TYPE_PLAYLIST);
    if (folder) pl->mutable_playlists();
    else { pl->mutable_items(); m_current = pro::uuid(pl->uuid()); }
    changed();
    return pro::uuid(pl->uuid());
}

void AudioPlaylists::renamePlaylist(const QString &uuid, const QString &name)
{
    if (auto *pl = find(uuid)) { if (!name.trimmed().isEmpty()) pl->set_name(name.toStdString()); changed(); }
}

void AudioPlaylists::deletePlaylist(const QString &uuid)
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
    if (rm(m_doc.mutable_root_node())) { if (m_current == uuid.toUpper()) m_current.clear(); changed(); }
}

void AudioPlaylists::addFiles(const QVariantList &urls, int index)
{
    auto *pl = current();
    if (!pl) { createPlaylist(tr("Audio Playlist")); pl = current(); }
    auto *prefs = Prefs::instance();
    QString beh = pl->items().items_size() ? behavior() : prefs->value("import/audioNext").toBool() ? "next" : prefs->value("import/audioPlayback") == "Loop" ? "loop" : "stop";
    if (beh == "loop")   // the list loops only if all its tracks do; one that loops by itself says nothing about the new ones
        for (const auto &it : pl->items().items())
            if (const auto *a = audioAction(it.cue()); a && a->media().audio().playback_behavior() != MT::PLAYBACK_BEHAVIOR_LOOP) beh = "stop";
    for (const auto &u : urls) {
        QString f = AppController::toLocalFile(u.toString());
        if (!AppController::isAudioFile(f)) continue;
        auto *it = pl->mutable_items()->add_items();
        pro::newUuid(it->mutable_uuid());
        it->set_name(QFileInfo(f).completeBaseName().toStdString());
        auto *c = it->mutable_cue();
        pro::newUuid(c->mutable_uuid());
        c->set_isenabled(true);
        c->set_name(it->name());
        auto *a = c->add_actions();
        pro::newUuid(a->mutable_uuid());
        a->set_isenabled(true);
        a->set_type(rv::data::Action::ACTION_TYPE_MEDIA);
        a->set_name(it->name());
        auto *m = a->mutable_media();
        pro::setFileUrl(m->mutable_element()->mutable_url(), f);
        pro::newUuid(m->mutable_element()->mutable_uuid());
        m->mutable_audio()->set_audio_type(MT::Audio::MEDIA_ACTION_AUDIO_TYPE_TUNE);
        mediacue::initAudio(a);
        if (beh != "stop") setItemBehavior(*it, beh);
        if (index >= 0) for (int k = pl->items().items_size() - 1; k > index; --k) pl->mutable_items()->mutable_items()->SwapElements(k, k - 1);
        if (index >= 0) ++index;
    }
    changed();
}

void AudioPlaylists::removeTrack(int index)
{
    auto *pl = current();
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    pl->mutable_items()->mutable_items()->DeleteSubrange(index, 1);
    changed();
}

void AudioPlaylists::moveTrack(int from, int to)
{
    auto *pl = current();
    if (!pl) return;
    auto *items = pl->mutable_items()->mutable_items();
    if (from < 0 || to < 0 || from >= items->size() || to >= items->size() || from == to) return;
    for (int i = from; i != to; i += (to > from ? 1 : -1)) items->SwapElements(i, i + (to > from ? 1 : -1));
    changed();
}

void AudioPlaylists::setTrack(int index, const QString &key, const QVariant &value) { setTrack(index, {{key, value}}); }

void AudioPlaylists::setTrack(int index, const QVariantMap &values)
{
    auto *pl = current();
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    auto *it = pl->mutable_items()->mutable_items(index);
    if (values.contains("name")) {
        it->set_name(values["name"].toString().toStdString());
        if (it->has_cue()) it->mutable_cue()->set_name(it->name());
    }
    if (it->has_cue())
        for (auto &a : *it->mutable_cue()->mutable_actions())
            if (a.has_media()) for (const auto &[k, v] : values.asKeyValueRange()) mediacue::set(&a, k, v);
    changed();
}

void AudioPlaylists::renameTrack(int index, const QString &name) { setTrack(index, "name", name); }
void AudioPlaylists::setTrackSound(int index, bool sound) { setTrack(index, "sound", sound); }

void AudioPlaylists::setTrackPlayback(int index, const QString &mode, double amount)
{
    QVariantMap m{{"behavior", mode == "loop" ? 1 : mode == "count" ? 2 : mode == "time" ? 3 : 0}};
    if (mode == "count") m["loopCount"] = amount;
    if (mode == "time") m["loopTime"] = amount;
    setTrack(index, m);
}

void AudioPlaylists::playAction(const rv::data::Action &a, const QString &playlist, const QString &item)
{
    const QString f = pro::resolveUrl(a.media().element().url(), DocStore::instance()->mediaDirs());
    if (f.isEmpty()) return;
    const bool effect = a.media().audio().audio_type() == MT::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND;
    ++m_wait[effect];
    if (effect) { MediaEngine::instance()->playSound(a, true); return; }
    m_playingList = playlist.toUpper();
    m_playingItem = item.toUpper();
    m_playingFile = f;
    MediaEngine::instance()->playSound(a, false);
    emit playingChanged();
    emit playlistsChanged();
}

// From the bin: after the delay of the cue, unless something else is played or the audio is cleared meanwhile.
void AudioPlaylists::start(const rv::data::Action &a, const QString &playlist, const QString &item)
{
    const bool effect = a.media().audio().audio_type() == MT::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND;
    if (a.delay_time() <= 0) { playAction(a, playlist, item); return; }
    QTimer::singleShot(int(std::min(a.delay_time(), 86400.0) * 1000), this, [this, a, playlist, item, effect, turn = ++m_wait[effect]] { if (turn == m_wait[effect]) playAction(a, playlist, item); });
}

void AudioPlaylists::play(int index)
{
    auto *pl = current();
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    const auto &it = pl->items().items(index);
    if (const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr) { emit triggered(*a); start(*a, m_current, pro::uuid(it.uuid())); }
}

void AudioPlaylists::playPlaylist(const QString &playlist, const QString &item)
{
    auto *pl = find(playlist);
    if (!pl) return;
    for (const auto &it : pl->items().items()) {
        if (!item.isEmpty() && pro::uuid(it.uuid()) != item.toUpper()) continue;
        if (const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr) { start(*a, playlist, pro::uuid(it.uuid())); return; }
    }
}

void AudioPlaylists::stopEffects()
{
    ++m_wait[1];
    MediaEngine::instance()->stopEffect();
}

// Has a sound whose file is there: the others are passed over when a playlist runs on
bool AudioPlaylists::playable(const rv::data::PlaylistItem &it) const
{
    const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr;
    return a && !pro::resolveUrl(a->media().element().url(), DocStore::instance()->mediaDirs()).isEmpty();
}

void AudioPlaylists::next()
{
    auto *pl = find(m_playingList);
    if (!pl) return;
    const auto &items = pl->items().items();
    for (int i = 0; i < items.size(); ++i)
        if (pro::uuid(items.Get(i).uuid()) == m_playingItem) {
            while (++i < items.size() && !playable(items.Get(i))) {}
            if (i < items.size()) playPlaylist(m_playingList, pro::uuid(items.Get(i).uuid()));
            return;
        }
}

void AudioPlaylists::onEnded()
{
    auto *pl = find(m_playingList);
    if (!pl || m_playingItem.isEmpty()) return;
    const auto &items = pl->items().items();
    int cur = -1;
    for (int i = 0; i < items.size(); ++i) if (pro::uuid(items.Get(i).uuid()) == m_playingItem) cur = i;
    if (cur < 0 || !items.Get(cur).has_cue()) return;
    const auto &cue = items.Get(cur).cue();
    int n = -1;
    switch (cue.completion_target_type()) {
    case rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT: for (int i = cur + 1; i < items.size() && n < 0; ++i) if (playable(items.Get(i))) n = i; break;
    case rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST: for (int k = 1; k <= items.size() && n < 0; ++k) if (const int i = (cur + k) % items.size(); playable(items.Get(i))) n = i; break;
    case rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM: {
        QList<int> others;
        for (int i = 0; i < items.size(); ++i) if (i != cur && playable(items.Get(i))) others << i;
        n = !others.isEmpty() ? others[QRandomGenerator::global()->bounded(int(others.size()))] : playable(items.Get(cur)) ? cur : -1;
        break;
    }
    default: break;
    }
    if (n >= 0) playPlaylist(m_playingList, pro::uuid(items.Get(n).uuid()));
    else { m_playingItem.clear(); emit playingChanged(); emit playlistsChanged(); }
}
