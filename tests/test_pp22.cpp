// Import of ProPresenter 22 workspaces, on the synthetic one of tests/fixtures/pp22 (made by make.py there).
#include <QCryptographicHash>
#include <QDirIterator>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "appcontroller.h"
#include "audiobin.h"
#include "cleargroups.h"
#include "docstore.h"
#include "lorojson.h"
#include "macros.h"
#include "mediaplaylists.h"
#include "messages.h"
#include "platform.h"
#include "pp22.h"
#include "props.h"
#include "screens.h"
#include "settings.h"
#include "stage.h"
#include "themes.h"
#include "timers.h"

static const QString kMain = "6f1d2c3b-0a4e-4b5f-8c6d-7e8f9a0b1c2d", kStore = "DocumentStore/workspace-v1.sqlite3";
static std::atomic_bool never = false;

// name -> content and time of every file
static QMap<QString, QByteArray> hashes(const QString &dir)
{
    QMap<QString, QByteArray> out;
    for (QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories); it.hasNext();) {
        QFile f(it.next());
        if (!f.open(QIODevice::ReadOnly)) return {};
        out[QDir(dir).relativeFilePath(f.fileName())] = QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256) + QByteArray::number(QFileInfo(f).lastModified().toMSecsSinceEpoch());
    }
    return out;
}

static QString textOf(const rv::data::Cue &c) { const auto *s = pro::slideOf(c); return s ? pro::slideText(s->base_slide()) : QString(); }

class TestPp22 : public QObject {
    Q_OBJECT
    QTemporaryDir m_tmp;
    QString m_all, m_ws;   // a copy of the fixture

