#include "pp22.h"
#include "appcontroller.h"
#include "audiobin.h"
#include "cleargroups.h"
#include "importers.h"
#include "keymap.h"
#include "macros.h"
#include "mediaplaylists.h"
#include "messages.h"
#include "props.h"
#include "settings.h"
#include "stage.h"
#include "timers.h"
#include <QCoreApplication>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>
#include <QUuid>
#include <google/protobuf/descriptor.h>
#include <google/protobuf/reflection.h>
#ifdef OPENPRESENTER_PP22
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include "lorojson.h"
#endif

// The differences between a ProPresenter 22 document and the old message follow the notes and the converter of
// Presenter Garage (https://github.com/eugenius1/presenter-garage, GPL-3.0), see THIRD-PARTY.md.
namespace pp22 {

using google::protobuf::Descriptor;
using google::protobuf::FieldDescriptor;
using google::protobuf::Message;
using rv::data::Playlist;

static QString tr(const char *s) { return Pp22::tr(s); }
static QString fold(const QString &s) { return s.normalized(QString::NormalizationForm_C).toLower(); }   // compares names of macOS and Windows

// ---------------------------------------------------------------- JSON -> protobuf

namespace {

constexpr int kMaxDepth = 90;   // protobuf refuses to read messages nested more than 100 deep

class Converter {
public:
    QSet<QString> unknown;

    void message(const QJsonObject &o, Message &m, int depth = 0)
    {
        const Descriptor *d = m.GetDescriptor();
        if (depth > kMaxDepth) { note(d, "(too deep)"); return; }
        for (auto it = o.begin(); it != o.end(); ++it) {
            if (it->isNull()) continue;
            // a oneof is an object under its own name: {"__tag": "color", "color": {…}}; the tag tells, should the name differ
            if (d->FindOneofByName(it.key().toStdString()) || it->toObject().contains(QStringLiteral("__tag"))) {
                const QJsonObject u = it->toObject();
                const QString tag = u["__tag"].toString();
                if (tag.isEmpty()) continue;
                bool v2;
                const auto *f = field(d, tag, &v2);
                if (!f || f->is_repeated()) note(d, it.key() + "." + tag);
                else if (const QJsonValue v = u[tag]; v.isNull() || v.isUndefined()) { if (f->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) m.GetReflection()->MutableMessage(&m, f); }
                else value(m, f, v, depth);
                continue;
            }
            bool v2 = false;
            const auto *f = field(d, it.key(), &v2);
            if (!f) { if (it.key() != u"value_array_migration_version") note(d, it.key()); continue; }
            if (!f->is_repeated()) { value(m, f, *it, depth); continue; }
            if (!it->isArray()) { note(d, it.key()); continue; }
            const QJsonArray list = it->toArray();
            if (v2 && !list.isEmpty()) m.GetReflection()->ClearField(&m, f);   // the new list replaces the old one
            for (const QJsonValue &v : list) value(m, f, v, depth);
        }
        // where a media file is was stored twice; the second copy is left
        if (auto *media = dynamic_cast<rv::data::Media *>(&m); media && !media->has_url()) {
            const auto &file = media->has_video() ? media->video().file() : media->has_image() ? media->image().file() : media->audio().file();
            if (file.has_local_url()) *media->mutable_url() = file.local_url();
        }
    }
    void note(const Descriptor *d, const QString &key) { if (unknown.size() < 1000) unknown << QString::fromStdString(d->name()) + "." + key.left(80); }

private:
    struct Entry { const FieldDescriptor *f; bool v2; };
    QHash<const Descriptor *, QHash<QString, const FieldDescriptor *>> m_index;

    // "isEnabled" and "is_enabled" are one field, and "group_identifiers_v2" is group_identifiers
    const FieldDescriptor *field(const Descriptor *d, const QString &key, bool *v2)
    {
        auto &index = m_index[d];
        auto plain = [](QString s) { return s.remove('_').toLower(); };
        if (index.isEmpty()) for (int i = 0; i < d->field_count(); ++i) index.insert(plain(QString::fromStdString(d->field(i)->name())), d->field(i));
        *v2 = false;
        if (key.endsWith("_v2"))
            if (const auto *f = index.value(plain(key.chopped(3)))) { *v2 = true; return f; }
        return index.value(plain(key));
    }

