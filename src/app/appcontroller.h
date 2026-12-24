#pragma once
#include <QDateTime>
#include <QDir>
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include "docstore.h"

// Library, playlists and the live (output) state. Exposed to QML as the "App" singleton.
class AppController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON
    // library
    Q_PROPERTY(QString proRoot READ proRoot WRITE setProRoot NOTIFY librariesChanged)
    Q_PROPERTY(QStringList libraries READ libraries NOTIFY librariesChanged)
    Q_PROPERTY(QString currentLibrary READ currentLibrary WRITE setCurrentLibrary NOTIFY librariesChanged)
    Q_PROPERTY(QVariantList documents READ documents NOTIFY documentsChanged)
    // playlists
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY playlistsChanged)
    Q_PROPERTY(QString currentPlaylist READ currentPlaylist WRITE setCurrentPlaylist NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantList playlistItems READ playlistItems NOTIFY playlistsChanged)
    // selection (what the slide grid shows)
    Q_PROPERTY(bool editing MEMBER m_editing)   // the selected presentation is open in the editor or in Reflow: a remote must not select another
    Q_PROPERTY(QString selectedPath READ selectedPath WRITE setSelectedPath NOTIFY selectionChanged)
    Q_PROPERTY(int selectedItem READ selectedItem WRITE setSelectedItem NOTIFY selectionChanged)
    Q_PROPERTY(bool playlistView READ playlistView NOTIFY selectionChanged)   // the selection is in a playlist: an item, or nothing yet
    Q_PROPERTY(int liveItem READ liveItem NOTIFY liveItemChanged)   // item of the current playlist that is live, or -1
    // live state
    Q_PROPERTY(QString livePath READ livePath NOTIFY liveChanged)
    Q_PROPERTY(int liveCue READ liveCue NOTIFY liveChanged)
    Q_PROPERTY(int liveRow READ liveRow NOTIFY liveChanged)   // position in play order: an arrangement may repeat a slide
    Q_PROPERTY(QString liveText READ liveText NOTIFY liveChanged)
    Q_PROPERTY(QString nextText READ nextText NOTIFY liveChanged)
    Q_PROPERTY(int nextCue READ nextCue NOTIFY liveChanged)
    Q_PROPERTY(QString liveNotes READ liveNotes NOTIFY liveChanged)
    Q_PROPERTY(QString copyrightText READ copyrightText NOTIFY liveChanged)   // Settings > General > Copyright Display
    Q_PROPERTY(QString mediaSource READ mediaSource NOTIFY layersChanged)
    Q_PROPERTY(bool mediaIsVideo READ mediaIsVideo NOTIFY layersChanged)
    Q_PROPERTY(bool mediaLoop READ mediaLoop NOTIFY layersChanged)
    Q_PROPERTY(QString audioSource READ audioSource NOTIFY layersChanged)
    Q_PROPERTY(bool slideLayer READ slideLayer NOTIFY layersChanged)
    Q_PROPERTY(bool outputsEnabled READ outputsEnabled WRITE setOutputsEnabled NOTIFY layersChanged)
    Q_PROPERTY(QString stageMessage MEMBER m_stageMessage NOTIFY stageMessageChanged)
