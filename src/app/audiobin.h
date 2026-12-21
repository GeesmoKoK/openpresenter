#pragma once
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include "propresenter.pb.h"

// Audio Bin (SPEC §4.13). Audio playlists: <proRoot>/Configuration/Audio (rv.data.PlaylistDocument TYPE_AUDIO).
// Each track is a PlaylistItem cue holding one audio media action. Tunes play on the Audio layer
// (App.triggerAudio / MediaEngine), Sound Effects on a separate player (cleared by "Audio Effects").
class AudioPlaylists : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY playlistsChanged)
    Q_PROPERTY(QString currentPlaylist READ currentPlaylist WRITE setCurrentPlaylist NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY playlistsChanged)
    Q_PROPERTY(QString playingTrack READ playingTrack NOTIFY playingChanged)     // item uuid of the tune playing
    Q_PROPERTY(QString playingName READ playingName NOTIFY playingChanged)
    Q_PROPERTY(bool effectPlaying READ effectPlaying NOTIFY playingChanged)
    Q_PROPERTY(QString behavior READ behavior WRITE setBehavior NOTIFY playlistsChanged) // stop|next|loop|random|repeat
public:
    static AudioPlaylists *instance();
    static AudioPlaylists *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QVariantList playlists() const;
    QString currentPlaylist() const { return m_current; }
    void setCurrentPlaylist(const QString &uuid) { m_current = uuid.toUpper(); emit playlistsChanged(); }
    QVariantList tracks() const;
    QString playingTrack() const { return m_playingItem; }
    QString playingName() const;
    bool effectPlaying() const { return m_fx.playbackState() == QMediaPlayer::PlayingState; }
    QString behavior() const;
    void setBehavior(const QString &b);

    Q_INVOKABLE QString createPlaylist(const QString &name, bool folder = false, const QString &parent = {});
    Q_INVOKABLE void renamePlaylist(const QString &uuid, const QString &name);
    Q_INVOKABLE void deletePlaylist(const QString &uuid);
    Q_INVOKABLE void addFiles(const QVariantList &urls, int index = -1);
    Q_INVOKABLE void removeTrack(int index);
    Q_INVOKABLE void moveTrack(int from, int to);
    Q_INVOKABLE void renameTrack(int index, const QString &name);
    Q_INVOKABLE void setTrackSound(int index, bool soundEffect);
    // playback of one track: stop | loop | count (amount = times) | time (amount = seconds)
    Q_INVOKABLE void setTrackPlayback(int index, const QString &mode, double amount = 0);
    Q_INVOKABLE void play(int index);
    Q_INVOKABLE void playPlaylist(const QString &playlist, const QString &item = {});
    Q_INVOKABLE void stopEffects();
    Q_INVOKABLE void next();

    // plays the audio media action of a cue (used by the action engine too)
    void playAction(const rv::data::Action &a, const QString &playlist = {}, const QString &item = {});
    const rv::data::PlaylistDocument &document() const { return m_doc; }

signals:
    void playlistsChanged();
    void playingChanged();
    void triggered(const rv::data::Action &a);   // by the operator (timeline recording)

private:
    explicit AudioPlaylists(QObject *parent = nullptr);
    rv::data::Playlist *find(const QString &uuid, rv::data::Playlist *node = nullptr);
    rv::data::Playlist *current() { return find(m_current); }
    const rv::data::Action *audioAction(const rv::data::Cue &c) const;
    void changed();
    void onEnded();
    void applyOutput();       // Settings > Audio > Output device
    rv::data::PlaylistDocument m_doc;
    QString m_current, m_playingList, m_playingItem, m_playingFile;
    int m_loopsLeft = 0;
    double m_loopFor = 0;      // seconds
    QElapsedTimer m_since;     // since the track started (Loop for Time)
    bool m_ducked = false;     // paused by foreground media
    QMediaPlayer m_fx;
    QAudioOutput m_fxOut;
};