    void value(Message &m, const FieldDescriptor *f, const QJsonValue &v, int depth)
    {
        const auto *r = m.GetReflection();
        const bool many = f->is_repeated();
        // a cast from a double that does not fit is undefined
        auto whole = [&](qint64 lo, qint64 hi) { return v.isBool() ? qint64(v.toBool()) : qint64(std::clamp(v.toInteger(qint64(std::clamp(v.toDouble(), -9e15, 9e15))), lo, hi)); };
        auto text = [&](const std::string &s) { many ? r->AddString(&m, f, s) : r->SetString(&m, f, s); };
        const bool number = v.isDouble() || v.isBool();
        switch (f->cpp_type()) {
        case FieldDescriptor::CPPTYPE_MESSAGE: {
            const bool id = v.isString() && f->message_type()->full_name() == "rv.data.UUID";
            if (!id && !v.isObject()) break;
            Message *sub = many ? r->AddMessage(&m, f) : r->MutableMessage(&m, f);
            if (id) static_cast<rv::data::UUID *>(sub)->set_string(v.toString().toStdString());
            else message(v.toObject(), *sub, depth + 1);
            return;
        }
        case FieldDescriptor::CPPTYPE_ENUM: {
            int n;
            if (number) n = int(whole(INT_MIN, INT_MAX));
            else if (const auto *e = f->enum_type()->FindValueByName(v.toString().toStdString())) n = e->number();
            else break;
            many ? r->AddEnumValue(&m, f, n) : r->SetEnumValue(&m, f, n);
            return;
        }
        case FieldDescriptor::CPPTYPE_STRING:
            if (v.isString()) { text(v.toString().toStdString()); return; }
            if (f->type() == FieldDescriptor::TYPE_BYTES && v.isObject() && v.toObject().contains(QStringLiteral("$bytes"))) {
                text(QByteArray::fromBase64(v.toObject()[QStringLiteral("$bytes")].toString().toLatin1()).toStdString());
                return;
            }
            break;
#define NUMBER(TYPE, NAME, EXPR) case FieldDescriptor::CPPTYPE_##TYPE: if (!number) break; many ? r->Add##NAME(&m, f, EXPR) : r->Set##NAME(&m, f, EXPR); return;
        NUMBER(BOOL, Bool, v.isBool() ? v.toBool() : v.toDouble() != 0)
        NUMBER(DOUBLE, Double, v.isBool() ? double(v.toBool()) : v.toDouble())
        NUMBER(FLOAT, Float, float(std::clamp(v.isBool() ? double(v.toBool()) : v.toDouble(), -3e38, 3e38)))
        NUMBER(INT32, Int32, int32_t(whole(INT32_MIN, INT32_MAX)))
        NUMBER(UINT32, UInt32, uint32_t(whole(0, UINT32_MAX)))
        NUMBER(INT64, Int64, whole(INT64_MIN, INT64_MAX))
        NUMBER(UINT64, UInt64, uint64_t(whole(0, INT64_MAX)))
#undef NUMBER
        }
        note(m.GetDescriptor(), QString::fromStdString(f->name()) + " (value)");
    }
};

// A node of a LoroTree: {meta: {uuid, name, Kind: {__tag, …}}, children}, in display order.
struct Node {
    QJsonObject meta, kind;
    QString tag;
    QJsonArray children;
    explicit Node(const QJsonValue &v)
        : meta(v["meta"].toObject()), kind(meta["Kind"].toObject()), tag(kind["__tag"].toString()), children(v["children"].toArray()) { kind = kind[tag].toObject(); }
    QString uuid() const { return meta["uuid"].toString(); }
    std::string name() const { return meta["name"].toString().toStdString(); }
};

void setUuid(rv::data::UUID *u, const QString &s)
{
    if (s.isEmpty()) pro::newUuid(u);
    else u->set_string(s.toStdString());
}

// cues is a map by uuid; order and groups are in a tree
void presentation(QJsonObject root, rv::data::Presentation &out, Converter &c)
{
    const QJsonValue cues = root["cues"], tree = root["cue_group_placements"];
    root.remove("cue_group_placements");
    if (cues.isObject()) root.remove("cues");
    c.message(root, out);
    if (!cues.isObject()) return;
    QHash<QString, QPair<QString, QJsonObject>> left;
    QStringList order;
    const QJsonObject map = cues.toObject();
    for (auto it = map.begin(); it != map.end(); ++it) { left.insert(it.key().toLower(), {it.key(), it->toObject()}); order << it.key().toLower(); }
    auto take = [&](const QString &key) {
        if (!left.contains(key)) return;
        const auto [id, o] = left.take(key);
        auto *cue = out.add_cues();
        c.message(o, *cue, 1);
        if (cue->uuid().string().empty()) setUuid(cue->mutable_uuid(), id);
        // a slide's label: ProPresenter 7 writes it here and on the slide's action, where we read it
        for (auto &a : *cue->mutable_actions()) if (a.has_slide() && a.label().text().empty() && !cue->name().empty()) a.mutable_label()->set_text(cue->name());
    };
    out.clear_cue_groups();
    for (const QJsonValue &v : tree.toArray()) {
        const Node n(v);
        if (n.tag != u"group") { c.note(out.GetDescriptor(), "cue_group_placements." + n.tag); continue; }
        auto *g = out.add_cue_groups();
        c.message(n.kind, *g->mutable_group(), 1);
        setUuid(g->mutable_group()->mutable_uuid(), n.uuid());
        if (g->group().name().empty()) g->mutable_group()->set_name(n.name());
        for (const QJsonValue &w : n.children) {
            const Node cue(w);
            if (cue.tag != u"cue" || cue.uuid().isEmpty()) { c.note(out.GetDescriptor(), "cue_group_placements.group." + cue.tag); continue; }
            g->add_cue_identifiers()->set_string(cue.uuid().toStdString());
            take(cue.uuid().toLower());
        }
    }
    for (const QString &key : std::as_const(order)) take(key);   // slides in no group are kept, at the end
}

void playlist(const Node &n, Playlist &out, Converter &c, int depth = 0)
{
    c.message(n.kind, out);
    setUuid(out.mutable_uuid(), n.uuid());
    out.set_name(n.name());
    const bool folder = n.tag == u"group";
    out.set_type(folder ? Playlist::TYPE_GROUP : out.has_smart_directory() ? Playlist::TYPE_SMART : Playlist::TYPE_PLAYLIST);
    if (folder) out.mutable_playlists(); else out.mutable_items();
    if (depth > kMaxDepth / 3) { c.note(out.GetDescriptor(), "(too deep)"); return; }   // two messages per folder
    for (const QJsonValue &v : n.children) {
        const Node child(v);
        if (folder && (child.tag == u"group" || child.tag == u"playlist")) playlist(child, *out.mutable_playlists()->add_playlists(), c, depth + 1);
        else if (!folder && child.tag == u"item") {
            auto *it = out.mutable_items()->add_items();
            c.message(child.kind, *it, 1);
            setUuid(it->mutable_uuid(), child.uuid());
            it->set_name(child.name());
        } else c.note(out.GetDescriptor(), n.tag + "." + child.tag);
    }
}

void playlists(QJsonObject root, rv::data::PlaylistDocument &out, Converter &c)
{
    const QJsonArray nodes = root["playlists"].toArray();
    root.remove("playlists");
    root.remove("live_video_playlist_nodes");   // inputs of that computer
    c.message(root, out);
    auto *top = out.mutable_root_node();
    // the one top node is the old root
    if (nodes.size() == 1 && Node(nodes[0]).tag == u"group") playlist(Node(nodes[0]), *top, c);
    else for (const QJsonValue &v : nodes)
        if (const Node n(v); n.tag == u"group" || n.tag == u"playlist") playlist(n, *top->mutable_playlists()->add_playlists(), c);
    top->set_type(Playlist::TYPE_ROOT);
}

// macros and props sit inside their collection; ours are in one list, and the collection names them
template <class Coll, class Item> void hoist(google::protobuf::RepeatedPtrField<Coll> *colls, google::protobuf::RepeatedPtrField<Item> *(Coll::*inner)(),
                                             google::protobuf::RepeatedPtrField<Item> *all, const std::function<rv::data::UUID *(Coll &)> &addRef, const std::function<QSet<QString>(const Coll &)> &refs)
{
    QSet<QString> known;
    for (const auto &x : *all) known << pro::uuid(x.uuid());
    for (auto &c : *colls) {
        const QSet<QString> named = refs(c);
        for (const auto &x : *(c.*inner)()) {
            if (!named.contains(pro::uuid(x.uuid()))) *addRef(c) = x.uuid();
            if (!known.contains(pro::uuid(x.uuid()))) { *all->Add() = x; known << pro::uuid(x.uuid()); }
        }
        (c.*inner)()->Clear();
    }
}

} // namespace

bool convert(const QJsonObject &root, Message &out, QSet<QString> *unknown)
{
    Converter c;
    out.Clear();
    if (auto *p = dynamic_cast<rv::data::Presentation *>(&out)) presentation(root, *p, c);
    else if (auto *l = dynamic_cast<rv::data::PlaylistDocument *>(&out)) playlists(root, *l, c);
    else c.message(root, out);
    if (auto *m = dynamic_cast<rv::data::MacrosDocument *>(&out)) {
        using Coll = rv::data::MacrosDocument::MacroCollection;
        hoist<Coll, rv::data::MacrosDocument::Macro>(m->mutable_macro_collections(), &Coll::mutable_macros, m->mutable_macros(),
            [](Coll &k) { return k.add_items()->mutable_macro_id(); }, [](const Coll &k) { QSet<QString> s; for (const auto &i : k.items()) s << pro::uuid(i.macro_id()); return s; });
    } else if (auto *p = dynamic_cast<rv::data::PropDocument *>(&out)) {
        using Coll = rv::data::PropDocument::PropCollection;
        hoist<Coll, rv::data::Cue>(p->mutable_prop_collections(), &Coll::mutable_cues, p->mutable_cues(),
            [](Coll &k) { return k.add_items()->mutable_prop_cue_uuid(); }, [](const Coll &k) { QSet<QString> s; for (const auto &i : k.items()) s << pro::uuid(i.prop_cue_uuid()); return s; });
    }
    if (unknown) *unknown |= c.unknown;
    return true;
}

// ---------------------------------------------------------------- names

QStringList splitPath(const QString &corePath)
{
    if (corePath.size() > 2000 || corePath.contains('\\') || corePath.contains(QChar(0))) return {};
    const QStringList parts = corePath.split('/');
    for (const QString &p : parts) if (p.trimmed().isEmpty() || p == u"." || p == u"..") return {};
    return parts;
}

QString cleanName(const QString &name)
{
    QString s;
    for (const QChar c : name.normalized(QString::NormalizationForm_C)) s += c.category() == QChar::Other_Control ? QChar(' ') : QStringLiteral("/\\:*?\"<>|").contains(c) ? QChar('-') : c;
    while (s.toUtf8().size() > 180) s.chop(s.back().isLowSurrogate() ? 2 : 1);   // room for a number and an extension
    s = s.trimmed();
    while (s.startsWith('.')) s.remove(0, 1);              // hidden
    while (s.endsWith('.') || s.endsWith(' ')) s.chop(1);  // Windows drops them
    s = s.trimmed();
    static const QRegularExpression device("^(con|prn|aux|nul|com\\d|lpt\\d)(\\..*)?$", QRegularExpression::CaseInsensitiveOption);
    if (device.match(s).hasMatch()) s.prepend('_');
    return s.isEmpty() ? QStringLiteral("Untitled") : s;
}

QStringList parts()
{
    return {"presentations", "themes", "playlists", "mediaPlaylists", "audioPlaylists", "media", "groups", "labels", "macros", "props", "timers", "messages", "stage", "clearGroups"};
}

static int countPlaylists(const Playlist &n)
{
    int k = 0;
    for (const auto &c : n.playlists().playlists()) k += c.type() == Playlist::TYPE_GROUP ? countPlaylists(c) : 1;
    return k;
}

QVariantMap Source::counts() const
{
    return {{"presentations", presentations.size()}, {"themes", themes.size()}, {"playlists", countPlaylists(docs.library.root_node())}, {"mediaPlaylists", countPlaylists(docs.media.root_node())},
            {"audioPlaylists", countPlaylists(docs.audio.root_node())}, {"media", media.size()}, {"groups", docs.groups.groups_size()}, {"labels", docs.labels.labels_size()},
            {"macros", docs.macros.macros_size()}, {"props", docs.props.cues_size()}, {"timers", docs.timers.timers_size()}, {"messages", docs.messages.messages_size()},
            {"stage", docs.stage.layouts_size()}, {"clearGroups", docs.clearGroups.groups_size()}};
}

// ---------------------------------------------------------------- reading

#ifdef OPENPRESENTER_PP22

static const QString kStore = QStringLiteral("DocumentStore/workspace-v1.sqlite3"), kRegistry = QStringLiteral("registry-v1.sqlite3");
constexpr qint64 kMaxSnapshot = qint64(128) << 20, kMaxJson = qint64(512) << 20;

// Opened on a private copy only: SQLite may write next to the file even when it just reads.
class Db {
public:
    explicit Db(const QString &file) : m_name(QUuid::createUuid().toString())
    {
        m_db = QSqlDatabase::addDatabase("QSQLITE", m_name);
        m_db.setDatabaseName(file);
        m_db.open();
        QSqlQuery(m_db).exec("PRAGMA trusted_schema=OFF");
    }
    ~Db() { m_db.close(); m_db = {}; QSqlDatabase::removeDatabase(m_name); }
    Db(const Db &) = delete;
    Db &operator=(const Db &) = delete;
    // calls row for each result; false if the query failed
    bool query(const QString &sql, const QVariantList &args, const std::function<void(const QSqlQuery &)> &row, QString *error = nullptr)
    {
        QSqlQuery q(m_db);
        q.setForwardOnly(true);
        bool ok = q.prepare(sql);
        for (const QVariant &a : args) q.addBindValue(a);
        ok = ok && q.exec();
        while (ok && q.next()) row(q);
        ok = ok && !q.lastError().isValid();
        if (!ok && error) *error = q.lastError().isValid() ? q.lastError().databaseText() : m_db.lastError().databaseText();
        return ok;
    }
private:
    QString m_name;
    QSqlDatabase m_db;
};

// The database and what is still in its -wal. ProPresenter may be running: both must be of one moment.
static QString copyDatabase(const QString &file, const QTemporaryDir &dir, QString *error)
{
    const QString to = dir.filePath(QFileInfo(file).fileName()), wal = file + "-wal";
    auto stamp = [&] { QString s; for (const QString &f : {file, wal}) { const QFileInfo i(f); s += QString("%1:%2;").arg(i.exists() ? i.size() : -1).arg(i.lastModified().toMSecsSinceEpoch()); } return s; };
    QFile head(file);
    if (!dir.isValid() || !head.open(QIODevice::ReadOnly)) { *error = tr("%1 cannot be read.").arg(file); return {}; }
    if (head.read(16) != QByteArray("SQLite format 3\0", 16)) { *error = tr("%1 is not a ProPresenter 22 database.").arg(file); return {}; }
    if (QStorageInfo(dir.path()).bytesAvailable() < QFileInfo(file).size() + QFileInfo(wal).size() + (1 << 20)) { *error = tr("There is not enough space for a temporary copy of the database."); return {}; }
    for (int i = 0; i < 5; ++i) {
        if (i) QThread::msleep(200);
        for (const char *s : {"", "-wal", "-shm"}) QFile::remove(to + s);   // our own copy of the last round
        const QString before = stamp();
        if (!QFile::copy(file, to) || (QFileInfo::exists(wal) && !QFile::copy(wal, to + "-wal")) || stamp() != before) continue;
        for (const char *s : {"", "-wal"}) QFile::setPermissions(to + s, QFile::ReadOwner | QFile::WriteOwner);
        return to;
    }
    *error = tr("The database is changing. Close ProPresenter and try again.");
    return {};
}

QList<Workspace> find(const QString &path, QString *error)
{
    QFileInfo fi(path);
    QString dir = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    if (path.startsWith("//") || path.startsWith("\\\\") || !fi.exists()) { *error = tr("%1 was not found.").arg(path); return {}; }
    if (!fi.isDir() && fi.fileName() != QFileInfo(kStore).fileName() && fi.fileName() != kRegistry) { *error = tr("%1 is not a ProPresenter 22 workspace.").arg(path); return {}; }
    if (QFileInfo(dir).fileName() == "DocumentStore") dir = QFileInfo(dir).absolutePath();
    auto isWorkspace = [](const QString &d) { return QFileInfo(QDir(d).filePath(kStore)).isFile(); };
    const bool one = isWorkspace(dir);
    const QDir all(one ? QFileInfo(dir).absolutePath() : dir);

    QList<Workspace> out;
    if (QFileInfo(all.filePath(kRegistry)).isFile()) {
        QTemporaryDir tmp;
        QString why;
        if (const QString copy = copyDatabase(all.filePath(kRegistry), tmp, &why); !copy.isEmpty()) {
            Db db(copy);
            QString active;
            db.query("SELECT value FROM meta WHERE key = 'active_local_uuid'", {}, [&](const QSqlQuery &q) { active = q.value(0).toString(); });
            db.query("SELECT local_uuid, root_path, display_name, cloud_uuid FROM workspaces LIMIT 1000", {}, [&](const QSqlQuery &q) {
                const QUuid id = QUuid::fromString(q.value(0).toString());
                if (id.isNull()) return;
                // the folder beside the registry first: the whole tree may have been copied from another computer
                QString at = all.filePath(q.value(0).toString()), root = QDir::fromNativeSeparators(q.value(1).toString());
                if (!isWorkspace(at)) at = root;
                if (at.startsWith("//") || !QDir::isAbsolutePath(at) || !isWorkspace(at)) return;
                out << Workspace{QFileInfo(at).canonicalFilePath(), q.value(2).toString(), QUuid::fromString(active) == id, !q.value(3).toString().isEmpty()};
            });
        }
    }
    if (one) {
        Workspace w{QFileInfo(dir).canonicalFilePath(), QFileInfo(dir).fileName(), true, false};
        for (const auto &x : std::as_const(out)) if (QFileInfo(x.path) == QFileInfo(dir)) w = x;
        w.active = true;
        return {w};
    }
    for (const QFileInfo &d : all.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))   // no registry, or it lacks some
        if (isWorkspace(d.absoluteFilePath()) && std::none_of(out.cbegin(), out.cend(), [&](const Workspace &w) { return QFileInfo(w.path) == d; }))
            out << Workspace{d.canonicalFilePath(), d.fileName(), false, false};
    if (out.isEmpty()) *error = tr("There is no ProPresenter 22 workspace in %1.").arg(path);
    return out;
}