public:
    static AppController *instance();
    static AppController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QString proRoot() const { return m_root; }
    void setProRoot(const QString &r);
    QStringList libraries() const;
    QString currentLibrary() const { return m_library; }
    void setCurrentLibrary(const QString &l);
    QVariantList documents() const { return m_documents; }
    Q_INVOKABLE void refreshLibrary();
    Q_INVOKABLE QString libraryDir(const QString &library = {}) const;
    QString documentOf(const rv::data::URL &url) const;
    void folderRenamed(const QString &from, const QString &to);
    QString findPresentation(const QString &name, const QString &uuid = {}) const;   // in every library, the open one first; "" = none
    Q_INVOKABLE QString createLibrary(const QString &name);   // the name it got, "" = it could not be made
    Q_INVOKABLE QString newPresentation(const QString &name);
    Q_INVOKABLE QString importFile(const QString &fileOrUrl);   // copies a .pro into the current library
    Q_INVOKABLE bool renamePresentation(const QString &path, const QString &name);
    Q_INVOKABLE bool deletePresentation(const QString &path);    // moves to trash
    Q_INVOKABLE QString duplicatePresentation(const QString &path);

    QVariantList playlists() const;
    QString currentPlaylist() const { return m_playlist; }
    void setCurrentPlaylist(const QString &uuid);
    Q_INVOKABLE QVariantList itemsOf(const QString &playlistUuid) const;
    QVariantList playlistItems() const { return itemsOf(m_playlist); }
    Q_INVOKABLE QString createPlaylist(const QString &name, bool folder = false, const QString &parentUuid = {});
    Q_INVOKABLE void renamePlaylist(const QString &uuid, const QString &name);
    Q_INVOKABLE void setPlaylistHotKey(const QString &uuid, const QString &key);
    Q_INVOKABLE void deletePlaylist(const QString &uuid);
    Q_INVOKABLE void addToPlaylist(const QString &docPath, int index = -1, const QString &playlistUuid = {});
    Q_INVOKABLE void addMediaToPlaylist(const QVariantList &media,   /* files, or numbers: cues of the Media Bin */
                                        int index = -1, const QString &playlistUuid = {});
    Q_INVOKABLE void triggerItem(int index);         // media item: shows or plays it; header: runs its actions
    Q_INVOKABLE void renamePlaylistItem(int index, const QString &name);
    Q_INVOKABLE void setHeaderColor(int index, const QColor &color);
    Q_INVOKABLE void setHeaderTimer(int index, const QVariantMap &action);   // the header's (first) timer action; {} removes it, the other actions stay
    Q_INVOKABLE void addHeader(const QString &name, const QColor &color, int index = -1);
    Q_INVOKABLE void addPlaceholder(const QString &name, int index = -1);
    Q_INVOKABLE void removePlaylistItem(int index);
    bool announces(const QString &path, const QString &itemUuid) const;   // for the announcements layer: the presentation itself, or this item of a playlist
    bool movesAnnouncement() const;      // Next and Previous move the announcements layer: the selected item belongs there and is not on the main one
    bool announced() const { return m_announced; }                        // the slide triggered last went there
    Q_INVOKABLE void movePlaylistItem(int from, int to);
    Q_INVOKABLE void copyPlaylistItem(int index, const QString &playlist);   // to the end of another one, with its arrangement
    Q_INVOKABLE void setPlaylistItemArrangement(int index, const QString &arrangementUuid);
    Q_INVOKABLE bool importPlaylistFile(const QString &file);
    Q_INVOKABLE bool savePlaylists();
    // raw playlist tree access for LibraryOps (import/export, folders, templates)
    rv::data::PlaylistDocument &playlistDocument() { return m_playlists; }
    rv::data::Playlist *playlistNode(const QString &uuid) { return findPlaylist(uuid); }
    void commitPlaylists() { playlistEdited(); }

    QString selectedPath() const { return m_selectedPath; }
    void setSelectedPath(const QString &p);
    bool editing() const { return m_editing; }
    int selectedItem() const { return m_selectedItem; }
    void setSelectedItem(int i);
    bool playlistView() const { return !m_playlist.isEmpty() && (m_selectedItem >= 0 || m_selectedPath.isEmpty()); }
    int liveItem() const { return m_liveItem; }
    // Name of the playlist item that was started last (offset 0) or of the one after it (1), in its own playlist, which may not be
    // the open one. The selected item as long as nothing was started.
    QString itemName(int offset) const;
    QString headerName(bool next) const;   // the header above that item, or the first one below it
    // An item has its own arrangement (none = Master, "-"); a presentation outside a playlist uses the one chosen in the document ("").
    QString itemArrangement(int index) const;
    QString arrangementOf(const QString &path) const;   // of the selected or live occurrence, for pro::slidesInOrder

    QString livePath() const { return m_live.path; }
    int liveCue() const { return m_live.cue(); }
    int liveRow() const { return m_live.row(); }
    int liveSlide() const { return m_live.id(); }   // what the outputs show: stays the same slide while its document is edited (see Pin)
    const OnAir &live() const { return m_live; }
    QString liveText() const;
    QString nextText() const;
    int nextCue() const;
    int nextRow() const { return m_live.step(1); }
    QString liveNotes() const;
    QString copyrightText() const;
    QString mediaSource() const { return m_mediaSource; }
    bool mediaIsVideo() const { return m_mediaIsVideo; }
    bool mediaLoop() const { return m_mediaLoop; }
    QString audioSource() const { return m_audioSource; }
    bool slideLayer() const { return m_live.id() >= 0; }
    bool outputsEnabled() const { return m_outputsEnabled; }
    void setOutputsEnabled(bool e) { m_outputsEnabled = e; emit layersChanged(); }

    // row: position in play order; item: occurrence in the current playlist (-1: the selected one, if it is this presentation)
    Q_INVOKABLE void trigger(const QString &path, int cue, int row = -1, int item = -1);
    void arrangementRenamed(const QString &path, const QString &arrangement, const QString &name);   // the playlist items that use it show the new name
    void runMedia(const QString &playlist, int index);   // a media item, without selecting it
    void triggerAs(const QString &path, int cue, int row, const QString &itemUuid, const QString &arrangement);
    std::pair<QString, QString> itemFor(const QString &path) const;   // uuid and arrangement of the playlist item it is shown from now: the selected one, else the live one
    void triggerLive(int cue, int row = -1) { triggerAs(m_live.path, cue, row, m_liveUuid, m_live.arrangement); }   // another slide of what is live
    void startSelected();        // first slide of the selection
    QString liveArrangement() const { return m_live.arrangement; }
    Q_INVOKABLE void next(bool within = false);   // within: only what is live, not the selected item nor the playlist
    void restart() { m_live.rewind(); emit liveChanged(); }   // the next slide is the first one again
    Q_INVOKABLE void previous(bool within = false);
    Q_INVOKABLE void triggerMedia(const QString &file, bool loop = false);
    Q_INVOKABLE void triggerAudio(const QString &file);
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE void clearSlide();
    Q_INVOKABLE void clearMedia(bool byItself = false);   // byItself: a video reached its end, nobody cleared it
    Q_INVOKABLE void clearAudio();
    Q_INVOKABLE static bool isVideoFile(const QString &file);
    Q_INVOKABLE static bool isAudioFile(const QString &file);
    Q_INVOKABLE static bool isImageFile(const QString &file);
    Q_INVOKABLE static bool isMediaFile(const QString &f) { return isVideoFile(f) || isAudioFile(f) || isImageFile(f); }
    Q_INVOKABLE static QString toLocalFile(const QString &fileOrUrl);

