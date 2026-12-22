#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <functional>
#include "propresenter.pb.h"

// Media Bin (SPEC §1.8, §4.14): <proRoot>/Configuration/Media, an rv.data.PlaylistDocument of TYPE_MEDIA.
// An item is a cue with one media action; its settings are the mediacue map (Media Inspector).
// A smart playlist follows a folder: files appear and disappear by themselves, their settings stay in the document.
class MediaPlaylists : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY changed)   // [{uuid, name, depth, folder, smart, expanded, count}]
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY changed)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)           // mediacue maps + index
    Q_PROPERTY(QVariantList effectTypes READ effectTypes CONSTANT)     // see mediaeffects.h
    Q_PROPERTY(int importing READ importing NOTIFY importingChanged)   // files still being copied
public:
    static MediaPlaylists *instance();
    static MediaPlaylists *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QVariantList playlists() const;
    QString current() const { return m_current; }
    void setCurrent(const QString &uuid);
    QVariantList items() const;
    QVariantList effectTypes() const;
    int importing() const { return m_importing; }

    // kind: playlist | folder | smart (dir = the folder it follows)
    Q_INVOKABLE QString createPlaylist(const QString &name, const QString &kind = "playlist", const QString &parent = {}, const QUrl &dir = {});
    Q_INVOKABLE void renamePlaylist(const QString &uuid, const QString &name);
    Q_INVOKABLE void deletePlaylist(const QString &uuid);
    Q_INVOKABLE void toggleExpanded(const QString &uuid);
    // Files and folders. Copied to <proRoot>/Media first when "Manage Media Automatically" is on.
    Q_INVOKABLE void addFiles(const QVariantList &urls, int index = -1, bool foreground = false);
    Q_INVOKABLE void removeItem(int index);
    Q_INVOKABLE void moveItem(int from, int to);
    Q_INVOKABLE void duplicateItem(int index);
    Q_INVOKABLE void moveToPlaylist(int index, const QString &playlist);
    Q_INVOKABLE void setItem(int index, const QString &key, const QVariant &value);   // see mediacue.h; key "file" relinks
    Q_INVOKABLE void trigger(int index);
    Q_INVOKABLE void playPlaylist(const QString &playlist, const QString &item = {});
    Q_INVOKABLE void step(int delta);                                 // Next / Previous Background
    Q_INVOKABLE void addToSlide(const QString &path, int cue, int index);     // replaces the slide's media action of that layer
    // Drops on the slide view, one undo step each. side -1 / 1: before / after the slide (cue -1: at the end), a new slide per
    // cue or file, as Foreground; side 0: the (first) file becomes the Background of the slide. slidesAdded follows for new slides.
    Q_INVOKABLE void addSlide(const QString &path, int cue, int side, int index);
    Q_INVOKABLE void dropFiles(const QString &path, int cue, int side, const QVariantList &urls);   // imported first, like addFiles
    Q_INVOKABLE static QStringList localMedia(const QVariantList &urls);   // the images and videos on this computer among them
    // the (first) media action of a slide, for the Media Inspector: {} = none
    Q_INVOKABLE QVariantMap slideMedia(const QString &path, int cue) const;
    Q_INVOKABLE void setSlideMedia(const QString &path, int cue, const QString &key, const QVariant &value);

    const rv::data::Action *action(int index) { return mediaAction(item(index)); }
    const rv::data::PlaylistDocument &document() const { return m_doc; }

signals:
    void changed();
    void importingChanged();
    void slidesAdded(const QString &path, const QVariantList &cues);
    void triggered(const rv::data::Action &a);   // by the operator, from the bin (timeline recording)

private:
    explicit MediaPlaylists(QObject *parent = nullptr);
    void load();
    void save();
    rv::data::Playlist *find(const QString &uuid, rv::data::Playlist *node = nullptr);
    rv::data::PlaylistItem *item(int index);
    static rv::data::Action *mediaAction(rv::data::PlaylistItem *it);
    static void fillItem(rv::data::PlaylistItem *it, const rv::data::Action &a);
    bool rescan(rv::data::Playlist *smart);
    void watch();
    void copyInto(const QString &dir, const QStringList &files, const std::function<void(const QStringList &)> &done);   // in the background
    static void setSlideLayer(rv::data::Cue *cue, const rv::data::Action &a);
    void placeOnSlides(const QString &path, const QString &cueUuid, int side, const QList<rv::data::Action> &media);
    void insert(const QStringList &files, const QString &playlist, int index, bool foreground);
    rv::data::PlaylistDocument m_doc;
    QString m_current, m_root;
    QFileSystemWatcher m_watcher;
    int m_importing = 0;
};