static QString readSnapshot(Db &db, const QVariant &id, int scope, Message &out, QSet<QString> *unknown)
{
    QString error;
    QByteArray data;
    qint64 size = -1;
    if (!db.query("SELECT length(snapshot) FROM workspace_streams WHERE document_id = ? AND scope = ?", {id, scope}, [&](const QSqlQuery &q) { size = q.value(0).toLongLong(); }, &error)) return error;
    if (size > kMaxSnapshot) return tr("too large");
    if (!db.query("SELECT snapshot FROM workspace_streams WHERE document_id = ? AND scope = ?", {id, scope}, [&](const QSqlQuery &q) { data = q.value(0).toByteArray(); }, &error)) return error;
    uint8_t *json = nullptr;
    size_t length = 0;
    const int code = lorojson_read(reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()), size_t(kMaxJson), &json, &length);
    if (code) return code == LOROJSON_TOO_LARGE ? tr("too large") : tr("the document is damaged");
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromRawData(reinterpret_cast<const char *>(json), qsizetype(length)), &parse);
    lorojson_free(json, length);
    if (parse.error || !doc.object()["root"].isObject()) return tr("the document is damaged");
    convert(doc.object()["root"].toObject(), out, unknown);
    return {};
}

std::shared_ptr<Source> open(const QString &workspace, QString *error, const std::atomic_bool &cancel)
{
    auto s = std::make_shared<Source>();
    s->folder = QFileInfo(workspace).canonicalFilePath();
    s->database = copyDatabase(QDir(s->folder).filePath(kStore), s->copy, error);
    if (s->database.isEmpty()) return {};
    Db db(s->database);

    const QHash<QString, Message *> single{{"PlaylistLibrary", &s->docs.library}, {"PlaylistMedia", &s->docs.media}, {"PlaylistAudio", &s->docs.audio}, {"Groups", &s->docs.groups},
        {"Labels", &s->docs.labels}, {"Macros", &s->docs.macros}, {"Props", &s->docs.props}, {"Timers", &s->docs.timers}, {"Messages", &s->docs.messages}, {"Stage", &s->docs.stage},
        {"ClearGroups", &s->docs.clearGroups}};
    QList<Row> fixed, local;
    QString why;
    const bool ok = db.query("SELECT document_id, scope, kind, core_path, availability, snapshot IS NULL FROM workspace_streams ORDER BY core_path LIMIT 200000", {}, [&](const QSqlQuery &q) {
        const Row r{q.value(0), q.value(2).toString(), q.value(3).toString()};
        const bool doc = r.kind == u"Presentation" || r.kind == u"Theme";
        if (q.value(1).toInt() == 1) { if (r.kind == u"Timers" || r.kind == u"Messages") local << r; return; }
        if (!doc && !single.contains(r.kind)) { if (r.kind != u"LibraryData" && !s->others.contains(r.kind)) s->others << r.kind.left(60); return; }
        if (q.value(4).toInt() != 0 || q.value(5).toBool()) { s->offline << (doc ? r.path : r.kind).left(300); return; }
        if (doc && splitPath(r.path).isEmpty()) { s->skipped << tr("%1: its name is not a valid path").arg(r.path.left(300)); return; }
        (r.kind == u"Presentation" ? s->presentations : r.kind == u"Theme" ? s->themes : fixed) << r;
    }, &why);
    if (!ok) { *error = tr("The database cannot be read: %1").arg(why); return {}; }

    for (const Row &r : std::as_const(fixed)) {
        if (cancel) return {};
        if (const QString e = readSnapshot(db, r.id, 0, *single[r.kind], &s->unknown); !e.isEmpty()) { single[r.kind]->Clear(); s->skipped << r.kind + ": " + e; }
    }
    // values that are kept per computer fill what the shared document lacks
    for (const Row &r : std::as_const(local)) {
        if (r.kind == u"Timers") {
            rv::data::TimersLocalDocument d;
            readSnapshot(db, r.id, 1, d, nullptr);
            for (auto &t : *s->docs.timers.mutable_timers())
                for (const auto &l : d.timers()) if (!t.has_configuration() && pro::uuid(l.uuid()) == pro::uuid(t.uuid())) *t.mutable_configuration() = l.configuration();
        } else {
            rv::data::MessageLocalDocument d;
            readSnapshot(db, r.id, 1, d, nullptr);
            for (auto &m : *s->docs.messages.mutable_messages())
                for (const auto &l : d.messages()) if (!m.token_values_size() && pro::uuid(l.uuid()) == pro::uuid(m.uuid())) *m.mutable_token_values() = l.token_values();
        }
    }

    for (const char *sub : {"Media", "Themes"}) {
        const QString base = QDir(s->folder).filePath(sub);
        if (QFileInfo(base).canonicalFilePath() != base) continue;   // missing, or a link to somewhere else
        for (QDirIterator it(base, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext() && s->media.size() < 1000000;) {
            if (cancel) return {};
            const QString f = it.next();
            if (!AppController::isMediaFile(f)) continue;
            s->media.insert(fold(f.mid(s->folder.size() + 1)), f);
            s->mediaBytes += it.fileInfo().size();
        }
    }
    return s;
}

// ---------------------------------------------------------------- importing

static bool copyFile(const QString &from, const QString &to, const std::atomic_bool &cancel, const std::function<void(qint64)> &copied)
{
    QFile in(from);
    QSaveFile out(to);   // nobody sees half a video
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return false;
    while (!in.atEnd()) {
        const QByteArray b = in.read(1 << 20);
        if (cancel || b.isEmpty() || out.write(b) != b.size()) { out.cancelWriting(); return false; }
        copied(b.size());
    }
    return out.commit();
}

template <class Doc> static bool writeDoc(const QString &path, const Doc &doc)
{
    const std::string bytes = doc.SerializeAsString();
    Doc check;   // what we could not read back is not worth writing
    if (!check.ParseFromString(bytes)) return false;
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes.data(), qint64(bytes.size())) == qint64(bytes.size()) && f.commit();
}

