#include <QRegularExpression>
#include <QtTest>
#include <QMediaPlayer>
#include <QQuickView>
#include <QQuickPaintedItem>
#include <QPainter>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QVideoFrame>
#include "actions.h"
#include "appcontroller.h"
#include "capture.h"
#include "docstore.h"
#include "livevideo.h"
#include "slidemedia.h"
#include "rtf.h"
#include <QSettings>
#include "mediacue.h"
#include "mediaeffects.h"
#include "mediaengine.h"
#include "mediaplaylists.h"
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
        b->moveItem(0, 2);
        b->setItem(1, "foreground", true);
        b->moveToPlaylist(0, c);
        b->setItem(99, "foreground", true);  // out of range: ignored
        b->moveItem(-1, 5);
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
        tl->toggle(path);
        QTest::qWait(100);
        app->trigger(path, 1);
        QTest::qWait(200);
        app->trigger(path, 2);
        QTest::qWait(400);                          // past the end: recording extends it
        app->clearSlide();
        QVERIFY(tl->state(path)["playing"].toBool());
        tl->stop(path);
        QVERIFY(!tl->state(path)["recording"].toBool());
        QVariantList c = tl->cues(path);
        QCOMPARE(c.size(), 3);
        QCOMPARE(c[0].toMap()["cue"].toInt(), 1);
        QCOMPARE(c[2].toMap()["track"].toInt(), 3);
        QVERIFY(c[2].toMap()["time"].toDouble() > 0.6);
        // stored in the file, retimed and played back in order
        tl->move(path, c[0].toMap()["index"].toInt(), 0.35);
        tl->move(path, c[1].toMap()["index"].toInt(), 0.1);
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
        QFile::remove(file);
        DocStore::instance()->forget(file);
        QCOMPARE(s->lookLayers(look, scr)["theme"].toString(), QString());         // gone: the slide is drawn as it is
        s->removeLook(look);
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
        QFile::link(key, link);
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
        // ponytail: the slide views are edited elsewhere at the moment; take them off this list when they follow
        const QStringList later{"SlideGrid.qml", "SlideSection.qml", "SlideTile.qml"};
        QDir d(FIXTURES "/../../src/qml");
        QStringList bad;
        int seen = 0;
        for (const QString &n : d.entryList({"*.qml"})) {
            if (later.contains(n)) continue;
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
    TestOutputs t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_outputs.moc"
