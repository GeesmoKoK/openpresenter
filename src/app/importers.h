#pragma once
#include <QColor>
#include <QObject>
#include <QUrl>
#include <QQmlEngine>
#include <QVariantList>
#include <atomic>
#include <functional>
#include "prodoc.h"
#include "playlist.pb.h"

// File compatibility (SPEC §2.2, §4.23): ProPresenter 6 XML, plain text/lyrics, PowerPoint text,
// .probundle and .proPlaylist archives; Reflow (§3.3) text <-> slides; arrangement editing (§1.4).
namespace imp {
using ColorFor = std::function<QColor(const QString &groupName)>;

bool fromPro6(const QByteArray &xml, const QString &name, rv::data::Presentation &out);
// "[Chorus]" lines start a group, blank lines split slides.
rv::data::Presentation fromText(const QString &name, const QString &text, const ColorFor &colorFor = {});
// A text file with a song. Without "[...]" lines, a line that is only "Verse 1", "Chorus:" or one of `groups` starts a group.
// A group that comes again with the same words, or without any, is there once: the song gets an arrangement with its order.
rv::data::Presentation fromSongText(const QString &name, const QString &text, const QStringList &groups, const ColorFor &colorFor = {});
QString decodeText(const QByteArray &data);   // UTF-8, UTF-16 with its mark, else Windows-1252
bool fromPptx(const QByteArray &zipData, const QString &name, rv::data::Presentation &out, const QString &mediaDir = {}, bool backgrounds = true);   // pictures are written to mediaDir (none if empty)

QString reflowText(const rv::data::Presentation &p);
// Reuses existing cues in order (keeping their formatting), clones the last one for extra
// slides, deletes leftovers and rebuilds the groups from the headers.
void applyReflow(rv::data::Presentation &p, const QString &text, const ColorFor &colorFor = {});

// Calls fn for every rv.data.URL anywhere inside msg.
void forEachUrl(google::protobuf::Message &msg, const std::function<void(rv::data::URL &)> &fn);

// A document may name any local file, and an imported one is untrusted: exports only take files with
// a media extension whose canonical path (symlinks resolved) is below one of the roots.
struct ExportOptions {
    QStringList roots;
    bool includeOutside = false; // set once the user confirmed ExportReport::outside
};
struct ExportReport { QStringList outside, rejected, missing; }; // files left out, for the UI

// .probundle: deflate zip, media flat at the root (URLs -> ROOT_CURRENT_RESOURCE), .pro last.
QByteArray exportBundle(const rv::data::Presentation &p, const QString &proName, const QStringList &mediaDirs,
                        const ExportOptions &opts, ExportReport *report = nullptr);
// Extracts media into mediaDir and repoints the URLs there.
bool importBundle(const QByteArray &zipData, const QString &mediaDir, rv::data::Presentation &out, QString *proName = nullptr);

// .proPlaylist: stored zip with "data" (rv.data.Playlist root "PLAYLIST" -> playlist), the .pro
// files at the root and media at their absolute path without the leading slash.
QByteArray exportPlaylist(const rv::data::Playlist &pl, const QStringList &libraryDirs, const QStringList &mediaDirs,
                          const ExportOptions &opts, ExportReport *report = nullptr);
// Writes presentations into libraryDir and media under mediaDir; returns the playlists found
// with document paths pointing at the written files. A song that the library has already is used as it is;
// makeRoom(name) is called before one is written.
bool importPlaylist(const QByteArray &zipData, const QString &libraryDir, const QString &mediaDir,
                    QList<rv::data::Playlist> &out, QStringList *written = nullptr,
                    const std::function<void(const QString &)> &makeRoom = {});

// ProPresenter 6: a folder with .pro6 documents and .pro6pl playlists, one playlist, or a .pro6plx archive of both and
// media. Writes the documents into libraryDir and the media that they use and that came with them into mediaDir, never over
// a file. A playlist on its own brings the documents next to it that the library does not have. For any thread.
struct Pro6Import {
    QStringList written, skipped, missing;   // documents; what was left out, with the reason; media not found
    int media = 0;                           // files copied
    bool cancelled = false;
    QString error;                           // nothing was imported
    rv::data::PlaylistDocument playlists;    // linked to the documents; for pp22::add()
};
Pro6Import importPro6(const QString &path, const QString &libraryDir, const QString &mediaDir, const std::atomic_bool &cancel,
                      const std::function<void(double, const QString &)> &progress = {});

void renew(rv::data::Playlist &pl);   // new ids for a copy of a playlist: itself, its items and what is in it
QString uniqueFile(const QString &dir, const QString &base, const QString &suffix);
}