namespace {
// Points the links of a document at the files of our workspace.
struct Links {
    const Source &s;
    QDir root;
    QHash<QString, QString> placed, byName, docs;   // media file -> its copy; name -> file ("" if several); "library/song" -> .pro
    QStringList missing;

    Links(const Source &src, const QString &to) : s(src), root(to)
    {
        for (const QString &f : src.media) { auto &x = byName[fold(QFileInfo(f).fileName())]; x = x.isNull() ? f : QStringLiteral(""); }
    }
    static QStringList names(const rv::data::URL &u)
    {
        QStringList out;
        const QString abs = QString::fromStdString(u.absolute_string());
        for (QString p : {QString::fromStdString(u.local().path()), QString::fromStdString(u.external().path()), abs.startsWith("file:") ? QUrl(abs).toLocalFile() : abs, QString::fromStdString(u.relative_path())})
            if (!p.isEmpty()) out << p.replace('\\', '/');
        return out;
    }
    // what follows folder/ in the path, for each place where it could start
    static QStringList below(const QString &path, const QString &folder)
    {
        QStringList out;
        const QString p = path.startsWith('/') ? path : '/' + path;
        for (qsizetype i = p.indexOf('/' + folder + '/'); i >= 0; i = p.indexOf('/' + folder + '/', i + 1)) out << p.mid(i + 1);
        return out;
    }
    QString mediaFile(const rv::data::URL &u) const
    {
        const QStringList paths = names(u);
        for (const QString &p : paths)
            for (const char *f : {"Media", "Themes"})
                for (const QString &rel : below(p, f)) if (const QString hit = s.media.value(fold(rel)); !hit.isEmpty()) return hit;
        for (const QString &p : paths) if (const QString hit = byName.value(fold(QFileInfo(p).fileName())); !hit.isEmpty()) return hit;
        return {};
    }
    void media(Message &m)
    {
        imp::forEachUrl(m, [&](rv::data::URL &u) {
            const QStringList paths = names(u);
            if (paths.isEmpty() || !AppController::isMediaFile(paths.first())) return;
            if (const QString f = mediaFile(u); !f.isEmpty()) pro::setFileUrl(&u, placed.value(f, f));
            else if (const QString n = QFileInfo(paths.first()).fileName(); !missing.contains(n) && pro::resolveUrl(u).isEmpty()) missing << n;
        });
    }
    // a playlist names a presentation by its path, "Libraries/<library>/<name>.pro"
    void document(rv::data::URL &u) const
    {
        for (const QString &p : names(u))
            for (QString rel : below(p, "Libraries")) {
                rel.remove(0, 10);
                if (rel.endsWith(".pro", Qt::CaseInsensitive)) rel.chop(4);
                const QStringList at = splitPath(rel);
                if (at.isEmpty()) continue;
                pro::setFileUrl(&u, docs.value(fold(rel), target(at) + ".pro"));
                return;
            }
    }
    QString target(const QStringList &at) const { return root.filePath("Libraries/" + (at.size() > 1 ? cleanName(at.first()) : QStringLiteral("Default")) + "/" + cleanName(at.last())); }
    void smart(rv::data::URL &u, bool copied) const
    {
        for (const QString &p : names(u))
            for (const QString &rel : below(p + '/', "Media")) {
                const QString dir = QFileInfo(QDir(s.folder).filePath(rel)).canonicalFilePath();
                if (!QFileInfo(dir).isDir() || (dir + '/').indexOf(s.folder + "/Media/") != 0) continue;
                const QString to = root.filePath(dir.mid(s.folder.size() + 1));
                if (copied) QDir().mkpath(to);
                pro::setFileUrl(&u, copied ? to : dir);
                return;
            }
    }
    void playlists(Playlist &n, bool copied)
    {
        if (n.has_smart_directory()) smart(*n.mutable_smart_directory()->mutable_smart_directory(), copied);
        if (n.has_items())
            for (auto &it : *n.mutable_items()->mutable_items()) {
                media(it);
                auto *i = &it;
                if (it.has_placeholder() && it.placeholder().has_linked_data()) i = it.mutable_placeholder()->mutable_linked_data();
                if (it.has_planning_center() && it.planning_center().has_linked_data()) i = it.mutable_planning_center()->mutable_linked_data();
                if (i->has_presentation()) document(*i->mutable_presentation()->mutable_document_path());
            }
        if (n.has_playlists()) for (auto &c : *n.mutable_playlists()->mutable_playlists()) playlists(c, copied);
    }
};
} // namespace

