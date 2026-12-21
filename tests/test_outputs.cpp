#include <QRegularExpression>
#include <QtTest>
#include <QGuiApplication>
#include <QTemporaryDir>
#include "actions.h"
#include "appcontroller.h"
#include "docstore.h"
#include "screens.h"
#include "stage.h"
#include "transitions.h"

static QTemporaryDir *g_tmp;

class TestOutputs : public QObject {
    Q_OBJECT
private slots:
    void defaults()
    {
        auto *s = Screens::instance();
        QCOMPARE(s->screensOfType("audience", false).size(), 1);
        QCOMPARE(s->screensOfType("stage", false).size(), 1);
        QCOMPARE(s->looks().size(), 1);
        QVERIFY(!s->liveLook().isEmpty());
        QVERIFY(!s->audienceEnabled() && !s->stageEnabled()); // first launch must not cover the operator display
        QVERIFY(s->outputWindows().isEmpty());
        QVERIFY(QFile::exists(QDir(Screens::configDir()).filePath("ProPresenterWorkspace")));
        QCOMPARE(StageLayouts::instance()->layouts().size(), 6); // presets except Blank
    }

    void screensRoundTrip()
    {
        auto *s = Screens::instance();
        const QString eb = s->addScreen("audience", "edgeblend", {}, "Wide");
        s->setOutput(eb, 0, "width", 1280); // aspect locked -> 720, applied to every projector
        s->setEdgeBlend(eb, 0, "width", 200);
        s->setEdgeBlend(eb, 0, "mode", 2);
        s->setOutput(eb, 1, "brightness", 0.25);
        s->setOutput(eb, 1, "cornerPin", true);
        s->setOutput(eb, 1, "tlx", 0.05);
        s->setScreen(eb, "color", QColor(Qt::green));
        s->setScreen(eb, "colorEnabled", true);
        QCOMPARE(s->canvasSize(eb), QSize(2360, 720));

        const QString grp = s->addScreen("audience", "grouped");
        s->setScreen(grp, "rows", 2);
        s->setScreen(grp, "columns", 3);
        QCOMPARE(s->screen(grp)["outputs"].toList().size(), 6);
        QCOMPARE(s->canvasSize(grp), QSize(5760, 2160));

        const QString look = s->addLook("Lower Thirds");
        s->setLookLayer(look, eb, "props", false);
        const QString mask = s->addMask("Frame", "frame", 0.1);
        QCOMPARE(s->mask(mask)->base_slide().elements_size(), 4);
        s->setLookLayer(look, eb, "mask", mask);
        s->makeLookLive(look);
        s->setLookDuration(look, 1.5);
        const QString stage = s->firstScreen("stage");
        const QString layout = StageLayouts::instance()->layouts().last().toMap()["uuid"].toString();
        s->setStageLayout(stage, layout);
        s->setScreen(stage, "enabled", false);

        s->reload();   // from disk
        QVariantMap m = s->screen(eb);
        QCOMPARE(m["arrangement"].toString(), QString("edgeblend"));
        QCOMPARE(m["blends"].toList()[0].toMap()["width"].toDouble(), 200.0);
        QCOMPARE(m["blends"].toList()[0].toMap()["mode"].toInt(), 2);
        QCOMPARE(m["outputs"].toList()[1].toMap()["height"].toInt(), 720);
        QCOMPARE(m["outputs"].toList()[1].toMap()["brightness"].toDouble(), 0.25);
        QCOMPARE(m["outputs"].toList()[1].toMap()["tlx"].toDouble(), 0.05);
        QCOMPARE(m["colorEnabled"].toBool(), true);
        QCOMPARE(s->screen(grp)["rows"].toInt(), 2);
        QCOMPARE(s->liveLook(), look);
        QCOMPARE(s->liveLookDuration(), 1.5);
        QCOMPARE(s->liveLayers(eb)["props"].toBool(), false);
        QCOMPARE(s->liveLayers(eb)["slide"].toBool(), true);
        QCOMPARE(s->liveLayers(eb)["mask"].toString(), mask);
        QCOMPARE(s->stageLayout(stage), layout);
        QCOMPARE(StageLayouts::instance()->layoutFor(stage), layout);
        QCOMPARE(s->screen(stage)["enabled"].toBool(), false);
        QVERIFY(s->screensOfType("stage").isEmpty());          // disabled screens are not listed

        // the file is a plain rv.data.ProPresenterWorkspace
        QFile f(QDir(Screens::configDir()).filePath("ProPresenterWorkspace"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray b = f.readAll();
        rv::data::ProPresenterWorkspace ws;
        QVERIFY(ws.ParseFromArray(b.constData(), int(b.size())));
        QCOMPARE(ws.pro_screens_size(), 4);
        QCOMPARE(ws.audience_looks_size(), 2);
        QCOMPARE(ws.masks_size(), 1);
        QCOMPARE(ws.stage_layout_mappings_size(), 1);
        QVERIFY(ws.pro_screens(2).has_arrangement_edge_blend());
        QCOMPARE(ws.pro_screens(2).arrangement_edge_blend().edge_blends_size(), 1);

        s->removeScreen(grp);
        s->removeLook(look);
        QCOMPARE(s->screensOfType("audience").size(), 2);
        QCOMPARE(s->looks().size(), 1);
        s->setScreen(stage, "enabled", true);
    }

    void transitions()
    {
        rv::data::Transition t;
        Transitions::fromMap(Transitions::make("wipe", 0.8, "topLeft"), &t);
        QCOMPARE(QString::fromStdString(t.effect().render_id()), QString("7084A71F-C12C-4EEA-8D90-A2D30FB0B256"));
        const QVariantMap m = Transitions::toMap(t);
        QCOMPARE(m["type"].toString(), QString("wipe"));
        QCOMPARE(m["direction"].toString(), QString("topLeft"));
        QCOMPARE(m["duration"].toDouble(), 0.8);
        QCOMPARE(Transitions::make("cut", 3)["duration"].toDouble(), 0.0);

        // fixture: element builds use Wipe/Dissolve; slides fall back to presentation, then global
        const QString path = g_tmp->filePath("ft.pro");
        QFile::copy(FIXTURES "/pro7/v7 - Feature Test.pro", path);
        auto *tr = Transitions::instance();
        tr->setGlobal("slide", Transitions::make("push", 0.4, "up"));
        QCOMPARE(tr->forSlide(path, 0)["type"].toString(), tr->presentationTransition(path).isEmpty() ? QString("push") : tr->presentationTransition(path)["type"].toString());
        tr->setPresentationTransition(path, {});
        QCOMPARE(tr->forSlide(path, 0)["type"].toString(), QString("push"));
        tr->setSlideTransition(path, 0, Transitions::make("zoomIn", 1.2));
        QCOMPARE(tr->forSlide(path, 0)["type"].toString(), QString("zoomIn"));
        QVERIFY(DocStore::instance()->save(path));
        DocStore::instance()->forget(path);
        QCOMPARE(tr->slideTransition(path, 0)["type"].toString(), QString("zoomIn"));
    }

    void stageLayouts()
    {
        auto *st = StageLayouts::instance();
        const QString l = st->addLayout("blank", "Test");
        QCOMPARE(st->elements(l).size(), 0);
        const int clock = st->addObject(l, "clock");
        const int msg = st->addObject(l, "stageMessage");
        st->setElement(l, clock, "fontSize", 144);
        st->setElement(l, clock, "x", 10);
        st->setElement(l, msg, "flash", false);
        st->reload();
        const QVariantList els = st->elements(l);
        QCOMPARE(els.size(), 2);
        QCOMPARE(els[clock].toMap()["kind"].toString(), QString("clock"));
        QCOMPARE(els[clock].toMap()["fontSize"].toDouble(), 144.0);
        QCOMPARE(els[clock].toMap()["x"].toDouble(), 10.0);
        QCOMPARE(els[msg].toMap()["flash"].toBool(), false);
        const QString dup = st->duplicateLayout(l);
        QCOMPARE(st->elements(dup).size(), 2);
        st->removeLayout(dup);
        st->removeLayout(l);
    }

    void stageOnlyAndAnnouncements()
    {
        auto *app = AppController::instance();
        auto *s = Screens::instance();
        const QString song = g_tmp->filePath("song.pro"), ann = g_tmp->filePath("ann.pro");
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", song);
        QFile::copy(FIXTURES "/pro7/Plain Song.pro", ann);
        app->trigger(song, 0);
        QCOMPARE(s->audienceCue(), 0);
        s->setStageOnly(true);
        app->trigger(song, 1);
        QCOMPARE(app->liveCue(), 1);
        QCOMPARE(s->audienceCue(), 0);   // audience keeps the last audience slide
        s->setStageOnly(false);
        QCOMPARE(s->audienceCue(), 1);

        s->setDestination(ann, true);
        DocStore::instance()->forget(ann);
        QVERIFY(s->isAnnouncement(ann));
        app->trigger(ann, 2);
        QCOMPARE(s->announcementPath(), ann);
        QCOMPARE(s->announcementCue(), 2);
        QCOMPARE(app->livePath(), song);  // presentation layer untouched
        app->clearAll();
        QCOMPARE(s->announcementCue(), -1);
    }

    void announcementLoop()
    {
        auto *s = Screens::instance();
        const QString ann = g_tmp->filePath("loop.pro");
        QFile::copy(FIXTURES "/pro7/Plain Song.pro", ann);
        auto *d = DocStore::instance()->get(ann);
        const auto order = pro::slidesInOrder(*d);
        const int a = order[0].cueIndex, b = order[1].cueIndex;
        for (int c : {a, b}) {
            d->mutable_cues(c)->set_isenabled(true);
            d->mutable_cues(c)->set_completion_action_type(rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_TIME);
            d->mutable_cues(c)->set_completion_time(0.05);
            d->mutable_cues(c)->set_completion_target_type(c == a ? rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT : rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST);
        }
        s->setDestination(ann, true);
        AppController::instance()->trigger(ann, a);
        QTRY_COMPARE_WITH_TIMEOUT(s->announcementCue(), b, 1000);
        QTRY_COMPARE_WITH_TIMEOUT(s->announcementCue(), a, 1000);
        s->clearAnnouncements();
        QTest::qWait(150);
        QCOMPARE(s->announcementCue(), -1);   // clearing stops the loop
    }

    void cueActions()
    {
        auto *s = Screens::instance();
        QTest::qWait(10); // deferred connection to the action engine
        const QString look = s->addLook("Other");
        const QString stage = s->firstScreen("stage"), layout = StageLayouts::instance()->layouts()[2].toMap()["uuid"].toString();
        rv::data::Action a;
        a.set_type(rv::data::Action::ACTION_TYPE_AUDIENCE_LOOK);
        a.mutable_audience_look()->mutable_identification()->mutable_parameter_uuid()->set_string(look.toStdString());
        Actions::instance()->runNow(a);
        QCOMPARE(s->liveLook(), look);
        rv::data::Action b;
        b.set_type(rv::data::Action::ACTION_TYPE_STAGE_LAYOUT);
        auto *m = b.mutable_stage()->add_stage_screen_assignments();
        m->mutable_screen()->mutable_parameter_uuid()->set_string(stage.toStdString());
        m->mutable_layout()->mutable_parameter_uuid()->set_string(layout.toStdString());
        b.mutable_stage()->set_slide_target(rv::data::Action::StageLayoutType::SLIDE_TARGET_STAGE_ONLY);
        Actions::instance()->runNow(b);
        QCOMPARE(s->stageLayout(stage), layout);
        QVERIFY(s->stageOnly());
        s->setStageOnly(false);
    }

    void qmlRevisionReadsSurviveCompiler()
    {
        // qmlcachegen drops a bare `X.prop;` statement, so the binding never updates; branch on it instead.
        static const QRegularExpression bare(R"(\{\s*\w+(\.\w+)?\s*;)");
        QDir d(FIXTURES "/../../src/qml");
        QVERIFY(!d.entryList({"*.qml"}).isEmpty());
        for (const QString &n : d.entryList({"*.qml"})) {
            QFile f(d.filePath(n));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY2(!bare.match(QString::fromUtf8(f.readAll())).hasMatch(), qPrintable(n));
        }
    }

    void damagedConfigIsKept()
    {
        auto *s = Screens::instance();
        const QString file = QDir(Screens::configDir()).filePath("ProPresenterWorkspace");
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("not a protobuf \xff\xff\xff"); }
        s->reload();
        QCOMPARE(s->screensOfType("audience", false).size(), 1);
        QCOMPARE(QDir(Screens::configDir()).entryList({"ProPresenterWorkspace.damaged-*"}).size(), 1);
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir tmp;
    g_tmp = &tmp;
    qputenv("XDG_CONFIG_HOME", tmp.filePath("config").toUtf8());
    qputenv("AMBON_ROOT", tmp.filePath("root").toUtf8());
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Ambon");
    app.setApplicationName("Ambon");
    TestOutputs t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_outputs.moc"