class LibraryOps : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit LibraryOps(QObject *parent = nullptr) : QObject(parent) {}
    // import ▸ any supported file; returns the library paths created (presentations)
    Q_INVOKABLE QStringList importFiles(const QVariantList &files, bool addToPlaylist = false, bool backgrounds = true, int at = -1);   // backgrounds: of PowerPoint slides
    Q_INVOKABLE QString importText(const QString &name, const QString &text);
    // export
    Q_INVOKABLE bool exportPresentation(const QString &path, const QString &dest);
    // These two return {ok, confirm, outside, rejected, missing}. With outside == "ask", files outside
    // the library/media folders write nothing and set confirm; call again with "include" or "skip".
    Q_INVOKABLE QVariantMap exportBundle(const QString &path, const QString &dest, const QString &outside = "ask");
    Q_INVOKABLE bool exportText(const QString &path, const QString &dest);
    Q_INVOKABLE QVariantMap exportPlaylist(const QString &uuid, const QString &dest, const QString &outside = "ask");
    Q_INVOKABLE int exportLibrary(const QString &library, const QString &destDir);
    // suggested file for a Save dialog: <Documents>/<name of the presentation>.<extension>
    Q_INVOKABLE static QUrl saveUrl(const QString &path, const QString &extension);
    // File > Print: slides in play order, perPage on a sheet. print() opens the PDF in the system's viewer.
    Q_INVOKABLE bool writePdf(const QString &path, const QString &dest, int perPage);
    Q_INVOKABLE bool print(const QString &path, int perPage);
    // Running order of a playlist: items with their key and groups. {kind, name, detail} each
    Q_INVOKABLE QVariantList runningOrder(const QString &uuid);
    Q_INVOKABLE bool writeRunningOrder(const QString &uuid, const QString &dest);
    Q_INVOKABLE bool printRunningOrder(const QString &uuid);
    // Check Playlist: missing files, texts that run off the screen, fonts that are not installed (playlistcheck.cpp)
    Q_INVOKABLE QVariantMap checkPlaylist(const QString &uuid);
    // After an import (fontreplace.cpp): the families these presentations ask for that are not installed; {family: the one to use instead}
    Q_INVOKABLE QStringList missingFonts(const QStringList &paths);
    Q_INVOKABLE void replaceFonts(const QStringList &paths, const QVariantMap &with);
    // Settings > Clean Up Media: files in <root>/Media that no document of the workspace mentions. {ok, files: [{path, name, size}]}
    Q_INVOKABLE QVariantMap unusedMedia();
    Q_INVOKABLE QStringList trashMedia(const QStringList &paths);   // returns the ones that were kept
    // arrangements
    Q_INVOKABLE QVariantList arrangementGroups(const QString &path, const QString &arrangement);
    Q_INVOKABLE QString newArrangement(const QString &path, const QString &name, bool fromMaster = true);
    Q_INVOKABLE QString duplicateArrangement(const QString &path, const QString &arrangement);
    Q_INVOKABLE void renameArrangement(const QString &path, const QString &arrangement, const QString &name);
    Q_INVOKABLE void deleteArrangement(const QString &path, const QString &arrangement);
    Q_INVOKABLE void setArrangementGroups(const QString &path, const QString &arrangement, const QStringList &groups);
    // library / playlist extras
    Q_INVOKABLE QVariantMap docInfo(const QString &path);
    Q_INVOKABLE QVariantList arrangements(const QString &path);
    Q_INVOKABLE bool renameLibrary(const QString &from, const QString &to);
    Q_INVOKABLE bool deleteLibrary(const QString &name);
    Q_INVOKABLE void reveal(const QString &path);
    Q_INVOKABLE QString duplicatePlaylist(const QString &uuid);
    Q_INVOKABLE bool movePlaylist(const QString &uuid, const QString &newParent, const QString &nextTo = {}, bool after = false);   // nextTo: before or after that one, in its folder
    Q_INVOKABLE void setItemDestination(int index, bool announcements);
    Q_INVOKABLE bool saveAsPlaylistTemplate(const QString &uuid);
    Q_INVOKABLE bool deletePlaylistTemplate(const QString &templateName);   // to the trash
    Q_INVOKABLE QStringList playlistTemplates();
    Q_INVOKABLE QString newPlaylistFromTemplate(const QString &templateName);

signals:
    void importFailed(const QStringList &files);

private:
    static void makeRoom(const QString &name);
    QString finishImport(rv::data::Presentation &p, const QString &name);
};