Result import(const Source &s, const QString &to, const QSet<QString> &what, const std::atomic_bool &cancel, const Progress &progress)
{
    Result r;
    QDir().mkpath(to);
    const QString root = QFileInfo(to).canonicalFilePath();
    if (root.isEmpty()) { r.error = tr("Cannot write to %1.").arg(to); return r; }
    if ((root + '/').startsWith(s.folder + '/') || root == QFileInfo(s.folder).absolutePath()) { r.error = tr("OpenPresenter's own workspace is inside the ProPresenter folder. Choose another one in Settings ▸ Library & Media first."); return r; }
    Links links(s, root);
    const bool withMedia = what.contains("media");
    r.skipped = s.skipped;
    QSet<QString> unknown = s.unknown;

    constexpr double kPerDoc = 2e6;   // a document takes about as long as this many bytes of a copy
    double done = 0, total = 1;
    if (withMedia) total += double(s.mediaBytes);
    if (what.contains("themes")) total += kPerDoc * double(s.themes.size());
    if (what.contains("presentations")) total += kPerDoc * double(s.presentations.size());
    auto tell = [&](const QString &text) { if (progress) progress(std::min(1.0, done / total), text); };

    if (withMedia) {
        const QStringList files = s.media.values();
        QHash<QString, QString> planned;
        qint64 need = 0;
        for (const QString &f : files) {
            const QString rel = f.mid(s.folder.size() + 1), at = root + '/' + (rel.startsWith("Media/") ? rel : "Media/" + rel);
            planned.insert(f, at);
            if (QFileInfo(at).size() != QFileInfo(f).size()) need += QFileInfo(f).size();
        }
        if (const qint64 left = QStorageInfo(root).bytesAvailable(); left >= 0 && left < need + (20 << 20)) {
            r.error = tr("The media need %1, and there is only %2 of free space.").arg(QLocale().formattedDataSize(need), QLocale().formattedDataSize(left));
            return r;
        }
        for (const QString &f : files) {
            if (cancel) break;
            QString at = planned[f];
            const QFileInfo fi(at);
            tell(tr("Copying %1").arg(fi.fileName()));
            const double before = done;
            bool ok = QDir().mkpath(fi.path());
            for (int n = 2; ok && QFileInfo::exists(at) && !sameContent(f, at); ++n) at = fi.dir().filePath(QStringLiteral("%1 %2.%3").arg(fi.completeBaseName()).arg(n).arg(fi.suffix()));
            if (ok && !QFileInfo::exists(at)) {
                ok = copyFile(f, at, cancel, [&](qint64 n) { done += double(n); tell(tr("Copying %1").arg(fi.fileName())); });
                r.media += ok;
            }
            if (ok) links.placed.insert(f, at);
            else if (!cancel) r.skipped << tr("%1: could not be copied").arg(f.mid(s.folder.size() + 1));
            done = before + double(QFileInfo(f).size());
        }
    }

    Db db(s.database);
    auto each = [&](const char *part, const QList<Row> &rows, const std::function<QString(const Row &, const QStringList &)> &write) {
        if (!what.contains(part)) return;
        for (const Row &row : rows) {
            if (cancel) return;
            tell(tr("Reading %1").arg(row.path));
            if (const QString e = write(row, splitPath(row.path)); !e.isEmpty()) r.skipped << row.path + ": " + e;
            done += kPerDoc;
        }
    };
    each("themes", s.themes, [&](const Row &row, QStringList at) {
        rv::data::Template::Document doc;
        if (const QString e = readSnapshot(db, row.id, 0, doc, &unknown); !e.isEmpty()) return e;
        links.media(doc);
        if (at.size() > 1 && at.last() == u"Theme") at.removeLast();   // "<name>/Theme"
        const QDir themes(root + "/Themes");
        QString dir = themes.filePath(cleanName(at.last()));
        for (int i = 2; QFileInfo::exists(dir); ++i) dir = themes.filePath(cleanName(at.last()) + ' ' + QString::number(i));
        if (!QDir().mkpath(dir) || !writeDoc(dir + "/Theme", doc)) return tr("could not be written");
        ++r.themes;
        return QString();
    });
    each("presentations", s.presentations, [&](const Row &row, const QStringList &at) {
        rv::data::Presentation doc;
        if (const QString e = readSnapshot(db, row.id, 0, doc, &unknown); !e.isEmpty()) return e;
        links.media(doc);
        const QFileInfo file(links.target(at));
        if (!QDir().mkpath(file.path())) return tr("could not be written");
        const QString path = imp::uniqueFile(file.path(), file.fileName(), "pro");
        doc.set_name(QFileInfo(path).completeBaseName().toStdString());
        if (!writeDoc(path, doc)) return tr("could not be written");
        links.docs.insert(fold(row.path), path);
        ++r.presentations;
        return QString();
    });

    r.cancelled = cancel;
    if (!cancel) {
        auto take = [&](const char *part, auto Documents::*doc) { if (what.contains(part)) { r.docs.*doc = s.docs.*doc; links.media(r.docs.*doc); } };
        auto lists = [&](const char *part, rv::data::PlaylistDocument Documents::*doc) {
            if (!what.contains(part)) return;
            r.docs.*doc = s.docs.*doc;
            links.playlists(*(r.docs.*doc).mutable_root_node(), withMedia);
        };
        lists("playlists", &Documents::library);
        lists("mediaPlaylists", &Documents::media);
        lists("audioPlaylists", &Documents::audio);
        take("groups", &Documents::groups);
        take("labels", &Documents::labels);
        take("macros", &Documents::macros);
        take("props", &Documents::props);
        take("timers", &Documents::timers);
        take("messages", &Documents::messages);
        take("stage", &Documents::stage);
        take("clearGroups", &Documents::clearGroups);
    }
    r.missing = links.missing;
    r.unknown = unknown.values();
    r.unknown.sort();
    if (!cancel) done = total;
    tell({});
    return r;
}

