#include "audiobin.h"
#include "ctlconfig.h"
#include "docstore.h"
#include "mediaprobe.h"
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
    m_fx.setAudioOutput(&m_fxOut);
    connect(&m_fx, &QMediaPlayer::playbackStateChanged, this, &AudioPlaylists::playingChanged);
    applyOutput();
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
        if (l == "all" || l == "audio") { m_playingItem.clear(); m_playingFile.clear(); emit playingChanged(); }
        if (l == "all" || l == "audioEffects") stopEffects();
    });
}

void AudioPlaylists::applyOutput()
{
    const QString name = Prefs::instance()->value("audio/output").toString();
    QAudioDevice dev = QMediaDevices::defaultAudioOutput();
    for (const auto &d : QMediaDevices::audioOutputs()) if (!name.isEmpty() && d.description() == name) dev = d;
    m_fxOut.setDevice(dev);
    MediaEngine::instance()->setAudioDevice(dev);
}

void AudioPlaylists::changed()
{
    ctl::save("Audio", m_doc);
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

QVariantList AudioPlaylists::playlists() const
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
    walk(m_doc.root_node(), 0);
    return out;
}

QVariantList AudioPlaylists::tracks() const
{
    QVariantList out;
    auto *pl = const_cast<AudioPlaylists *>(this)->find(m_current);
    if (!pl) return out;
    const QStringList dirs = DocStore::instance()->mediaDirs();
    int i = 0;
    for (const auto &it : pl->items().items()) {
        const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr;
        QString file = a ? pro::resolveUrl(a->media().element().url(), dirs) : QString();
        bool sound = a && a->media().audio().audio_type() == MT::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND;
        QString playback = "stop"; double amount = 0;
        if (a) switch (const auto &au = a->media().audio(); au.playback_behavior()) {
            case MT::PLAYBACK_BEHAVIOR_LOOP: playback = "loop"; break;
            case MT::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT: playback = "count"; amount = au.times_to_loop(); break;
            case MT::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME: playback = "time"; amount = au.loop_time(); break;
            default: break;
        }
        const auto *info = MediaProbe::instance()->cached(file);
        if (auto *self = const_cast<AudioPlaylists *>(this); !info && !file.isEmpty() && !MediaProbe::instance()->queued(file)) MediaProbe::instance()->get(file, self, [self](const MediaProbe::Info &) { emit self->playlistsChanged(); });
        out << QVariantMap{{"duration", info ? info->ms : 0}, {"artist", info ? info->artist : QString()}, {"playback", playback}, {"amount", amount}, {"index", i++}, {"uuid", pro::uuid(it.uuid())}, {"name", QString::fromStdString(it.name())}, {"file", file},
                           {"missing", file.isEmpty()}, {"sound", sound}, {"playing", pro::uuid(it.uuid()) == m_playingItem}};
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

void AudioPlaylists::setBehavior(const QString &b)
{
    auto *pl = current();
    if (!pl) return;
    for (auto &it : *pl->mutable_items()->mutable_items()) {
        if (!it.has_cue()) continue;
        auto *c = it.mutable_cue();
        c->set_completion_target_type(b == "next" ? rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT : b == "random" ? rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM
                                      : b == "repeat" ? rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST : rv::data::Cue::COMPLETION_TARGET_TYPE_NONE);
        c->set_completion_action_type(rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_ACTION);
        for (auto &a : *c->mutable_actions())
            if (a.has_media()) a.mutable_media()->mutable_audio()->set_playback_behavior(b == "loop" ? MT::PLAYBACK_BEHAVIOR_LOOP : MT::PLAYBACK_BEHAVIOR_STOP);
    }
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
    if (auto *pl = find(uuid)) { pl->set_name(name.toStdString()); changed(); }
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
        if (index >= 0) for (int k = pl->items().items_size() - 1; k > index; --k) pl->mutable_items()->mutable_items()->SwapElements(k, k - 1);
        if (index >= 0) ++index;
    }
    changed();
    if (beh != "stop") setBehavior(beh);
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

void AudioPlaylists::renameTrack(int index, const QString &name)
{
    auto *pl = current();
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    pl->mutable_items()->mutable_items(index)->set_name(name.toStdString());
    changed();
}

void AudioPlaylists::setTrackSound(int index, bool sound)
{
    auto *pl = current();
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    for (auto &a : *pl->mutable_items()->mutable_items(index)->mutable_cue()->mutable_actions())
        if (a.has_media()) a.mutable_media()->mutable_audio()->set_audio_type(sound ? MT::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND : MT::Audio::MEDIA_ACTION_AUDIO_TYPE_TUNE);
    changed();
}

void AudioPlaylists::setTrackPlayback(int index, const QString &mode, double amount)
{
    auto *pl = current();
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    for (auto &a : *pl->mutable_items()->mutable_items(index)->mutable_cue()->mutable_actions()) {
        if (!a.has_media()) continue;
        auto *au = a.mutable_media()->mutable_audio();
        au->set_playback_behavior(mode == "loop" ? MT::PLAYBACK_BEHAVIOR_LOOP : mode == "count" ? MT::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT
                                  : mode == "time" ? MT::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME : MT::PLAYBACK_BEHAVIOR_STOP);
        if (mode == "count") au->set_times_to_loop(uint32_t(std::clamp(amount, 1.0, 9999.0)));
        if (mode == "time") au->set_loop_time(std::clamp(amount, 1.0, 86400.0));
    }
    changed();
}

void AudioPlaylists::playAction(const rv::data::Action &a, const QString &playlist, const QString &item)
{
    QString f = pro::resolveUrl(a.media().element().url(), DocStore::instance()->mediaDirs());
    if (f.isEmpty()) return;
    if (a.media().audio().audio_type() == MT::Audio::MEDIA_ACTION_AUDIO_TYPE_SOUND) {
        m_fx.setSource(QUrl::fromLocalFile(f));
        m_fx.setLoops(a.media().audio().playback_behavior() == MT::PLAYBACK_BEHAVIOR_LOOP ? QMediaPlayer::Infinite
                      : a.media().audio().playback_behavior() == MT::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT ? int(std::max(1u, a.media().audio().times_to_loop())) : 1);
        m_fx.play();
        return;
    }
    m_playingList = playlist.toUpper();
    m_playingItem = item.toUpper();
    m_playingFile = f;
    m_loopsLeft = a.media().audio().playback_behavior() == MT::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT ? int(a.media().audio().times_to_loop()) - 1 : 0;
    m_loopFor = a.media().audio().loop_time();
    m_since.start();
    auto *app = AppController::instance();
    if (app->audioSource() == QUrl::fromLocalFile(f).toString()) {
        MediaEngine::instance()->seek("audio", 0);
        if (!MediaEngine::instance()->audioPlaying()) MediaEngine::instance()->togglePlay("audio");
    } else app->triggerAudio(f);
    emit playingChanged();
    emit playlistsChanged();
}

void AudioPlaylists::play(int index)
{
    auto *pl = current();
    if (!pl || index < 0 || index >= pl->items().items_size()) return;
    const auto &it = pl->items().items(index);
    if (const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr) { emit triggered(*a); playAction(*a, m_current, pro::uuid(it.uuid())); }
}

void AudioPlaylists::playPlaylist(const QString &playlist, const QString &item)
{
    auto *pl = find(playlist);
    if (!pl) return;
    for (const auto &it : pl->items().items()) {
        if (!item.isEmpty() && pro::uuid(it.uuid()) != item.toUpper()) continue;
        if (const auto *a = it.has_cue() ? audioAction(it.cue()) : nullptr) { playAction(*a, playlist, pro::uuid(it.uuid())); return; }
    }
}

void AudioPlaylists::stopEffects()
{
    m_fx.stop();
}

void AudioPlaylists::next()
{
    auto *pl = find(m_playingList);
    if (!pl) return;
    const auto &items = pl->items().items();
    for (int i = 0; i < items.size(); ++i)
        if (pro::uuid(items.Get(i).uuid()) == m_playingItem) {
            if (i + 1 < items.size()) playPlaylist(m_playingList, pro::uuid(items.Get(i + 1).uuid()));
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
    const auto *a = audioAction(cue);
    auto replay = [this] { MediaEngine::instance()->seek("audio", 0); MediaEngine::instance()->togglePlay("audio"); };
    if (a && a->media().audio().playback_behavior() == MT::PLAYBACK_BEHAVIOR_LOOP) { replay(); return; }
    // the pass that is running when the time is over plays to its end
    if (a && a->media().audio().playback_behavior() == MT::PLAYBACK_BEHAVIOR_LOOP_FOR_TIME && m_since.elapsed() < m_loopFor * 1000) { replay(); return; }
    if (m_loopsLeft > 0) { --m_loopsLeft; replay(); return; }
    int n = -1;
    switch (cue.completion_target_type()) {
    case rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT: n = cur + 1 < items.size() ? cur + 1 : -1; break;
    case rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST: n = (cur + 1) % items.size(); break;
    case rv::data::Cue::COMPLETION_TARGET_TYPE_RANDOM:
        n = items.size() > 1 ? (cur + 1 + int(QRandomGenerator::global()->bounded(items.size() - 1))) % items.size() : cur; break;
    default: break;
    }
    if (n >= 0) playPlaylist(m_playingList, pro::uuid(items.Get(n).uuid()));
    else { m_playingItem.clear(); emit playingChanged(); emit playlistsChanged(); }
}
