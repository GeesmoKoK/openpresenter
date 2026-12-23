#include <QTextCursor>
#include <QTextDocument>
#include <QtTest>
#include <QGuiApplication>
#include <QTemporaryDir>
#include "actions.h"
#include "notifications.h"
#include "appcontroller.h"
#include "cleargroups.h"
#include "docstore.h"
#include "ctlconfig.h"
#include "macros.h"
#include "mediaplaylists.h"
#include "screens.h"
#include "mediaengine.h"
#include "messages.h"
#include "props.h"
#include "renderer.h"
#include "rtf.h"
#include "schedule.h"
#include "midi.h"
#include "platform.h"
#include "timers.h"
#include "transitions.h"
#include "updates.h"
#include "settings.h"
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <google/protobuf/util/message_differencer.h>
#include "prodoc.h"

using TFmt = rv::data::Timer::Format;
using TCfg = rv::data::Timer::Configuration;

class TestControls : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {   // as saved before props and messages had an effect: only the seconds of a dissolve
        rv::data::PropDocument d;
        d.mutable_transition()->set_duration(1.7);
        ctl::save("Props", d);
        QSettings().setValue("messages/transition", 1.2);
    }

    void ownTransitions()
    {
        auto *p = Props::instance();
        QCOMPARE(p->transition()["type"].toString(), QString("dissolve"));
        QCOMPARE(p->transitionDuration(), 1.7);
        auto *m = Messages::instance();
        QCOMPARE(m->transition()["type"].toString(), QString("dissolve"));
        QCOMPARE(m->transitionDuration(), 1.2);

        for (const QVariant &v : Transitions::instance()->types()) {
            QVariantMap t = Transitions::make(v.toMap()["type"].toString(), 0.8, "up");
            if (t["type"] == "fade") t["color"] = "#3D8EF7";
            t = Transitions::normalized(t);
            p->setTransition(t);
            m->setTransition(t);
            QCOMPARE(p->transition(), t);
            QCOMPARE(m->transition(), t);
            rv::data::PropDocument d;
            QVERIFY(ctl::load("Props", d));
            QCOMPARE(Transitions::toMap(d.transition()), t);
            QCOMPARE(Transitions::toMap(Messages::savedTransition()), t);
        }
        // the quick spinner keeps the effect, and brings a Cut to life
        p->setTransition(Transitions::make("wipe", 1, "left"));
        p->setTransitionDuration(2.5);
        QCOMPARE(p->transition(), Transitions::normalized(Transitions::make("wipe", 2.5, "left")));
        p->setTransition(Transitions::make("cut", 0));
        QCOMPARE(p->transitionDuration(), 0.0);
        p->setTransitionDuration(1);
        QCOMPARE(p->transition()["type"].toString(), QString("dissolve"));
        p->setTransition({});
        m->setTransition({});
        QCOMPARE(p->transitionDuration(), 0.5);
        QCOMPARE(m->transition()["type"].toString(), QString("dissolve"));

        // an effect from another program that is not known here stays in the file as it came
        rv::data::Transition other;
        other.set_duration(2);
        other.mutable_effect()->set_render_id("someone-else");
        const rv::data::Transition before = other;
        Transitions::upgradeOwn(&other, 2);
        QVERIFY(google::protobuf::util::MessageDifferencer::Equals(other, before));
    }

    void parseDuration()
    {
        QCOMPARE(timermath::parseDuration("5:00"), 300.0);
        QCOMPARE(timermath::parseDuration("1:02:03"), 3723.0);
        QCOMPARE(timermath::parseDuration("90"), 90.0);
        QCOMPARE(timermath::parseDuration("7:30", true), 7 * 3600.0 + 30 * 60);
        QCOMPARE(timermath::formatHms(300), QString("00:05:00"));
        QCOMPARE(timermath::formatHms(-61), QString("-00:01:01"));
    }

    void timerValue()
    {
        TCfg c;
        c.mutable_countdown()->set_duration(300);
        QCOMPARE(timermath::value(c, 10, 0), 290.0);
        QCOMPARE(timermath::value(c, 400, 0), 0.0);       // no overrun: clamps
        c.set_allows_overrun(true);
        QCOMPARE(timermath::value(c, 400, 0), -100.0);
        QVERIFY(timermath::reachedEnd(c, 0));

        TCfg e;
        e.mutable_elapsed_time()->set_start_time(60);
        e.mutable_elapsed_time()->set_end_time(120);
        e.mutable_elapsed_time()->set_has_end_time(true);
        QCOMPARE(timermath::value(e, 30, 0), 90.0);
        QCOMPARE(timermath::value(e, 100, 0), 120.0);
        QVERIFY(timermath::reachedEnd(e, 120));

        TCfg t;
        t.mutable_countdown_to_time()->set_time_of_day(3 * 3600);
        t.mutable_countdown_to_time()->set_period(TCfg::TimerTypeCountdownToTime::TIME_PERIOD_PM);
        QCOMPARE(timermath::targetOfDay(t.countdown_to_time()), 15 * 3600.0);
        QCOMPARE(timermath::value(t, 0, 14 * 3600), 3600.0);
        QCOMPARE(timermath::value(t, 0, 16 * 3600), 0.0);
        t.mutable_countdown_to_time()->set_time_of_day(12 * 3600);   // 12:00 AM, the coming one
        t.mutable_countdown_to_time()->set_period(rv::data::Timer::Configuration::TimerTypeCountdownToTime::TIME_PERIOD_AM);
        QCOMPARE(timermath::value(t, 0, 23 * 3600 + 50 * 60), 600.0);
        QCOMPARE(timermath::value(t, 0, 11 * 3600), 13 * 3600.0);
        QCOMPARE(timermath::value(t, 0, 60), 0.0);
        t.set_allows_overrun(true);
        QCOMPARE(timermath::value(t, 0, 60), -60.0);
    }

    void timerFormat()
    {
        TFmt d = timermath::defaultFormat();
        QCOMPARE(timermath::format(300, d), QString("5:00"));
        QCOMPARE(timermath::format(299.2, d), QString("5:00"));        // countdowns round up
        QCOMPARE(timermath::format(3725, d), QString("1:02:05"));
        QCOMPARE(timermath::format(-65, d), QString("-1:05"));
        TFmt l; l.set_hour(TFmt::STYLE_LONG); l.set_minute(TFmt::STYLE_LONG); l.set_second(TFmt::STYLE_LONG);
        QCOMPARE(timermath::format(65, l), QString("00:01:05"));
        TFmt h; h.set_minute(TFmt::STYLE_SHORT); h.set_second(TFmt::STYLE_LONG);   // hours hidden -> fold into minutes
        QCOMPARE(timermath::format(4500, h), QString("75:00"));
        TFmt s; s.set_second(TFmt::STYLE_SHORT);
        QCOMPARE(timermath::format(4500, s), QString("4500"));
        TFmt ms = d; ms.set_millisecond(TFmt::STYLE_LONG); ms.set_show_milliseconds_under_minute_only(true);
        QCOMPARE(timermath::format(12.345, ms), QString("0:12.34"));   // minutes "Short" are not removed
        QCOMPARE(timermath::format(75.5, ms), QString("1:16"));
        QCOMPARE(timermath::format(300, s), QString("300"));
        TFmt hs = s; hs.set_hour(TFmt::STYLE_SHORT); hs.set_second(TFmt::STYLE_LONG);   // only minutes hidden
        QCOMPARE(timermath::format(4500, hs), QString("1:900"));
        TFmt noSec; noSec.set_minute(TFmt::STYLE_SHORT); noSec.set_millisecond(TFmt::STYLE_SHORT);   // seconds hidden -> into the tenths
        QCOMPARE(timermath::format(65.5, noSec), QString("1.55"));
        TFmt tenths; tenths.set_millisecond(TFmt::STYLE_SHORT);
        QCOMPARE(timermath::format(65.5, tenths), QString("655"));
        TFmt rare = d; rare.set_millisecond(TFmt::STYLE_REMOVE_LONG);
        QCOMPARE(timermath::format(5.25, rare), QString("0:05.25"));
        QCOMPARE(timermath::format(5, rare), QString("0:05"));
    }

    void timerFormatChoices()
    {
        TFmt f = timermath::defaultFormat();
        QCOMPARE(timermath::formatMap(f)["sample"].toString().section(' ', 0, 0), QString("1:15:00"));
        QVERIFY(timermath::setFormatUnit(&f, "hour", TFmt::STYLE_NONE));
        QVERIFY(timermath::setFormatUnit(&f, "minute", TFmt::STYLE_NONE));
        QCOMPARE(timermath::formatMap(f)["sample"].toString().section(' ', 0, 0), QString("4500"));
        QVERIFY(!timermath::setFormatUnit(&f, "second", TFmt::STYLE_NONE));   // the last one stays
        QVERIFY(!timermath::setFormatUnit(&f, "second", 9));
        QVERIFY(!timermath::setFormatUnit(&f, "week", 1));
        QCOMPARE(int(f.second()), int(TFmt::STYLE_LONG));
        f.set_is_wall_clock_time(true);
        QVERIFY(timermath::setFormatUnit(&f, "minute", TFmt::STYLE_SHORT));
        QCOMPARE(timermath::format(300, f), QString("5:00"));
    }

    void tokens()
    {
        rv::data::Message m;
        m.set_message_text("Child {Number}: {Countdown} at {Clock}");
        msgtext::syncTokens(m, [](const QString &n) { return n == "Countdown" ? QString("ABC") : QString(); });
        QCOMPARE(m.tokens_size(), 3);
        QVERIFY(m.tokens(0).has_text());
        QVERIFY(m.tokens(1).has_timer());
        QCOMPARE(QString::fromStdString(m.tokens(1).timer().timer_uuid().string()), QString("ABC"));
        QVERIFY(m.tokens(2).has_clock());
        auto *v = m.add_token_values();
        v->set_token_name("Number");
        v->mutable_text()->set_value("42");
        auto dyn = [](const rv::data::Message::Token &t, const rv::data::Message::TokenValue *) { return t.has_clock() ? QString("9:00") : QString("4:59"); };
        QCOMPARE(msgtext::substitute(m, nullptr, dyn), QString("Child 42: 4:59 at 9:00"));
        msgtext::Values ov;
        auto *o = ov.Add(); o->set_token_name("Number"); o->mutable_text()->set_value("7");
        QCOMPARE(msgtext::substitute(m, &ov, dyn), QString("Child 7: 4:59 at 9:00"));
        // removing a reference drops the token, keeping the others
        m.set_message_text("{Number}");
        msgtext::syncTokens(m, {});
        QCOMPARE(m.tokens_size(), 1);
    }

    void messageThemeWithTwoBoxes()
    {
        rv::data::Slide theme;
        for (const char *n : {"Title", "Text", "Label"}) {
            auto e = pro::defaultTextElement(n == QByteArray("Label") ? "Notice" : n);
            e.set_name(n);
            *theme.add_elements()->mutable_element() = e;
        }
        const auto s = msgtext::buildSlide("Hello", &theme);
        auto text = [&](int i) { return rtf::toPlainText(QByteArray::fromStdString(s.elements(i).element().text().rtf_data())); };
        QCOMPARE(text(0), QString("Hello"));
        QCOMPARE(text(1).trimmed(), QString());      // the placeholder
        QCOMPARE(text(2), QString("Notice"));        // words of the theme itself
    }

    void messageSlideRenders()
    {
        rv::data::Slide s = msgtext::buildSlide("Hello world", nullptr);
        QImage img = render::slideImage(s, QSize(480, 270), {}, Qt::transparent);
        int lit = 0;
        for (int y = 0; y < img.height(); ++y) for (int x = 0; x < img.width(); ++x) if (qAlpha(img.pixel(x, y)) > 0) ++lit;
        QVERIFY2(lit > 1000, qPrintable(QString::number(lit)));
        QVERIFY(qAlpha(img.pixel(240, 30)) == 0);                       // top stays clear (lower third)
        int white = 0;
        for (int y = 0; y < img.height(); ++y) for (int x = 0; x < img.width(); ++x) if (qRed(img.pixel(x, y)) > 200) ++white;
        QVERIFY2(white > 50, qPrintable(QString::number(white)));       // and the text itself is drawn
    }

    void timersRuntimeAndRoundTrip()
    {
        auto *t = Timers::instance();
        QString id = t->add("Count");
        t->setDuration(id, "2:00");
        QCOMPARE(t->text(id), QString("00:02:00"));
        t->increment(id, 30);
        QCOMPARE(t->text(id), QString("00:02:30"));
        t->start(id);
        QVERIFY(t->isRunning(id));
        t->stopAndReset(id);
        QVERIFY(!t->isRunning(id));
        rv::data::TimersDocument doc;
        QVERIFY(ctl::load("Timers", doc));
        QCOMPARE(QString::fromStdString(doc.timers(doc.timers_size() - 1).name()), QString("Count"));
        QCOMPARE(doc.timers(doc.timers_size() - 1).configuration().countdown().duration(), 120.0);
    }

    void actionsExecute()
    {
        auto *t = Timers::instance();
        QString id = t->uuidByName("Count");
        QVariantMap a = Actions::newAction("timer");
        a["target"] = id; a["targetName"] = "Count"; a["op"] = 3; a["delay"] = 0;
        rv::data::Action pa = Actions::fromMap(a);
        QCOMPARE(pa.type(), rv::data::Action::ACTION_TYPE_TIMER);
        QCOMPARE(Actions::toMap(pa)["op"].toInt(), 3);
        // via a macro (MacrosDocument round trip + action engine)
        auto *m = Macros::instance();
        QString mid = m->add("Start Count");
        m->addAction(mid, a);
        m->trigger(mid);
        QVERIFY(t->isRunning(id));
        rv::data::MacrosDocument md;
        QVERIFY(ctl::load("Macros", md));
        QCOMPARE(md.macros(md.macros_size() - 1).actions(0).timer().action_type(), rv::data::Action::TimerType::ACTION_RESET_AND_START);
        // stop by name only (no uuid) resolves too
        QVariantMap stop = a; stop["target"] = ""; stop["op"] = 1;
        Actions::instance()->runMap(stop);
        QVERIFY(!t->isRunning(id));
    }

    void propsAndMessages()
    {
        auto *p = Props::instance();
        QString id = p->add("Bug");
        p->show(id);
        QVERIFY(p->isActive(id));
        QString coll = p->addCollection("Lower Thirds");
        p->addToCollection(id, coll);
        QString id2 = p->add("Bug 2");   // added to current collection
        p->setSingleProp(coll, true);
        p->show(id2);
        QVERIFY(!p->isActive(id) && p->isActive(id2));
        QVariantMap clr = Actions::newAction("clear");
        clr["layer"] = int(rv::data::Action::ClearType::CLEAR_TARGET_LAYER_PROP);
        Actions::instance()->runMap(clr);
        QVERIFY(!p->anyActive());
        rv::data::PropDocument pd;
        QVERIFY(ctl::load("Props", pd));
        QCOMPARE(pd.cues_size(), 2);
        QCOMPARE(pd.prop_collections(0).items_size(), 2);

        auto *ms = Messages::instance();
        QString mid = ms->add("Hi");
        ms->setText(mid, "Hello {Name}");
        ms->setTokenValue(mid, "Name", "Ann");
        QCOMPARE(ms->preview(mid), QString("Hello Ann"));
        ms->show(mid);
        QVERIFY(ms->isActive(mid));
        emit AppController::instance()->clearRequested("messages");
        QVERIFY(!ms->isActive(mid));
        rv::data::MessageDocument mdoc;
        QVERIFY(ctl::load("Messages", mdoc));
        QCOMPARE(QString::fromStdString(mdoc.messages(0).message_text()), QString("Hello {Name}"));
    }

    // slide with a timed Go To Next, a delayed macro and a clear: the whole live path through AppController
    void slideCueRunsActionsAndAdvances()
    {
        auto *app = AppController::instance();
        auto *timers = Timers::instance();
        const QString path = app->newPresentation("Actions");
        auto *doc = DocStore::instance()->get(path);
        pro::addTextSlide(*doc, "two");
        const QString timer = timers->uuidByName("Count");
        timers->stop(timer);
        QVariantMap a = Actions::newAction("macro");
        a["targetName"] = "Start Count";
        a["delay"] = 0.1;
        Actions::instance()->setSlideActions(path, 0, {a});
        Actions::instance()->setGoToNext(path, 0, 0.3, "next");
        Actions::instance()->setGoToNext(path, 1, 0.3, "first");
        DocStore::instance()->reload(path);                                   // read back what was saved
        QCOMPARE(Actions::instance()->slideActions(path, 0).size(), 1);
        QVERIFY(pro::slideOf(DocStore::instance()->get(path)->cues(0)));
        app->trigger(path, 0);
        QVERIFY(!timers->isRunning(timer));                                   // delayed
        QTRY_VERIFY_WITH_TIMEOUT(timers->isRunning(timer), 280);
        QTRY_COMPARE_WITH_TIMEOUT(app->liveCue(), 1, 600);
        QTRY_COMPARE_WITH_TIMEOUT(app->liveCue(), 0, 600);                    // loop to beginning
        app->clearSlide();
        QCOMPARE(Actions::instance()->autoAdvanceRemaining(), -1.0);
        QTest::qWait(400);
        QCOMPARE(app->liveCue(), -1);                                         // cleared slides do not come back
    }

    void actionsWithoutTargetSaySo()
    {
        for (const char *type : {"macro", "timer", "prop", "message"}) {
            const QString name = QString("Gone ") + type;
            auto told = [&] { for (const auto &v : Notifications::instance()->items()) if (v.toMap()["text"].toString().contains(name)) return true; return false; };
            QVERIFY(!told());
            QVariantMap m = Actions::newAction(type);
            m["target"] = "NOT-THERE"; m["targetName"] = name;
            Actions::instance()->run(Actions::fromMap(m));
            QTRY_VERIFY2(told(), type);
        }
        // what other parts of the program run
        Screens::instance(); MediaPlaylists::instance();
        QTest::qWait(20);
        const QVariantMap gone{{"target", "NOT-THERE"}, {"targetName", "Gone layout"}};
        const QList<std::pair<QString, QVariantMap>> others{{"Gone look", {{"type", "look"}, {"target", "NOT-THERE"}, {"targetName", "Gone look"}}},
            {"Gone mask", {{"type", "mask"}, {"target", "NOT-THERE"}, {"targetName", "Gone mask"}}},
            {"Gone layout", {{"type", "stageLayout"}, {"assignments", QVariantList{QVariantMap{{"screen", gone}, {"layout", gone}}}}}},
            {"Gone media", {{"type", "mediaBinPlaylist"}, {"playlist", "NOT-THERE"}, {"playlistName", "Gone media"}}},
            {"Gone audio", {{"type", "audioBinPlaylist"}, {"playlist", "NOT-THERE"}, {"playlistName", "Gone audio"}}}};
        for (const auto &[name, action] : others) {
            QVariantMap m = Actions::newAction(action["type"].toString());
            m.insert(action);
            Actions::instance()->run(Actions::fromMap(m));
            auto told = [&] { for (const auto &v : Notifications::instance()->items()) if (v.toMap()["text"].toString().contains(name)) return true; return false; };
            QTRY_VERIFY2(told(), qPrintable(name));
        }
    }

    void clearingStopsWhatIsStillWaiting()
    {
        auto *app = AppController::instance();
        auto *timers = Timers::instance();
        const QString timer = timers->uuidByName("Count");
        QVariantMap a = Actions::newAction("macro"), c = Actions::newAction("clear");
        a["targetName"] = "Start Count";
        a["delay"] = 0.1;
        c["layer"] = int(rv::data::Action::ClearType::CLEAR_TARGET_LAYER_ALL);
        for (const auto &[pressed, button] : {std::pair{true, true}, {true, false}, {false, false}}) {   // by the operator (the button, F1), and by an action of the same list
            timers->stop(timer);
            Actions::instance()->runMaps(pressed ? QVariantList{a} : QVariantList{a, c}, false);
            if (pressed) button ? ClearGroups::instance()->trigger(ClearGroups::instance()->list()[0].toMap()["uuid"].toString()) : app->clearAll();
            QTest::qWait(250);
            QCOMPARE(timers->isRunning(timer), !pressed);
        }
        timers->stop(timer);
    }

    // Clear Media and Clear Audio also stop what of that layer is still waiting, and only that
    void clearingALayerStopsItsWaitingAction()
    {
        auto *app = AppController::instance();
        const QString png = QDir(QDir::tempPath()).filePath("op-delayed.png");
        QImage(8, 8, QImage::Format_RGB32).save(png);
        const auto restore = qScopeGuard([&] { app->clearAll(); QFile::remove(png); });
        for (const bool media : {true, false}) {
            app->clearAll();
            Actions::instance()->runMaps({QVariantMap{{"type", "media"}, {"file", png}, {"delay", 0.1}, {"enabled", true}}}, false);
            if (media) app->clearMedia(); else app->clearAudio();
            QTest::qWait(250);
            QCOMPARE(MediaEngine::instance()->current()["file"].toString().isEmpty(), media);
        }
    }

    // The time is past already: the message goes each time it is shown, not only the first
    void messageForATimeThatIsPast()
    {
        auto *ms = Messages::instance();
        auto *timers = Timers::instance();
        const QString t = timers->add("Doors"), m = ms->add("Starts");
        timers->setType(t, "countdownToTime");
        const QTime now = QTime::currentTime(), past = now.addSecs(-std::min(60, QTime(0, 0).secsTo(now)));   // not 23:59 in the first minute of the day
        timers->setTimeOfDay(t, past.toString("HH:mm"), rv::data::Timer::Configuration::TimerTypeCountdownToTime::TIME_PERIOD_24);
        ms->setText(m, "In {Doors}");
        ms->setClearType(m, rv::data::Message::CLEAR_TYPE_AFTER_TIMERS);
        for (int i = 0; i < 3; ++i) {
            ms->show(m);
            QVERIFY(ms->isActive(m));
            QTRY_VERIFY_WITH_TIMEOUT(!ms->isActive(m), 1000);
        }
        ms->remove(m); timers->remove(t);
    }

    void messageDismissAndClearGroupTrigger()
    {
        auto *ms = Messages::instance();
        auto *timers = Timers::instance();
        const QString t = timers->add("Short");
        timers->setDuration(t, "1");
        const QString m = ms->add("Dismiss");
        ms->setText(m, "In {Short}");
        ms->setClearType(m, rv::data::Message::CLEAR_TYPE_AFTER_TIMERS);
        ms->show(m);
        QVERIFY(timers->isRunning(t));
        QTRY_VERIFY_WITH_TIMEOUT(!ms->isActive(m), 2000);
        ms->setClearType(m, rv::data::Message::CLEAR_TYPE_AFTER_TIME);
        ms->setTimeToRemove(m, 0.1);
        ms->show(m);
        QTRY_VERIFY_WITH_TIMEOUT(!ms->isActive(m), 1000);

        // "Clear" changed while the message is on air
        ms->setTimeToRemove(m, 0.3);
        ms->show(m);
        ms->setClearType(m, rv::data::Message::CLEAR_TYPE_MANUAL);
        QTest::qWait(500);
        QVERIFY(ms->isActive(m));
        ms->setClearType(m, rv::data::Message::CLEAR_TYPE_AFTER_TIME);
        QVERIFY(ms->isActive(m));
        QTRY_VERIFY_WITH_TIMEOUT(!ms->isActive(m), 1000);

        // a copy made in a collection is in it
        auto *pr = Props::instance();
        auto *mc = Macros::instance();
        const QString pc = pr->addCollection("Sunday"), kc = mc->addCollection("Sunday"), mac = mc->add("Walk in");
        pr->addToCollection(pr->allProps()[0].toMap()["uuid"].toString(), pc);
        mc->addToCollection(mac, kc);
        pr->setCurrentCollection(pc);
        mc->setCurrentCollection(kc);
        const auto before = std::pair(pr->list().size(), mc->list().size());
        const QString p2 = pr->duplicate(pr->allProps()[0].toMap()["uuid"].toString()), k2 = mc->duplicate(mac);
        QCOMPARE(pr->list().size(), before.first + 1);
        QCOMPARE(mc->list().size(), before.second + 1);
        pr->remove(p2); mc->remove(k2); mc->remove(mac);
        pr->removeCollection(pc); mc->removeCollection(kc);
        pr->setCurrentCollection({}); mc->setCurrentCollection({});

        // media playlists into a folder and out; never a folder into itself
        auto *bin = MediaPlaylists::instance();
        const QString outer = bin->createPlaylist("Christmas", "folder"), inner = bin->createPlaylist("Inner", "folder", outer), loops = bin->createPlaylist("Loops");
        auto depth = [&](const QString &u) { for (const auto &x : bin->playlists()) if (x.toMap()["uuid"].toString() == u) return x.toMap()["depth"].toInt(); return -1; };
        const int top = depth(outer);
        QVERIFY(bin->movePlaylist(loops, inner));
        QCOMPARE(depth(loops), top + 2);
        QVERIFY(!bin->movePlaylist(outer, inner) && !bin->movePlaylist(outer, outer) && !bin->movePlaylist(inner, loops));
        QCOMPARE(depth(inner), top + 1);
        QVERIFY(bin->movePlaylist(loops, {}));
        QCOMPARE(depth(loops), top);
        bin->deletePlaylist(outer);
        bin->deletePlaylist(loops);

        // a prop taken off and shown again has all its time
        const QString prop = Props::instance()->allProps()[0].toMap()["uuid"].toString();
        Props::instance()->show(prop, 0.6);
        QTest::qWait(400);
        Props::instance()->hide(prop);
        Props::instance()->show(prop, 0.6);
        QTest::qWait(350);
        QVERIFY(Props::instance()->isActive(prop));
        QTRY_VERIFY_WITH_TIMEOUT(!Props::instance()->isActive(prop), 1000);

        auto *cg = ClearGroups::instance();
        const QString g = cg->add("Props only");
        for (const QString &k : ClearGroups::elementKeys()) if (k != "props") cg->setElement(g, k, false);
        ms->setClearType(m, 0);
        ms->show(m);
        Props::instance()->show(Props::instance()->allProps()[0].toMap()["uuid"].toString());
        QVariantMap a = Actions::newAction("clearGroup");
        a["targetName"] = "Props only";
        Actions::instance()->runMap(a);
        QVERIFY(!Props::instance()->anyActive());
        QVERIFY(ms->isActive(m));
        rv::data::ClearGroupsDocument d;
        QVERIFY(ctl::load("ClearGroups", d));
        QCOMPARE(d.groups(d.groups_size() - 1).layer_targets_size(), 1);
        AppController::instance()->clearAll();
        QVERIFY(!ms->isActive(m));
    }

    void clearGroups()
    {
        auto g = ClearGroups::defaultGroup();
        for (const QString &k : ClearGroups::elementKeys()) QVERIFY2(ClearGroups::hasElement(g, k), qPrintable(k));
        ClearGroups::setElement(g, "props", false);
        QVERIFY(!ClearGroups::hasElement(g, "props"));
        QVERIFY(ClearGroups::hasElement(g, "presentation") && ClearGroups::hasElement(g, "announcements"));
        QVERIFY(!ClearGroups::instance()->list().isEmpty());
    }

    void autoAdvance()
    {
        rv::data::Cue c;
        QCOMPARE(Actions::autoAdvanceSeconds(c, 0), 0.0);
        QCOMPARE(Actions::autoAdvanceSeconds(c, 8), 8.0);
        c.set_completion_target_type(rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT);
        c.set_completion_action_type(rv::data::Cue::COMPLETION_ACTION_TYPE_AFTER_TIME);
        c.set_completion_time(2.5);
        QCOMPARE(Actions::autoAdvanceSeconds(c, 8), 2.5);
        QVector<int> order{3, 1, 2, 0};
        QVector<bool> en{true, false, true, true};
        QCOMPARE(Actions::autoAdvanceTarget(order, en, 3, rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT), 2);   // skips disabled cue 1
        QCOMPARE(Actions::autoAdvanceTarget(order, en, 0, rv::data::Cue::COMPLETION_TARGET_TYPE_NEXT), -1);
        QCOMPARE(Actions::autoAdvanceTarget(order, en, 0, rv::data::Cue::COMPLETION_TARGET_TYPE_FIRST), 3);  // loop to beginning
    }

    void calendar()
    {
        rv::data::Calendar::Event e;
        QDateTime base(QDate(2026, 12, 20), QTime(10, 0)); // Sunday
        e.mutable_date()->set_seconds(base.toSecsSinceEpoch());
        QVERIFY(calmath::occursBetween(e, base.addSecs(-5), base));
        QVERIFY(!calmath::occursBetween(e, base, base.addDays(30)));
        {   // skipped, and given another time
            auto once = e;
            once.add_recurrence_excluded_dates_v2()->set_seconds(base.toSecsSinceEpoch());
            QVERIFY(!calmath::occursBetween(once, base.addSecs(-5), base));
            QVERIFY(!calmath::nextOccurrence(once, base.addSecs(-5)).isValid());
            once.mutable_date()->set_seconds(base.addSecs(60).toSecsSinceEpoch());
            QCOMPARE(calmath::nextOccurrence(once, base), base.addSecs(60));
        }
        e.add_recurrence_days(rv::data::Calendar::Event::DAY_OF_WEEK_SUNDAY);
        QDateTime next = base.addDays(7);
        QVERIFY(calmath::occursBetween(e, next.addSecs(-1), next));
        QCOMPARE(calmath::nextOccurrence(e, base), next);
        e.add_recurrence_excluded_dates_v2()->set_seconds(next.toSecsSinceEpoch());
        QCOMPARE(calmath::nextOccurrence(e, base), base.addDays(14));
        e.mutable_recurrence_limit_date()->set_seconds(base.addDays(10).toSecsSinceEpoch());
        QVERIFY(!calmath::nextOccurrence(e, base).isValid());
    }