#else

QList<Workspace> find(const QString &, QString *error) { *error = tr("This build cannot read ProPresenter 22 workspaces."); return {}; }
std::shared_ptr<Source> open(const QString &, QString *error, const std::atomic_bool &) { find({}, error); return {}; }
Result import(const Source &, const QString &, const QSet<QString> &, const std::atomic_bool &, const Progress &) { Result r; find({}, &r.error); return r; }

#endif

// ---------------------------------------------------------------- merging into the open workspace

// adds what has an id that is not there yet
template <class T> static int merge(google::protobuf::RepeatedPtrField<T> *to, const google::protobuf::RepeatedPtrField<T> &from)
{
    QSet<QString> have;
    for (const T &x : *to) have << pro::uuid(x.uuid());
    int n = 0;
    for (const T &x : from) {
        const QString id = pro::uuid(x.uuid());
        if (!id.isEmpty() && have.contains(id)) continue;
        T *y = to->Add();
        *y = x;
        if (id.isEmpty()) pro::newUuid(y->mutable_uuid());
        have << pro::uuid(y->uuid());
        ++n;
    }
    return n;
}

static void ids(const Playlist &p, QSet<QString> &out)
{
    out << pro::uuid(p.uuid());
    for (const auto &it : p.items().items()) out << pro::uuid(it.uuid());
    for (const auto &c : p.playlists().playlists()) ids(c, out);
}