    static void copyTree(const QString &from, const QString &to)
    {
        QDir().mkpath(to);
        for (QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString f = it.next(), t = QDir(to).filePath(QDir(from).relativeFilePath(f));
            QDir().mkpath(QFileInfo(t).path());
            QFile::copy(f, t);
            QFile::setPermissions(t, QFile::ReadOwner | QFile::WriteOwner);
        }
    }
    // a copy of the main workspace, in a new temporary folder, changed with SQL
    QString changed(const QString &name, const QString &sql, const QVariantList &args = {})
    {
        const QString ws = m_tmp.filePath(name);
        copyTree(m_ws, ws);
        bool ok = false;
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", name);
            db.setDatabaseName(QDir(ws).filePath(kStore));
            db.open();
            QSqlQuery q(db);
            ok = q.prepare(sql);
            for (const auto &a : args) q.addBindValue(a);
            ok = ok && q.exec() && q.numRowsAffected() > 0;
            if (!ok) qWarning() << q.lastError();
        }
        QSqlDatabase::removeDatabase(name);
        return ok ? ws : QString();
    }
    static QSet<QString> everything() { const auto l = pp22::parts(); return {l.begin(), l.end()}; }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);   // never the user's library or settings
        QCoreApplication::setOrganizationName("OpenPresenterTest");
        QCoreApplication::setApplicationName("pp22");
        const QString tmp = QFileInfo(m_tmp.path()).canonicalFilePath();   // on macOS it is behind a link
        qputenv("OPENPRESENTER_ROOT", (tmp + "/root").toUtf8());
        QFile::remove(Screens::configDir() + "/Stage");   // of the last run of this test
        m_all = tmp + "/Workspaces";
        m_ws = m_all + "/" + kMain;
        copyTree(QStringLiteral(FIXTURES) + "/pp22/Workspaces", m_all);
        QVERIFY(QFileInfo::exists(m_ws + "/" + kStore + "-wal"));
    }

    void findsWorkspaces()
    {
        const auto before = hashes(m_all);
        QString error;
        const auto all = pp22::find(m_all, &error);
        QCOMPARE(all.size(), 2);
        const auto &main = all[0].active ? all[0] : all[1], &other = all[0].active ? all[1] : all[0];
        QCOMPARE(main.name, QString("Main Campus"));
        QCOMPARE(main.path, m_ws);
        QCOMPARE(other.name, QString("Youth"));
        QVERIFY(other.cloud && !main.cloud && !other.active);
        for (const QString &p : {m_ws, m_ws + "/DocumentStore", m_ws + "/" + kStore}) {
            const auto one = pp22::find(p, &error);
            QCOMPARE(one.size(), 1);
            QCOMPARE(one[0].path, m_ws);
            QCOMPARE(one[0].name, QString("Main Campus"));
        }
        QVERIFY(symlink(m_all, m_tmp.filePath("link")));   // the same path as open() gives, so that the list can mark the open one
        for (const auto &w : pp22::find(m_tmp.filePath("link"), &error)) QVERIFY2(w.path.startsWith(m_all + "/"), qPrintable(w.path));
        QVERIFY(pp22::find(m_tmp.path() + "/nothing", &error).isEmpty() && !error.isEmpty());
        error.clear();
        QVERIFY(pp22::find(m_ws + "/Media", &error).isEmpty() && !error.isEmpty());
        QCOMPARE(hashes(m_all), before);
    }

    void convertsLoroDocuments()
    {
        // generic rules, without a database
        const auto root = QJsonDocument::fromJson(QByteArray(
            "{'uuid':'ab-cd','name':'N','unknown_thing':1,'is_enabled':true,'hot_key':null,'actions':["
            "{'type':'ACTION_TYPE_MEDIA','isEnabled':1,'ActionTypeData':{'__tag':'media','media':{'element':{'TypeProperties':{'__tag':'video','video':{'file':{'local_url':{'Storage':{'__tag':'absolute_string','absolute_string':'file:///a.mp4'}}}}}}}}},"
            "{'type':11,'ActionTypeData':{'__tag':null}},{'ActionTypeData':{'__tag':'no_such_action','no_such_action':{}}}]}").replace('\'', '"')).object();
        rv::data::Cue cue;
        QSet<QString> unknown;
        QVERIFY(pp22::convert(root, cue, &unknown));
        QCOMPARE(cue.uuid().string(), std::string("ab-cd"));
        QVERIFY(cue.isenabled() && !cue.has_hot_key());
        QCOMPARE(cue.actions_size(), 3);
        QCOMPARE(int(cue.actions(0).type()), int(rv::data::Action::ACTION_TYPE_MEDIA));
        QCOMPARE(cue.actions(0).media().element().url().absolute_string(), std::string("file:///a.mp4"));   // put back from local_url
        QCOMPARE(int(cue.actions(1).type()), 11);
        QCOMPARE(unknown, (QSet<QString>{"Cue.unknown_thing", "Action.ActionTypeData.no_such_action"}));
    }

    void importsEverything()
    {
        const auto before = hashes(m_all);
        QString error;
        const auto s = pp22::open(m_ws, &error, never);
        QVERIFY2(s, qPrintable(error));
        const auto n = s->counts();
        QCOMPARE(n, (QVariantMap{{"presentations", 2}, {"themes", 1}, {"playlists", 2}, {"mediaPlaylists", 1}, {"audioPlaylists", 1}, {"media", 3}, {"groups", 2}, {"labels", 1},
                                 {"macros", 1}, {"props", 1}, {"timers", 1}, {"messages", 1}, {"stage", 1}, {"clearGroups", 1}}));
        QCOMPARE(s->offline, QStringList{"Hymns/Not Here"});
        QCOMPARE(QSet<QString>(s->others.begin(), s->others.end()), (QSet<QString>{"Workspace", "Calendar"}));

        auto *app = AppController::instance();
        const QString root = app->proRoot();
        const auto r = pp22::import(*s, root, everything(), never);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QVERIFY2(r.unknown.size() == 1, qPrintable(r.unknown.join(" ")));
        QVERIFY2(r.skipped.isEmpty(), qPrintable(r.skipped.join('\n')));
        QCOMPARE(r.presentations, 2);
        QCOMPARE(r.themes, 1);
        QCOMPARE(r.media, 3);
        QCOMPARE(r.missing, QStringList{"gone.png"});
        QCOMPARE(r.unknown, QStringList{"Presentation.a_field_from_the_future"});
        const auto added = pp22::add(r.docs);
        QCOMPARE(hashes(m_all), before);   // same files, same bytes, same times

        // slides, their order, groups, arrangements and words
        const QString file = root + "/Libraries/Hymns/Amazing Grace.pro", later = root + "/Libraries/Default/Later.pro";
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(file, p));
        QCOMPARE(p.name(), std::string("Amazing Grace"));
        QStringList groups, texts, shortly, twice;
        for (const auto &x : pro::slidesInOrder(p, "-")) { groups << x.groupName; texts << textOf(p.cues(x.cueIndex)); }
        QCOMPARE(groups, (QStringList{"Verse 1", "Verse 1", "Verse 2", "Ending", ""}));
        QCOMPARE(texts, (QStringList{"Amazing grace! how sweet the sound,\nThat saved a wretch; like me!", "I once was lost, but now am found,\nWas blind, but now I see.",
                                     QString::fromUtf8("’Twas grace that taught my heart to fear,\nAnd grace my fears relieved;"), "Amen\nSecond box", "A slide in no group"}));
        QCOMPARE(p.arrangements_size(), 2);
        for (const auto &x : pro::slidesInOrder(p)) shortly << x.groupName;   // the selected one
        QCOMPARE(shortly, (QStringList{"Verse 2", "Verse 1", "Verse 1"}));
        for (const auto &x : pro::slidesInOrder(p, pro::uuid(p.arrangements(1).uuid()))) twice << x.groupName;
        QCOMPARE(twice, (QStringList{"Verse 1", "Verse 1", "Verse 1", "Verse 1", "Ending"}));
        QCOMPARE(pro::color(p.cue_groups(1).group().color()).name(), QString("#bf4040"));
        QCOMPARE(pro::slidesInOrder(p, "-")[0].label, QString("Start"));
        QCOMPARE(int(p.ccli().copyright_year()), 1779);
        QCOMPARE(p.cues(2).actions(1).macro().identification().parameter_name(), std::string("Lights"));

        // links: slide -> media, playlist -> presentation, media and audio bin, theme
        const auto media = pro::mediaActions(p.cues(0));
        QCOMPARE(media.size(), 1);
        const QString sky = root + "/Media/Assets/blue sky.png";
        QCOMPARE(pro::resolveUrl(media[0]->media().element().url()), sky);
        QCOMPARE(pro::resolveUrl(media[0]->media().element().image().file().local_url()), sky);
        QVERIFY(!QFileInfo::exists(root + "/Media/notes.txt"));
        const auto lists = app->playlists();
        QCOMPARE(lists.size(), 3);
        QCOMPARE(lists[0].toMap()["name"], QVariant("Sundays"));
        QVERIFY(lists[0].toMap()["folder"].toBool() && lists[1].toMap()["depth"].toInt() == 1);
        const auto items = app->itemsOf(lists[1].toMap()["uuid"].toString());
        QCOMPARE(items.size(), 5);
        QCOMPARE(items[0].toMap()["kind"], QVariant("header"));
        QCOMPARE(items[1].toMap()["path"], QVariant(file));
        QCOMPARE(items[1].toMap()["arrangement"], QVariant(pro::uuid(p.arrangements(1).uuid())));
        QCOMPARE(items[2].toMap()["path"], QVariant(later));   // was only in the -wal
        QVERIFY(items[3].toMap()["missing"].toBool());          // not downloaded
        QCOMPARE(items[4].toMap()["file"], QVariant(sky));      // a Windows path
        auto *bin = MediaPlaylists::instance();
        const auto all = bin->allPlaylists();
        QCOMPARE(all.last().toMap()["name"], QVariant("Backgrounds"));
        bin->setCurrent(all.last().toMap()["uuid"].toString());
        QCOMPARE(bin->items().value(0).toMap()["file"], QVariant(sky));
        const auto &tune = AudioPlaylists::instance()->document().root_node().playlists().playlists(0).items().items(0);
        QCOMPARE(pro::resolveUrl(tune.cue().actions(0).media().element().url()), root + "/Media/Audio/tone.wav");
        const auto themes = Themes::instance()->themes();
        QCOMPARE(themes.size(), 1);
        QCOMPARE(themes[0].toMap()["name"], QVariant("Plain"));
        QCOMPARE(themes[0].toMap()["slides"].toStringList(), (QStringList{"Lyrics", "Title"}));
        rv::data::Template::Document t;
        QFile tf(themes[0].toMap()["path"].toString());
        QVERIFY(tf.open(QIODevice::ReadOnly) && t.ParseFromString(tf.readAll().toStdString()));
        QCOMPARE(pro::resolveUrl(t.slides(0).actions(0).media().element().url()), root + "/Media/Themes/Plain/Assets/corner.png");

        // settings
        QCOMPARE(added["groups"].toInt(), 2);
        QCOMPARE(Prefs::instance()->groupColor("verse 1").name(), QString("#4080bf"));   // took the place of the built-in default
        QCOMPARE(Prefs::instance()->labels().size(), 1);
        const auto &macros = Macros::instance()->document();
        QCOMPARE(macros.macros(0).name(), std::string("Lights"));
        QCOMPARE(pro::uuid(macros.macro_collections(0).items(0).macro_id()), pro::uuid(macros.macros(0).uuid()));
        QCOMPARE(Props::instance()->document().cues(0).name(), std::string("Logo"));
        QCOMPARE(Props::instance()->document().prop_collections(0).items_size(), 1);
        QCOMPARE(Timers::instance()->document().timers(0).configuration().countdown().duration(), 300.);   // from this computer's row
        QCOMPARE(Messages::instance()->document().messages(0).message_text(), std::string("Please move car ${Plate}"));
        const auto &stage = StageLayouts::instance()->document();
        QCOMPARE(stage.layouts(stage.layouts_size() - 1).name(), std::string("Band"));
        const auto &clear = ClearGroups::instance()->document();
        QCOMPARE(clear.groups(clear.groups_size() - 1).name(), std::string("Reset"));
    }

    void secondImportOverwritesNothing()
    {
        auto *app = AppController::instance();
        const QString root = app->proRoot();
        Macros::instance()->document().mutable_macros(0)->set_name("Mine");
        Macros::instance()->commitDocument();
        const auto before = hashes(root + "/Libraries"), media = hashes(root + "/Media"), themes = hashes(root + "/Themes");
        QString error;
        const auto s = pp22::open(m_ws, &error, never);
        QVERIFY(s);
        const auto r = pp22::import(*s, root, everything(), never);
        const auto added = pp22::add(r.docs);
        const auto after = hashes(root + "/Libraries"), themesAfter = hashes(root + "/Themes");
        for (auto it = before.begin(); it != before.end(); ++it) QCOMPARE(after[it.key()], it.value());
        for (auto it = themes.begin(); it != themes.end(); ++it) QCOMPARE(themesAfter[it.key()], it.value());
        QCOMPARE(after.size(), before.size() + 2);
        QVERIFY(after.contains("Hymns/Amazing Grace 2.pro"));
        QCOMPARE(hashes(root + "/Media"), media);   // the same files are used again
        QCOMPARE(r.media, 0);
        for (const char *k : {"groups", "labels", "macros", "props", "timers", "messages", "stage", "clearGroups"}) QVERIFY2(!added.contains(k), k);
        QCOMPARE(Macros::instance()->document().macros(0).name(), std::string("Mine"));
        // the new playlists have their own ids and lead to the new presentations
        QSet<QString> ids;
        const auto lists = app->playlists();
        for (const auto &l : lists) ids << l.toMap()["uuid"].toString();
        QCOMPARE(lists.size(), 6);
        QCOMPARE(ids.size(), 6);
        QCOMPARE(app->itemsOf(lists[4].toMap()["uuid"].toString())[1].toMap()["path"], QVariant(root + "/Libraries/Hymns/Amazing Grace 2.pro"));
        // a different file under the same name is not replaced either
        QFile f(root + "/Media/Audio/tone.wav");
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("mine") == 4);
        f.close();
        pp22::import(*s, root, {"media"}, never);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("mine"));
        QVERIFY(QFileInfo::exists(root + "/Media/Audio/tone 2.wav"));
    }

    void onlyWhatWasChosen()
    {
        QTemporaryDir root;
        QString error;
        const auto s = pp22::open(m_ws, &error, never);
        QVERIFY(s);
        const auto r = pp22::import(*s, root.path(), {"presentations"}, never);
        QCOMPARE(r.presentations, 2);
        QVERIFY(!QFileInfo::exists(root.filePath("Media")) && !QFileInfo::exists(root.filePath("Themes")));
        QCOMPARE(r.docs.library.ByteSizeLong() + r.docs.macros.ByteSizeLong(), size_t(0));
        // without the media files the slides use the ones of the source
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(root.filePath("Libraries/Hymns/Amazing Grace.pro"), p));
        QCOMPARE(pro::resolveUrl(pro::mediaActions(p.cues(0))[0]->media().element().url()), m_ws + "/Media/Assets/blue sky.png");
        std::atomic_bool stop = true;
        QTemporaryDir other;
        const auto c = pp22::import(*s, other.path(), everything(), stop);
        QVERIFY(c.cancelled && !c.presentations && !c.media && !c.docs.macros.macros_size());
        // never into the source
        QVERIFY(!pp22::import(*s, m_ws + "/Media", everything(), never).error.isEmpty());
        QVERIFY(!QFileInfo::exists(m_ws + "/Media/Libraries"));
    }

    void pathsStayInside_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("file");   // empty: refused
        QTest::newRow("up") << "../../../evil" << "";
        QTest::newRow("up inside") << "Hymns/../../evil" << "";
        QTest::newRow("absolute") << "/tmp/evil" << "";
        QTest::newRow("backslash") << "..\\..\\evil" << "";
        QTest::newRow("empty part") << "Hymns//evil" << "";
        QTest::newRow("drive") << "C:/evil" << "C-/evil.pro";
        QTest::newRow("bad characters") << "Hymns/a:b?*\"<|>\nc. " << "Hymns/a-b------ c.pro";
        QTest::newRow("device") << "Hymns/CON" << "Hymns/_CON.pro";
        QTest::newRow("hidden") << "Hymns/..x" << "Hymns/x.pro";
        QTest::newRow("long") << "Hymns/" + QString(400, 'a') << "Hymns/" + QString(180, 'a') + ".pro";
    }
    void pathsStayInside()
    {
        QFETCH(QString, path);
        QFETCH(QString, file);
        static int n = 0;
        const QString ws = changed(QString("path%1").arg(++n), "UPDATE workspace_streams SET core_path = ? WHERE core_path = 'Hymns/Amazing Grace'", {path});
        QVERIFY(!ws.isEmpty());
        const QString out = m_tmp.filePath(QString("in%1/a/b/root").arg(n));
        QString error;
        const auto s = pp22::open(ws, &error, never);
        QVERIFY(s);
        const auto r = pp22::import(*s, out, {"presentations"}, never);
        QStringList files = hashes(m_tmp.filePath(QString("in%1").arg(n))).keys();
        files.removeOne("a/b/root/Libraries/Default/Later.pro");
        QCOMPARE(files, file.isEmpty() ? QStringList() : QStringList{"a/b/root/Libraries/" + file});
        QCOMPARE(r.skipped.size(), file.isEmpty() ? 1 : 0);
        QVERIFY(!QFileInfo::exists("/tmp/evil") && !QFileInfo::exists("/tmp/evil.pro"));
    }

    void damagedDocuments()
    {
        QByteArray good;
        const QString copy = changed("read", "UPDATE workspace_streams SET byte_count = byte_count");
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "read2");
            db.setDatabaseName(QDir(copy).filePath(kStore));
            QVERIFY(db.open());
            QSqlQuery q("SELECT snapshot FROM workspace_streams WHERE core_path = 'Hymns/Amazing Grace'", db);
            QVERIFY(q.next());
            good = q.value(0).toByteArray();
        }
        QSqlDatabase::removeDatabase("read2");
        QVERIFY(good.startsWith("loro"));
        QByteArray flipped = good;
        flipped[good.size() / 2] = char(~flipped[good.size() / 2]);
        int n = 0;
        for (const QByteArray &bad : {QByteArray("loro"), QByteArray("not a document"), good.left(good.size() / 2), flipped, QByteArray("")}) {
            const QString ws = changed(QString("bad%1").arg(++n), "UPDATE workspace_streams SET snapshot = ? WHERE core_path = 'Hymns/Amazing Grace'", {bad});
            QString error;
            QTemporaryDir root;
            const auto s = pp22::open(ws, &error, never);
            QVERIFY(s);
            const auto r = pp22::import(*s, root.path(), everything(), never);
            QCOMPARE(r.presentations, 1);   // the others still come in
            QCOMPARE(r.skipped.size(), 1);
        }
        // the reader itself, on damage of every kind
        QRandomGenerator rnd(7);
        for (int i = 0; i < 1500; ++i) {
            QByteArray b = good;
            if (i % 3 == 0) b = b.left(rnd.bounded(int(b.size())));
            else if (i % 3 == 1) for (int k = 0; k < 1 + i % 9; ++k) b[rnd.bounded(int(b.size()))] = char(rnd.bounded(256));
            else { b.resize(4 + rnd.bounded(400)); for (int k = 4; k < b.size(); ++k) b[k] = char(rnd.bounded(256)); }
            uint8_t *out = nullptr;
            size_t len = 0;
            if (!lorojson_read(reinterpret_cast<const uint8_t *>(b.constData()), size_t(b.size()), 1 << 26, &out, &len)) QVERIFY(QJsonDocument::fromJson(QByteArray(reinterpret_cast<char *>(out), qsizetype(len))).isObject());
            else QVERIFY(!out && !len);
            lorojson_free(out, len);
        }
        uint8_t *out = nullptr;
        size_t len = 0;
        QCOMPARE(lorojson_read(reinterpret_cast<const uint8_t *>(good.constData()), size_t(good.size()), 100, &out, &len), int(LOROJSON_TOO_LARGE));
        QCOMPARE(lorojson_read(nullptr, 5, 100, &out, &len), int(LOROJSON_BAD_ARGUMENT));
    }

    void damagedDatabases()
    {
        QFile in(m_ws + "/" + kStore);
        QVERIFY(in.open(QIODevice::ReadOnly));
        const QByteArray good = in.readAll();
        QRandomGenerator rnd(11);
        QList<QByteArray> bad{{}, "SQLite", QByteArray(5000, 'x'), good.left(100), good.left(good.size() / 2), good.left(good.size() - 5000)};
        for (int i = 0; i < 25; ++i) { QByteArray b = good; for (int k = 0; k < 400; ++k) b[16 + rnd.bounded(int(b.size()) - 16)] = char(rnd.bounded(256)); bad << b; }
        const QString ws = m_tmp.filePath("broken");
        QDir().mkpath(ws + "/DocumentStore");
        for (const QByteArray &b : std::as_const(bad)) {
            QFile f(ws + "/" + kStore);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(b) == b.size());
            f.close();
            QString error;
            QTemporaryDir root;
            if (const auto s = pp22::open(ws, &error, never)) pp22::import(*s, root.path(), everything(), never);
            else QVERIFY(!error.isEmpty());
            QCOMPARE(QDir(ws + "/DocumentStore").entryList(QDir::Files).size(), 1);
        }
    }

    void theWindowsSide()
    {
        auto *p = Pp22::instance();
        p->open(m_all);
        QCOMPARE(p->state(), QString("reading"));
        QTRY_COMPARE(p->state(), QString("ready"));
        QCOMPARE(p->workspace(), m_ws);   // the active one
        QCOMPARE(p->workspaces().size(), 2);
        QVERIFY(p->notes().contains("Hymns/Not Here"));
        const auto all = p->workspaces();
        for (const auto &w : all) if (w.toMap()["name"] == "Youth") p->choose(w.toMap()["path"].toString());
        QTRY_COMPARE(p->state(), QString("ready"));
        QCOMPARE(p->found()[0].toMap()["count"].toInt(), 1);
        p->start({"presentations"});
        QTRY_COMPARE(p->state(), QString("done"));
        QVERIFY(QFileInfo::exists(AppController::instance()->proRoot() + "/Libraries/Default/Games.pro"));
        QVERIFY(p->summary().contains("Presentations: 1"));
        p->close();
        p->open(m_tmp.path() + "/nothing");
        QTRY_COMPARE(p->state(), QString("failed"));
        QVERIFY(!p->error().isEmpty());
        p->open(m_ws);
        p->close();                       // while it is reading
        QTRY_COMPARE(p->state(), QString());
        QVERIFY(p->workspace().isEmpty());
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    TestPp22 t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_pp22.moc"