private slots:
    // a box that was emptied keeps its capitals for what is typed next
    void emptyTextKeepsItsCapitals()
    {
        rv::data::Graphics::Text t;
        t.mutable_attributes()->set_capitalization(rv::data::Graphics::Text::Attributes::CAPITALIZATION_ALL_CAPS);
        QTextDocument d;
        rtf::load(t, &d);
        QVERIFY(d.isEmpty());
        QTextCursor(&d).insertText("amazing love");
        rtf::store(&d, &t);
        QCOMPARE(int(t.attributes().capitalization()), 1);
        QCOMPARE(t.attributes().custom_attributes_size(), 0);
    }

    // the list of an open Calendar follows an event that has run, also while the calendar is off
    void calendarShowsWhatHasRun()
    {
        auto *cal = CalendarSchedule::instance();
        const bool was = cal->active();
        cal->setActive(false);
        const QString id = cal->add("Soon");
        const QDateTime at = QDateTime::currentDateTime().addSecs(120);
        cal->setInfo(id, "Soon", "", at);
        cal->check(at.addSecs(-60));
        QSignalSpy shown(cal, &CalendarSchedule::calendarChanged), ran(cal, &CalendarSchedule::fired);
        cal->check(at.addSecs(-30));
        QCOMPARE(shown.size(), 0);
        cal->check(at.addSecs(1));
        QCOMPARE(shown.size(), 1);
        QCOMPARE(ran.size(), 0);
        cal->check(QDateTime::currentDateTime());
        cal->remove(id);
        cal->setActive(was);
    }

    // what is drawn in memory is never read from the shared temporary folder, nor written there
    void scratchDocumentsStayInMemory()
    {
        const QString path = ctl::scratchPath("planted");
        QVERIFY(pro::savePresentation(path, pro::newPresentation("Planted")));
        const auto gone = qScopeGuard([&] { QFile::remove(path); });
        QVERIFY(!DocStore::instance()->get(path));
        QVERIFY(QFile::remove(path));
        DocStore::instance()->adopt(path, pro::newPresentation("Ours"));
        QVERIFY(DocStore::instance()->get(path));
        QVERIFY(DocStore::instance()->save(path));
        QVERIFY(!QFile::exists(path));
        DocStore::instance()->forget(path);
    }

    void timerColorTriggers()
    {
        timermath::Triggers t;
        timermath::parseTriggers("1:00 yellow; 0:10 #ff0000,", &t);
        QCOMPARE(t.size(), 2);
        for (const char *bad : {"1:00 yellow, nonsense", "yellow 0:30", "0:30 amarillo"}) QVERIFY(!timermath::parseTriggers(bad, &t).isEmpty());   // and keeps those it had
        QCOMPARE(t.size(), 2);
        QVERIFY(!timermath::triggerColor(t, 61, true).isValid());
        QCOMPARE(timermath::triggerColor(t, 60, true), QColor("yellow"));
        QCOMPARE(timermath::triggerColor(t, 5, true), QColor("red"));
        QCOMPARE(timermath::triggerColor(t, -30, true), QColor("red"));     // overrun keeps the last one
        QCOMPARE(timermath::triggerColor(t, 30, false), QColor("red"));     // counting up: 0:10 passed, 1:00 not yet
        QCOMPARE(timermath::triggerColor(t, 90, false), QColor("yellow"));
        timermath::Triggers again;
        timermath::parseTriggers(timermath::triggersText(t), &again);
        QCOMPARE(again.size(), 2);
        QCOMPARE(again.Get(0).time(), 60.0);
    }

    void updates()
    {
        QTcpServer srv;   // answers /latest and /dl/<file>
        QVERIFY(srv.listen(QHostAddress::LocalHost));
        const QString base = QString("http://127.0.0.1:%1").arg(srv.serverPort()), dl = base + "/dl/";
        const QByteArray payload(200000, 'x');
        QByteArray answer, requests;
        connect(&srv, &QTcpServer::newConnection, &srv, [&] {
            auto *s = srv.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [&, s] {
                const QByteArray q = s->readAll();
                requests += q;
                const QByteArray body = q.startsWith("GET /latest") ? answer : payload;
                s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                s->disconnectFromHost();
            });
        });
        auto json = [&](const QString &tag, const QByteArray &sum, const QString &url, const QString &name = "OpenPresenter-99.0.0.x86_64.rpm") {
            return QString(R"({"tag_name":"%1","body":"<b>notes</b>","assets":[{"name":"%2","size":%3,"digest":"sha256:%4","browser_download_url":"%5"}]})")
                .arg(tag, name).arg(payload.size()).arg(QString::fromLatin1(sum), url).toUtf8();
        };
        const QByteArray sum = QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex(), bad(64, '0');
        const QString url = dl + "v99.0.0/OpenPresenter-99.0.0.x86_64.rpm";

        QCOMPARE(Updates::parse(json("v99.0.0", sum, url), dl).assets.size(), 1);
        QCOMPARE(Updates::parse(json("v99.0.0", sum, "https://evil.example/a.rpm"), dl).assets.size(), 0);
        QCOMPARE(Updates::parse(json("v99.0.0", sum, dl + "../other/a.rpm"), dl).assets.size(), 0);
        QCOMPARE(Updates::parse(json("v99.0.0", sum, url, "../a.rpm"), dl).assets.size(), 0);
        QCOMPARE(Updates::parse(json("v99.0.0", "", url), dl).assets.size(), 0);   // no checksum
        QVERIFY(Updates::parse(json("v99.0.0-beta", sum, url), dl).version.isNull());
        QVERIFY(Updates::parse("not json", dl).version.isNull());

        Updates u(QUrl(base + "/latest"), dl, "rpm");
        QSignalSpy offered(&u, &Updates::offered), ready(&u, &Updates::ready);
        answer = json("v" + Prefs::instance()->version(), sum, url);
        u.check(false);
        QTRY_COMPARE(u.state(), QString("current"));
        QCOMPARE(offered.count(), 0);

        answer = json("v99.0.0", bad, url);
        u.checkAtStartup();   // on unless the user turns it off
        QTRY_COMPARE(u.state(), QString("available"));
        QCOMPARE(offered.count(), 1);
        QVERIFY(u.canInstall());
        u.install();
        QTRY_COMPARE(u.state(), QString("failed"));   // damaged download: nothing to install, nothing left behind
        QCOMPARE(ready.count(), 0);
        const QDir dir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/updates");
        QVERIFY(dir.entryList(QDir::Files).isEmpty());

        answer = json("v99.0.0", sum, url);
        u.check(false);
        QTRY_COMPARE(u.state(), QString("available"));
        u.install();
        QTRY_COMPARE(ready.count(), 1);
        QFile f(ready.first().first().toString());
        QVERIFY(f.open(QIODevice::ReadOnly) && f.readAll() == payload);

        u.skip();
        const auto shown = offered.count();
        u.check(false);
        QTRY_COMPARE(u.state(), QString("available"));
        QCOMPARE(offered.count(), shown);   // skipped: not offered again on its own
        Prefs::instance()->setValue("updates/auto", false);
        requests.clear();
        u.checkAtStartup();
        QTest::qWait(50);
        QVERIFY(requests.isEmpty());
    }

    void midiBytes()
    {
        QCOMPARE(midi::note(true, 1, 60, 127), QByteArray("\x90\x3c\x7f", 3));
        QCOMPARE(midi::note(false, 16, 200, -5), QByteArray("\x8f\x7f\x00", 3));
        QVERIFY(!midi::send("no such port", "x"));
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir root;
    qputenv("OPENPRESENTER_ROOT", root.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (root.path() + "/config").toUtf8());   // never the user's own settings
    qputenv("XDG_DATA_HOME", (root.path() + "/data").toUtf8());
    qputenv("XDG_CACHE_HOME", (root.path() + "/cache").toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    app.setOrganizationName("OpenPresenterTest");
    cleanStart();
    TestControls t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_controls.moc"