signals:
    void librariesChanged();
    void documentsChanged();
    void playlistsChanged();
    void selectionChanged();
    void liveItemChanged();
    void liveChanged();
    void layersChanged();
    // other modules (props, messages, announcements, timers...) hook their clear here
    void clearRequested(const QString &layer);
    void cueTriggered(const QString &path, int cue);
    void stageMessageChanged();

private:
    explicit AppController(QObject *parent = nullptr);
    void loadPlaylists();
    QString playlistFile() const { return QDir(m_root).filePath("Playlists/Library"); }   // one document for all libraries
    void setupRoot();
    void watchFolders();
    void foldersChanged();       // files added, changed or removed by another program
    rv::data::Playlist *findPlaylist(const QString &uuid, rv::data::Playlist *node = nullptr);
    void playlistEdited();
    std::pair<const rv::data::Playlist *, int> startedItem() const;   // index -1: none
    void followItems();          // items moved or went away: keep the selection and the live mark on theirs
    const rv::data::PlaylistItem *itemAt(int index) const;

    QString m_root, m_library;
    QFileSystemWatcher m_watcher;
    bool m_cueNext = false, m_announced = false;
    bool m_selectionMoved = false;   // the operator picked another item since the last trigger (Up/Down, click)     // a media item is selected and not shown yet: Next shows it
    QTimer m_rescan;
    QDateTime m_playlistTime;    // of the version in memory
    QVariantList m_documents;
    rv::data::PlaylistDocument m_playlists;
    QString m_playlist, m_selectedPath;
    bool m_editing = false;
    int m_selectedItem = -1, m_liveItem = -1;
    QString m_afterLive;     // the item on air was removed: what followed it
    QString m_selectedUuid, m_liveUuid, m_startedUuid;   // playlist item uuids; empty outside a playlist. m_startedUuid: also of a media item
    OnAir m_live;
    QString m_mediaSource, m_audioSource, m_stageMessage;
    bool m_mediaIsVideo = false, m_mediaLoop = false, m_outputsEnabled = true;
};