static int addPlaylists(rv::data::PlaylistDocument &to, const rv::data::PlaylistDocument &from)
{
    for (const auto &p : from.root_node().playlists().playlists()) {
        QSet<QString> have{QString()}, own;
        ids(to.root_node(), have);
        ids(p, own);
        auto *n = to.mutable_root_node()->mutable_playlists()->add_playlists();
        *n = p;
        if (have.intersects(own)) imp::renew(*n);   // imported before
    }
    return countPlaylists(from.root_node());
}

QVariantMap add(const Documents &d)
{
    QVariantMap n;
    if (d.library.root_node().playlists().playlists_size()) {
        n["playlists"] = addPlaylists(AppController::instance()->playlistDocument(), d.library);
        AppController::instance()->commitPlaylists();
    }
    auto store = [&](const char *key, auto *to, int added) { if (added) { n[key] = added; to->commitDocument(); } };
    store("mediaPlaylists", MediaPlaylists::instance(), addPlaylists(MediaPlaylists::instance()->document(), d.media));
    store("audioPlaylists", AudioPlaylists::instance(), addPlaylists(AudioPlaylists::instance()->document(), d.audio));

    // groups and labels are looked up by name, so a second one with the same name would never be used
    auto named = [&](const char *key, QVariantList list, const QVariantList &more, bool builtIn) {
        int added = 0;
        for (const QVariant &v : more) {
            const QString name = v.toMap()["name"].toString(), id = v.toMap()["uuid"].toString();
            auto at = std::find_if(list.begin(), list.end(), [&](const QVariant &x) {
                const QVariantMap m = x.toMap();
                return m["name"].toString().compare(name, Qt::CaseInsensitive) == 0 || (!id.isEmpty() && m["uuid"].toString().compare(id, Qt::CaseInsensitive) == 0); });
            if (at == list.end()) list << v;
            else if (builtIn && at->toMap()["uuid"].toString().isEmpty()) *at = v;   // a default that the user never saved
            else continue;
            ++added;
        }
        if (added) n[key] = added;
        return list;
    };
    if (d.groups.groups_size()) {
        QVariantList more;
        for (const auto &g : d.groups.groups()) more << QVariantMap{{"uuid", pro::uuid(g.uuid())}, {"name", QString::fromStdString(g.name())}, {"color", pro::color(g.color(), true)}, {"hotKey", hotkey::name(g.hotkey().code())}};
        const QVariantList all = named("groups", Prefs::instance()->groups(), more, true);
        if (n.contains("groups")) Prefs::instance()->setGroups(all);
    }
    if (d.labels.labels_size()) {
        QVariantList more;
        for (const auto &l : d.labels.labels()) more << QVariantMap{{"name", QString::fromStdString(l.text())}, {"color", pro::color(l.color(), true)}};
        const QVariantList all = named("labels", Prefs::instance()->labels(), more, false);
        if (n.contains("labels")) Prefs::instance()->setLabels(all);
    }
    auto &macros = Macros::instance()->document();
    int added = merge(macros.mutable_macros(), d.macros.macros());
    added += merge(macros.mutable_macro_collections(), d.macros.macro_collections()) && !added;
    store("macros", Macros::instance(), added);
    auto &props = Props::instance()->document();
    added = merge(props.mutable_cues(), d.props.cues());
    added += merge(props.mutable_prop_collections(), d.props.prop_collections()) && !added;
    store("props", Props::instance(), added);
    store("timers", Timers::instance(), merge(Timers::instance()->document().mutable_timers(), d.timers.timers()));
    store("messages", Messages::instance(), merge(Messages::instance()->document().mutable_messages(), d.messages.messages()));
    store("stage", StageLayouts::instance(), merge(StageLayouts::instance()->document().mutable_layouts(), d.stage.layouts()));
    store("clearGroups", ClearGroups::instance(), merge(ClearGroups::instance()->document().mutable_groups(), d.clearGroups.groups()));
    AppController::instance()->refreshLibrary();
    emit AppController::instance()->librariesChanged();
    return n;
}

} // namespace pp22

// ======================================================================== the window's side

Pp22 *Pp22::instance()
{
    static Pp22 *s = new Pp22;
    return s;
}

bool Pp22::available()
{
#ifdef OPENPRESENTER_PP22
    return true;
#else
    return false;
#endif
}

QUrl Pp22::defaultFolder()
{
    QString d;
#if defined(Q_OS_WIN)
    d = qEnvironmentVariable("APPDATA") + "/RenewedVision/ProPresenter/Workspaces";
#elif defined(Q_OS_MACOS)
    d = QDir::homePath() + "/Library/Application Support/RenewedVision/ProPresenter/Workspaces";
#endif
    return !d.isEmpty() && QFileInfo(d).isDir() ? QUrl::fromLocalFile(QDir::fromNativeSeparators(d)) : QUrl();
}

static QString partName(const QString &key)
{
    static const QHash<QString, const char *> names{{"presentations", QT_TRANSLATE_NOOP("Pp22", "Presentations")}, {"themes", QT_TRANSLATE_NOOP("Pp22", "Themes")},
        {"playlists", QT_TRANSLATE_NOOP("Pp22", "Playlists")}, {"mediaPlaylists", QT_TRANSLATE_NOOP("Pp22", "Media playlists")}, {"audioPlaylists", QT_TRANSLATE_NOOP("Pp22", "Audio playlists")},
        {"media", QT_TRANSLATE_NOOP("Pp22", "Media files")}, {"groups", QT_TRANSLATE_NOOP("Pp22", "Groups")}, {"labels", QT_TRANSLATE_NOOP("Pp22", "Labels")},
        {"macros", QT_TRANSLATE_NOOP("Pp22", "Macros")}, {"props", QT_TRANSLATE_NOOP("Pp22", "Props")}, {"timers", QT_TRANSLATE_NOOP("Pp22", "Timers")},
        {"messages", QT_TRANSLATE_NOOP("Pp22", "Messages")}, {"stage", QT_TRANSLATE_NOOP("Pp22", "Stage layouts")}, {"clearGroups", QT_TRANSLATE_NOOP("Pp22", "Clear groups")}};
    return Pp22::tr(names.value(key));
}

