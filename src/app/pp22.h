#pragma once
#include <QJsonObject>
#include <QObject>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>
#include "clearGroups.pb.h"
#include "groups.pb.h"
#include "labels.pb.h"
#include "macros.pb.h"
#include "messages.pb.h"
#include "presentation.pb.h"
#include "propDocument.pb.h"
#include "propresenter.pb.h"
#include "stage.pb.h"
#include "template.pb.h"
#include "timers.pb.h"

// File ▸ Import ▸ ProPresenter 22 Workspace. Since version 22 a workspace is a SQLite database of Loro documents
// (DocumentStore/workspace-v1.sqlite3) next to a Media folder. The source is only ever read: the database and its
// -wal are copied to a temporary folder and opened there. Everything but add() may run in a worker thread.
namespace pp22 {

struct Workspace { QString path, name; bool active = false, cloud = false; };
// The workspaces at a Workspaces folder, a workspace folder, its DocumentStore or its database file.
QList<Workspace> find(const QString &path, QString *error);

// The JSON of a document's root as our message. Fields we do not have are left out and noted in unknown.
bool convert(const QJsonObject &root, google::protobuf::Message &out, QSet<QString> *unknown = nullptr);
// "Library/Song" -> {"Library", "Song"}; empty if it is not plainly a path below a folder.
QStringList splitPath(const QString &corePath);
QString cleanName(const QString &name);   // a file name that every system takes

struct Documents {
    rv::data::PlaylistDocument library, media, audio;
    rv::data::ProGroupsDocument groups;
    rv::data::ProLabelsDocument labels;
    rv::data::MacrosDocument macros;
    rv::data::PropDocument props;
    rv::data::TimersDocument timers;
    rv::data::MessageDocument messages;
    rv::data::Stage::Document stage;
    rv::data::ClearGroupsDocument clearGroups;
};
struct Row { QVariant id; QString kind, path; };
struct Source {
    QTemporaryDir copy;
    QString database, folder;            // the copied file; the workspace's own folder
    QList<Row> presentations, themes;
    QStringList offline, skipped;        // not downloaded from Cloud; unreadable, with the reason
    QStringList others;                  // kinds of document that are not imported
    QHash<QString, QString> media;       // "media/assets/a.jpg" -> file, of Media and Themes
    qint64 mediaBytes = 0;
    Documents docs;
    QSet<QString> unknown;
    QVariantMap counts() const;          // what -> number, see parts()
};
QStringList parts();                     // what can be chosen: presentations, themes, playlists, media, ...

using Progress = std::function<void(double, const QString &)>;
std::shared_ptr<Source> open(const QString &workspace, QString *error, const std::atomic_bool &cancel);

struct Result {
    int presentations = 0, themes = 0, media = 0;
    QStringList skipped, missing;        // with the reason; media files that were not found
    QStringList unknown;                 // "Message.field" that were left out
    bool cancelled = false;
    Documents docs;                      // of the chosen parts, their links pointing into our workspace
    QString error;
};
// Writes presentations, themes and media into the workspace at root, never over an existing file.
Result import(const Source &s, const QString &root, const QSet<QString> &what, const std::atomic_bool &cancel, const Progress &progress = {});
// Adds playlists and settings to the open workspace, keeping what is there. GUI thread. Returns what -> number added.
QVariantMap add(const Documents &d);

} // namespace pp22

class Pp22 : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)          // built with the reader
    Q_PROPERTY(QString state READ state NOTIFY changed)         // "" | reading | ready | importing | done | failed
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantList workspaces READ workspaces NOTIFY changed)   // [{path, name, active, cloud}]
    Q_PROPERTY(QString workspace READ workspace NOTIFY changed)
    Q_PROPERTY(QVariantList found READ found NOTIFY changed)    // [{key, name, count}]
    Q_PROPERTY(QString notes READ notes NOTIFY changed)         // about what was found
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString doing READ doing NOTIFY progressChanged)
    Q_PROPERTY(QUrl defaultFolder READ defaultFolder CONSTANT)  // empty if there is none
public:
    static Pp22 *instance();
    static Pp22 *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    static bool available();
    static QUrl defaultFolder();
    QString state() const { return m_state; }
    QString error() const { return m_error; }
    QVariantList workspaces() const { return m_workspaces; }
    QString workspace() const { return m_source ? m_source->folder : QString(); }
    QVariantList found() const;
    QString notes() const;
    QString summary() const { return m_summary; }
    double progress() const { return m_progress; }
    QString doing() const { return m_doing; }

    Q_INVOKABLE void open(const QString &fileOrUrl);      // lists the workspaces there and reads the active one
    Q_INVOKABLE void choose(const QString &workspace);    // one of workspaces
    Q_INVOKABLE void start(const QStringList &what);
    // File ▸ Import ▸ ProPresenter 6 has the same window and worker, without the step of choosing. See imp::importPro6.
    Q_INVOKABLE void importPro6(const QString &fileOrUrl);
    Q_INVOKABLE void cancel() { m_cancel = true; }
    Q_INVOKABLE void close();                             // forgets the workspace and its temporary copy

signals:
    void changed();
    void progressChanged();

private:
    explicit Pp22(QObject *parent = nullptr) : QObject(parent) {}
    void run(const std::function<void()> &work);
    void read(const QString &path, bool list);
    void set(const QString &state, const QString &error = {});
    void finish(const pp22::Result &r);
    pp22::Progress reporter();   // for the worker: tells the window, not too often
    QString m_state, m_error, m_summary, m_doing;
    QVariantList m_workspaces;
    std::shared_ptr<pp22::Source> m_source;
    double m_progress = 0;
    std::atomic_bool m_cancel = false;
    bool m_close = false;   // close() was called while a worker was busy
};
