#include <QRegularExpression>
#include <QtTest>
#include <QMediaPlayer>
#include <QQuickView>
#include <QQuickPaintedItem>
#include <QPainter>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QVideoFrame>
#include "bible.h"
#include "messages.h"
#include "themes.h"
#include "timers.h"
#include "actions.h"
#include "appcontroller.h"
#include "capture.h"
#include "docstore.h"
#include "editorops.h"
#include "importers.h"
#include "reflow.h"
#include "slideops.h"
#include "slidesmodel.h"
#include "livevideo.h"
#include "slidemedia.h"
#include "rtf.h"
#include <QSettings>
#include "mediacue.h"
#include "mediaeffects.h"
#include "audiobin.h"
#include "ctlconfig.h"
#include "mediaengine.h"
#include "mediaplaylists.h"
#include "platform.h"
#include "screens.h"
#include "settings.h"
#include "stage.h"
#include "slideview.h"
#include "themedoc.h"
#include "timeline.h"
#include "transitions.h"

static QTemporaryDir *g_tmp;

// a silent test clip; empty when ffmpeg is not installed
static QString clip(const QString &name, double seconds)
{
    const QString ff = QStandardPaths::findExecutable("ffmpeg"), f = g_tmp->filePath(name);
    if (ff.isEmpty()) return {};
    QProcess::execute(ff, {"-v", "error", "-y", "-f", "lavfi", "-i", QString("testsrc=s=320x180:r=25:d=%1").arg(seconds), "-f", "lavfi", "-i", QString("sine=f=440:d=%1").arg(seconds), "-pix_fmt", "yuv420p", f});
    return QFile::exists(f) ? f : QString();
}

struct RedItem : QQuickPaintedItem { void paint(QPainter *p) override { p->fillRect(boundingRect(), Qt::red); } };

class TestOutputs : public QObject {
    Q_OBJECT
private slots:
    // first, before anything writes settings: a start after the rename copies the old "Ambon" settings and folders
    void settingsMigrateFromTheOldName()
    {
#ifndef Q_OS_LINUX
        QSKIP("the old name was only ever used on Linux");
#endif
        QVERIFY(QSettings().allKeys().isEmpty());
        {
            QSettings old(QSettings::NativeFormat, QSettings::UserScope, "Ambon", "Ambon");
            old.setValue("prefs/show/easySize", 24);
            old.setValue("mediaBin/thumb", 180);
        }
        const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME"), oldFile = cfg + "/Ambon/Ambon/Workspace/fake.txt";
        QVERIFY(QDir().mkpath(QFileInfo(oldFile).absolutePath()));
        { QFile f(oldFile); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("old workspace"); }
        QVERIFY(Prefs::migrateSettings());
        QCOMPARE(QSettings().value("prefs/show/easySize").toInt(), 24);
        QCOMPARE(QSettings().value("mediaBin/thumb").toInt(), 180);
        const QString newFile = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/Workspace/fake.txt";
        QVERIFY(newFile.contains("OpenPresenter"));
        QVERIFY(QFile::exists(newFile));
        // copied, never moved: the old ones are still there
        QVERIFY(QFile::exists(oldFile));
        QCOMPARE(QSettings(QSettings::NativeFormat, QSettings::UserScope, "Ambon", "Ambon").value("prefs/show/easySize").toInt(), 24);
        // the next start copies nothing again, so new values are kept
        QSettings().setValue("prefs/show/easySize", 12);
        QVERIFY(!Prefs::migrateSettings());
        QCOMPARE(QSettings().value("prefs/show/easySize").toInt(), 12);
        // the other tests start from defaults
        QSettings().clear();
        QFile::remove(newFile);
    }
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
        const QString copy = s->addLook({}, look);
        QCOMPARE(s->looks().last().toMap()["name"].toString(), QString("Lower Thirds Copy"));
        s->removeLook(copy);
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

    // The slide on air is that slide, not a number: edits of its presentation change neither the outputs nor what Next means.
    void editsKeepTheLiveSlide()
    {
        auto *app = AppController::instance();
        auto *s = Screens::instance();
        auto *act = Actions::instance();
        auto *ed = EditorOps::instance();
        auto *store = DocStore::instance();
        SlideOps ops;
        const QString f = g_tmp->filePath("live-edit.pro");
        auto p = pro::newPresentation("Live edit");
        for (const char *t : {"one", "two", "three", "four", "five"}) pro::addTextSlide(p, t);
        QVERIFY(pro::savePresentation(f, p));
        auto cueOf = [&](const QString &text) { const auto *d = store->get(f); for (int i = 0; i < d->cues_size(); ++i) if (pro::slideText(pro::slideOf(d->cues(i))->base_slide()) == text) return i; return -1; };
        auto shown = [&] { const auto *x = store->slide(s->audiencePath(), s->audienceSlide()); return x ? pro::slideText(x->base_slide()) : QString(); };
        act->addToSlide(f, 2, Actions::newAction("clear"));     // clears nothing that is asked about here
        {
            QVariantMap m = act->slideActions(f, 2)[0].toMap();
            m["layer"] = int(rv::data::Action::ClearType::CLEAR_TARGET_LAYER_AUDIO);
            act->setSlideActions(f, 2, {m});
        }
        app->trigger(f, 2);
        QSignalSpy audience(s, &Screens::audienceChanged), ran(act, &Actions::actionRun), triggered(app, &AppController::cueTriggered);
        // the outputs are asked while others are told of the change too
        QStringList seen;
        const auto watch = connect(store, &DocStore::documentChanged, this, [&] { seen << shown() + "/" + app->liveText() + "/" + app->nextText(); });
        const auto watch2 = connect(app, &AppController::liveChanged, this, [&] { seen << shown() + "/" + app->liveText() + "/" + app->nextText(); });
        const QString good = "three/three/four";
        auto check = [&](int cue, int row) { return app->liveCue() == cue && app->liveRow() == row && shown() + "/" + app->liveText() + "/" + app->nextText() == good; };

        ed->beginSlideOp(f); ops.deleteSlide(f, 0); ed->endSlideOp();
        QVERIFY(check(1, 1));
        ed->undo();
        QVERIFY(check(2, 2));
        ed->redo();
        QVERIFY(check(1, 1));
        ed->undo();
        ops.duplicateSlide(f, 0);                               // makes a group; the copy is the last cue
        QVERIFY(check(2, 3));
        ops.deleteSlide(f, store->get(f)->cues_size() - 1);
        QVERIFY(check(2, 2));
        ops.copySlides(f, {0, 1});
        ops.pasteSlides(f, 0);
        QVERIFY(check(2, 4));
        store->reload(f);
        QVERIFY(check(2, 4));
        ops.deleteSlides(f, {5, 6});
        {   // Reflow notifies the document only when it saves; the live slide is right at once
            ReflowModel r;
            r.setPath(f);
            QVERIFY(r.merge(1) >= 0);
            QVERIFY(check(1, 1));
            QVERIFY(r.split(0, 3));
            QVERIFY(app->liveRow() == 2 && app->liveCue() == cueOf("three"));
            QTest::qWait(600);                                  // saved and notified
            QVERIFY(app->liveRow() == 2 && app->liveCue() == cueOf("three"));
        }
        QCOMPARE(QSet<QString>(seen.begin(), seen.end()), QSet<QString>{good});
        QCOMPARE(audience.size(), 0);                           // nothing for the outputs to do: no transition either
        QCOMPARE(ran.size(), 0);
        QCOMPARE(triggered.size(), 0);

        // its text is still edited live
        disconnect(watch); disconnect(watch2);
        ops.setText(f, cueOf("three"), "THREE");
        QCOMPARE(shown(), QString("THREE"));
        QCOMPARE(app->liveText(), QString("THREE"));

        // the live slide itself goes: its picture stays, Next and Previous are its neighbours
        ed->beginSlideOp(f); ops.deleteSlide(f, app->liveCue()); ed->endSlideOp();
        QVERIFY(app->slideLayer());
        QCOMPARE(app->liveCue(), -1);
        QCOMPARE(app->liveRow(), -1);
        QCOMPARE(shown(), QString("THREE"));
        QCOMPARE(app->liveText(), QString("THREE"));
        QCOMPARE(app->nextText(), QString("four"));
        ops.deleteSlide(f, 0);                                  // edits go on
        QCOMPARE(app->nextText(), QString("four"));
        QCOMPARE(audience.size(), 0);
        app->previous();
        QCOMPARE(app->liveText(), QString("two"));
        app->next();
        QCOMPARE(app->liveText(), QString("four"));
        // and it comes back with undo
        ops.deleteSlide(f, cueOf("two"));
        app->next();
        QCOMPARE(app->liveText(), QString("five"));
        ed->beginSlideOp(f); ops.deleteSlide(f, app->liveCue()); ed->endSlideOp();
        QCOMPARE(app->nextCue(), -1);
        ed->undo();
        QCOMPARE(app->liveCue(), cueOf("five"));
        QVERIFY(app->liveRow() >= 0);
        app->previous();
        QCOMPARE(app->liveText(), QString("four"));
        // cleared: the place still follows
        app->clearSlide();
        QVERIFY(!app->slideLayer());
        ops.addSlide(f, "new", -1);
        app->next();
        QCOMPARE(app->liveText(), QString("five"));
        app->clearAll();
    }

    // a slide that plays twice: the occurrence on air stays the one on air
    void editsKeepTheLiveOccurrence()
    {
        auto *app = AppController::instance();
        auto *store = DocStore::instance();
        LibraryOps lib;
        SlideOps ops;
        const QString f = g_tmp->filePath("live-twice.pro");
        auto p = pro::newPresentation("Twice");
        QStringList g;
        for (const char *t : {"verse 1", "chorus", "verse 2", "ending"}) {
            auto *cg = p.add_cue_groups()->mutable_group();
            pro::newUuid(cg->mutable_uuid());
            cg->set_name(t);
            g << pro::uuid(cg->uuid());
            pro::addTextSlide(p, t, g.last());
        }
        QVERIFY(pro::savePresentation(f, p));
        const QString arr = lib.newArrangement(f, "A", false);
        lib.setArrangementGroups(f, arr, {g[0], g[1], g[2], g[1], g[3]});
        app->trigger(f, 1, 3);
        QCOMPARE(app->nextText(), QString("ending"));
        lib.setArrangementGroups(f, arr, {g[1], g[0], g[1], g[2], g[1], g[3]});      // a chorus more at the start
        QCOMPARE(app->liveRow(), 4);
        QCOMPARE(app->nextText(), QString("ending"));
        lib.setArrangementGroups(f, arr, {g[0], g[2], g[1], g[3]});
        QCOMPARE(app->liveRow(), 2);
        lib.setArrangementGroups(f, arr, {g[0], g[1], g[2], g[1], g[3]});
        QCOMPARE(app->liveRow(), 3);
        app->trigger(f, 1, 1);
        lib.setArrangementGroups(f, arr, {g[0], g[2], g[1], g[3]});                  // this chorus is gone, the other one is not
        QCOMPARE(app->liveText(), QString("chorus"));
        QCOMPARE(app->liveRow(), -1);
        QCOMPARE(app->nextText(), QString("verse 2"));
        lib.setArrangementGroups(f, arr, {g[0], g[1], g[2], g[1], g[3]});            // put back
        QCOMPARE(app->liveRow(), 1);
        // Go To Next follows the occurrence too, and the edit does not stop it
        Actions::instance()->setGoToNext(f, 1, 0.2, "next");
        app->trigger(f, 1, 3);
        ops.duplicateSlide(f, 0);
        QTRY_COMPARE_WITH_TIMEOUT(app->liveText(), QString("ending"), 3000);
        // the slide with the running time is deleted: it goes on to the one after it
        app->trigger(f, 1, app->live().order().indexOf(1));
        ops.deleteSlide(f, 1);
        QCOMPARE(app->liveText(), QString("chorus"));
        QTRY_COMPARE_WITH_TIMEOUT(app->liveText(), QString("verse 2"), 3000);
        app->clearAll();
    }