QVariantList Pp22::found() const
{
    QVariantList out;
    if (!m_source) return out;
    const QVariantMap n = m_source->counts();
    for (const QString &k : pp22::parts()) {
        const QString size = k == u"media" ? "  (" + QLocale().formattedDataSize(m_source->mediaBytes) + ")" : QString();
        out << QVariantMap{{"key", k}, {"name", partName(k) + size}, {"count", n[k]}};
    }
    return out;
}

static QString listed(const QString &title, const QStringList &l)
{
    if (l.isEmpty()) return {};
    QString t = title + "\n" + l.mid(0, 200).join('\n');
    if (l.size() > 200) t += "\n" + Pp22::tr("… and %1 more").arg(l.size() - 200);
    return t;
}

QString Pp22::notes() const
{
    if (!m_source) return {};
    QStringList t{listed(tr("Not downloaded from ProPresenter Cloud (open them in ProPresenter first): %1").arg(m_source->offline.size()), m_source->offline),
                  listed(tr("Cannot be read:"), m_source->skipped),
                  m_source->others.isEmpty() ? QString() : tr("Not imported: %1").arg(m_source->others.join(", "))};
    t.removeAll(QString());
    return t.join("\n\n");
}

void Pp22::set(const QString &state, const QString &error)
{
    m_state = state;
    m_error = error;
    emit changed();
}

// One worker at a time; it hands its results over with invokeMethod and never touches this object otherwise.
void Pp22::run(const std::function<void()> &work)
{
    m_cancel = false;
    auto *t = QThread::create(work);
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    connect(qApp, &QCoreApplication::aboutToQuit, t, [this, t] { m_cancel = true; t->wait(); });
    t->start();
}

void Pp22::open(const QString &fileOrUrl) { read(AppController::toLocalFile(fileOrUrl), true); }
void Pp22::choose(const QString &workspace) { if (workspace != this->workspace()) read(workspace, false); }

void Pp22::read(const QString &path, bool list)
{
    if (m_state == "reading" || m_state == "importing") return;
    m_source.reset();
    m_close = false;
    if (list) m_workspaces.clear();
    set("reading");
    run([this, path, list] {
        QString error, at = path;
        QVariantList all;
        if (list) {
            const auto found = pp22::find(path, &error);
            for (const auto &w : found) all << QVariantMap{{"path", w.path}, {"name", w.name}, {"active", w.active}, {"cloud", w.cloud}};
            at = found.isEmpty() ? QString() : found.first().path;
            for (const auto &w : found) if (w.active) at = w.path;
        }
        const auto source = at.isEmpty() ? nullptr : pp22::open(at, &error, m_cancel);
        QMetaObject::invokeMethod(this, [this, source, all, list, error] {
            if (m_close) { m_workspaces.clear(); return set({}); }
            m_source = source;
            if (list) m_workspaces = all;
            set(source ? "ready" : "failed", error);
        });
    });
}

void Pp22::start(const QStringList &what)
{
    if (m_state != "ready" || !m_source || what.isEmpty()) return;
    m_progress = 0;
    m_doing.clear();
    emit progressChanged();
    set("importing");
    run([this, source = m_source, root = AppController::instance()->proRoot(), what] {
        const auto r = pp22::import(*source, root, QSet<QString>(what.begin(), what.end()), m_cancel, reporter());
        QMetaObject::invokeMethod(this, [this, r] { finish(r); });
    });
}

pp22::Progress Pp22::reporter()
{
    return [this, last = QElapsedTimer()](double p, const QString &text) mutable {
        if (last.isValid() && last.elapsed() < 60) return;
        last.start();
        QMetaObject::invokeMethod(this, [this, p, text] { m_progress = p; m_doing = text; emit progressChanged(); });
    };
}

void Pp22::importPro6(const QString &fileOrUrl)
{
    if (m_state == "reading" || m_state == "importing") return;
    m_source.reset();
    m_workspaces.clear();
    m_close = false;
    m_progress = 0;
    m_doing.clear();
    emit progressChanged();
    set("importing");
    auto *app = AppController::instance();
    run([this, path = AppController::toLocalFile(fileOrUrl), library = app->libraryDir(), media = QDir(app->proRoot()).filePath("Media/Imported/ProPresenter 6")] {
        const auto got = imp::importPro6(path, library, media, m_cancel, reporter());
        pp22::Result r;
        r.presentations = int(got.written.size());
        r.media = got.media;
        r.skipped = got.skipped;
        r.missing = got.missing;
        r.cancelled = got.cancelled;
        r.error = got.error;
        r.docs.library = got.playlists;
        QMetaObject::invokeMethod(this, [this, r] { finish(r); });
    });
}

void Pp22::finish(const pp22::Result &r)
{
    if (!r.error.isEmpty()) { set(m_close ? QString() : "failed", r.error); return; }
    QVariantMap n = pp22::add(r.docs);
    n["presentations"] = r.presentations;
    n["themes"] = r.themes;
    n["media"] = r.media;
    QStringList got;
    for (const QString &k : pp22::parts()) if (n[k].toInt()) got << QString("%1: %2").arg(partName(k)).arg(n[k].toInt());
    QStringList t{r.cancelled ? tr("The import was cancelled. What had been copied stays; playlists and settings were not added.") : QString(),
                  got.isEmpty() ? tr("Nothing new was added.") : tr("Added:") + "\n" + got.join('\n'),
                  listed(tr("Left out:"), r.skipped),
                  listed(tr("Not downloaded from ProPresenter Cloud:"), m_source ? m_source->offline : QStringList()),
                  listed(tr("Media files that were not found:"), r.missing),
                  !r.unknown.isEmpty() ? tr("Kinds of value that OpenPresenter does not know, left out: %1").arg(r.unknown.size()) : QString()};
    t.removeAll(QString());
    m_summary = t.join("\n\n");
    m_source.reset();
    set(m_close ? QString() : "done");
}

void Pp22::close()
{
    m_cancel = true;
    m_close = true;
    if (m_state == "reading" || m_state == "importing") return;   // the worker's answer finds the window closed
    m_source.reset();
    m_workspaces.clear();
    set({});
}