    // a click's builds go on with the same slide
    void editsKeepTheBuilds()
    {
        auto *app = AppController::instance();
        SlideOps ops;
        const QString f = g_tmp->filePath("live-builds.pro");
        auto p = pro::newPresentation("Builds");
        for (const char *t : {"one", "two", "three"}) pro::addTextSlide(p, t);
        auto *e = pro::mutableSlideOf(p.mutable_cues(1))->mutable_base_slide()->mutable_elements(0);
        auto *b = e->mutable_build_in();
        pro::newUuid(b->mutable_uuid());
        *b->mutable_elementuuid() = e->element().uuid();
        b->set_start(rv::data::Slide::Element::Build::START_ON_CLICK);
        QVERIFY(pro::savePresentation(f, p));
        app->trigger(f, 1);
        app->next();                                             // the build
        QCOMPARE(app->liveCue(), 1);
        ops.deleteSlide(f, 0);
        QHash<int, render::ElementAnim> anim;
        QVERIFY(Builds::instance()->frame(f, app->liveSlide(), &anim));
        QCOMPARE(anim.size(), 1);
        app->previous();                                         // the build again, not the slide before
        QCOMPARE(app->liveText(), QString("two"));
        app->next();
        QCOMPARE(app->liveText(), QString("two"));
        app->next();
        QCOMPARE(app->liveText(), QString("three"));
        app->clearAll();
    }

    void editsKeepTheAnnouncement()
    {
        auto *app = AppController::instance();
        auto *s = Screens::instance();
        auto *act = Actions::instance();
        auto *store = DocStore::instance();
        SlideOps ops;
        const QString f = g_tmp->filePath("live-ann.pro");
        auto p = pro::newPresentation("Loop");
        for (const char *t : {"one", "two", "three", "four"}) pro::addTextSlide(p, t);
        QVERIFY(pro::savePresentation(f, p));
        s->setDestination(f, true);
        for (int i = 0; i < 4; ++i) act->setGoToNext(f, i, 0.3, i == 3 ? "first" : "next");
        auto shown = [&] { const auto *x = store->slide(s->announcementPath(), s->announcementSlide()); return x ? pro::slideText(x->base_slide()) : QString(); };
        app->trigger(f, 1);
        QSignalSpy triggered(app, &AppController::cueTriggered);
        const int slide = s->announcementSlide();
        ops.deleteSlide(f, 0);
        QCOMPARE(shown(), QString("two"));
        QCOMPARE(s->announcementSlide(), slide);
        QCOMPARE(s->announcementCue(), 0);
        QCOMPARE(triggered.size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(shown(), QString("three"), 3000);      // the loop runs on
        ops.deleteSlide(f, s->announcementCue());
        QCOMPARE(shown(), QString("three"));
        QCOMPARE(s->announcementCue(), -1);
        QTRY_COMPARE_WITH_TIMEOUT(shown(), QString("four"), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(shown(), QString("two"), 3000);        // the first one now
        s->clearAnnouncements();
        QVERIFY(shown().isEmpty());
        s->nextAnnouncement();
        QCOMPARE(shown(), QString("two"));
        s->clearAnnouncements();
    }

    void stageOnlyKeepsTheAudienceSlide()
    {
        auto *app = AppController::instance();
        auto *s = Screens::instance();
        SlideOps ops;
        const QString f = g_tmp->filePath("live-stage.pro");
        auto p = pro::newPresentation("Stage");
        for (const char *t : {"one", "two", "three"}) pro::addTextSlide(p, t);
        QVERIFY(pro::savePresentation(f, p));
        auto shown = [&] { const auto *x = DocStore::instance()->slide(s->audiencePath(), s->audienceSlide()); return x ? pro::slideText(x->base_slide()) : QString(); };
        app->trigger(f, 1);
        s->setStageOnly(true);
        app->trigger(f, 2);
        ops.deleteSlide(f, 0);
        QCOMPARE(shown(), QString("two"));
        QCOMPARE(app->liveText(), QString("three"));
        ops.deleteSlide(f, 0);
        QCOMPARE(shown(), QString("two"));
        s->setStageOnly(false);
        QCOMPARE(shown(), QString("three"));
        app->clearAll();
    }

    void editsKeepTheSelection()
    {
        SlideOps ops;
        const QString f = g_tmp->filePath("live-select.pro");
        auto p = pro::newPresentation("Select");
        for (const char *t : {"one", "two", "three"}) pro::addTextSlide(p, t);
        QVERIFY(pro::savePresentation(f, p));
        SlidesModel m;
        m.setPath(f);
        ops.deleteSlide(f, 0);
        QCOMPARE(m.followed({0, 1, 2}), (QVariantList{0, 1}));
        ops.addSlide(f, "new", 0);
        QCOMPARE(m.followed({0, 1}), (QVariantList{0, 2}));
    }

    // Media, clear and transport actions of an announcement slide stay on the announcements layer.
    void announcementMedia()
    {
        auto *app = AppController::instance();
        auto *me = MediaEngine::instance();
        auto *act = Actions::instance();
        auto *s = Screens::instance();
        const QString song = g_tmp->filePath("annsong.pro"), ann = g_tmp->filePath("annloop.pro"), blue = g_tmp->filePath("worship.png"), red = g_tmp->filePath("announce.png");
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", song) && QFile::copy(FIXTURES "/pro7/Plain Song.pro", ann));
        for (const auto &[f, c] : {std::pair{blue, Qt::blue}, {red, Qt::red}}) { QImage i(16, 9, QImage::Format_RGB32); i.fill(QColor(c)); QVERIFY(i.save(f)); }
        auto clear = [](int layer) { QVariantMap m = Actions::newAction("clear"); m["layer"] = layer; return m; };
        act->setSlideActions(song, 0, {Actions::toMap(mediacue::make(blue))});
        act->setSlideActions(ann, 0, {Actions::toMap(mediacue::make(red, true))});
        act->setSlideActions(ann, 1, {clear(rv::data::Action::ClearType::CLEAR_TARGET_LAYER_BACKGROUND)});
        s->setDestination(ann, true);
        auto shown = [&] { return QFileInfo(me->current()["file"].toString()).fileName(); };
        auto announced = [&] { return QFileInfo(me->announcement()["file"].toString()).fileName(); };
        QSignalSpy media(me, &MediaEngine::currentChanged);
        app->trigger(song, 0);
        QCOMPARE(shown(), QString("worship.png"));
        QVERIFY(announced().isEmpty());
        const auto changes = media.size();
        app->trigger(ann, 0);
        QCOMPARE(announced(), QString("announce.png"));
        QVERIFY(me->announcement()["foreground"].toBool());
        QVERIFY(me->announcement()["channel"].toInt() >= 2);
        app->clearMedia();                       // Clear Media: not the announcement's
        QVERIFY(shown().isEmpty());
        QCOMPARE(announced(), QString("announce.png"));
        app->trigger(song, 0);
        const auto now = media.size();
        app->trigger(ann, 1);                    // its own clear action
        QVERIFY(announced().isEmpty());
        QCOMPARE(shown(), QString("worship.png"));
        app->trigger(ann, 0);
        emit app->clearRequested("announcements");
        QVERIFY(announced().isEmpty());
        QCOMPARE(shown(), QString("worship.png"));
        QCOMPARE(app->livePath(), song);
        QCOMPARE(media.size(), now);             // nobody was told that the Media layer changed
        QVERIFY(now > changes);
        app->trigger(ann, 0);
        app->clearAll();
        QVERIFY(announced().isEmpty() && shown().isEmpty());
        // a normal presentation that an action puts on the layer
        s->setDestination(ann, false);
        QTest::qWait(10);
        emit act->externalAction("announcementsPresentation", {{"path", ann}});
        QCOMPARE(s->announcementCue(), pro::slidesInOrder(*DocStore::instance()->get(ann))[0].cueIndex);
        QCOMPARE(announced(), QString("announce.png"));
        QVERIFY(shown().isEmpty());
        app->clearAll();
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

    void mediaCueMap()
    {
        const QString img = g_tmp->filePath("pic.png");
        QImage(64, 36, QImage::Format_RGB32).save(img);
        auto a = mediacue::make(img, true);
        QCOMPARE(mediacue::toMap(a)["foreground"].toBool(), true);
        QVERIFY(!mediacue::toMap(a)["video"].toBool());
        const QString vid = g_tmp->filePath("v.mp4");
        { QFile f(vid); QVERIFY(f.open(QIODevice::WriteOnly)); }
        auto v = mediacue::make(vid);
        const QVariantMap want{{"foreground", true}, {"scaling", "stretch"}, {"blur", true}, {"align", 3}, {"flipH", true}, {"rotation", 90}, {"behavior", 2}, {"loopCount", 4},
                               {"softLoop", true}, {"softLoopDuration", 0.5}, {"retrigger", 2}, {"end", 3}, {"in", 1.5}, {"out", 4.0}, {"rate", 1.5}, {"volume", 0.25},
                               {"fadeIn", true}, {"fadeInDuration", 0.75}, {"fadeOut", true}, {"fadeOutDuration", 2.0}, {"delay", 1.0}, {"name", "Renamed"}, {"crop", true}, {"cropL", 10}};
        for (auto it = want.begin(); it != want.end(); ++it) QVERIFY2(mediacue::set(&v, it.key(), it.value()), qPrintable(it.key()));
        rv::data::Action back;
        QVERIFY(back.ParseFromString(v.SerializeAsString()));
        const QVariantMap m = mediacue::toMap(back);
        for (auto it = want.begin(); it != want.end(); ++it) QVERIFY2(m[it.key()].toString() == it.value().toString(), qPrintable(it.key() + " " + m[it.key()].toString()));
        QVERIFY(!mediacue::set(&v, "nonsense", 1));
        QVERIFY(mediacue::set(&v, "transition", Transitions::make("ripple", 1.5)));
        QCOMPARE(mediacue::toMap(v)["transition"].toMap()["type"].toString(), QString("ripple"));
        // fade colour and out-of-range values
        QCOMPARE(QColor(Transitions::normalized({{"type", "fade"}, {"duration", 1}, {"color", "#E5484D"}})["color"].toString()), QColor("#E5484D"));
        QVERIFY(Transitions::normalized({{"type", "dissolve"}, {"duration", 1e9}})["duration"].toDouble() < 1000);
        // effects survive, foreign ones too
        google::protobuf::RepeatedPtrField<rv::data::Effect> fx;
        fx.Add()->set_render_id("00000000-0000-4000-8000-000000000001");
        QVariantList l = mediafx::toList(fx);
        QCOMPARE(l[0].toMap()["mode"].toInt(), 0);
        QVariantMap first = mediafx::types().first().toMap();
        first["enabled"] = true; first["amount"] = 0.8;
        l.prepend(first);
        mediafx::fromList(l, &fx);
        QCOMPARE(fx.size(), 2);
        QCOMPARE(fx[1].render_id(), std::string("00000000-0000-4000-8000-000000000001"));
        QVERIFY(qAbs(mediafx::toList(fx)[0].toMap()["amount"].toDouble() - 0.8) < 1e-3);
    }

    void fadeLevels()
    {
        const QVariantMap c{{"fadeIn", true}, {"fadeInDuration", 1.0}, {"fadeOut", true}, {"fadeOutDuration", 2.0}, {"in", 1.0}};
        QCOMPARE(MediaEngine::fadeLevel(c, 1.5, 10, true, true), 0.5);
        QCOMPARE(MediaEngine::fadeLevel(c, 1.5, 10, false, true), 1.0);   // later passes do not fade in
        QCOMPARE(MediaEngine::fadeLevel(c, 9, 10, true, true), 0.5);
        QCOMPARE(MediaEngine::fadeLevel(c, 9, 10, true, false), 1.0);     // will loop
        QCOMPARE(MediaEngine::fadeLevel(c, 12, 10, true, true), 0.0);
    }

    void mediaPlaylists()
    {
        auto *b = MediaPlaylists::instance();
        const QString folder = b->createPlaylist("Folder", "folder"), a = b->createPlaylist("A", "playlist", folder), c = b->createPlaylist("C");
        b->setCurrent(a);
        QStringList names;
        for (const char *n : {"one", "two", "three"}) { const QString f = g_tmp->filePath(QString(n) + ".png"); QImage(8, 8, QImage::Format_RGB32).save(f); names << f; }
        b->addFiles({QUrl::fromLocalFile(names[0]), QUrl::fromLocalFile(names[1]), QUrl::fromLocalFile(names[2]), QUrl("https://example.com/x.png")});
        QTRY_COMPARE(b->items().size(), 3);
        b->moveItems({0}, 2);
        b->setItem(1, "foreground", true);
        b->moveToPlaylist({0}, c);
        b->setItem(99, "foreground", true);  // out of range: ignored
        b->moveItems({-1}, 5);
        QCOMPARE(b->items().size(), 2);
        rv::data::PlaylistDocument d;
        QFile f(g_tmp->filePath("root/Configuration/Media"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(d.ParseFromString(f.readAll().toStdString()));
        QCOMPARE(d.type(), rv::data::PlaylistDocument::TYPE_MEDIA);
        // onto a slide: one media action, its settings editable there
        const QString path = g_tmp->filePath("slide.pro");
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", path);
        b->addToSlide(path, 0, 0);
        QCOMPARE(b->slideMedia(path, 0)["file"].toString(), b->items()[0].toMap()["file"].toString());
        b->setSlideMedia(path, 0, "scaling", "stretch");
        DocStore::instance()->forget(path);
        QCOMPARE(b->slideMedia(path, 0)["scaling"].toString(), QString("stretch"));
        // smart playlist: follows its folder
        QDir().mkpath(g_tmp->filePath("smart"));
        QFile::copy(names[0], g_tmp->filePath("smart/first.png"));
        b->setCurrent(b->createPlaylist("Smart", "smart", {}, QUrl::fromLocalFile(g_tmp->filePath("smart"))));
        QTRY_COMPARE(b->items().size(), 1);
        QFile::copy(names[1], g_tmp->filePath("smart/second.png"));
        QTRY_COMPARE(b->items().size(), 2);
        b->deletePlaylist(folder);
        for (const auto &p : b->playlists()) QVERIFY(p.toMap()["uuid"] != a);
    }

    void mediaPlayback()
    {
        const QString f1 = clip("one.mp4", 3), f2 = clip("two.mp4", 3);
        if (f1.isEmpty() || f2.isEmpty()) QSKIP("ffmpeg is not installed");
        auto *me = MediaEngine::instance();
        me->setVolume(0);
        Transitions::instance()->setGlobal("media", Transitions::make("dissolve", 0.5));
        QSignalSpy ended(me, &MediaEngine::mediaEnded);
        auto a = mediacue::make(f1);
        for (const auto &[k, v] : QVariantMap{{"in", 1.0}, {"out", 1.6}, {"behavior", 2}, {"loopCount", 2}, {"end", 0}}.asKeyValueRange()) mediacue::set(&a, k, v);
        me->playCue(a);
        QTRY_VERIFY(!me->current().isEmpty());
        qint64 lo = 1e9, hi = 0;
        QElapsedTimer t;
        t.start();
        while (ended.isEmpty() && t.elapsed() < 6000) { QTest::qWait(5); lo = std::min(lo, me->position()); hi = std::max(hi, me->position()); }
        QCOMPARE(ended.size(), 1);
        QVERIFY2(t.elapsed() > 1000 && t.elapsed() < 3000, qPrintable(QString::number(t.elapsed())));   // two passes of 0.6 s
        QVERIFY2(lo >= 900 && hi <= 1800, qPrintable(QString("%1..%2").arg(lo).arg(hi)));
        QVERIFY(!me->playing());
        // the next video comes on the other decoder and the first is still there during the transition
        const int ch = me->current()["channel"].toInt();
        auto b = mediacue::make(f2);
        mediacue::set(&b, "end", 2);          // stop on clear
        mediacue::set(&b, "behavior", 0);    // backgrounds loop by default
        mediacue::set(&b, "out", 1.0);
        me->playCue(b);
        QTRY_VERIFY(me->current()["uuid"].toString() == mediacue::toMap(b)["uuid"].toString());
        QCOMPARE(me->current()["channel"].toInt(), 1 - ch);
        QTRY_VERIFY_WITH_TIMEOUT(me->current().isEmpty(), 4000);
        QVERIFY(AppController::instance()->mediaSource().isEmpty());
    }

    // A loop of videos with Go To Next after each, and a timed slide, while a song with its own video is live.
    void announcementVideoLoop()
    {
        const QString back = clip("back.mp4", 2), f = clip("lobby.mp4", 1);
        if (back.isEmpty() || f.isEmpty()) QSKIP("ffmpeg is not installed");
        auto *app = AppController::instance();
        auto *me = MediaEngine::instance();
        auto *act = Actions::instance();
        auto *s = Screens::instance();
        me->setVolume(0);
        const QString song = g_tmp->filePath("vsong.pro"), ann = g_tmp->filePath("vloop.pro");
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", song) && QFile::copy(FIXTURES "/pro7/Plain Song.pro", ann));
        const auto order = pro::slidesInOrder(*DocStore::instance()->get(ann));
        const int a = order[0].cueIndex, b = order[1].cueIndex;
        act->setSlideActions(song, 0, {Actions::toMap(mediacue::make(back))});     // a background: loops
        auto video = mediacue::make(f, true);
        mediacue::set(&video, "end", 2);          // stop on clear: gone when it ends, and the loop still goes on
        act->setSlideActions(ann, a, {Actions::toMap(video)});
        act->setGoToNext(ann, a, 0, "next", true);
        act->setGoToNext(ann, b, 0.3, "first");
        s->setDestination(ann, true);
        app->trigger(song, 0);
        QTRY_VERIFY(me->playing());
        const int id = me->current()["id"].toInt();
        app->trigger(ann, a);
        QTRY_VERIFY(me->announcementPlaying());
        QVERIFY(me->announcementDuration() > 900);
        QTRY_VERIFY(me->announcementPosition() > 200);
        // its own transport
        me->togglePlay("announcements");
        QVERIFY(!me->announcementPlaying() && me->playing());
        const qint64 at = me->announcementPosition();
        QTest::qWait(300);
        QCOMPARE(me->announcementPosition(), at);
        QCOMPARE(s->announcementCue(), a);
        for (const bool lobby : {true, false}) {   // a countdown on a stage screen follows the one it names
            rv::data::Slide stage;
            auto *el = stage.add_elements();
            el->mutable_element()->mutable_text()->set_rtf_data(rtf::replaceText({}, "x").toStdString());
            using VC = rv::data::Slide::Element::DataLink::VideoCountdown;
            auto *vc = el->add_data_links()->mutable_video_countdown();
            vc->set_video_countdown_source(lobby ? VC::VIDEO_COUNTDOWN_SOURCE_ANNOUNCEMENT : VC::VIDEO_COUNTDOWN_SOURCE_PRESENTATION);
            vc->mutable_timer_format()->set_millisecond(rv::data::Timer::Format::STYLE_LONG);   // hundredths
            const auto left = [&] { return me->remaining(lobby ? "announcements" : "media") / 10; };
            const qint64 before = left();
            StageLayouts::resolve(&stage);
            const int shown = rtf::toPlainText(QByteArray::fromStdString(stage.elements(0).element().text().rtf_data())).trimmed().toInt();
            if (lobby) QCOMPARE(shown, int(before));   // paused
            else QVERIFY2(shown > 0 && shown <= 200, qPrintable(QString::number(shown)));
        }
        me->togglePlay("announcements");
        QTRY_COMPARE_WITH_TIMEOUT(s->announcementCue(), b, 5000);     // the video ended
        QTRY_COMPARE_WITH_TIMEOUT(s->announcementCue(), a, 3000);     // the time was over
        QTRY_VERIFY(me->announcementPlaying());
        QCOMPARE(app->livePath(), song);
        QCOMPARE(app->liveCue(), 0);
        QCOMPARE(me->current()["id"].toInt(), id);
        QVERIFY(me->playing());
        s->clearAnnouncements();
        QVERIFY(me->announcement().isEmpty() && !me->announcementPlaying());
        QTRY_COMPARE_WITH_TIMEOUT(me->audioSources()[3].first->playbackState(), QMediaPlayer::StoppedState, 3000);   // nothing is decoded for it any more
        QTRY_COMPARE_WITH_TIMEOUT(me->audioSources()[4].first->playbackState(), QMediaPlayer::StoppedState, 3000);
        QVERIFY(me->playing());
        app->clearAll();
    }

    static QString wav(const QString &name, double seconds, float left = 0)   // stereo, silent unless `left`
    {
        const quint32 rate = 8000, frames = quint32(rate * seconds), n = frames * 4;
        QByteArray b;
        QDataStream d(&b, QIODevice::WriteOnly);
        d.setByteOrder(QDataStream::LittleEndian);
        d.writeRawData("RIFF", 4); d << quint32(36 + n); d.writeRawData("WAVEfmt ", 8);
        d << quint32(16) << quint16(1) << quint16(2) << rate << rate * 4 << quint16(4) << quint16(16);
        d.writeRawData("data", 4); d << n;
        for (quint32 i = 0; i < frames; ++i) d << qint16(32767 * left * std::sin(i * 0.35)) << qint16(0);
        const QString file = g_tmp->filePath(name);
        QFile f(file);
        return f.open(QIODevice::WriteOnly) && f.write(b) == b.size() ? file : QString();
    }
    static rv::data::Action soundCue(const QString &file, const QVariantMap &values)
    {
        rv::data::Action a;
        pro::newUuid(a.mutable_uuid());
        a.set_type(rv::data::Action::ACTION_TYPE_MEDIA);
        a.mutable_media()->mutable_audio();
        pro::setFileUrl(a.mutable_media()->mutable_element()->mutable_url(), file);
        for (const auto &[k, v] : values.asKeyValueRange()) mediacue::set(&a, k, v);
        return a;
    }

    void audioCueFields()
    {
        // as the original writes one, with things that are not shown here
        auto a = soundCue(wav("fields.wav", 0.1), {});
        auto *el = a.mutable_media()->mutable_element();
        el->mutable_metadata()->set_artist("Somebody");
        auto *props = el->mutable_audio()->mutable_audio();
        props->set_volume(0.8);
        props->add_audio_channels()->set_volume(0.3);
        el->mutable_audio()->mutable_transport()->set_play_rate(1);
        el->mutable_audio()->mutable_transport()->set_end_point(9);
        const std::string before = a.SerializeAsString();
        const QVariantMap want{{"in", 1.5}, {"out", 7.25}, {"rate", 1.25}, {"volume", 0.4}, {"delay", 2.0}, {"fadeIn", true}, {"fadeInDuration", 0.5}, {"fadeOut", true}, {"fadeOutDuration", 3.0},
                               {"behavior", 2}, {"loopCount", 4}, {"loopTime", 30.0}, {"sound", true}};
        for (const auto &[k, v] : want.asKeyValueRange()) QVERIFY2(mediacue::set(&a, k, v), qPrintable(k));
        QVERIFY(!mediacue::set(&a, "scaling", "fill") && !mediacue::set(&a, "in", qQNaN()));
        rv::data::Action b;
        QVERIFY(b.ParseFromString(a.SerializeAsString()));
        const QVariantMap m = mediacue::toMap(b);
        QVERIFY(m["audio"].toBool() && !m["video"].toBool());
        for (const auto &[k, v] : want.asKeyValueRange()) QVERIFY2(m[k] == v, qPrintable(k));
        const auto &t = b.media().element().audio().transport();   // where the original keeps them
        QCOMPARE(t.in_point(), 1.5);
        QCOMPARE(t.out_point(), 7.25);
        QCOMPARE(b.media().element().audio().audio().volume(), 0.4);
        QCOMPARE(b.media().audio().times_to_loop(), 4u);
        QCOMPARE(b.media().element().audio().audio().audio_channels(0).volume(), 0.3);
        QVERIFY(!b.media().element().has_video() && !b.media().element().has_image());
        for (const auto &[k, v] : QVariantMap{{"in", 0}, {"out", 0}, {"rate", 1}, {"volume", 0.8}, {"delay", 0}, {"fadeIn", false}, {"fadeInDuration", 0}, {"fadeOut", false}, {"fadeOutDuration", 0},
                                              {"behavior", 0}, {"sound", false}}.asKeyValueRange()) mediacue::set(&b, k, v);
        b.mutable_media()->mutable_audio()->clear_times_to_loop(); b.mutable_media()->mutable_audio()->clear_loop_time();
        b.mutable_media()->mutable_element()->mutable_audio()->mutable_transport()->clear_times_to_loop();
        b.mutable_media()->mutable_element()->mutable_audio()->mutable_transport()->clear_loop_time();
        QVERIFY(b.SerializeAsString() == before);
        // one that says nothing about its sound plays at full volume and normal speed
        const QVariantMap plain = mediacue::toMap(soundCue(wav("fields.wav", 0.1), {}));
        QCOMPARE(plain["volume"].toDouble(), 1.0);
        QCOMPARE(plain["rate"].toDouble(), 1.0);
    }

    void audioCuePlayback()
    {
        const QString f = wav("cue.wav", 3);
        auto *me = MediaEngine::instance();
        QAudioOutput *out = me->audioSources()[2].second;
        QSignalSpy ended(me, &MediaEngine::audioEnded);
        struct Run { qint64 ms, lo = 1e9, hi = 0; };
        auto play = [&](const QVariantMap &values) {
            ended.clear();
            me->playSound(soundCue(f, values), false);
            (void)QTest::qWaitFor([&] { return me->audioPlaying(); });
            Run r;
            QElapsedTimer t;
            t.start();
            while (ended.isEmpty() && t.elapsed() < 6000) { QTest::qWait(5); r.lo = std::min(r.lo, me->audioPosition()); r.hi = std::max(r.hi, me->audioPosition()); }
            r.ms = t.elapsed();
            return r;
        };
        auto fits = [&](const Run &r, qint64 ms, qint64 lo, qint64 hi) {
            const bool ok = ended.size() == 1 && r.ms > ms - 250 && r.ms < ms + 700 && r.lo >= lo - 60 && r.hi <= hi + 200;
            if (!ok) qWarning() << ended.size() << r.ms << r.lo << r.hi;
            return ok;
        };
        QVERIFY(fits(play({{"in", 1.0}, {"out", 1.6}}), 600, 1000, 1600));
        QVERIFY(!me->audioPlaying());
        QVERIFY(fits(play({{"in", 0.5}, {"out", 2.5}, {"rate", 2.5}}), 800, 500, 2500));
        QVERIFY(fits(play({{"in", 1.0}, {"out", 1.5}, {"behavior", 2}, {"loopCount", 2}}), 1000, 1000, 1500));
        QVERIFY(fits(play({{"in", 1.0}, {"out", 1.5}, {"behavior", 3}, {"loopTime", 1}}), 1000, 1000, 1500));   // the pass that runs when the time is over is played to its end
        QVERIFY(fits(play({{"in", 2.4}}), 600, 2400, 3000));   // no out point: the end of the file
        // play after the end starts again at the in point
        me->togglePlay("audio");
        QTRY_VERIFY(me->audioPlaying() && me->audioPosition() >= 2400 && me->audioPosition() < 2900);

        // volume: the operator's, the cue's and the fades together (the file is silent)
        me->setAudioVolume(0.5);
        const auto fading = soundCue(f, {{"volume", 0.5}, {"fadeIn", true}, {"fadeInDuration", 1.0}, {"fadeOut", true}, {"fadeOutDuration", 0.8}});
        me->playSound(fading, false);
        QTRY_VERIFY(me->audioPlaying());
        QVERIFY2(out->volume() < 0.1, qPrintable(QString::number(out->volume())));
        QTRY_VERIFY(out->volume() > 0.05 && out->volume() < 0.2);
        QTRY_COMPARE(out->volume(), 0.25f);
        QCOMPARE(me->audioVolume(), 0.5);
        me->toEnd("audio", 1000);
        QTRY_VERIFY(out->volume() < 0.15);
        QTRY_COMPARE(ended.size(), 1);

        // edits reach a cue on air; transport stays inside the points
        auto loop = soundCue(f, {{"behavior", 1}});
        me->playSound(loop, false);
        QTRY_VERIFY(me->audioPlaying());
        QTRY_COMPARE(out->volume(), 0.5f);
        mediacue::set(&loop, "volume", 0.2);
        mediacue::set(&loop, "in", 1.0);
        mediacue::set(&loop, "out", 2.0);
        me->refreshCue(loop);
        QTRY_COMPARE(out->volume(), 0.1f);
        me->togglePlay("audio");
        me->toEnd("audio", 90000);   // longer than the clip
        QTRY_COMPARE(me->audioPosition(), 1000);
        me->toEnd("audio", 400);
        QTRY_COMPARE(me->audioPosition(), 1600);
        QCOMPARE(me->remaining("audio"), 400);
        me->skip("audio", -15000);
        QTRY_COMPARE(me->audioPosition(), 1000);
        // a sound effect plays over it, with its own settings
        me->togglePlay("audio");
        QTRY_VERIFY(me->audioPlaying());
        ended.clear();
        QElapsedTimer t;
        me->playSound(soundCue(f, {{"sound", true}, {"in", 1.0}, {"out", 1.5}}), true);
        QTRY_VERIFY(me->effectPlaying());
        t.start();
        QTRY_VERIFY(!me->effectPlaying());
        QVERIFY2(t.elapsed() < 1900, qPrintable(QString::number(t.elapsed())));   // half a second; to the end of the file it would be two
        QVERIFY(me->audioPlaying() && ended.isEmpty());
        AppController::instance()->clearAudio();
        QVERIFY(!me->audioPlaying());
        me->setAudioVolume(1);
    }

    void audioMeters()
    {
        const QString f = wav("tone.wav", 3, 0.5f);
        auto *me = MediaEngine::instance();
        const auto src = me->audioSources()[2];
        QObject heardContext;
        auto left = [&] { return me->audioPeaks()[0].toDouble(); };
        // on the real output, muted: the tap is put in while it plays and hears the tone, the meter shows what the operator hears
        src.second->setMuted(true);
        me->playSound(soundCue(f, {{"behavior", 1}}), false);
        QTRY_VERIFY(me->audioPlaying());
        QVERIFY(!src.first->audioBufferOutput());   // nobody looks: nothing is measured
        float heard = 0;
        connect(me->tap(2), &QAudioBufferOutput::audioBufferReceived, &heardContext, [&heard](const QAudioBuffer &b) { for (qsizetype i = 0; i < b.sampleCount(); ++i) heard = std::max(heard, b.constData<float>()[i]); });
        me->setMetering(true);
        QTRY_VERIFY(heard > 0.45f && heard < 0.55f);
        QTest::qWait(80);
        QCOMPARE(left(), 0.0);
        AppController::instance()->clearAudio();
        src.second->setMuted(false);
        // decoded for the meters, sent to no speaker
        src.first->setAudioOutput(nullptr);
        me->hold(2, MediaEngine::Recorder, true);
        me->playSound(soundCue(f, {{"behavior", 1}}), false);
        QSignalSpy shown(me, &MediaEngine::audioPeaksChanged);
        QTRY_VERIFY2(qAbs(left() - 0.5) < 0.05, qPrintable(QString::number(left())));
        QVERIFY(me->audioPeaks()[1].toDouble() < 0.001);
        // as heard: after the volume
        me->setAudioVolume(0.2);
        QTRY_VERIFY2(qAbs(left() - 0.1) < 0.02, qPrintable(QString::number(left())));
        src.second->setMuted(true);
        QTRY_COMPARE(left(), 0.0);
        src.second->setMuted(false);
        QTRY_VERIFY(left() > 0.05);
        shown.clear();
        QTest::qWait(500);
        QVERIFY2(shown.size() <= 15, qPrintable(QString::number(shown.size())));
        // Capture listens to the same tap and leaves it to the meters
        me->hold(2, MediaEngine::Recorder, false);
        QCOMPARE(src.first->audioBufferOutput(), me->tap(2));
        me->togglePlay("audio");
        QTRY_COMPARE(left(), 0.0);
        QVERIFY(!src.first->audioBufferOutput());
        me->setMetering(false);
        AppController::instance()->clearAudio();
        me->setAudioVolume(1);
        src.first->setAudioOutput(src.second);
    }

    void audioBinCues()
    {
        const QString f = wav("bin.wav", 2), g = wav("other.wav", 1);
        auto *ab = AudioPlaylists::instance();
        auto *me = MediaEngine::instance();
        const QString one = ab->createPlaylist("Walk-in"), empty = ab->createPlaylist("Empty");
        ab->setCurrentPlaylist(one);
        ab->addFiles({QUrl::fromLocalFile(f), QUrl::fromLocalFile(g)});
        auto row = [&](const QString &id) { for (const auto &p : ab->playlists()) if (p.toMap()["uuid"] == id) return p.toMap(); return QVariantMap(); };
        QTRY_VERIFY(row(one)["known"].toBool());
        QCOMPARE(row(one)["count"].toInt(), 2);
        QCOMPARE(row(one)["duration"].toLongLong(), 3000);
        QCOMPARE(row(empty)["duration"].toLongLong(), 0);
        ab->setTrack(0, "in", 0.5);
        ab->setTrack(0, "out", 1.0);
        ab->setTrack(1, "rate", 2);
        QCOMPARE(row(one)["duration"].toLongLong(), 1000);
        QCOMPARE(ab->tracks()[0].toMap()["duration"].toLongLong(), 500);
        QCOMPARE(ab->tracks()[0].toMap()["length"].toDouble(), 2.0);
        ab->setTrack(0, "name", "Intro");
        rv::data::PlaylistDocument d;
        QVERIFY(ctl::load("Audio", d));
        const auto &it = d.root_node().playlists().playlists(0).items().items(0);
        QCOMPARE(it.name(), std::string("Intro"));
        QCOMPARE(it.cue().actions(0).media().element().audio().transport().out_point(), 1.0);
        // the out point ends the track: the next one follows
        ab->setBehavior("next");
        ab->play(0);
        const QString second = ab->tracks()[1].toMap()["uuid"].toString();
        QTRY_COMPARE_WITH_TIMEOUT(ab->playingTrack(), second, 2000);
        AppController::instance()->clearAudio();
        // the delay; clearing meanwhile cancels it
        ab->setBehavior("stop");
        ab->setTrack(0, "delay", 0.3);
        ab->play(0);
        AppController::instance()->clearAudio();
        QTest::qWait(400);
        QVERIFY(AppController::instance()->audioSource().isEmpty());
        ab->play(0);
        QVERIFY(ab->playingTrack().isEmpty());
        QTRY_VERIFY(me->audioPlaying());
        QTRY_VERIFY(ab->playingTrack().isEmpty());   // over
        AppController::instance()->clearAudio();
        // the file of the second track is gone: the third follows
        const QString gone = wav("gone.wav", 1), last = wav("last.wav", 2), run = ab->createPlaylist("Runs on");
        ab->setCurrentPlaylist(run);
        ab->addFiles({QUrl::fromLocalFile(g), QUrl::fromLocalFile(gone), QUrl::fromLocalFile(last)});
        ab->setTrack(0, "rate", 2);
        ab->setBehavior("next");
        QVERIFY(QFile::remove(gone));
        const QString third = ab->tracks()[2].toMap()["uuid"].toString();
        ab->play(0);
        QTRY_COMPARE_WITH_TIMEOUT(ab->playingTrack(), third, 2500);
        ab->play(0);
        ab->next();
        QCOMPARE(ab->playingTrack(), third);
        QVERIFY(QFile::remove(last));
        ab->play(0);
        QVERIFY(!ab->playingTrack().isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(ab->playingTrack().isEmpty(), 2500);   // none is left: nothing is shown as playing
        AppController::instance()->clearAudio();
        ab->deletePlaylist(run);
        ab->deletePlaylist(one); ab->deletePlaylist(empty);
    }

    void backgroundsStepInThePlaylistOnAir()
    {
        auto *b = MediaPlaylists::instance();
        auto fill = [&](const QString &name, const QByteArray &letters) {
            const QString pl = b->createPlaylist(name);
            QVariantList files;
            for (char c : letters) { const QString f = g_tmp->filePath(QString("s_%1.png").arg(c)); QImage(8, 8, QImage::Format_RGB32).save(f); files << QUrl::fromLocalFile(f); }
            b->addFiles(files);
            return pl;
        };
        const QString one = fill("Playing", "abcd");
        QTRY_COMPARE(b->items().size(), 4);
        const QString two = fill("Preparing", "xy");
        QTRY_COMPARE(b->items().size(), 2);
        const auto restore = qScopeGuard([&] { AppController::instance()->clearAll(); b->deletePlaylist(one); b->deletePlaylist(two); });
        auto live = [] { return QFileInfo(MediaEngine::instance()->current()["file"].toString()).completeBaseName().right(1); };
        b->setCurrent(one); b->trigger(0);
        QTRY_COMPARE(live(), QString("a"));
        b->setCurrent(two);                 // looking at another one
        b->step(1);
        QTRY_COMPARE(live(), QString("b"));
        QCOMPARE(b->current(), two);
        b->step(-1); b->step(-1);
        QTRY_COMPARE(live(), QString("d")); // round the end
        b->setCurrent(one); b->trigger(2);
        b->removeItems({0, 2});             // a, and c which is on air
        b->setCurrent(two);
        b->step(1);
        QTRY_COMPARE(live(), QString("d"));
        b->setCurrent(one); b->trigger(1);
        b->removeItems({1});
        b->step(-1);
        QTRY_COMPARE(live(), QString("b"));
        AppController::instance()->clearAll();
        b->setCurrent(two);
        b->step(1);                         // nothing on air: the one in view
        QTRY_COMPARE(live(), QString("x"));
    }

    void mediaItemsTogether()
    {
        auto *b = MediaPlaylists::instance();
        const QString other = b->createPlaylist("Other"), pl = b->createPlaylist("Many");
        QVariantList files;
        for (char c : QByteArray("abcdef")) { const QString f = g_tmp->filePath(QString("m_%1.png").arg(c)); QImage(8, 8, QImage::Format_RGB32).save(f); files << QUrl::fromLocalFile(f); }
        b->addFiles(files);
        QTRY_COMPARE(b->items().size(), 6);
        auto names = [&] { QString s; for (const auto &i : b->items()) s += i.toMap()["name"].toString().back(); return s; };
        const QString id = b->items()[4].toMap()["id"].toString();
        b->moveItems({3, 0}, 4);          // down: after it
        QCOMPARE(names(), QString("bceadf"));
        b->moveItems({4, 5}, 0);          // up: before it
        QCOMPARE(names(), QString("dfbcea"));
        b->moveItems({0, 1}, 1);          // onto itself
        b->moveItems({9, -1}, 0);
        QCOMPARE(names(), QString("dfbcea"));
        QCOMPARE(b->items()[4].toMap()["id"].toString(), id);
        b->setItems({0, 2, 77}, {{"foreground", true}, {"scaling", "stretch"}});
        for (int i = 0; i < 6; ++i) QCOMPARE(b->items()[i].toMap()["foreground"].toBool(), i == 0 || i == 2);
        b->duplicateItems({0, 1});
        QCOMPARE(names(), QString("dfdfbcea"));
        QSet<QString> ids;
        for (const auto &i : b->items()) ids << i.toMap()["id"].toString() << i.toMap()["uuid"].toString();
        QCOMPARE(ids.size(), 16);
        b->removeItems({3, 2, 3});
        QCOMPARE(names(), QString("dfbcea"));
        b->moveToPlaylist({5, 0, 2}, other);
        QCOMPARE(names(), QString("fce"));
        b->setCurrent(other);
        QCOMPARE(names(), QString("dba"));
        const QString folder = b->createPlaylist("Shut", "folder"), inside = b->createPlaylist("Inside", "playlist", folder);
        b->toggleExpanded(folder);
        auto has = [](const QVariantList &l, const QString &id) { return std::any_of(l.begin(), l.end(), [&](const QVariant &p) { return p.toMap()["uuid"] == id; }); };
        QVERIFY(!has(b->playlists(), inside) && has(b->allPlaylists(), inside) && !has(b->allPlaylists(), folder));
        for (const QString &u : {other, pl, folder}) b->deletePlaylist(u);
    }

    void videoInsideSlides()
    {
        const QString f = clip("fill.mp4", 1);
        if (f.isEmpty()) QSKIP("ffmpeg is not installed");
        MediaEngine::instance()->setVolume(0);
        auto *sm = SlideMedia::instance();
        auto *lv = LiveVideo::instance();
        const QString id = lv->addInput("Fill", "openpresenter:test", "Test Signal");
        rv::data::Slide s;
        auto *film = s.add_elements()->mutable_element()->mutable_fill(), *cam = s.add_elements()->mutable_element()->mutable_fill();
        film->set_enable(true);
        pro::setFileUrl(film->mutable_media()->mutable_url(), f);
        film->mutable_media()->mutable_video()->mutable_transport()->set_playback_behavior(rv::data::Media::TransportProperties::PLAYBACK_BEHAVIOR_LOOP);
        cam->set_enable(true);
        cam->mutable_media()->mutable_live_video()->mutable_live_video()->mutable_video_device()->set_unique_id("openpresenter:test");
        auto running = [&] { return lv->inputs()[0].toMap()["running"].toBool(); };
        QVERIFY(!SlideMedia::still(cam->media()).isNull() && !running());   // a thumbnail starts nothing
        QCOMPARE(sm->frame(film->media()).size(), QSize(1, 1));
        QObject preview, output;
        sm->use(&preview, &s);
        sm->use(&output, &s);
        QVERIFY(running());
        QTRY_VERIFY(sm->frame(film->media()).width() > 1 && sm->frame(cam->media()).width() == 1280);
        QSignalSpy frames(sm, &SlideMedia::frameReady);
        QTest::qWait(1800);                                                    // longer than the clip: it loops
        frames.clear();
        QTRY_VERIFY(std::any_of(frames.cbegin(), frames.cend(), [&](const auto &a) { return a[0].toString() == f; }));
        sm->use(&preview, nullptr);
        QVERIFY(running());                                                    // an output still shows it
        sm->use(&output, nullptr);
        QVERIFY(!running());
        QCOMPARE(sm->frame(film->media()).size(), QSize(1, 1));
        lv->removeInput(id);
    }

    void liveVideoTestSignal()
    {
        auto *lv = LiveVideo::instance();
        const QString id = lv->addInput("Cam 1", "openpresenter:test", "Test Signal");
        QVERIFY(!lv->inputs()[0].toMap()["running"].toBool());   // adding an input does not start it
        QVideoSink sink;
        lv->attach(&sink, id);
        lv->show(id);
        QCOMPARE(lv->live(), id);
        QTRY_VERIFY(sink.videoFrame().isValid());
        emit AppController::instance()->clearRequested("livevideo");
        QVERIFY(lv->live().isEmpty());
        QTRY_VERIFY(!lv->inputs()[0].toMap()["running"].toBool());   // off once the transition is over
        // as a slide action
        const QString path = g_tmp->filePath("live.pro");
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", path);
        lv->addToSlide(path, 1, id);
        const auto &acts = DocStore::instance()->get(path)->cues(1).actions();
        Actions::instance()->runNow(acts[acts.size() - 1]);
        QCOMPARE(lv->live(), id);
        lv->clear();
        lv->show("no such input");
        QVERIFY(lv->live().isEmpty());
        const QString gone = lv->addInput("Gone", "nothing", "Unplugged");
        lv->show(gone);
        QVERIFY(lv->live().isEmpty() && !lv->inputs()[1].toMap()["error"].toString().isEmpty());
        lv->removeInput(gone);
        Screens::instance()->reload();
        QCOMPARE(lv->inputs().size(), 1);
    }

    // its slides belong to the playlist item it was started in; its sound starts again with every pass
    void timelineKeepsItsItemAndItsSound()
    {
        auto *tl = Timeline::instance();
        auto *app = AppController::instance();
        const QString one = g_tmp->filePath("item1.pro"), two = g_tmp->filePath("item2.pro");
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", one);
        QFile::copy(FIXTURES "/pro7/It Is Well.pro", two);
        app->clearAll();
        const QString was = app->currentPlaylist(), list = app->createPlaylist("With a timeline");
        app->setCurrentPlaylist(list);
        app->addToPlaylist(one);
        app->addToPlaylist(two);
        app->setSelectedItem(0);
        tl->set(one, "duration", 1.0);
        tl->set(one, "loop", true);
        tl->set(one, "audio", wav("short.wav", 0.3));
        tl->addSlide(one, 1, 0.4);
        tl->toggle(one);
        app->setSelectedItem(1);                      // looking at what comes next
        QTRY_COMPARE_WITH_TIMEOUT(app->liveCue(), 1, 2000);
        QCOMPARE(app->liveItem(), 0);
        auto *me = MediaEngine::instance();
        QTRY_VERIFY_WITH_TIMEOUT(!me->audioPlaying() && tl->state(one)["position"].toDouble() > 0.6, 2000);
        QTRY_VERIFY_WITH_TIMEOUT(me->audioPlaying(), 2000);
        QVERIFY(tl->state(one)["position"].toDouble() < 0.5);
        tl->stop(one);
        app->clearAll();
        app->deletePlaylist(list);
        app->setCurrentPlaylist(was);
    }

    void clearAllStopsTheTimeline()
    {
        auto *tl = Timeline::instance();
        auto *app = AppController::instance();
        const QString path = g_tmp->filePath("stops.pro");
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", path);
        app->clearAll();
        tl->set(path, "duration", 5.0);
        tl->addSlide(path, 1, 0.4);
        tl->toggle(path);
        app->clearAll();
        QVERIFY(!tl->state(path)["playing"].toBool());
        QTest::qWait(600);
        QCOMPARE(app->liveCue(), -1);                // its next cue brought nothing back
        // music somebody else started goes on when the timeline with its own sound stops
        tl->set(path, "audio", wav("own.wav", 3));
        tl->toggle(path);
        QVERIFY(!app->audioSource().isEmpty());
        const QString other = wav("other.wav", 3);
        app->triggerAudio(other);
        tl->stop(path);
        QCOMPARE(AppController::toLocalFile(app->audioSource()), AppController::toLocalFile(other));
        app->clearAll();
    }

    void timeline()
    {
        auto *tl = Timeline::instance();
        auto *app = AppController::instance();
        const QString path = g_tmp->filePath("tl.pro");
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", path);
        app->clearAll();
        QCOMPARE(tl->cues(path).size(), 0);
        // record two slides, a clear and media, triggered while it plays; a slide's own actions are not recorded
        tl->set(path, "duration", 0.5);
        tl->setRecording(path, true);
        app->trigger(path, 0);                      // not playing yet
        QCOMPARE(tl->cues(path).size(), 0);
        QSignalSpy shown(app, &AppController::cueTriggered);
        tl->toggle(path);
        QTest::qWait(100);
        app->trigger(path, 1);
        QTest::qWait(200);
        app->trigger(path, 2);
        QTest::qWait(400);                          // past the end: recording extends it
        app->clearSlide();
        QVERIFY(tl->state(path)["playing"].toBool());
        tl->stop(path);
        QCOMPARE(shown.size(), 2);                  // what was recorded did not run a second time
        QVERIFY(!tl->state(path)["recording"].toBool());
        QVariantList c = tl->cues(path);
        QCOMPARE(c.size(), 3);
        QCOMPARE(c[0].toMap()["cue"].toInt(), 1);
        QCOMPARE(c[2].toMap()["track"].toInt(), 3);
        QVERIFY(c[2].toMap()["time"].toDouble() > 0.6);
        // stored in the file, retimed and played back in order
        tl->move(path, c[0].toMap()["index"].toInt(), 0.35);
        tl->move(path, c[1].toMap()["index"].toInt(), 0.1);
        tl->move(path, c[2].toMap()["index"].toInt(), 0.7);   // recorded later than 0.9 on a slow computer
        tl->set(path, "duration", 0.9);
        tl->remove(path, 99);
        DocStore::instance()->forget(path);
        QCOMPARE(tl->cues(path)[0].toMap()["cue"].toInt(), 2);
        QList<int> played;
        const auto con = connect(app, &AppController::cueTriggered, this, [&](const QString &p, int i) { if (p == path) played << i; });
        tl->seek(path, 0);
        tl->toggle(path);
        QTRY_VERIFY_WITH_TIMEOUT(!tl->state(path)["playing"].toBool(), 3000);
        disconnect(con);
        QCOMPARE(played, (QList<int>{2, 1}));
        QCOMPARE(app->liveCue(), -1);               // the recorded clear
        QCOMPARE(tl->cues(path).size(), 3);         // playing back records nothing
        QCOMPARE(tl->state(path)["position"].toDouble(), 0.9);
        // a clear group can stop it
        tl->set(path, "loop", true);
        tl->toggle(path);
        QTest::qWait(1100);
        QVERIFY(tl->state(path)["playing"].toBool());
        emit app->clearRequested("presentationTimeline");
        QVERIFY(!tl->state(path)["playing"].toBool());
    }

    void markerActions()
    {
        const QString f = clip("marks.mp4", 2);
        if (f.isEmpty()) QSKIP("ffmpeg is not installed");
        MediaEngine::instance()->setVolume(0);
        QSignalSpy tab(Actions::instance(), &Actions::externalAction);
        auto a = mediacue::make(f);
        QVariantMap act = Actions::newAction("capture");
        act["start"] = false;    // harmless and visible from outside
        mediacue::set(&a, "markers", QVariantList{QVariantMap{{"time", 0.4}, {"name", "A"}, {"actions", QVariantList{act}}}, QVariantMap{{"time", 1.5}, {"name", "B"}, {"actions", QVariantList{act}}}});
        mediacue::set(&a, "behavior", 0);
        QVariantList marks = mediacue::toMap(a)["markers"].toList();
        QCOMPARE(marks[0].toMap()["actions"].toList().size(), 1);
        mediacue::set(&a, "markers", marks);
        MediaEngine::instance()->playCue(a);
        QTRY_COMPARE_WITH_TIMEOUT(tab.size(), 1, 3000);
        QVERIFY(MediaEngine::instance()->position() < 1400);
        QTRY_COMPARE_WITH_TIMEOUT(tab.size(), 2, 3000);
        MediaEngine::instance()->seek("media", 100);    // back and over the first again
        QTRY_COMPARE_WITH_TIMEOUT(tab.size(), 3, 3000);
        AppController::instance()->clearMedia();
    }

    void captureSound()
    {
        QList<QList<float>> q{{0.5f, 0.5f, 0.9f}, {0.5f, -0.5f}};
        const auto mix = Capture::mixDown(q, {1.f, 0.5f}, 4);
        QCOMPARE(mix, (QList<float>{0.75f, 0.25f, 0.9f, 0.f}));
        QVERIFY(q[0].isEmpty() && q[1].isEmpty());
        const QString f = clip("tone.mp4", 4);
        if (f.isEmpty()) QSKIP("ffmpeg is not installed");
        auto *me = MediaEngine::instance();
        for (const auto &s : me->audioSources()) s.second->setMuted(true);   // silent for us, still recorded
        me->setVolume(1);
        Transitions::instance()->setGlobal("media", Transitions::make("cut", 0));
        auto *c = Capture::instance();
        QDir().mkpath(g_tmp->filePath("sound"));
        c->set("folder", g_tmp->filePath("sound"));
        c->set("width", 320); c->set("height", 180); c->set("codec", 0);
        QQuickView v;
        auto *item = new RedItem;
        item->setSize({320, 180});
        item->setParentItem(v.contentItem());
        v.resize(320, 180);
        v.show();
        QVERIFY(QTest::qWaitForWindowExposed(&v));
        c->setSource(item);
        me->playCue(mediacue::make(f));
        QTRY_VERIFY(me->playing());
        if (!c->start()) QSKIP(qPrintable("no video encoder: " + c->error()));
        QTest::qWait(2000);
        QVERIFY2(c->active(), qPrintable(c->error()));
        c->stop();
        me->setVolume(0);
        AppController::instance()->clearMedia();
        for (const auto &s : me->audioSources()) s.second->setMuted(false);
        QProcess p;
        auto level = [&] {
            p.start("ffmpeg", {"-hide_banner", "-i", c->file(), "-af", "volumedetect", "-vn", "-f", "null", "-"});
            p.waitForFinished();
            static const QRegularExpression re("mean_volume: (-?[\\d.]+) dB");
            const auto m = re.match(QString::fromUtf8(p.readAllStandardError()));
            return m.hasMatch() ? m.captured(1).toDouble() : -999;
        };
        double db = -999;
        QTRY_VERIFY2((db = level()) > -999, "no sound track");
        QVERIFY2(db > -40, qPrintable(QString::number(db)));   // silence would be -91
    }

    void capture()
    {
        auto *c = Capture::instance();
        c->set("folder", g_tmp->filePath("nowhere"));
        QDir().mkpath(g_tmp->filePath("video"));
        c->set("folder", g_tmp->filePath("video"));
        c->set("width", 321);           // encoders need even sizes
        c->set("height", 180);
        c->set("fps", 2);
        c->set("codec", 999);           // ignored
        QCOMPARE(c->settings()["width"].toInt(), 320);
        QCOMPARE(c->settings()["folder"].toString(), g_tmp->filePath("video"));
        QCOMPARE(c->settings()["codec"].toInt(), 0);
        c->savePreset("Small");
        c->set("width", 1280);
        c->savePreset("Big");
        c->savePreset("Big");
        QCOMPARE(c->presets().size(), 2);
        c->loadPreset(c->presets()[0].toMap()["uuid"].toString());
        Screens::instance()->reload();
        QCOMPARE(c->settings()["width"].toInt(), 320);
        c->set("codec", 5);             // ProRes from another program: refused, not replaced silently
        QVERIFY(!c->start());
        QCOMPARE(c->status(), QString("error"));
        c->set("codec", 0);

        QQuickView v;
        auto *item = new RedItem;
        item->setSize({320, 180});
        item->setParentItem(v.contentItem());
        v.resize(320, 180);
        v.show();
        QVERIFY(QTest::qWaitForWindowExposed(&v));
        c->setSource(item);
        if (!c->start()) QSKIP(qPrintable("no video encoder: " + c->error()));
        QTest::qWait(1500);
        QVERIFY2(c->active(), qPrintable(c->error()));
        QCOMPARE(c->elapsedText(), QString("00:00:01"));
        c->stop();
        QMediaPlayer p;
        QTRY_VERIFY(QFileInfo(c->file()).size() > 0);
        QTest::qWait(500);
        QVideoSink sink;
        p.setVideoSink(&sink);
        p.setSource(QUrl::fromLocalFile(c->file()));
        QTRY_VERIFY(p.duration() > 1000 && p.duration() < 2500);
        p.play();
        QTRY_VERIFY(sink.videoFrame().isValid());
        const QColor px = sink.videoFrame().toImage().pixelColor(160, 90);
        QVERIFY2(px.red() > 200 && px.green() < 60, qPrintable(px.name()));
    }

    void alternateTheme()
    {
        // a theme whose text sits in the bottom left corner on a red box
        const QString file = g_tmp->filePath("root/Themes/Low/Theme"), path = g_tmp->filePath("alt.pro");
        QDir().mkpath(QFileInfo(file).path());
        auto t = pro::newPresentation("Low");
        const int c = pro::addTextSlide(t, "Theme");
        auto *base = pro::mutableSlideOf(t.mutable_cues(c))->mutable_base_slide();
        auto *e = base->mutable_elements(0)->mutable_element();
        e->mutable_bounds()->mutable_origin()->set_x(0);
        e->mutable_bounds()->mutable_origin()->set_y(880);
        e->mutable_bounds()->mutable_size()->set_width(400);
        e->mutable_bounds()->mutable_size()->set_height(200);
        e->mutable_fill()->set_enable(true);
        pro::setColor(e->mutable_fill()->mutable_color(), Qt::red);
        QVERIFY(theme::save(file, t));
        auto *s = Screens::instance();
        const QString look = s->addLook("Themed"), scr = s->firstScreen("audience");
        s->setLookLayer(look, scr, "theme", g_tmp->filePath("slide.pro") + "#0");   // not a theme: refused
        QCOMPARE(s->lookLayers(look, scr)["theme"].toString(), QString());
        s->setLookLayer(look, scr, "theme", file + "#0");
        s->reload();
        QCOMPARE(s->lookLayers(look, scr)["theme"].toString(), file + "#0");

        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", path);
        SlideView v;
        v.setSize({480, 270});
        v.setPath(path);
        v.setCue(0);
        auto shot = [&] { QImage img(480, 270, QImage::Format_RGB32); img.fill(Qt::black); QPainter p(&img); v.paint(&p); return img; };
        QVERIFY(shot().pixelColor(4, 266).red() < 50);
        const std::string before = DocStore::instance()->get(path)->SerializeAsString();
        v.setProperty("theme", s->lookLayers(look, scr)["theme"]);
        QCOMPARE(shot().pixelColor(4, 266), QColor(Qt::red));
        QCOMPARE(DocStore::instance()->get(path)->SerializeAsString(), before);
        // the default theme and that of the Bible are slides, not places
        QCOMPARE(pro::addTextSlide(*DocStore::instance()->get(file), "Second"), 1);
        auto *th = Themes::instance();
        Bibles bible;
        th->setDefaultTheme(file, 1);
        QSettings().setValue("bible/options", QVariantMap{{"theme", file + "#1"}});
        QCOMPARE(bible.savedOptions()["theme"].toString(), file + "#1");
        const auto both = *DocStore::instance()->get(file);
        DocStore::instance()->get(file)->mutable_cues()->DeleteSubrange(0, 1);
        QCOMPARE(th->defaultTheme(), file + "#0");
        QCOMPARE(bible.savedOptions()["theme"].toString(), file + "#0");
        *DocStore::instance()->get(file) = both;
        QCOMPARE(th->defaultTheme(), file + "#1");
        DocStore::instance()->get(file)->mutable_cues()->DeleteSubrange(1, 1);
        QCOMPARE(th->defaultTheme(), QString());
        th->setDefaultTheme({}, 0);

        // another name: Looks, messages and the Bible go on using it
        auto *ms = Messages::instance();
        const QString m = ms->add("With theme");
        ms->setTheme(m, "Low");
        QSettings().setValue("bible/options", QVariantMap{{"theme", file + "#0"}});
        const QString now = Themes::instance()->rename(file, "Lower"), nowFile = now;
        QVERIFY(now != file && QFileInfo::exists(now));
        QCOMPARE(s->lookLayers(look, scr)["theme"].toString(), now + "#0");
        s->reload();
        QCOMPARE(s->lookLayers(look, scr)["theme"].toString(), now + "#0");
        QString of;
        for (const auto &x : ms->list()) if (x.toMap()["uuid"].toString() == m) of = x.toMap()["theme"].toString();
        QCOMPARE(of, QString("Lower"));
        QCOMPARE(QSettings().value("bible/options").toMap()["theme"].toString(), now + "#0");
        QSettings().remove("bible/options");
        ms->remove(m);
        // the clock of a stage layout
        const QDateTime six(QDate(2026, 12, 20), QTime(18, 8));
        QCOMPARE(timermath::clock("h:mm a", six), QString("6:08 PM"));
        QCOMPARE(timermath::clock("h:mm AP", six), QString("6:08 PM"));
        QCOMPARE(timermath::clock("h:mm ap", six), QString("6:08 pm"));
        QCOMPARE(timermath::clock("HH:mm", six), QString("18:08"));
        QCOMPARE(timermath::clock("dddd H:mm", six), QLocale().dayName(7) + " 18:08");

        QFile::remove(nowFile);
        DocStore::instance()->forget(nowFile);
        QCOMPARE(s->lookLayers(look, scr)["theme"].toString(), QString());         // gone: the slide is drawn as it is
        s->removeLook(look);
    }

    void maskPresetIsRead()
    {
        auto *s = Screens::instance();
        for (const char *p : {"frame", "letterbox", "pillarbox", "top", "bottom", "blank"}) {
            const QString m = s->addMask("M", p, 0.23);
            QCOMPARE(s->maskPreset(m)["preset"].toString(), QString(p));
            if (QString(p) != "blank") QVERIFY(qAbs(s->maskPreset(m)["amount"].toDouble() - 0.23) < 1e-6);
            s->removeMask(m);
        }
        const QString m = s->addMask("M", "letterbox", 0.2), path = s->editMask(m);
        auto *slide = pro::mutableSlideOf(DocStore::instance()->get(path)->mutable_cues(0))->mutable_base_slide();
        slide->mutable_elements(0)->mutable_element()->mutable_bounds()->mutable_size()->set_width(900);
        DocStore::instance()->touch(path);
        QCOMPARE(s->maskPreset(m)["preset"].toString(), QString());   // drawn by hand
        s->removeMask(m);
    }

    void addedTracksLeaveTheOthers()
    {
        auto *ab = AudioPlaylists::instance();
        const QString before = ab->currentPlaylist();
        QVariantList f;
        for (const char *n : {"t1", "t2", "t3"}) { QFile w(g_tmp->filePath(QString(n) + ".wav")); QVERIFY(w.open(QIODevice::WriteOnly)); f << QUrl::fromLocalFile(w.fileName()); }
        auto state = [&] { QStringList r; for (const auto &t : ab->tracks()) r << t.toMap()["playback"].toString() + t.toMap()["amount"].toString(); return r; };
        const QString a = ab->createPlaylist("One loops");
        ab->addFiles({f[0], f[1]});
        ab->setTrackPlayback(0, "loop");
        ab->addFiles({f[2]});
        QCOMPARE(state(), (QStringList{"loop0", "stop0", "stop0"}));
        const QString b = ab->createPlaylist("Next");
        ab->addFiles({f[0], f[1]});
        ab->setBehavior("next");
        ab->setTrackPlayback(1, "count", 3);
        ab->addFiles({f[2]});
        QCOMPARE(state(), (QStringList{"stop0", "count3", "stop0"}));
        ab->removeTrack(0); ab->removeTrack(0);
        QCOMPARE(ab->behavior(), QString("next"));   // the new one goes on like the list
        ab->deletePlaylist(a); ab->deletePlaylist(b);
        ab->setCurrentPlaylist(before);
    }

    void freeFormMask()
    {
        auto *s = Screens::instance();
        const QString a = s->addMask("A", "top", 0.2), b = s->addMask("B", "blank");
        const QString path = s->editMask(b);
        auto *slide = pro::mutableSlideOf(DocStore::instance()->get(path)->mutable_cues(0))->mutable_base_slide();
        *slide->add_elements() = s->mask(a)->base_slide().elements(0);
        slide->mutable_uuid()->set_string("other");
        DocStore::instance()->touch(path);
        s->reload();
        QVERIFY(s->mask(b));                                  // keeps its identity: Looks refer to it
        QCOMPARE(s->mask(b)->base_slide().elements_size(), 1);
        QCOMPARE(s->mask(a)->base_slide().elements_size(), 1);
        QVERIFY(s->editMask("none").isEmpty());
        s->removeMask(a);
        s->removeMask(b);
    }

    void stageFileFeed()
    {
        QDir().mkpath(g_tmp->filePath("secret"));
        const QString key = g_tmp->filePath("secret/id_test.txt"), link = g_tmp->filePath("root/linked.txt");
        QDir().mkpath(g_tmp->filePath("root"));
        QFile k(key);
        QVERIFY(k.open(QIODevice::WriteOnly));
        k.write("PRIVATE");
        k.close();
        QVERIFY(symlink(key, link));
        bool ok = true;
        QVERIFY(!StageLayouts::feedText(key, &ok).contains("PRIVATE") && !ok);
        QVERIFY(!StageLayouts::feedText(link, &ok).contains("PRIVATE") && !ok);       // a link inside the library to a file outside
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", g_tmp->filePath("root/notes.pro"));
        QVERIFY(!StageLayouts::feedText(g_tmp->filePath("root/notes.pro"), &ok).isEmpty() && !ok);   // not a text file
        // a layout pointing outside shows the reason, not the file
        auto *st = StageLayouts::instance();
        const QString l = st->addLayout("blank", "feed");
        st->addObject(l, "fileFeed");
        rv::data::Slide::Element se;
        StageLayouts::link(&se, "fileFeed");
        pro::setFileUrl(se.mutable_data_links(0)->mutable_file_feed()->mutable_url(), key);
        rv::data::Slide s;
        *s.add_elements() = se;
        s.mutable_elements(0)->mutable_element()->mutable_text()->set_rtf_data(rtf::replaceText({}, "x").toStdString());
        StageLayouts::resolve(&s);
        QVERIFY(!QString::fromStdString(s.elements(0).element().text().rtf_data()).contains("PRIVATE"));
        // picked by the operator in the editor: readable
        StageLayouts::setLinkOption(&se, "file", key);
        QCOMPARE(StageLayouts::feedText(key, &ok), QString("PRIVATE"));
        QVERIFY(ok);
        QSettings().remove("stage/feedFolders");
    }

    void stageLiveObjects()
    {
        auto *st = StageLayouts::instance();
        StageView v;
        v.setSize({960, 540});
        auto shot = [&](const QString &layout) {
            v.setProperty("layout", layout);
            QImage img(960, 540, QImage::Format_RGB32);
            QPainter p(&img);
            v.paint(&p);
            return img;
        };
        auto single = [&](const QString &kind) { const QString l = st->addLayout("blank", kind); st->addObject(l, kind); return l; };
        const QString colour = single("captureColor"), advance = single("autoAdvance"), marker = single("playbackMarker");
        const QVariantMap box = st->elements(colour)[0].toMap();
        QCOMPARE(box["kind"].toString(), QString("captureColor"));
        const QPoint mid((box["x"].toDouble() + box["w"].toDouble() / 2) / 2, (box["y"].toDouble() + box["h"].toDouble() / 2) / 2);
        Capture::instance()->set("codec", 0);
        QCOMPARE(shot(colour).pixelColor(mid), Capture::instance()->statusColor());

        const QString path = g_tmp->filePath("adv.pro");
        QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", path);
        const QImage idle = shot(advance);
        Actions::instance()->setGoToNext(path, 0, 30, "next");
        AppController::instance()->trigger(path, 0);
        QVERIFY(shot(advance) != idle);
        AppController::instance()->clearAll();
        QCOMPARE(shot(advance), idle);

        const QString f = clip("marks.mp4", 3);
        if (f.isEmpty()) QSKIP("ffmpeg is not installed");
        const QImage none = shot(marker);
        auto a = mediacue::make(f);
        mediacue::set(&a, "markers", QVariantList{QVariantMap{{"time", 2.5}, {"name", "Chorus"}, {"color", QColor(Qt::green)}}, QVariantMap{{"time", 0.0}, {"name", "Start"}, {"color", QColor(Qt::red)}}});
        QCOMPARE(mediacue::toMap(a)["markers"].toList()[0].toMap()["name"].toString(), QString("Start"));
        MediaEngine::instance()->playCue(a);
        QTRY_VERIFY(MediaEngine::instance()->playing());
        const QImage next = shot(marker);
        QVERIFY(next != none);
        int green = 0;
        for (int y = 0; y < next.height(); ++y) for (int x = 0; x < next.width(); ++x) { const QColor c = next.pixelColor(x, y); green += c.green() > 200 && c.red() < 60; }
        QVERIFY(green > 20);                                 // "Chorus" in its marker colour
        AppController::instance()->clearAll();
        for (const QString &l : {colour, advance, marker}) st->removeLayout(l);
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

    // names from files and devices must not be read as HTML: an <img> in one would even load a file
    void namesAreShownAsPlainText()
    {
        static const QRegularExpression head(R"(\b(Text|Label) \{)"), text(R"((?<![\w.])text:([^;\n]*))"),
            name(R"([nN]ame\b|\btitle\b|\.text\b|[mM]essage\b|summary|artist|snippet|abbreviation|[fF]ile\b|[fF]older\b|proRoot|\.reference\b|\.error\b|reason\b)");
        QDir d(FIXTURES "/../../src/qml");
        QStringList bad;
        int seen = 0;
        for (const QString &n : d.entryList({"*.qml"})) {
            QFile f(d.filePath(n));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString s = QString::fromUtf8(f.readAll());
            for (auto it = head.globalMatch(s); it.hasNext();) {
                const auto m = it.next();
                int end = m.capturedEnd(), depth = 1;
                for (; end < s.size() && depth; ++end) depth += s[end] == '{' ? 1 : s[end] == '}' ? -1 : 0;
                const QString body = s.mid(m.capturedEnd(), end - m.capturedEnd());
                if (!name.match(text.match(body).captured(1).remove(QRegularExpression("\"[^\"]*\""))).hasMatch()) continue;
                ++seen;
                if (!body.contains("textFormat:")) bad << QString("%1:%2").arg(n).arg(s.left(m.capturedStart()).count('\n') + 1);
            }
        }
        QVERIFY(seen > 40);
        QVERIFY2(bad.isEmpty(), qPrintable("no textFormat: " + bad.join(", ")));
    }

    void stageLook()
    {
        auto *st = StageLayouts::instance();
        auto shot = [&](const QString &layout) {
            StageView v;
            v.setSize({960, 540});
            v.setProperty("layout", layout);
            QImage img(960, 540, QImage::Format_RGB32);
            img.fill(Qt::black);
            QPainter p(&img);
            v.paint(&p);
            return img;
        };
        auto has = [](const QImage &i, QColor c) {
            int n = 0;
            for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) {
                const QColor q = i.pixelColor(x, y);
                n += qAbs(q.red() - c.red()) + qAbs(q.green() - c.green()) + qAbs(q.blue() - c.blue()) < 40;
            }
            return n;
        };
        AppController::instance()->setProperty("stageMessage", "MMM");
        // every kind of text: what the inspector sets is drawn with the live words
        for (const QString kind : {"text", "clock", "stageMessage"}) {
            const QString l = st->addLayout("blank", "look " + kind);
            st->addObject(l, kind);
            QVERIFY(!st->elementProps(l, 0).isEmpty());
            auto set = [&](const QString &k, const QVariant &v) { st->setElementProp(l, 0, k, v); };
            auto get = [&](const QString &k) { return st->elementProps(l, 0)[k]; };
            const QImage plain = shot(l);
            set("color", QColor("#FF00FF"));
            QVERIFY2(has(shot(l), QColor("#FF00FF")) > 20, qPrintable(kind));
            set("tstroke.enable", true); set("tstroke.width", 6.0); set("tstroke.color", QColor("#00FF00"));
            QVERIFY2(has(shot(l), QColor("#00FF00")) > 20, qPrintable(kind));
            set("fill.enable", true); set("fill.type", "color"); set("fill.color", QColor("#0000FF"));
            QVERIFY2(has(shot(l), QColor("#0000FF")) > 500, qPrintable(kind));
            set("font.size", 40.0); set("bold", true); set("italic", true); set("underline", true);
            set("align", 2); set("valign", 2); set("scale", 2);
            set("tshadow.enable", true); set("tshadow.radius", 9.0);
            set("stroke.enable", true); set("stroke.width", 5.0);
            set("opacity", 0.5);
            const QStringList keys{"font.size", "bold", "italic", "underline", "align", "valign", "scale", "color", "tstroke.enable", "tstroke.width", "tstroke.color",
                                   "tshadow.enable", "tshadow.radius", "stroke.enable", "stroke.width", "fill.enable", "fill.color", "opacity"};
            QVariantMap was;
            for (const QString &k : keys) { was[k] = get(k); QVERIFY2(was[k].isValid(), qPrintable(k)); }
            QCOMPARE(was["font.size"].toDouble(), 40.0);
            QVERIFY(was["bold"].toBool() && was["italic"].toBool() && was["underline"].toBool());
            QCOMPARE(was["align"].toInt(), 2);
            QCOMPARE(was["valign"].toInt(), 2);
            QCOMPARE(st->elements(l)[0].toMap()["kind"].toString(), kind);        // still linked
            const QImage look = shot(l);
            QVERIFY(look != plain);
            st->reload();                                                         // from the file
            for (const QString &k : keys) QCOMPARE(get(k), was[k]);
            if (kind != "clock") QCOMPARE(shot(l), look);
        }
        // undo and redo
        const QString l = st->addLayout("blank", "undo");
        st->addObject(l, "clock");
        const QVariant size = st->elementProps(l, 0)["font.size"];
        st->setElementProp(l, 0, "font.size", 31.0);
        st->setElementProp(l, 0, "bold", true);
        st->undo();
        QVERIFY(!st->elementProps(l, 0)["bold"].toBool());
        QCOMPARE(st->elementProps(l, 0)["font.size"].toDouble(), 31.0);
        st->undo();
        QCOMPARE(st->elementProps(l, 0)["font.size"], size);
        st->redo();
        QCOMPARE(st->elementProps(l, 0)["font.size"].toDouble(), 31.0);
        AppController::instance()->setProperty("stageMessage", QString());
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
    qputenv("QT_QUICK_BACKEND", "software");
    qputenv("XDG_CACHE_HOME", tmp.filePath("cache").toUtf8());
    qputenv("XDG_DATA_HOME", tmp.filePath("data").toUtf8());
    qputenv("OPENPRESENTER_ROOT", tmp.filePath("root").toUtf8());
    QGuiApplication app(argc, argv);
    app.setOrganizationName("OpenPresenter");
    app.setApplicationName("OpenPresenter");
    cleanStart();
    TestOutputs t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_outputs.moc"
