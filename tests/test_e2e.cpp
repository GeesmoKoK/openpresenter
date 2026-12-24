#include <QClipboard>
#include <QMimeData>
#include <QTextBlock>
#include <QTextDocument>
#include <QSaveFile>
#include <QRandomGenerator>
// End to end: loads the real main window and drives it with clicks and keys on copies of the fixtures.
// Everything lives in a temporary directory; nothing outside it is read as settings or written.
#include <QDirIterator>
#include <QPainter>
#include <QSignalSpy>
#include <QQuickItemGrabResult>
#include <QtTest>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlExpression>
#include <QQmlContext>
#include <QQmlComponent>
#include <QQmlProperty>
#include <QSGRendererInterface>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QProcess>
#include <QTemporaryDir>
#include <google/protobuf/util/message_differencer.h>
#include "actions.h"
#include "appcontroller.h"
#include "docstore.h"
#include "keymapping.pb.h"
#include "livevideo.h"
#include "importers.h"
#include "macros.h"
#include "mediacue.h"
#include "mediaengine.h"
#include "mediaplaylists.h"
#include "networkapi.h"
#include "notifications.h"
#include "pp22.h"
#include "settings.h"
#include "slideops.h"
#include "timers.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QTcpServer>
#include <QTcpSocket>
#include "schedule.h"
#include "timeline.h"
#include "prodoc.h"
#include "rtf.h"
#include "props.h"
#include "screens.h"
#include "transitions.h"
#include "editorops.h"
#include "slidesmodel.h"
#include "stage.h"
#include "keymap.h"

extern void qml_register_types_OpenPresenter();
static QTemporaryDir *tmp;
static QString binary;

class TestE2E : public QObject {
    Q_OBJECT
    QQmlApplicationEngine *engine = nullptr;
    QQuickWindow *win = nullptr;
    AppController *app = nullptr;

    QString lib(const QString &name) const { return tmp->filePath("root/Libraries/Default/" + name + ".pro"); }
    QVariant js(const QString &code)
    {
        QQmlExpression e(qmlContext(win), win, code);
        bool undefined = false;
        const QVariant v = e.evaluate(&undefined);
        if (e.hasError()) qWarning() << code << e.error();
        return v.metaType() == QMetaType::fromType<QJSValue>() ? v.value<QJSValue>().toVariant() : v;
    }
    // findChild does not see delegates, so walk the item tree
    QQuickItem *item(const QString &name, QQuickItem *from = nullptr)
    {
        if (!from) from = win->contentItem()->window()->contentItem();
        if (from->objectName() == name) return from;
        for (QQuickItem *c : from->childItems())
            if (auto *r = item(name, c)) return r;
        return nullptr;
    }
    void click(QQuickItem *i, Qt::MouseButton b = Qt::LeftButton)
    {
        QVERIFY(i);
        QTest::mouseClick(win, b, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint());
    }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(win, k, m); }
    QQuickItem *tile(int row)
    {
        QQuickItem *t = nullptr;
        QTest::qWaitFor([&] {   // on a real display the tile may come with the next frame
            QQuickItem *g = item("slideGrid");
            if (g) { js(QString("grid.showRow(%1)").arg(row)); QMetaObject::invokeMethod(g, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, t), Q_ARG(int, row)); }
            return t != nullptr;
        }, 1000);
        return t;
    }
    void select(const QString &name)
    {
        app->setSelectedPath(lib(name));
        QTRY_VERIFY(tile(0));
    }
    void focusSlides() { win->contentItem()->forceActiveFocus(); }

    void clickWith(QQuickItem *i, Qt::KeyboardModifiers m, Qt::MouseButton b = Qt::LeftButton)
    {
        QVERIFY(i);
        QTest::mouseClick(win, b, m, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint());
    }
    void useMaster(const QString &f) { SlidesModel m; m.setPath(f); m.setArrangement({}); }   // earlier tests leave their arrangements
    QVariantList rows() { return js("grid.rows.slice().sort((a, b) => a - b)").toList(); }
    int cuesOnDisk(const QString &f) { rv::data::Presentation p; return pro::loadPresentation(f, p) ? p.cues_size() : -1; }
    // calls the item of the slide menu that is reached through these texts
    bool slideMenu(int cue, const QStringList &path)
    {
        QString want = "'" + path.join("','") + "'";
        return js(QString(R"((function(cue, path) {
            for (const o of grid.resources) if (o.hasOwnProperty("cue") && o.popup) {
                o.cue = cue
                let menu = o
                for (let step = 0; step < path.length; ++step) {
                    let hit = null
                    for (let i = 0; i < menu.count; ++i) { const it = menu.itemAt(i); if (it && it.text === path[step]) hit = it }
                    if (!hit) return false
                    if (step === path.length - 1) { hit.triggered(); return true }
                    menu = hit.subMenu
                    menu.aboutToShow()   // some submenus are filled when they open
                }
            }
            return false })(%1, [%2]))").arg(cue).arg(want)).toBool();
    }

    void drop(QPointF scene, QMimeData *mime)
    {
        const QPoint at = scene.toPoint();
        QDragEnterEvent enter(at, Qt::CopyAction, mime, Qt::LeftButton, {});
        QCoreApplication::sendEvent(win, &enter);
        QDragMoveEvent move(at, Qt::CopyAction, mime, Qt::LeftButton, {});
        QCoreApplication::sendEvent(win, &move);
        QDropEvent ev(at, Qt::CopyAction, mime, Qt::LeftButton, {});
        QCoreApplication::sendEvent(win, &ev);
    }
    void drop(QQuickItem *on, QMimeData *mime) { QVERIFY(on); drop(on->mapToScene(QPointF(on->width() / 2, on->height() / 2)), mime); }
    static QPointF edge(QQuickItem *i, double side) { return i->mapToScene(QPointF(side < 0 ? 5 : i->width() - 5, i->height() / 2)); }
    // what the tile of Show Controls with this action would drag
    QString payload(const QString &type, const QString &name, QQuickItem *from = nullptr)
    {
        if (!from) from = item("showControls");
        const QString p = from->property("payload").toString();
        if (p.contains("\"" + type + "\"") && p.contains("\"" + name + "\"")) return p;
        for (QQuickItem *c : from->childItems()) if (const QString r = payload(type, name, c); !r.isEmpty()) return r;
        return {};
    }
    QStringList described(const QString &f, int cue)
    {
        QStringList out;
        for (const QVariant &a : Actions::instance()->slideActions(f, cue)) out << Actions::describe(a.toMap());
        return out;
    }
    int cueOf(const QString &f, int row) { return pro::slidesInOrder(*DocStore::instance()->get(f), "-")[row].cueIndex; }

private slots:
    void initTestCase()
    {
        QDir().mkpath(tmp->filePath("root/Libraries/Default"));
        QDir().mkpath(tmp->filePath("root/Media"));
        for (const QFileInfo &f : QDir(FIXTURES "/pro7").entryInfoList({"*.pro"}))
            QVERIFY(QFile::copy(f.filePath(), tmp->filePath("root/Libraries/Default/" + f.fileName())));
        for (const auto &[n, c] : {std::pair{"red", Qt::red}, {"blue", Qt::blue}}) {
            QImage i(64, 36, QImage::Format_RGB32);
            i.fill(QColor(c));
            QVERIFY(i.save(tmp->filePath(QString("root/Media/%1.png").arg(n))));
        }
        {   // a calendar as older versions wrote it: one action, not a list
            rv::data::Calendar c;
            auto *e = c.add_events();
            pro::newUuid(e->mutable_uuid());
            e->set_name("Old");
            e->mutable_date()->set_seconds(QDateTime::currentSecsSinceEpoch() - 86400);
            e->mutable_action()->mutable_playlist()->mutable_playlist_uuid()->set_string("0F0F0F0F-1111-4222-8333-444444444444");
            QDir().mkpath(tmp->filePath("root/Configuration"));
            QFile out(tmp->filePath("root/Configuration/Calendar"));
            QVERIFY(out.open(QIODevice::WriteOnly) && out.write(QByteArray::fromStdString(c.SerializeAsString())) > 0);
        }
        engine = new QQmlApplicationEngine;
        engine->loadFromModule("OpenPresenter", "Main");
        QVERIFY(!engine->rootObjects().isEmpty());
        win = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        QVERIFY(win);
        app = AppController::instance();
        Actions::instance();
        win->resize(1600, 960);
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        QCOMPARE(app->proRoot(), tmp->filePath("root"));
        QCOMPARE(app->documents().size(), QDir(FIXTURES "/pro7").entryList({"*.pro"}).size());
    }
    void cleanup()
    {
        app->clearAll();
        win->setProperty("mode", "show");
        focusSlides();
    }
    void cleanupTestCase() { delete engine; engine = nullptr; }

    void openEveryFixture()
    {
        for (const QVariant &d : app->documents()) {
            const QString path = d.toMap()["path"].toString();
            app->setSelectedPath(path);
            QTRY_COMPARE(js("App.selectedPath").toString(), path);
            QTRY_COMPARE(item("slideGrid")->property("count").toInt(), int(pro::slidesInOrder(*DocStore::instance()->get(path)).size()));
            QVERIFY(win->title().contains(DocStore::instance()->name(path)));
        }
    }

    void clickNextPreviousAndClear()
    {
        select("Amazing Grace");
        click(tile(1));
        QCOMPARE(app->livePath(), lib("Amazing Grace"));
        QCOMPARE(app->liveRow(), 1);
        QVERIFY(!app->liveText().isEmpty());
        QVERIFY(tile(1)->property("live").toBool());
        QVERIFY(!tile(0)->property("live").toBool());
        key(Qt::Key_Right);
        QCOMPARE(app->liveRow(), 2);
        key(Qt::Key_Space);
        QCOMPARE(app->liveRow(), 3);
        key(Qt::Key_Left);
        key(Qt::Key_PageUp);
        QCOMPARE(app->liveRow(), 1);
        key(Qt::Key_F2);
        QVERIFY(!app->slideLayer());
        click(tile(0));
        app->triggerMedia(tmp->filePath("root/Media/red.png"));
        QVERIFY(app->slideLayer());
        click(item("clearMedia"));
        QVERIFY(app->mediaSource().isEmpty());
        QVERIFY(app->slideLayer());
        app->triggerMedia(tmp->filePath("root/Media/red.png"));
        click(item("clearAll"));
        QVERIFY(!app->slideLayer());
        QVERIFY(app->mediaSource().isEmpty());
    }

    // not grabWindow(): on Wayland it leaves Qt's surface lock held, and a later expose hangs or aborts (Qt 6.10)
    static QImage grabOf(QQuickItem *i)
    {
        const auto g = i->grabToImage();
        if (!g) return {};
        QSignalSpy ready(g.data(), &QQuickItemGrabResult::ready);
        (void)ready.wait(5000);
        return g->image();
    }

    void previewShowsTheLayers()
    {
        select("Amazing Grace");
        QQuickItem *p = item("preview");
        QVERIFY(p);
        auto grab = [&] { return grabOf(p); };
        auto whites = [&] { const QImage i = grab(); int n = 0; for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) n += qGray(i.pixel(x, y)) > 200; return n; };
        // the media shader may round a channel by one level
        auto near = [&](QColor want) { const QColor c = grab().pixelColor(3, 3); return qAbs(c.red() - want.red()) <= 2 && qAbs(c.green() - want.green()) <= 2 && qAbs(c.blue() - want.blue()) <= 2; };
        QTRY_COMPARE(whites(), 0);
        click(tile(0));
        QTRY_VERIFY(whites() > 100);
        app->triggerMedia(tmp->filePath("root/Media/red.png"));
        QTRY_VERIFY2(near(Qt::red), qPrintable(grab().pixelColor(3, 3).name()));
        key(Qt::Key_F2);
        QTRY_COMPARE(whites(), 0);
        QTRY_VERIFY2(near(Qt::red), qPrintable(grab().pixelColor(3, 3).name()));
        key(Qt::Key_F1);
        QTRY_VERIFY2(near(Qt::black), qPrintable(grab().pixelColor(3, 3).name()));
    }

    // Slides are deleted, undone and duplicated during the song: the audience sees no difference
    void editsLeaveTheScreenAlone()
    {
        const QString f = lib("Live Edit");
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", f));
        const auto gone = qScopeGuard([&] { app->clearAll(); app->setSelectedPath({}); DocStore::instance()->reload(f); DocStore::instance()->forget(f); QFile::remove(f); });   // reload: empties the undo stack
        app->setCurrentPlaylist({});
        select("Live Edit");
        QQuickItem *p = item("preview");
        click(tile(2));
        const QString live = app->liveText(), next = app->nextText();
        QTest::qWait(900);                                    // the transition is over
        const QImage before = grabOf(p);
        auto same = [&] { return app->liveText() == live && app->nextText() == next && grabOf(p) == before; };
        clickWith(tile(0), Qt::ControlModifier);              // selects, does not trigger
        clickWith(tile(2), Qt::ControlModifier);
        QCOMPARE(rows(), (QVariantList{0}));
        js("grid.command('delete')");
        QVERIFY(same());
        QCOMPARE(app->liveRow(), 1);
        QTRY_VERIFY(tile(1)->property("live").toBool() && !tile(2)->property("live").toBool());
        key(Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(same());
        QCOMPARE(app->liveRow(), 2);
        js(QString("grid.select([4], 4); SlideOps.duplicateSlide('%1', %2)").arg(f).arg(cueOf(f, 0)));
        QVERIFY(same());
        QCOMPARE(app->liveRow(), 3);
        QCOMPARE(rows(), (QVariantList{5}));                  // the same slide stays selected
        // the live slide goes: its picture stays
        js("grid.select([3], 3); grid.command('delete')");
        QVERIFY(same());
        QVERIFY(app->slideLayer());
        js("grid.selectedRow = -1");
        key(Qt::Key_Right);
        QCOMPARE(app->liveText(), next);
        QCOMPARE(app->liveRow(), 3);
    }

    void repeatedGroupsAdvance()
    {
        // V1 C V2 C: "next" after the second C must not jump back to V2
        const QString f = lib("Amazing Grace");
        auto *doc = DocStore::instance()->get(f);
        const QString a = js("LibraryOps.newArrangement('" + f + "', 'Repeat', false)").toString();
        QVERIFY(!a.isEmpty());
        const QString g0 = pro::uuid(doc->cue_groups(0).group().uuid()), g1 = pro::uuid(doc->cue_groups(1).group().uuid());
        js(QString("LibraryOps.setArrangementGroups('%1','%2',['%3','%4','%3'])").arg(f, a, g0, g1));
        doc->mutable_selected_arrangement()->set_string(a.toStdString());
        const auto order = pro::slidesInOrder(*doc);
        app->trigger(f, order[0].cueIndex);
        for (int i = 1; i < order.size(); ++i) { app->next(); QCOMPARE(app->liveRow(), i); }
        app->next();
        QCOMPARE(app->liveRow(), int(order.size()) - 1);
        doc->clear_selected_arrangement();
        DocStore::instance()->reload(f);
    }

    void disabledSlidesAreSkipped()
    {
        const QString f = lib("Holy Holy Holy");
        app->trigger(f, pro::slidesInOrder(*DocStore::instance()->get(f))[0].cueIndex);
        const int second = pro::slidesInOrder(*DocStore::instance()->get(f))[1].cueIndex;
        js(QString("SlideOps.toggleEnabled('%1',%2)").arg(f).arg(second));
        app->next();
        QCOMPARE(app->liveRow(), 2);
        js(QString("SlideOps.toggleEnabled('%1',%2)").arg(f).arg(second));
    }

    void saveKeepsTheDocument()
    {
        // open + save must not lose anything the original wrote
        for (const QFileInfo &f : QDir(FIXTURES "/pro7").entryInfoList({"*.pro"})) {
            rv::data::Presentation before, after;
            QVERIFY(pro::loadPresentation(f.filePath(), before));
            const QString copy = tmp->filePath(f.fileName());
            QFile::remove(copy);
            QVERIFY(QFile::copy(f.filePath(), copy));
            QVERIFY(DocStore::instance()->get(copy));
            QVERIFY(DocStore::instance()->save(copy));
            QVERIFY(pro::loadPresentation(copy, after));
            *after.mutable_last_modified_date() = before.last_modified_date();
            before.mutable_last_modified_date(); after.mutable_last_modified_date();
            QVERIFY2(google::protobuf::util::MessageDifferencer::Equals(before, after), qPrintable(f.fileName()));
        }
    }

    // Ctrl+Z in a text that was not touched leaves it; what is pasted takes the paragraph and, when plain, the letters of its place
    void undoAndPasteInTheText()
    {
        select("Plain Song");
        const QString f = lib("Plain Song");
        useMaster(f);
        auto *clip = QGuiApplication::clipboard();
        const QString was = clip->text();
        const auto restore = qScopeGuard([&] { clip->setText(was); });
        const int cue = cueOf(f, 0);
        auto stored = [&] { return pro::slideText(pro::mutableSlideOf(DocStore::instance()->get(f)->mutable_cues(cue))->base_slide()); };
        const QString text = stored();
        QVERIFY(!text.isEmpty());
        QTest::mouseDClick(win, Qt::LeftButton, {}, tile(0)->mapToScene(QPointF(40, 40)).toPoint());
        QTRY_COMPARE(win->property("mode").toString(), QString("edit"));
        QQuickItem *canvas = item("editCanvas");
        QTRY_VERIFY(canvas->width() > 100);
        QTest::qWait(100);
        auto enter = [&] { QTest::mouseDClick(win, Qt::LeftButton, {}, canvas->mapToScene(QPointF(canvas->width() / 2, canvas->height() / 2)).toPoint()); };
        enter();
        QTRY_VERIFY(item("canvasTextEdit") && item("canvasTextEdit")->hasActiveFocus());
        for (int i = 0; i < 4; ++i) key(Qt::Key_Z, Qt::ControlModifier);
        key(Qt::Key_Escape);
        QTRY_VERIFY(!item("canvasTextEdit"));
        QCOMPARE(stored(), text);

        enter();
        QTRY_VERIFY(item("canvasTextEdit") && item("canvasTextEdit")->hasActiveFocus());
        // with a larger line height the letters stay where they are drawn when the typing starts
        key(Qt::Key_Escape);
        QTRY_VERIFY(!item("canvasTextEdit"));
        auto firstRow = [&] {                               // of the letters, in the box
            const QRectF r = canvas->mapRectToScene(QRectF(canvas->width() * 0.2, 0, canvas->width() * 0.6, canvas->height()));
            const QImage img = win->grabWindow();
            const double k = img.width() / double(win->width());
            for (int y = r.top() * k; y < r.bottom() * k; ++y) {
                int n = 0;
                for (int x = r.left() * k; x < r.right() * k; ++x) n += img.pixelColor(x, y).lightness() > 200;
                if (n > 12 && n < r.width() * k * 0.5) return y;
            }
            return -1;
        };
        for (const double mult : {1.0, 1.8}) {
            js(QString("EditorOps.setProp('lineMult', %1)").arg(mult));
            QTest::qWait(150);
            const int drawn = firstRow();
            QVERIFY(drawn > 0);
            enter();
            QTRY_VERIFY(item("canvasTextEdit") && item("canvasTextEdit")->hasActiveFocus());
            key(Qt::Key_End, Qt::ControlModifier);
            QTest::qWait(150);
            const int typed = firstRow();
            QVERIFY2(std::abs(typed - drawn) <= 4, qPrintable(QString("%1: %2 %3").arg(mult).arg(drawn).arg(typed)));
            key(Qt::Key_Escape);
            QTRY_VERIFY(!item("canvasTextEdit"));
        }
        // formatted text that names no colour takes the one of its place
        enter();
        QTRY_VERIFY(item("canvasTextEdit") && item("canvasTextEdit")->hasActiveFocus());
        auto *html = new QMimeData;
        html->setHtml("<p>Amazing <b>grace</b> <span style='color:#ff0000'>red</span></p>");
        clip->setMimeData(html);
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_V, Qt::ControlModifier);
        key(Qt::Key_Escape);
        QTRY_VERIFY(!item("canvasTextEdit"));
        {
            QTextDocument d;
            for (const auto &e : pro::mutableSlideOf(DocStore::instance()->get(f)->mutable_cues(cue))->base_slide().elements()) if (e.element().has_text()) { rtf::load(e.element().text(), &d); break; }
            QCOMPARE(d.toPlainText(), QString("Amazing grace red"));
            QStringList colours;
            for (auto it = d.begin().begin(); !it.atEnd(); ++it) colours << it.fragment().charFormat().foreground().color().name();
            colours.removeDuplicates();
            QCOMPARE(colours, QStringList({"#ffffff", "#ff0000"}));
        }

        enter();
        QTRY_VERIFY(item("canvasTextEdit") && item("canvasTextEdit")->hasActiveFocus());
        js("EditorOps.setProp('align', 2)");              // right: neither the default nor the centre of a new box
        js("EditorOps.setProp('font.size', 61)");
        const QVariant align = js("EditorOps.props.align");
        clip->setText("new words\nsecond line");
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_V, Qt::ControlModifier);
        for (int line = 0; line < 2; ++line) {
            key(line ? Qt::Key_End : Qt::Key_Home, Qt::ControlModifier);
            QTRY_COMPARE(js("EditorOps.props['font.size']").toDouble(), 61.0);
            QCOMPARE(js("EditorOps.props.align"), align);
        }
        key(Qt::Key_A, Qt::ControlModifier);                // and with its own letters
        key(Qt::Key_C, Qt::ControlModifier);
        QVERIFY(clip->mimeData()->hasHtml());
        key(Qt::Key_V, Qt::ControlModifier);
        key(Qt::Key_Home, Qt::ControlModifier);
        QTRY_COMPARE(js("EditorOps.props.align"), align);
        QCOMPARE(js("EditorOps.props['font.size']").toDouble(), 61.0);
        key(Qt::Key_Escape);
        QTRY_VERIFY(!item("canvasTextEdit"));
        QCOMPARE(stored(), QString("new words\nsecond line"));
        while (stored() != text && js("EditorOps.canUndo").toBool()) js("EditorOps.undo()");
        QCOMPARE(stored(), text);
        key(Qt::Key_S, Qt::ControlModifier);
        win->setProperty("mode", "show");
    }

    void editTextOnTheCanvas()
    {
        select("Plain Song");
        QTest::mouseDClick(win, Qt::LeftButton, {}, tile(0)->mapToScene(QPointF(40, 40)).toPoint());
        QTRY_COMPARE(win->property("mode").toString(), QString("edit"));
        QQuickItem *canvas = item("editCanvas");
        QVERIFY(canvas);
        QTRY_VERIFY(canvas->width() > 100);
        QTest::qWait(100);
        QTest::mouseDClick(win, Qt::LeftButton, {}, canvas->mapToScene(QPointF(canvas->width() / 2, canvas->height() / 2)).toPoint());
        QTRY_VERIFY(item("canvasTextEdit") && item("canvasTextEdit")->hasActiveFocus());
        key(Qt::Key_A, Qt::ControlModifier);
        for (char c : QByteArray("Edited by the tesX")) QTest::keyClick(win, c);
        // a size for the selected letter: Return, or Escape without a change, goes back to the text
        key(Qt::Key_Left, Qt::ShiftModifier);
        QTRY_VERIFY(item("num-font.size") && item("num-font.size")->isVisible());
        for (const int leave : {Qt::Key_Escape, Qt::Key_Return}) {
            click(item("num-font.size"));
            QTRY_VERIFY(item("num-font.size")->hasActiveFocus());
            key(Qt::Key_A, Qt::ControlModifier);
            for (char c : QByteArray("44")) QTest::keyClick(win, c);
            key(Qt::Key(leave));
            QTRY_VERIFY(item("canvasTextEdit")->hasActiveFocus());
            const double size = js("EditorOps.props['font.size']").toDouble();
            QVERIFY2((size == 44) == (leave == Qt::Key_Return), qPrintable(QString("%1, field %2, selection %3-%4").arg(size).arg(item("num-font.size")->property("text").toString()).arg(item("canvasTextEdit")->property("selectionStart").toInt()).arg(item("canvasTextEdit")->property("selectionEnd").toInt())));
        }
        const bool bold = js("EditorOps.props.bold").toBool();
        click(item("style-bold"));                          // the button does not take the keyboard
        QTRY_COMPARE(js("EditorOps.props.bold").toBool(), !bold);
        QVERIFY(item("canvasTextEdit")->hasActiveFocus());
        QTest::keyClick(win, 't');
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!item("canvasTextEdit"));
        QTest::qWait(50);
        key(Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(win->property("mode").toString(), QString("show"));
        QTRY_VERIFY(([&] {
            rv::data::Presentation p;
            if (!pro::loadPresentation(lib("Plain Song"), p)) return false;
            return pro::slideText(pro::slideOf(p.cues(pro::slidesInOrder(p)[0].cueIndex))->base_slide()).contains("Edited by the test");
        }()));
    }

    void shiftDragKeepsTheSelection()
    {
        select("Amazing Grace");
        win->setProperty("mode", "edit");
        focusSlides();
        QTRY_VERIFY(js("EditorOps.elements.length").toInt() > 0);
        const int n = js("EditorOps.elements.length").toInt();
        js("EditorOps.insert('shape', 1)");
        QTRY_COMPARE(js("EditorOps.elements.length").toInt(), n + 1);
        const QString e = QString("EditorOps.elements[%1]").arg(n);
        js(QString("EditorOps.setGeometry(%1, 700, 400, 300, 200)").arg(n));
        QTest::qWait(100);
        QQuickItem *page = item("editCanvas");
        QVERIFY(page);
        const qreal zoom = page->width() / js("EditorOps.slideSize.width").toDouble();
        auto at = [&](qreal x, qreal y) { return page->mapToScene(QPointF(x, y) * zoom).toPoint(); };
        QTest::mouseClick(win, Qt::LeftButton, {}, at(850, 500));
        QTRY_COMPARE(js("EditorOps.selection.join()").toString(), QString::number(n));
        const double x = js(e + ".x").toDouble(), y = js(e + ".y").toDouble();
        QTest::mousePress(win, Qt::LeftButton, Qt::ShiftModifier, at(850, 500));
        for (int i = 1; i <= 8; ++i) {
            const QPoint p = at(850 + i * 25, 500 + i * 4);
            QMouseEvent move(QEvent::MouseMove, p, win->mapToGlobal(p), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier);
            QCoreApplication::sendEvent(win, &move);
        }
        QTest::mouseRelease(win, Qt::LeftButton, Qt::ShiftModifier, at(1050, 532));
        QTRY_VERIFY(js(e + ".x").toDouble() > x + 100);
        QCOMPARE(js(e + ".y").toDouble(), y);
        QCOMPARE(js("EditorOps.selection.join()").toString(), QString::number(n));
        QTest::mouseClick(win, Qt::LeftButton, Qt::ShiftModifier, at(1050, 500));              // without a move: out of the selection
        QTRY_COMPARE(js("EditorOps.selection.length").toInt(), 0);
        QTest::mouseClick(win, Qt::LeftButton, Qt::ShiftModifier, at(1050, 500));
        QTRY_COMPARE(js("EditorOps.selection.length").toInt(), 1);

        // the list of objects: a drag moves the object behind another, and the keys are for it again after a new name
        QQuickItem *list = item("editorObjectList");
        auto row = [&](int i) { QQuickItem *r = nullptr; QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i)); return r; };
        QTRY_VERIFY(row(1));
        settled(list);
        const QPoint from = row(0)->mapToScene(QPointF(40, row(0)->height() / 2)).toPoint(), to = from + QPoint(0, int(row(0)->height()));
        QTest::mousePress(win, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 8; ++i) QTest::mouseMove(win, from + (to - from) * i / 8);
        QTest::mouseRelease(win, Qt::LeftButton, {}, to);
        QTRY_COMPARE(js("EditorOps.selection.join()").toString(), QString::number(n - 1));
        QTRY_VERIFY(row(1));
        QTest::mouseDClick(win, Qt::LeftButton, {}, to);
        QTRY_VERIFY(item("objectName", row(1)) && item("objectName", row(1))->hasActiveFocus());
        for (char c : QByteArray("Box")) QTest::keyClick(win, c);
        key(Qt::Key_Return);
        const QString b = QString("EditorOps.elements[%1]").arg(n - 1);
        QTRY_COMPARE(js(b + ".name").toString(), QString("Box"));
        const double was = js(b + ".x").toDouble();
        key(Qt::Key_Right);
        QTRY_COMPARE(js(b + ".x").toDouble(), was + 1);
        js("EditorOps.removeSelected()");
        QTRY_COMPARE(js("EditorOps.elements.length").toInt(), n);
        win->setProperty("mode", "show");
    }

    void playlistItemsAreDropped()
    {
        const QString other = app->createPlaylist("Next Week"), open = app->createPlaylist("This Week");
        app->setCurrentPlaylist(open);
        app->addToPlaylist(lib("It Is Well"));
        app->addPlaceholder("Opening song");
        app->addToPlaylist(lib("Amazing Grace"));
        app->addPlaceholder("Closing song");
        const auto *doc = DocStore::instance()->get(lib("Amazing Grace"));
        const QString arr = doc->arrangements_size() ? QString::fromStdString(doc->arrangements(0).uuid().string()) : QString();
        if (!arr.isEmpty()) app->setPlaylistItemArrangement(2, arr);
        QQuickItem *detail = item("detailList"), *outline = item("outlineList");
        auto names = [&] { QStringList l; for (const auto &i : app->playlistItems()) l << i.toMap()["name"].toString(); return l; };
        auto row = [&](int i) { QQuickItem *r = nullptr; QMetaObject::invokeMethod(detail, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i)); return r; };
        auto center = [](QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); };
        auto drag = [&](int from, QPoint to) {
            settled(row(from));
            const QPoint at = center(row(from));
            QTest::mousePress(win, Qt::LeftButton, {}, at);
            for (int i = 1; i <= 10; ++i) { QTest::mouseMove(win, at + (to - at) * i / 10); QTest::qWait(10); }
            QTest::mouseRelease(win, Qt::LeftButton, {}, to);
        };
        QTRY_VERIFY(detail->property("count").toInt() == 4 && row(3));
        settled(detail);   // the panels take their places after the change of view
        const QStringList was = names();
        // onto the name of another playlist: a copy with its arrangement
        QVERIFY(QMetaObject::invokeMethod(outline, "positionViewAtEnd"));
        QTRY_VERIFY(labelled("Next Week", outline) && outline->contains(outline->mapFromScene(center(labelled("Next Week", outline)))));
        drag(2, center(labelled("Next Week", outline)));
        QTRY_COMPARE(js("App.playlists.find(p => p.uuid === '" + other + "').count").toInt(), 1);
        QCOMPARE(names(), was);
        const QVariantMap mine = app->playlistItems()[2].toMap();
        app->setCurrentPlaylist(other);
        const QVariantMap copy = app->playlistItems()[0].toMap();
        QCOMPARE(copy["path"], mine["path"]);
        QCOMPARE(copy["arrangement"], mine["arrangement"]);
        QVERIFY(copy["uuid"] != mine["uuid"]);
        app->setCurrentPlaylist(open);
        // onto a placeholder: the song takes its place; a placeholder does not
        QTRY_VERIFY(detail->property("count").toInt() == 4 && row(3));
        drag(3, center(row(1)));
        QTRY_COMPARE(names(), QStringList({was[0], was[3], was[1], was[2]}));
        QTRY_VERIFY(row(3));
        drag(0, center(row(2)));
        QTRY_COMPARE(names(), QStringList({was[3], was[0], was[2]}));
        QTRY_VERIFY(row(2));
        drag(2, center(row(0)));
        QTRY_COMPARE(names(), QStringList({was[2], was[0]}));
        app->deletePlaylist(open);
        app->deletePlaylist(other);
    }

    void textStyleIsCopied()
    {
        select("Amazing Grace");
        win->setProperty("mode", "edit");
        focusSlides();
        QTRY_VERIFY(js("EditorOps.elements.length").toInt() > 0);
        js("EditorOps.selection = [0]; EditorOps.setProp('font.size', 33); EditorOps.setProp('bold', true)");
        QTRY_COMPARE(js("EditorOps.props['font.size']").toInt(), 33);
        key(Qt::Key_C, Qt::ControlModifier | Qt::AltModifier);
        js("EditorOps.setProp('font.size', 80); EditorOps.setProp('bold', false)");
        QTRY_COMPARE(js("EditorOps.props['font.size']").toInt(), 80);
        key(Qt::Key_V, Qt::ShiftModifier | Qt::AltModifier);
        QTRY_COMPARE(js("EditorOps.props['font.size']").toInt(), 33);
        QVERIFY(js("EditorOps.props['bold']").toBool());
        key(Qt::Key_Z, Qt::ControlModifier);   // one step for the whole style
        QTRY_COMPARE(js("EditorOps.props['font.size']").toInt(), 80);
        QVERIFY(!js("EditorOps.props['bold']").toBool());
        for (int i = 0; i < 4; ++i) js("EditorOps.undo()");
        js("EditorOps.selection = []");
    }

    void playlistRunsAcrossItems()
    {
        const QString pl = app->createPlaylist("Sunday");
        app->setCurrentPlaylist(pl);
        app->addHeader("Songs", Qt::blue);
        app->addToPlaylist(lib("It Is Well"));
        app->addToPlaylist(lib("Holy Holy Holy"));
        QCOMPARE(js("App.playlistItems.length").toInt(), 3);
        QTRY_COMPARE(item("detailList")->property("count").toInt(), 3);
        app->setSelectedItem(1);
        QTRY_VERIFY(tile(0));
        click(tile(0));
        const int n = pro::slidesInOrder(*DocStore::instance()->get(lib("It Is Well"))).size();
        for (int i = 0; i < n; ++i) key(Qt::Key_Right);
        QCOMPARE(app->livePath(), lib("Holy Holy Holy"));
        QCOMPARE(app->liveRow(), 0);
        QCOMPARE(app->selectedItem(), 2);
        // and it is on disk in the original's format
        rv::data::PlaylistDocument d;
        QVERIFY(pro::loadPlaylist(tmp->filePath("root/Playlists/Library"), d));
        QCOMPARE(d.root_node().playlists().playlists(0).items().items_size(), 3);
    }

    void mediaItemsPlayBetweenPresentations()
    {
        const QString before = app->currentPlaylist();
        const QString pl = app->createPlaylist("With media");
        app->setCurrentPlaylist(pl);
        const QString image = QDir(tmp->filePath("root/Media")).entryInfoList({"*.png"}).first().filePath();
        app->addToPlaylist(lib("It Is Well"));
        app->addMediaToPlaylist({QUrl::fromLocalFile(image).toString(), "/no/such/file.txt"});
        app->addToPlaylist(lib("Holy Holy Holy"));
        QCOMPARE(js("App.playlistItems.map(i => i.kind).join()").toString(), QString("presentation,cue,presentation"));
        app->clearAll();
        app->setSelectedItem(0);
        const int n = pro::slidesInOrder(*DocStore::instance()->get(lib("It Is Well"))).size();
        QTRY_VERIFY(tile(n - 1));
        click(tile(n - 1));
        app->next();
        QCOMPARE(app->selectedItem(), 1);
        QTRY_COMPARE(QUrl(app->mediaSource()).toLocalFile(), image);
        app->next();
        QCOMPARE(app->livePath(), lib("Holy Holy Holy"));
        // selecting the item: Next shows it
        app->clearAll();
        app->setSelectedItem(1);
        QVERIFY(app->mediaSource().isEmpty());
        app->next();
        QTRY_COMPARE(QUrl(app->mediaSource()).toLocalFile(), image);
        app->clearAll();
        app->deletePlaylist(pl);
        app->setCurrentPlaylist(before);
    }

    void exportAndImportAgain()
    {
        const QString pl = app->currentPlaylist(), zip = tmp->filePath("Sunday.proPlaylist");
        QVERIFY(js(QString("LibraryOps.exportPlaylist('%1','%2').ok").arg(pl, zip)).toBool());
        const int docs = app->documents().size();
        app->createLibrary("Second");
        app->setCurrentLibrary("Second");
        QCOMPARE(app->documents().size(), 0);
        js("LibraryOps.importFiles(['" + zip + "'])");
        QCOMPARE(app->documents().size(), 2);
        rv::data::Presentation a, b;
        QVERIFY(pro::loadPresentation(lib("It Is Well"), a));
        QVERIFY(pro::loadPresentation(tmp->filePath("root/Libraries/Second/It Is Well.pro"), b));
        QCOMPARE(b.cues_size(), a.cues_size());
        QCOMPARE(pro::slideText(pro::slideOf(b.cues(0))->base_slide()), pro::slideText(pro::slideOf(a.cues(0))->base_slide()));

        const QString bundle = tmp->filePath("song.probundle");
        QVERIFY(js(QString("LibraryOps.exportBundle('%1','%2').ok").arg(lib("Amazing Grace"), bundle)).toBool());
        js("LibraryOps.importFiles(['" + bundle + "'])");
        QCOMPARE(app->documents().size(), 3);
        app->setCurrentLibrary("Default");
        QCOMPARE(app->documents().size(), docs);
    }

    static void shot(QQuickWindow *w, const QString &name)   // OPENPRESENTER_E2E_SHOTS=<dir>: pictures of the windows to look at
    {
        if (const QString dir = qEnvironmentVariable("OPENPRESENTER_E2E_SHOTS"); !dir.isEmpty()) {
            const QImage top = grabOf(w->contentItem());
            QImage all(top.size(), QImage::Format_RGB32);
            all.fill(w->color());   // the window's own background is not part of the grab
            QPainter(&all).drawImage(0, 0, top);
            all.save(dir + "/" + name + ".png");
        }
    }

    void showModeEditsCanBeUndone()
    {
        select("Holy Holy Holy");
        const QString f = lib("Holy Holy Holy");
        auto count = [&] { rv::data::Presentation p; pro::loadPresentation(f, p); return p.cues_size(); };
        const int n = count();
        click(tile(1));
        focusSlides();
        key(Qt::Key_C, Qt::ControlModifier);
        key(Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(count(), n + 1);
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), n + 1);
        key(Qt::Key_Delete);
        QTRY_COMPARE(count(), n);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(count(), n + 1);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(count(), n);
        key(Qt::Key_Y, Qt::ControlModifier);
        QTRY_COMPARE(count(), n + 1);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(count(), n);
    }

    void copyrightLineFollowsTheSettings()
    {
        const QString f = lib("Amazing Grace");
        js("SlideOps.setCcli('" + f + "', {title: 'Grace', artist: 'J. Newton', year: 1779, publisher: 'PD', song: 22025, display: true})");
        js("Prefs.setValue('ccli/license', '12345'); Prefs.setValue('ccli/display', true); Prefs.setValue('ccli/when', 'First Slide')");
        select("Amazing Grace");
        click(tile(0));
        QCOMPARE(app->copyrightText(), QString("“Grace” J. Newton © 1779 PD CCLI #12345"));
        QTRY_VERIFY(item("copyright")->isVisible());
        app->next();
        QCOMPARE(app->copyrightText(), QString());
        js("Prefs.setValue('ccli/when', 'All Slides')");
        QVERIFY(!app->copyrightText().isEmpty());
        js("Prefs.setValue('ccli/display', false)");
        QVERIFY(app->copyrightText().isEmpty());
        QCOMPARE(js("Prefs.value('ccli/display', true) === false").toBool(), true); // ini text "false" must stay false
    }

    void foldersReloadByThemselves()
    {
        const int n = app->documents().size();
        QVERIFY(QFile::copy(lib("Plain Song"), lib("Dropped In")));
        QTRY_COMPARE(app->documents().size(), n + 1);
        QVERIFY(QFile::remove(lib("Dropped In")));
        QTRY_COMPARE(app->documents().size(), n);
        // another program rewrites an open document
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(lib("Plain Song"), p));
        DocStore::instance()->get(lib("Plain Song"));
        p.set_name("Changed Outside");
        QTest::qWait(20);
        QVERIFY(pro::savePresentation(lib("Plain Song"), p));
        QTRY_COMPARE(DocStore::instance()->name(lib("Plain Song")), QString("Changed Outside"));
    }

    void switchingWorkspaceKeepsBothPlaylistFiles()
    {
        const QString one = tmp->filePath("root"), two = tmp->filePath("other");
        const int here = app->playlists().size();
        QVERIFY(here > 0);
        app->setProRoot(two);
        QCOMPARE(app->playlists().size(), 0);
        app->createPlaylist("Elsewhere");
        app->setProRoot(one);
        QCOMPARE(app->playlists().size(), here);
        rv::data::PlaylistDocument d;
        QVERIFY(pro::loadPlaylist(two + "/Playlists/Library", d));
        QCOMPARE(d.root_node().playlists().playlists_size(), 1);
    }

    void hotKeysAndMappings()
    {
        const QString f = lib("Rock Of Ages (Toplady)");
        select("Rock Of Ages (Toplady)");
        const int last = pro::slidesInOrder(*DocStore::instance()->get(f)).size() - 1;
        js(QString("SlideOps.setHotKey('%1', %2, 'k')").arg(f).arg(pro::slidesInOrder(*DocStore::instance()->get(f))[last].cueIndex));
        focusSlides();
        key(Qt::Key_K);
        QCOMPARE(app->liveRow(), last);
        QCOMPARE(tile(last)->property("hotKey").toString(), QString("K"));
        // global group key: first slide of the group with that name
        const QString group = pro::slidesInOrder(*DocStore::instance()->get(f))[0].groupName;
        js("Prefs.groups = [{uuid: '', name: '" + group + "', color: '#ff0000', hotKey: 'V'}]");
        key(Qt::Key_V);
        QCOMPARE(app->liveRow(), 0);
        QTRY_COMPARE(tile(0)->property("hotKey").toString(), QString("V"));
        // typing in a text field must not trigger anything
        js("quickSearch.open()");
        QTRY_VERIFY(js("typing || quickSearch.active").toBool());
        js("quickSearch.close()");
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        focusSlides();
        // remap a menu command and a macro
        js("KeyMap.assign('menu', 'Presentation/Clear All', '', 'Ctrl+Shift+X')");
        key(Qt::Key_F1);
        QVERIFY(app->slideLayer());
        key(Qt::Key_X, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!app->slideLayer());
        js("KeyMap.reset('menu', 'Presentation/Clear All')");
        const QString macro = js("Macros.add('Mapped')").toString();
        QVariantMap a = Actions::newAction("presentation");
        a["targetName"] = "Amazing Grace";
        Macros::instance()->addAction(macro, a);
        js("KeyMap.assign('macro', '" + macro + "', 'Mapped', 'Ctrl+Alt+G')");
        key(Qt::Key_G, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(app->livePath(), lib("Amazing Grace"));
        // stored the way the original does
        rv::data::KeyMappingDocument d;
        QFile file(tmp->filePath("root/Configuration/KeyMappings"));
        QVERIFY(file.open(QIODevice::ReadOnly) && d.ParseFromString(file.readAll().toStdString()));
        QCOMPARE(d.windows_keymappings_size() + d.macos_keymappings_size(), 1);
    }

    void noKeyConflictsAtFirst()
    {
        js("KeyMap.resetAll(); keyMappings.show()");
        QCOMPARE(js("keyMappings.rows.filter(r => r.conflict).map(r => r.name).join()").toString(), QString());
        js("KeyMap.assign('menu', 'View/Calendar', 'Calendar', 'Ctrl+P')");
        const auto put = qScopeGuard([this] { js("KeyMap.resetAll(); keyMappings.close()"); });
        QCOMPARE(js("keyMappings.rows.filter(r => r.conflict).length").toInt(), 2);
    }

    void keyMappingsWindowRecordsKeys()
    {
        js("keyMappings.show()");
        auto *w = win->findChild<QQuickWindow *>("keyMappings");
        QVERIFY(w && QTest::qWaitForWindowActive(w));
        auto *l = w->findChild<QQuickItem *>("keyList");
        QTRY_VERIFY(l && l->property("count").toInt() > 60);
        w->setProperty("filter", "Configure Clear Groups");
        QTRY_COMPARE(l->property("count").toInt(), 1);
        QTest::mouseDClick(w, Qt::LeftButton, {}, l->mapToScene(QPointF(30, 10)).toPoint());
        QTRY_VERIFY(!w->property("editing").toString().isEmpty());
        QTRY_VERIFY(w->isActive() && w->activeFocusItem() && w->activeFocusItem()->objectName() == "keyRecorder");   // keys sent earlier are lost
        QTest::keyClick(w, Qt::Key_J, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::keyClick(w, Qt::Key_Return);
        QCOMPARE(js("KeyMap.sequence('menu', 'Presentation/Configure Clear Groups…')").toString(), QString("Ctrl+Shift+J"));
        w->setProperty("filter", "");
        shot(w, "keys");
        js("KeyMap.resetAll(); keyMappings.close()");
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    void pro6ImportWindow()
    {
        const QString from = tmp->filePath("Six");
        QVERIFY(QDir().mkpath(from) && QFile::copy(FIXTURES "/pro6/v6 - Amazing Grace.pro6", from + "/Six Song.pro6"));
        QFile list(from + "/Default.pro6pl");
        QVERIFY(list.open(QIODevice::WriteOnly));
        list.write("<RVPlaylistDocument versionNumber=\"600\"><RVPlaylistNode displayName=\"root\" type=\"0\" rvXMLIvarName=\"rootNode\"><array rvXMLIvarName=\"children\">"
                   "<RVPlaylistNode displayName=\"Six Sunday\" type=\"3\"><array rvXMLIvarName=\"children\"><RVHeaderCue displayName=\"Start\" color=\"0 0 1 1\"/>"
                   "<RVDocumentCue displayName=\"Six Song\" filePath=\"%2FUsers%2Fme%2FDocuments%2FProPresenter6%2FSix%20Song.pro6\"/></array></RVPlaylistNode></array></RVPlaylistNode></RVPlaylistDocument>");
        list.close();
        QVERIFY(js("(() => { const c = menuBar.commands.find(c => c.id === 'File/Import/ProPresenter 6…'); if (!c) return false; c.action.trigger(); return true })()").toBool());
        auto *w = win->findChild<QQuickWindow *>("workspaceImport");
        QVERIFY(w && QTest::qWaitForWindowActive(w));
        QVERIFY(w->title().contains("ProPresenter 6"));
        QTRY_VERIFY(w->findChild<QQuickItem *>("wsTitle")->width() > 0);   // laid out
        shot(w, "pro6");
        const int had = int(app->playlists().size());
        js(QString("Pp22.importPro6('%1')").arg(from));   // what the folder dialog does
        QTRY_COMPARE(js("Pp22.state").toString(), QString("done"));
        QTRY_VERIFY(w->findChild<QQuickItem *>("wsSummary")->isVisible());
        QVERIFY(w->findChild<QQuickItem *>("wsSummary")->property("text").toString().contains("Presentations: 1"));
        shot(w, "pro6-done");
        QCOMPARE(app->playlists().size(), had + 1);
        const QVariantMap sunday = app->playlists().last().toMap();
        QCOMPARE(sunday["name"].toString(), QString("Six Sunday"));
        const QVariantList items = app->itemsOf(sunday["uuid"].toString());
        QCOMPARE(items.size(), 2);
        QCOMPARE(items[0].toMap()["kind"].toString(), QString("header"));
        QCOMPARE(items[1].toMap()["path"].toString(), lib("Six Song"));
        auto *close = w->findChild<QQuickItem *>("wsClose");
        QTest::mouseClick(w, Qt::LeftButton, {}, close->mapToScene(QPointF(close->width() / 2, close->height() / 2)).toPoint());
        QTRY_VERIFY(!w->isVisible());
        QCOMPARE(js("Pp22.state").toString(), QString());
        app->deletePlaylist(sunday["uuid"].toString());   // the other tests count what is there
        QVERIFY(QFile::remove(lib("Six Song")));
        app->refreshLibrary();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    void workspaceImportWindow()
    {
        if (!js("Pp22.available").toBool()) QSKIP("built without the reader");
        const QString from = tmp->filePath("Workspaces");
        for (QDirIterator it(FIXTURES "/pp22/Workspaces", QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString f = it.next(), t = from + "/" + QDir(FIXTURES "/pp22/Workspaces").relativeFilePath(f);
            QDir().mkpath(QFileInfo(t).path());
            QVERIFY(QFile::copy(f, t));
        }
        js("menuBar.workspaceImportRequested()");
        auto *w = win->findChild<QQuickWindow *>("workspaceImport");
        QVERIFY(w && QTest::qWaitForWindowActive(w));
        auto press = [w](QQuickItem *i) { QTest::mouseClick(w, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint()); };
        js(QString("Pp22.open('%1')").arg(from));
        QTRY_COMPARE(js("Pp22.state").toString(), QString("ready"));
        auto *list = w->findChild<QQuickItem *>("wsList"), *go = w->findChild<QQuickItem *>("wsImport");
        QTRY_VERIFY(list && list->isVisible() && list->property("count").toInt() == 2);
        QTRY_VERIFY(list->property("displayText").toString().startsWith("Main Campus"));
        auto *timers = item("ws_timers", w->contentItem());
        QTRY_VERIFY(timers && timers->width() > 0 && timers->property("text").toString().endsWith("1"));
        QVERIFY(QTest::qWaitFor([&] { const QPointF at = timers->mapToScene({}); QTest::qWait(100); return timers->mapToScene({}) == at; }));   // laid out
        press(timers);
        QTRY_VERIFY(!timers->property("checked").toBool());
        shot(w, "workspace");
        const int had = app->playlists().size();
        press(go);
        QTRY_COMPARE(js("Pp22.state").toString(), QString("done"));
        QTRY_VERIFY(w->findChild<QQuickItem *>("wsSummary")->property("text").toString().contains("Hymns/Not Here"));
        shot(w, "workspace-done");
        QVERIFY(QFileInfo::exists(tmp->filePath("root/Libraries/Hymns/Amazing Grace.pro")));
        QCOMPARE(app->playlists().size(), had + 3);
        QVERIFY(!Pp22::instance()->summary().contains("Timers"));   // not chosen
        press(w->findChild<QQuickItem *>("wsClose"));
        QTRY_VERIFY(!w->isVisible());
        QCOMPARE(js("Pp22.state").toString(), QString());
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    static QString silence(const QString &file, int ms)   // a WAV nobody hears
    {
        const quint32 rate = 8000, n = rate * ms / 1000 * 2;
        QByteArray b;
        QDataStream d(&b, QIODevice::WriteOnly);
        d.setByteOrder(QDataStream::LittleEndian);
        d.writeRawData("RIFF", 4); d << quint32(36 + n); d.writeRawData("WAVEfmt ", 8);
        d << quint32(16) << quint16(1) << quint16(1) << rate << rate * 2 << quint16(2) << quint16(16);
        d.writeRawData("data", 4); d << n;
        b.append(QByteArray(n, 0));
        QFile f(file);
        return f.open(QIODevice::WriteOnly) && f.write(b) == b.size() ? file : QString();
    }

    void goToNextWaitsForTheAudio()
    {
        const QString f = lib("Holy Holy Holy"), wav = silence(tmp->filePath("root/Media/silence.wav"), 400);
        select("Holy Holy Holy");
        const int cue = pro::slidesInOrder(*DocStore::instance()->get(f))[0].cueIndex;
        auto *act = Actions::instance();
        QVariantMap a = Actions::newAction("audio");
        a["file"] = wav;
        act->setSlideActions(f, cue, {a});
        act->setGoToNext(f, cue, 0, "next", true);
        QVERIFY(act->goToNext(f, cue)["afterMedia"].toBool());
        click(tile(0));
        QCOMPARE(app->liveRow(), 0);
        QCOMPARE(act->autoAdvanceRemaining(), -1.0);
        QTRY_COMPARE_WITH_TIMEOUT(app->liveRow(), 1, 8000);
        app->clearAll();
        act->setSlideActions(f, cue, {});
        act->setGoToNext(f, cue, 0, "next");
        // the audio bin reads the length of its files
        js("AudioPlaylists.createPlaylist('Bin')");
        js("AudioPlaylists.addFiles(['" + wav + "'])");
        QTRY_COMPARE(js("AudioPlaylists.tracks[0].duration").toInt(), 400);
        js("AudioPlaylists.setTrackPlayback(0, 'time', 2)");
        QCOMPARE(js("AudioPlaylists.tracks[0].playback + AudioPlaylists.tracks[0].amount").toString(), QString("time2"));
    }

    void actionPaletteAddsToTheSlide()
    {
        select("Holy Holy Holy");
        click(tile(1));
        js("palette.show(); palette.picked('clear')");
        const QString f = lib("Holy Holy Holy");
        const int cue = pro::slidesInOrder(*DocStore::instance()->get(f))[1].cueIndex;
        QCOMPARE(Actions::instance()->slideActions(f, cue).size(), 1);
        auto *w = win->findChild<QQuickWindow *>("slideActions");
        QVERIFY(w && QTest::qWaitForWindowExposed(w));
        shot(w, "actions");
        w->close();
        js("palette.close()");
        QTRY_COMPARE(tile(1)->property("actions").toList().size(), 1);
        Actions::instance()->setSlideActions(f, cue, {});
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    void clearGroupCanRestartThePresentation()
    {
        select("Amazing Grace");
        click(tile(2));
        const QString g = js("ClearGroups.add('Again')").toString();
        js("ClearGroups.setNextSlide('" + g + "', true); ClearGroups.trigger('" + g + "')");
        QVERIFY(!app->slideLayer());
        app->next();
        QCOMPARE(app->liveRow(), 0);
        js("ClearGroups.remove('" + g + "')");
    }

    void mediaBinDropsAndTimeline()
    {
        auto *bin = MediaPlaylists::instance();
        select("Amazing Grace");
        bin->setCurrent(bin->createPlaylist("Dropped"));
        QMimeData files;
        files.setUrls({QUrl::fromLocalFile(tmp->filePath("root/Media/red.png")), QUrl::fromLocalFile(tmp->filePath("root/Media/blue.png"))});
        drop(item("mediaGrid"), &files);
        QTRY_COMPARE(bin->items().size(), 2);
        // bin cue onto a slide, then the slide brings its media
        QMimeData cue;
        cue.setData("application/x-openpresenter-media", "1");
        drop(tile(2), &cue);
        QCOMPARE(bin->slideMedia(lib("Amazing Grace"), 2)["name"].toString(), QString("blue"));
        click(tile(2));
        QVERIFY(app->mediaSource().endsWith("blue.png"));
        // video input: click puts it on air, the clear button takes it off
        LiveVideo::instance()->addInput("Cam", "openpresenter:test", "Test Signal");
        auto *outline = item("mediaOutline");
        QTest::mouseClick(win, Qt::LeftButton, {}, outline->mapToScene(QPointF(30, 10)).toPoint());
        QTRY_VERIFY(item("liveVideoGrid")->isVisible());
        QTest::qWait(50);
        QVERIFY(LiveVideo::instance()->live().isEmpty());
        QTest::mouseClick(win, Qt::LeftButton, {}, item("liveVideoGrid")->mapToScene(QPointF(60, 50)).toPoint());
        QTRY_VERIFY(!LiveVideo::instance()->live().isEmpty());
        click(item("clearLiveVideo"));
        QVERIFY(LiveVideo::instance()->live().isEmpty());
        // timeline: record a slide by clicking it
        const QString path = lib("Amazing Grace");
        click(item("timelineButton"));
        QTRY_VERIFY(item("timelinePanel")->isVisible());
        QTest::qWait(50);
        click(item("timelineRecord"));
        click(item("timelinePlay"));
        QTest::qWait(150);
        click(tile(1));
        click(item("timelinePlay"));
        QCOMPARE(Timeline::instance()->cues(path).size(), 1);
        QCOMPARE(Timeline::instance()->cues(path)[0].toMap()["cue"].toInt(), 1);
        click(item("timelineButton"));
    }

    void printsAPdf()
    {
        const QString pdf = tmp->filePath("out.pdf");
        QVERIFY(js("LibraryOps.writePdf('" + lib("Amazing Grace") + "', '" + QUrl::fromLocalFile(pdf).toString() + "', 6)").toBool());
        QFile f(pdf);
        QVERIFY(f.open(QIODevice::ReadOnly) && f.read(5) == "%PDF-" && f.size() > 2000);
        QVERIFY(!js("LibraryOps.writePdf('/no/such.pro', '" + pdf + "', 6)").toBool());
        if (const QString dir = qEnvironmentVariable("OPENPRESENTER_E2E_SHOTS"); !dir.isEmpty()) { QFile::remove(dir + "/print.pdf"); QFile::copy(pdf, dir + "/print.pdf"); }
    }

    void printsTheRunningOrder()
    {
        LibraryOps ops;
        const QString before = app->currentPlaylist(), song = lib("Amazing Grace");
        const QString pl = app->createPlaylist("Sunday"), pdf = tmp->filePath("order.pdf");
        QVERIFY(!js("LibraryOps.writeRunningOrder('" + pl + "', '" + pdf + "')").toBool());   // nothing in it
        app->setCurrentPlaylist(pl);
        app->addHeader("Welcome", Qt::blue);
        app->addToPlaylist(song);
        QVariantList groups = ops.arrangementGroups(song, {});
        QVERIFY(!groups.isEmpty());
        const QString id = groups[0].toMap()["uuid"].toString(), name = groups[0].toMap()["name"].toString();
        const QString twice = ops.newArrangement(song, "Twice", false);
        ops.setArrangementGroups(song, twice, {id, id, id});
        app->setPlaylistItemArrangement(1, twice);
        const QVariantList rows = ops.runningOrder(pl);
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[0].toMap()["kind"].toString(), QString("header"));
        QVERIFY2(rows[1].toMap()["detail"].toString().endsWith(name + " \u00d73"), qPrintable(rows[1].toMap()["detail"].toString()));
        for (int i = 0; i < 40; ++i) app->addToPlaylist(lib("Holy Holy Holy"));   // more than a page
        QVERIFY(js("LibraryOps.writeRunningOrder('" + pl + "', '" + QUrl::fromLocalFile(pdf).toString() + "')").toBool());
        QVERIFY(QFileInfo(pdf).size() > 2000);
        if (const QString dir = qEnvironmentVariable("OPENPRESENTER_E2E_SHOTS"); !dir.isEmpty()) { QFile::remove(dir + "/order.pdf"); QFile::copy(pdf, dir + "/order.pdf"); }
        ops.deleteArrangement(song, twice);
        app->deletePlaylist(pl);
        app->setCurrentPlaylist(before);
    }

    void printsTheMedia()
    {
        QImage noise(400, 225, QImage::Format_RGB32);
        for (int y = 0; y < noise.height(); ++y) for (int x = 0; x < noise.width(); ++x) noise.setPixel(x, y, QRandomGenerator::global()->generate());
        const QString png = tmp->filePath("noise.png"), pdf = tmp->filePath("media.pdf"), doc = tmp->filePath("Printed.pro");
        QVERIFY(noise.save(png));
        QVERIFY(QFile::copy(lib("Amazing Grace"), doc));
        auto size = [&] { return js("LibraryOps.writePdf('" + doc + "', '" + QUrl::fromLocalFile(pdf).toString() + "', 6)").toBool() ? QFileInfo(pdf).size() : 0; };
        const qint64 plain = size();
        QVERIFY(plain > 2000);
        QVariantMap a = Actions::newAction("media");
        a["file"] = png;
        Actions::instance()->setSlideActions(doc, 0, {a});
        QVERIFY(size() > plain + 100000);
    }

    void cleanUpFindsOnlyUnusedMedia()
    {
        const QString media = tmp->filePath("root/Media/");
        QImage i(4, 4, QImage::Format_RGB32);
        i.fill(Qt::red);
        const QString used = media + "Used épico 1.png", unused = media + "Nobody.png", prop = media + "p.png";
        for (const QString &f : {used, unused, prop}) QVERIFY(i.save(f));
        QVariantMap a = Actions::newAction("media");
        a["file"] = used;
        const QString doc = lib("Amazing Grace");
        Actions::instance()->setSlideActions(doc, 0, {a});
        // a bare relative name, as other programs write it
        rv::data::Presentation other;
        QVERIFY(pro::loadPresentation(doc, other));
        other.mutable_cues(1)->add_actions()->mutable_media()->mutable_element()->mutable_url()->mutable_local()->set_path("p.png");
        QVERIFY(QDir().mkpath(tmp->filePath("root/Themes")));
        QVERIFY(pro::savePresentation(tmp->filePath("root/Themes/x"), other));
        QStringList found;
        const QVariantMap r = js("LibraryOps.unusedMedia()").toMap();
        QVERIFY(r["ok"].toBool());
        for (const auto &v : r["files"].toList()) found << v.toMap()["path"].toString();
        QVERIFY(found.contains(unused));
        QVERIFY(!found.contains(used));
        QVERIFY(!found.contains(prop));
        // a file in use is refused even if asked for
        QCOMPARE(js("LibraryOps.trashMedia(['" + used + "'])").toStringList(), QStringList{used});
        QVERIFY(QFile::exists(used));
        js("settingsWindow.openTab('library')");
        QVERIFY(QMetaObject::invokeMethod(win->findChild<QObject *>("cleanUpDialog"), "ask"));
        QVERIFY(QFile::exists(unused));   // only a list so far
        QTest::qWait(200);
        shot(win->findChild<QObject *>("cleanUpDialog")->property("parent").value<QQuickItem *>()->window(), "cleanup");
        QVERIFY(QMetaObject::invokeMethod(win->findChild<QObject *>("cleanUpDialog"), "close"));
        js("settingsWindow.close()");
        Actions::instance()->setSlideActions(doc, 0, {});
        QFile::remove(tmp->filePath("root/Themes/x"));
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    // sends raw bytes, returns the whole answer
    QByteArray ask(const QByteArray &raw, const QString &host = "127.0.0.1")
    {
        QTcpSocket s;
        s.connectToHost(host, quint16(Prefs::instance()->value("network/port").toInt()));
        (void)QTest::qWaitFor([&] { return s.state() == QAbstractSocket::ConnectedState || s.state() == QAbstractSocket::UnconnectedState; }, 2000);   // refused: no need to wait
        if (s.state() != QAbstractSocket::ConnectedState) return "no connection";
        s.write(raw);
        (void)QTest::qWaitFor([&] { return s.state() == QAbstractSocket::UnconnectedState; }, 5000);
        return s.readAll();
    }
    QByteArray get(const QByteArray &path, const QByteArray &extra = {}, const QByteArray &method = "GET", const QByteArray &body = {})
    {
        return ask(method + ' ' + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nX-OpenPresenter-Request: 1\r\n" + extra + (body.isEmpty() ? QByteArray() : "Content-Length: " + QByteArray::number(body.size()) + "\r\n") + "\r\n" + body);
    }

    void networkApiIsClosedByDefault()
    {
        auto *net = NetworkApi::instance();
        auto *prefs = Prefs::instance();
        QVERIFY(!net->running());
        quint16 port;
        { QTcpServer probe; QVERIFY(probe.listen(QHostAddress::LocalHost)); port = probe.serverPort(); }
        prefs->setValue("network/port", port);
        prefs->setValue("network/enabled", true);
        QVERIFY2(net->running(), qPrintable(net->error()));
        QVERIFY(!net->lan());
        prefs->setValue("network/lan", true);      // no password: still this computer only
        QVERIFY(net->running() && !net->lan());
        QString other;
        for (const QHostAddress &a : QNetworkInterface::allAddresses()) if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback()) other = a.toString();
        if (!other.isEmpty()) QVERIFY(!ask("GET /version HTTP/1.1\r\n\r\n", other).startsWith("HTTP/"));   // refused; macOS may show a connection that closes at once
        QVERIFY(get("/version").startsWith("HTTP/1.1 200"));

        net->setPassword("sesame");
        QVERIFY(net->lan());
        QVERIFY(!prefs->value("network/passwordHash").toString().contains("sesame"));
        const QByteArray good = "Authorization: Basic " + QByteArray("x:sesame").toBase64() + "\r\n";
        {   // together: each refusal takes a second, on purpose
            QElapsedTimer t;
            t.start();
            std::vector<std::unique_ptr<QTcpSocket>> asked;
            for (const char *path : {"/", "/version", "/v1/macros", "/v1/trigger/next"}) {
                asked.push_back(std::make_unique<QTcpSocket>());
                asked.back()->connectToHost("127.0.0.1", port);
                asked.back()->write(QByteArray("GET ") + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nX-OpenPresenter-Request: 1\r\n\r\n");
            }
            for (auto &s : asked) {
                QTRY_COMPARE(s->state(), QAbstractSocket::UnconnectedState);
                QVERIFY(s->readAll().startsWith("HTTP/1.1 401"));
            }
            QVERIFY(t.elapsed() >= 900);
        }
        QCOMPARE(app->liveCue(), -1);
        QVERIFY(get("/v1/macros", "Authorization: Basic " + QByteArray("x:wrong").toBase64() + "\r\n").startsWith("HTTP/1.1 401"));
        QTest::qWait(350);
        QVERIFY(get("/v1/macros", good).startsWith("HTTP/1.1 200"));
        net->setPassword({});
        QVERIFY(!net->lan());
        prefs->setValue("network/lan", false);
    }

    void networkApiControlsTheShow()
    {
        QVERIFY(NetworkApi::instance()->running());
        auto value = [&](const QByteArray &path) { const QByteArray r = get(path); return QJsonDocument::fromJson("[" + r.mid(r.indexOf("\r\n\r\n") + 4) + "]").array().at(0); };
        select("Amazing Grace");
        QVERIFY(get("/v1/presentation/focused/0/trigger").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->liveRow(), 0);
        QVERIFY(value("/v1/status/slide")["current"]["text"].toString().startsWith("Amazing grace"));
        QCOMPARE(value("/v1/status/layers")["slide"].toBool(), true);
        const QJsonObject active = value("/v1/presentation/active")["presentation"].toObject();
        QCOMPARE(active["id"].toObject()["name"].toString(), QString("Amazing Grace"));
        QCOMPARE(active["total_cues"].toInt(), int(pro::slidesInOrder(*DocStore::instance()->get(lib("Amazing Grace"))).size()));
        const QByteArray id = active["id"].toObject()["uuid"].toString().toLatin1();
        QVERIFY(get("/v1/presentation/" + id + "/3/trigger").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->liveRow(), 3);
        QCOMPARE(value("/v1/presentation/slide_index")["presentation_index"]["index"].toInt(), 3);
        for (const char *bad : {"/99/trigger", "/-1/trigger", "/x/trigger", "/99999999999999/trigger"}) QVERIFY(get("/v1/presentation/" + id + bad).startsWith("HTTP/1.1 404"));
        QVERIFY(get("/v1/presentation/active/next/trigger").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->liveRow(), 4);
        QVERIFY(get("/v1/presentation/active/previous/trigger").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->liveRow(), 3);
        for (const QJsonValue v : value("/v1/stage/layout_map").toArray()) QVERIFY(v.toObject()["layout"].isObject());   // the first one, when none was chosen
        // while a song is being edited, a remote shows another without taking the editor away
        const QString pl = app->createPlaylist("Remote"), listed = app->currentPlaylist();
        app->setCurrentPlaylist(pl);
        app->addToPlaylist(lib("Holy Holy Holy"));
        app->addMediaToPlaylist({QUrl::fromLocalFile(tmp->filePath("root/Media/red.png")).toString()});
        app->setCurrentPlaylist(listed);
        select("Amazing Grace");
        win->setProperty("mode", "edit");
        QTRY_VERIFY(app->editing());
        QVERIFY(get("/v1/library/Default/It%20Is%20Well/2/trigger").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->livePath(), lib("It Is Well"));
        QCOMPARE(app->liveRow(), 2);
        QVERIFY(get("/v1/playlist/Remote/0/trigger").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->livePath(), lib("Holy Holy Holy"));
        QVERIFY(get("/v1/playlist/Remote/1/trigger").startsWith("HTTP/1.1 204"));
        QTRY_VERIFY(app->mediaSource().endsWith("red.png"));
        QCOMPARE(app->selectedPath(), lib("Amazing Grace"));
        QCOMPARE(app->currentPlaylist(), listed);
        win->setProperty("mode", "show");
        QTRY_VERIFY(!app->editing());
        app->clearMedia();
        app->deletePlaylist(pl);
        QVERIFY(get("/v1/library/Default/It%20Is%20Well/1/trigger").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->livePath(), lib("It Is Well"));
        QCOMPARE(app->liveRow(), 1);
        QVERIFY(get("/v1/clear/layer/slide").startsWith("HTTP/1.1 204"));
        QVERIFY(!app->slideLayer());

        QVERIFY(get("/v1/stage/message", {}, "PUT", "\"Wrap up\"").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->property("stageMessage").toString(), QString("Wrap up"));
        QCOMPARE(value("/v1/stage/message").toString(), QString("Wrap up"));
        QVERIFY(get("/v1/stage/message", {}, "DELETE").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->property("stageMessage").toString(), QString());

        const QString timer = Timers::instance()->add("Api timer");
        QVERIFY(get("/v1/timer/Api%20timer/start").startsWith("HTTP/1.1 204"));
        QVERIFY(Timers::instance()->isRunning(timer));
        const double before = Timers::instance()->seconds(timer);
        QVERIFY(get("/v1/timer/" + timer.toLatin1() + "/increment/60").startsWith("HTTP/1.1 204"));
        QVERIFY(std::abs(Timers::instance()->seconds(timer) - before) > 50);
        QVERIFY(get("/v1/timer/" + timer.toLatin1() + "/increment/nan").startsWith("HTTP/1.1 404"));
        QVERIFY(get("/v1/timer/" + timer.toLatin1() + "/stop").startsWith("HTTP/1.1 204"));
        Timers::instance()->remove(timer);

        // no answer names a file or a folder
        app->triggerMedia(tmp->filePath("root/Media/red.png"));
        for (const char *path : {"/", "/version", "/v1/libraries", "/v1/library/0", "/v1/presentation/active", "/v1/presentation/focused", "/v1/presentation/slide_index", "/v1/playlists", "/v1/timers",
                                 "/v1/timers/current", "/v1/messages", "/v1/props", "/v1/macros", "/v1/looks", "/v1/look/current", "/v1/clear/groups", "/v1/stage/layouts", "/v1/stage/screens", "/v1/stage/layout_map", "/v1/status/slide",
                                 "/v1/status/layers", "/v1/status/screens", "/v1/status/audience_screens", "/v1/transport/presentation/current", "/v1/transport/audio/time"}) {
            const QByteArray r = get(path);
            QVERIFY2(r.startsWith("HTTP/1.1 200"), path);
            QVERIFY2(!r.contains(tmp->path().toUtf8()) && !r.contains(".pro\"") && !r.contains(".png"), path);
        }
        for (const char *path : {"/etc/passwd", "/../../etc/passwd", "/v1/library/..%2f..", "/v1/library/Default/..%2F..%2Fx/trigger", "/v1/", "/v1/status/x", "/v1/look/none/trigger"}) QVERIFY2(get(path).startsWith("HTTP/1.1 404"), path);
    }

    void networkApiRefusesBadRequests()
    {
        // a web page of another site, as <img src> or a simple fetch: no custom header
        select("Amazing Grace");
        app->trigger(lib("Amazing Grace"), pro::slidesInOrder(*DocStore::instance()->get(lib("Amazing Grace"))).at(0).cueIndex, 0);
        for (const QByteArray &extra : {QByteArray(), QByteArray("Sec-Fetch-Site: cross-site\r\n"), QByteArray("Origin: http://evil.example\r\n")})
            for (const char *path : {"/v1/trigger/next", "/v1/clear/layer/slide", "/v1/macro/0/trigger", "/v1/timers/start"})
                QVERIFY2(ask("GET " + QByteArray(path) + " HTTP/1.1\r\nHost: 127.0.0.1\r\n" + extra + "\r\n").startsWith("HTTP/1.1 403"), path);
        QCOMPARE(app->liveRow(), 0);
        QVERIFY(app->slideLayer());
        QVERIFY(ask("GET /v1/status/slide HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n").startsWith("HTTP/1.1 200"));   // reading needs nothing
        // the same request with the header, and as the web page sends it
        QVERIFY(ask("GET /v1/trigger/next HTTP/1.1\r\nHost: 127.0.0.1\r\nX-OpenPresenter-Request: 1\r\n\r\n").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->liveRow(), 1);
        const QByteArray page = ask("GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nSec-Fetch-Site: none\r\n\r\n");
        QVERIFY(page.startsWith("HTTP/1.1 200") && page.contains("'X-OpenPresenter-Request':'1'"));
        QVERIFY(page.contains("x.text") && ask("GET /v1/presentation/focused HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n").contains("Amazing grace"));   // the words are on its buttons
        QVERIFY(ask("GET /v1/trigger/previous HTTP/1.1\r\nHost: 127.0.0.1\r\nSec-Fetch-Site: same-origin\r\nX-OpenPresenter-Request: 1\r\n\r\n").startsWith("HTTP/1.1 204"));
        QCOMPARE(app->liveRow(), 0);
        // with a password: a plain client may leave the header out, a browser may not (it may have the password cached)
        NetworkApi::instance()->setPassword("sesame");
        const QByteArray auth = "Authorization: Basic " + QByteArray("x:sesame").toBase64() + "\r\n";
        QVERIFY(ask("GET /v1/trigger/next HTTP/1.1\r\nHost: 127.0.0.1\r\n" + auth + "\r\n").startsWith("HTTP/1.1 204"));
        QVERIFY(ask("GET /v1/trigger/next HTTP/1.1\r\nHost: 127.0.0.1\r\nSec-Fetch-Site: cross-site\r\n" + auth + "\r\n").startsWith("HTTP/1.1 403"));
        QCOMPARE(app->liveRow(), 1);
        NetworkApi::instance()->setPassword({});
        QVERIFY(get("/v1/macros", "Origin: http://evil.example\r\n").startsWith("HTTP/1.1 403"));
        QVERIFY(get("/v1/macros", "Origin: null\r\n").startsWith("HTTP/1.1 403"));
        QVERIFY(get("/v1/macros", "Sec-Fetch-Site: cross-site\r\n").startsWith("HTTP/1.1 403"));
        QVERIFY(get("/v1/macros", "Origin: http://127.0.0.1\r\n").startsWith("HTTP/1.1 200"));
        QVERIFY(ask("GET /v1/macros HTTP/1.1\r\nHost: evil.example\r\n\r\n").startsWith("HTTP/1.1 403"));   // DNS rebinding
        QVERIFY(ask("GET /v1/macros HTTP/1.1\r\n\r\n").startsWith("HTTP/1.1 403"));
        QVERIFY(ask("POST /v1/x HTTP/1.1\r\nHost: localhost\r\nContent-Length: 70000\r\n\r\n").startsWith("HTTP/1.1 413"));
        for (const char *len : {"-1", "x", "99999999999999999999"}) QVERIFY(ask("POST /v1/x HTTP/1.1\r\nHost: localhost\r\nContent-Length: " + QByteArray(len) + "\r\n\r\n").startsWith("HTTP/1.1 400"));
        QVERIFY(ask("POST /v1/x HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: chunked\r\n\r\n").startsWith("HTTP/1.1 400"));
        QVERIFY(ask("GET / HTTP/1.1\r\nX: " + QByteArray(20000, 'a')).startsWith("HTTP/1.1 431"));
        QVERIFY(ask("nonsense\r\n\r\n").startsWith("HTTP/1.1 400"));
        QVERIFY(get("/v1/stage/message", {}, "PUT", "{broken").startsWith("HTTP/1.1 400"));
        QVERIFY(get("/v1/macros", {}, "PATCH").startsWith("HTTP/1.1 405"));
        js("settingsWindow.openTab('network')");
        QTest::qWait(200);
        shot(win->findChild<QObject *>("cleanUpDialog")->property("parent").value<QQuickItem *>()->window(), "network");
        js("settingsWindow.close()");
        Prefs::instance()->setValue("network/enabled", false);
        QVERIFY(!NetworkApi::instance()->running());
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    // audit round 1, F1: Up/Down select playlist or library items without triggering; Right/Space then start them
    void upDownSelectItemsNotSlides()
    {
        const QString pl = app->createPlaylist("Arrows");
        app->setCurrentPlaylist(pl);
        app->addToPlaylist(lib("It Is Well"));
        app->addHeader("Break", Qt::blue);
        app->addToPlaylist(lib("Amazing Grace"));
        QTRY_COMPARE(item("detailList")->property("count").toInt(), 3);
        app->setSelectedItem(0);
        QTRY_VERIFY(tile(0));
        click(tile(0));
        QCOMPARE(app->livePath(), lib("It Is Well"));
        focusSlides();
        key(Qt::Key_Down);
        QCOMPARE(app->selectedItem(), 2);              // the header is skipped
        QCOMPARE(app->selectedPath(), lib("Amazing Grace"));
        QCOMPARE(app->livePath(), lib("It Is Well"));  // nothing was triggered
        QCOMPARE(app->liveRow(), 0);
        key(Qt::Key_Up);
        QCOMPARE(app->selectedItem(), 0);
        key(Qt::Key_Down);
        key(Qt::Key_Right);
        QCOMPARE(app->livePath(), lib("Amazing Grace"));
        QCOMPARE(app->liveRow(), 0);
        key(Qt::Key_PageDown);
        QCOMPARE(app->liveRow(), 1);
        // a library: the next presentation of the list as shown
        app->setCurrentPlaylist({});
        QTRY_VERIFY(!js("library.playlistMode").toBool());
        app->setSelectedPath(lib("Amazing Grace"));
        const QStringList names = js("library.libraryModel.map(d => d.name)").toStringList();
        key(Qt::Key_Down);
        QCOMPARE(app->selectedPath(), lib(names.value(names.indexOf("Amazing Grace") + 1)));
        key(Qt::Key_Up);
        QCOMPARE(app->selectedPath(), lib("Amazing Grace"));
        QCOMPARE(app->livePath(), lib("Amazing Grace"));
        QCOMPARE(app->liveRow(), 1);
    }

    // F2: Group ▸ offers Settings ▸ Groups, the file's own groups and Other…
    void groupMenuOffersGlobalGroups()
    {
        select("Amazing Grace");
        const QString f = lib("Amazing Grace");
        const QStringList choices = js("grid.groupChoices.map(g => g.name)").toStringList();
        QStringList global;
        for (const QVariant &g : Prefs::instance()->groups()) global << g.toMap()["name"].toString();
        QCOMPARE(choices.mid(0, global.size()), global);
        // a global group with a hot key that this file does not have yet
        const QString chorus = "Refrain";
        const QVariantList original = Prefs::instance()->groups();
        QVariantList withRefrain = original;
        withRefrain << QVariantMap{{"name", chorus}, {"color", QColor("#12A4B6")}, {"hotKey", "R"}};
        Prefs::instance()->setGroups(withRefrain);
        QTRY_VERIFY(js("grid.groupChoices.some(g => g.name === 'Refrain')").toBool());
        auto groupOf = [&](int cue) {
            const auto *p = DocStore::instance()->get(f);
            for (const auto &cg : p->cue_groups())
                for (const auto &id : cg.cue_identifiers())
                    if (pro::uuid(id) == pro::uuid(p->cues(cue).uuid())) return cg.group();
            return rv::data::Group();
        };
        const int before = DocStore::instance()->get(f)->cue_groups_size();
        const char *pick = R"((function(cue, name) {
            for (const o of grid.resources) if (o.hasOwnProperty("cue") && o.popup) {
                o.cue = cue
                for (let i = 0; i < o.count; ++i) { const it = o.itemAt(i); if (it && it.text === "Group")
                    for (let j = 0; j < it.subMenu.count; ++j) { const x = it.subMenu.itemAt(j); if (x && x.text === name) { x.triggered(); return true } } }
            }
            return false })(%1, "%2"))";
        QVERIFY(js(QString(pick).arg(0).arg(chorus)).toBool());
        QCOMPARE(QString::fromStdString(groupOf(0).name()), chorus);
        QCOMPARE(pro::color(groupOf(0).color(), true).name(), QString("#12a4b6"));
        QCOMPARE(groupOf(0).hotkey().code(), hotkey::code("R"));
        QCOMPARE(DocStore::instance()->get(f)->cue_groups_size(), before);   // the first slide of a group: all of it
        QCOMPARE(QString::fromStdString(groupOf(1).name()), chorus);
        QVERIFY(js(QString(pick).arg(1).arg(chorus)).toBool());   // is so already
        QCOMPARE(DocStore::instance()->get(f)->cue_groups_size(), before);
        QCOMPARE(QString::fromStdString(groupOf(1).name()), chorus);
        js("grid.assignOtherGroup(2, 'Coda')");
        QCOMPARE(QString::fromStdString(groupOf(2).name()), QString("Coda"));
        QVERIFY(js("Prefs.groups.some(g => g.name === 'Coda')").toBool());
        QVERIFY(js("grid.groupChoices.filter(g => g.name === 'Coda').length === 1").toBool());
        for (int i = 0; i < 3; ++i) js("EditorOps.undo()");
        QCOMPARE(DocStore::instance()->get(f)->cue_groups_size(), before);
        QVERIFY(QString::fromStdString(groupOf(0).name()) != chorus);
        Prefs::instance()->setGroups(original);
    }

    // F3: toolbar Text formats the selected slide, or every slide, in one undo step
    void textButtonFormatsSlides()
    {
        select("Holy Holy Holy");
        const QString f = lib("Holy Holy Holy");
        auto size = [&](int cue) { return js(QString("EditorOps.slideTextStyle(App.selectedPath, %1)['font.size']").arg(cue)).toDouble(); };
        const int n = DocStore::instance()->get(f)->cues_size();
        QVERIFY(n > 2);
        const double s1 = size(1);
        click(item("textButton"));
        QTRY_VERIFY(js("toolbar.textPopover.opened").toBool());
        js("toolbar.textPopover.set('font.size', 61); toolbar.textPopover.set('bold', true)");
        click(item("textApply"));
        for (int c = 0; c < n; ++c) if (js(QString("!!EditorOps.slideTextStyle(App.selectedPath, %1)['hasText']").arg(c)).toBool()) QCOMPARE(size(c), 61.0);
        QVERIFY(js("EditorOps.slideTextStyle(App.selectedPath, 0).bold").toBool());
        js("EditorOps.undo()");
        QCOMPARE(size(1), s1);
        // one selected slide
        js("grid.selectedRow = 1");
        const int cue = js("grid.currentCue").toInt(), other = cue == 0 ? 2 : 0;
        const double otherSize = size(other);
        click(item("textButton"));
        QTRY_VERIFY(js("toolbar.textPopover.opened").toBool());
        QCOMPARE(js("toolbar.textPopover.cue").toInt(), cue);
        js("toolbar.textPopover.set('font.size', 33)");
        click(item("textApply"));
        QCOMPARE(size(cue), 33.0);
        QCOMPARE(size(other), otherSize);
        js("EditorOps.undo(); grid.selectedRow = -1");
    }

    // U1/U2: table group rows and the "…" options, saved in settings
    void slideViewOptions()
    {
        select("Amazing Grace");
        js("grid.viewMode = 'table'");
        QTRY_VERIFY(item("tableGroupHeader"));
        QVERIFY(item("tableNumber"));
        js("grid.setOpt('table', 'truncate', 'middle'); grid.setOpt('table', 'bg', '#203040')");
        QCOMPARE(Prefs::instance()->value("show/viewOptions").toMap().value("table.truncate").toString(), QString("middle"));
        QCOMPARE(Prefs::instance()->value("show/viewOptions").toMap().value("table.bg").toString(), QString("#203040"));
        js("grid.viewMode = 'grid'; grid.columns = 4; grid.setOpt('grid', 'byGroup', true)");
        // every group starts a row of 4; the slides keep their order
        SlidesModel m;
        m.setPath(lib("Amazing Grace"));
        QVariantList expect;
        for (int r = 0; r < m.count(); ++r) {
            if (r > 0 && m.get(r)["groupId"] != m.get(r - 1)["groupId"]) while (expect.size() % 4) expect << -1;
            expect << r;
        }
        QVERIFY(expect.contains(-1));
        QTRY_COMPARE(item("slideGrid")->property("cells").toList(), expect);   // the grid model follows the document once it is saved
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), expect.size());
        js("grid.setOpt('grid', 'byGroup', false); grid.setOpt('table', 'bg', ''); grid.setOpt('table', 'truncate', 'end')");
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), m.count());
    }

    // audit round 2, F1: several slides, and none of the ways to select them goes on air
    void severalSlidesCanBeSelected()
    {
        const QString f = lib("Amazing Grace");
        useMaster(f);
        select("Amazing Grace");
        const int n = DocStore::instance()->get(f)->cues_size();
        QTRY_VERIFY(tile(n - 1));
        click(tile(0));
        QCOMPARE(app->liveRow(), 0);
        QCOMPARE(rows(), QVariantList{QVariant(0)});
        clickWith(tile(2), Qt::ControlModifier);
        QCOMPARE(rows(), QVariantList({0, 2}));
        QVERIFY(tile(0)->property("selected").toBool() && tile(2)->property("selected").toBool() && !tile(1)->property("selected").toBool());
        clickWith(tile(4), Qt::ShiftModifier);
        QCOMPARE(rows(), QVariantList({2, 3, 4}));
        clickWith(tile(3), Qt::ControlModifier);
        QCOMPARE(rows(), QVariantList({2, 4}));
        QCOMPARE(js("toolbar.cues.length").toInt(), 2);
        // the right button keeps the selection on one of its slides, and moves it elsewhere
        clickWith(tile(2), {}, Qt::RightButton);
        QCOMPARE(rows(), QVariantList({2, 4}));
        key(Qt::Key_Escape);
        clickWith(tile(1), {}, Qt::RightButton);
        QCOMPARE(rows(), QVariantList{QVariant(1)});
        key(Qt::Key_Escape);
        focusSlides();
        key(Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(rows().size(), n);
        shot(win, "selectall");
        key(Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(rows().size(), 0);
        QCOMPARE(app->liveRow(), 0);   // still the first click

        // one undo step each, on the whole selection
        js("EditorOps.path = ''; EditorOps.path = App.selectedPath");
        auto choose = [&] { js("grid.select([1, 3, 4], 1)"); };
        auto uuids = [&] { QStringList out; const auto *p = DocStore::instance()->get(f); for (const auto &r : pro::slidesInOrder(*p)) out << pro::uuid(p->cues(r.cueIndex).uuid()); return out; };
        const QStringList order = uuids();
        choose();
        key(Qt::Key_Delete);
        QCOMPARE(cuesOnDisk(f), n - 3);
        QStringList left = order; left.removeAt(4); left.removeAt(3); left.removeAt(1);
        QCOMPARE(uuids(), left);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(cuesOnDisk(f), n);
        QCOMPARE(uuids(), order);
        choose();
        key(Qt::Key_X, Qt::ControlModifier);
        QCOMPARE(cuesOnDisk(f), n - 3);
        js("grid.select([0], 0)");
        key(Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(cuesOnDisk(f), n);
        QCOMPARE(rows(), QVariantList({1, 2, 3}));   // what was pasted is selected, after slide 1
        key(Qt::Key_Z, Qt::ControlModifier); key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(uuids(), order);
        choose();
        key(Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(cuesOnDisk(f), n + 3);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(uuids(), order);
        choose();
        QVERIFY(slideMenu(DocStore::instance()->get(f) ? js("grid.selectedCues[0]").toInt() : 0, {"Enable / Disable Slide"}));
        auto disabled = [&] { int k = 0; for (const auto &c : DocStore::instance()->get(f)->cues()) k += !c.isenabled(); return k; };
        QCOMPARE(disabled(), 3);
        js("EditorOps.undo()");
        QCOMPARE(disabled(), 0);
        choose();
        js("grid.assignOtherGroup(grid.selectedCues[0], 'Bunch')");
        auto inGroup = [&] { QList<int> r; int k = 0; for (const auto &x : pro::slidesInOrder(*DocStore::instance()->get(f))) { if (x.groupName == "Bunch") r << k; ++k; } return r; };
        for (int k : {1, 3, 4}) QVERIFY(inGroup().contains(k));
        QVERIFY(!inGroup().contains(0) && !inGroup().contains(2));
        QCOMPARE(uuids(), order);                             // no slide moves
        QCOMPARE(rows(), QVariantList({1, 3, 4}));
        js("EditorOps.undo()");
        QVERIFY(inGroup().isEmpty());
        QCOMPARE(uuids(), order);
        choose();
        QVERIFY(slideMenu(js("grid.selectedCues[0]").toInt(), {"Label", "None"}));
        js("EditorOps.undo()");
        // toolbar Text: the selection and nothing else
        choose();
        const QVariantList cues = js("grid.selectedCues").toList();
        js("toolbar.textPopover.open(); toolbar.textPopover.set('font.size', 47); toolbar.textPopover.apply(); toolbar.textPopover.close()");
        int styled = 0;
        for (int c = 0; c < n; ++c) if (js(QString("EditorOps.slideTextStyle(App.selectedPath, %1)['font.size']").arg(c)).toInt() == 47) { QVERIFY(cues.contains(c)); ++styled; }
        QCOMPARE(styled, 3);
        js("EditorOps.undo()");
        QCOMPARE(app->liveRow(), 0);

        // Easy and Table
        js("grid.selectedRow = -1; grid.viewMode = 'easy'");
        clickWith(tile(1), Qt::ControlModifier);
        clickWith(tile(3), Qt::ShiftModifier);
        QCOMPARE(rows(), QVariantList({1, 2, 3}));
        js("grid.selectedRow = -1; grid.viewMode = 'table'");
        auto trow = [&](int r) { js(QString("grid.showRow(%1)").arg(r)); QQuickItem *t = nullptr; QMetaObject::invokeMethod(item("slideTable"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, t), Q_ARG(int, r)); return t; };
        QTRY_VERIFY(trow(0));
        clickWith(trow(0), Qt::ControlModifier);
        clickWith(trow(2), Qt::ControlModifier);
        QCOMPARE(rows(), QVariantList({0, 2}));
        clickWith(trow(3), Qt::ShiftModifier);
        QCOMPARE(rows(), QVariantList({2, 3}));
        QVERIFY(trow(3)->property("picked").toBool());
        shot(win, "tableselection");
        QCOMPARE(app->liveRow(), 0);
        click(trow(3));
        QCOMPARE(app->liveRow(), 3);
        QCOMPARE(rows(), QVariantList{QVariant(3)});
        js("grid.viewMode = 'grid'; grid.selectedRow = -1");
    }

    // F3: digits, then Enter
    void slideNumberAndEnter()
    {
        const QString f = lib("Amazing Grace");
        useMaster(f);
        select("Amazing Grace");
        const int n = pro::slidesInOrder(*DocStore::instance()->get(f)).size();
        QVERIFY(n >= 6);
        QTRY_VERIFY(tile(5));
        click(tile(1));
        key(Qt::Key_5);
        QCOMPARE(app->liveRow(), 1);
        QVERIFY(item("typedNumber")->isVisible());
        shot(win, "typednumber");
        key(Qt::Key_Return);
        QCOMPARE(app->liveRow(), 4);
        QVERIFY(!item("typedNumber")->isVisible());
        QTest::keyClick(win, Qt::Key_3, Qt::KeypadModifier);
        QTest::keyClick(win, Qt::Key_Enter, Qt::KeypadModifier);
        QCOMPARE(app->liveRow(), 2);
        // no such slide: nothing, not even the selected one again
        app->clearSlide();
        for (const auto &no : {QList<Qt::Key>{Qt::Key_9, Qt::Key_9}, {Qt::Key_0}}) {
            for (auto k : no) key(k);
            key(Qt::Key_Return);
            QVERIFY(!app->slideLayer());
        }
        key(Qt::Key_Return);   // without a number Enter is the selected slide, as before
        QCOMPARE(app->liveRow(), 2);
        // Esc, another key, or 2 s drop the number
        key(Qt::Key_6); key(Qt::Key_Escape);
        QCOMPARE(js("KeyMap.number").toString(), QString());
        key(Qt::Key_6); key(Qt::Key_Right);
        QCOMPARE(js("KeyMap.number").toString(), QString());
        QCOMPARE(app->liveRow(), 3);
        key(Qt::Key_6); key(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(js("KeyMap.number").toString(), QString());
        key(Qt::Key_6);
        QCOMPARE(js("KeyMap.number").toString(), QString("6"));
        QTest::qWait(1000);
        QCOMPARE(js("KeyMap.number").toString(), QString("6"));
        QTRY_COMPARE_WITH_TIMEOUT(js("KeyMap.number").toString(), QString(), 2500);
        // a digit that is a hot key stays one
        const int cue = pro::slidesInOrder(*DocStore::instance()->get(f))[5].cueIndex;
        js(QString("SlideOps.setHotKey('%1', %2, '2')").arg(f).arg(cue));
        key(Qt::Key_2);
        QCOMPARE(app->liveRow(), 5);
        QCOMPARE(js("KeyMap.number").toString(), QString());
        js(QString("SlideOps.setHotKey('%1', %2, '')").arg(f).arg(cue));
        // in the order of the arrangement
        const auto *doc = DocStore::instance()->get(f);
        const QString g0 = pro::uuid(doc->cue_groups(0).group().uuid()), g1 = pro::uuid(doc->cue_groups(1).group().uuid());
        const int second = doc->cue_groups(1).cue_identifiers_size();
        const QString a = js("LibraryOps.newArrangement('" + f + "', 'Swapped', false)").toString();
        js(QString("LibraryOps.setArrangementGroups('%1','%2',['%3','%4'])").arg(f, a, g1, g0));
        key(Qt::Key(Qt::Key_0 + second + 1)); key(Qt::Key_Return);
        QCOMPARE(app->liveRow(), second);
        QCOMPARE(pro::uuid(doc->cues(app->liveCue()).uuid()), pro::uuid(doc->cue_groups(0).cue_identifiers(0)));
        js("LibraryOps.deleteArrangement('" + f + "', '" + a + "')");
        // not while typing in a text field, and not in other modes
        js("quickSearch.open()");
        QTRY_VERIFY(js("typing || quickSearch.active").toBool());
        js("quickSearch.close()");
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        win->setProperty("mode", "edit");
        focusSlides();
        key(Qt::Key_3);
        QCOMPARE(js("KeyMap.number").toString(), QString());
    }

    // F2: fix a typo without leaving Show mode or going on air
    void quickEditSavesOnClose()
    {
        const QString f = lib("v7 - Come Thou Fount");
        select("v7 - Come Thou Fount");
        const auto refs = pro::slidesInOrder(*DocStore::instance()->get(f));
        const int live = refs[0].cueIndex, cue = refs[1].cueIndex;
        click(tile(0));
        auto first = [&](int c) -> const rv::data::Graphics::Element * { for (const auto &e : pro::slideOf(DocStore::instance()->get(f)->cues(c))->base_slide().elements()) if (e.element().has_text()) return &e.element(); return nullptr; };
        QVERIFY(first(cue));
        const std::string before = first(cue)->text().SerializeAsString();
        const QVariantMap style = js(QString("EditorOps.slideTextStyle(App.selectedPath, %1)").arg(cue)).toMap();
        js("EditorOps.path = ''; EditorOps.path = App.selectedPath");
        // open and close: nothing is written, there is nothing to undo
        QVERIFY(slideMenu(cue, {"Quick Edit…"}));
        auto *w = win->findChild<QQuickWindow *>("quickEdit");
        QVERIFY(w && QTest::qWaitForWindowActive(w));
        QCOMPARE(w->modality(), Qt::NonModal);
        shot(w, "quickedit");
        w->close();
        QCOMPARE(first(cue)->text().SerializeAsString(), before);
        QVERIFY(!js("EditorOps.canUndo").toBool());
        // type; digits, letters, Space and Enter stay in the window
        js(QString("SlideOps.setHotKey('%1', %2, 'K')").arg(f).arg(refs[2].cueIndex));
        QVERIFY(slideMenu(cue, {"Quick Edit…"}));
        QVERIFY(QTest::qWaitForWindowActive(w));
        auto *text = item("quickEditText", w->contentItem());
        QVERIFY(text);
        QTRY_VERIFY(text->hasActiveFocus());
        for (char c : QByteArray(" k 2")) QTest::keyClick(w, c);
        QTest::keyClick(w, Qt::Key_Return);
        for (char c : QByteArray("Fixed")) QTest::keyClick(w, c);
        QCOMPARE(app->liveCue(), live);
        QCOMPARE(win->property("mode").toString(), QString("show"));
        QCOMPARE(js("KeyMap.number").toString(), QString());
        QCOMPARE(first(cue)->text().SerializeAsString(), before);   // not before it is closed
        shot(w, "quickedit2");
        // the slide is found again although another one before it went away meanwhile
        js(QString("grid.slideOp(() => { SlideOps.deleteSlide('%1', %2) })").arg(f).arg(live));
        const int now = cue > live ? cue - 1 : cue;
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!w->isVisible());
        QVERIFY(js(QString("EditorOps.slideTextStyle(App.selectedPath, %1).hasText").arg(now)).toBool());
        rv::data::Presentation disk;
        QVERIFY(pro::loadPresentation(f, disk));
        const QString saved = pro::slideText(pro::slideOf(disk.cues(now))->base_slide());
        QVERIFY2(saved.contains(" k 2") && saved.contains("Fixed"), qPrintable(saved));
        const QVariantMap after = js(QString("EditorOps.slideTextStyle(App.selectedPath, %1)").arg(now)).toMap();
        for (const char *k : {"font.family", "font.size", "bold", "italic", "color", "align"}) QCOMPARE(after[k], style[k]);
        js("EditorOps.undo()");
        QCOMPARE(first(now)->text().SerializeAsString(), before);
        js("EditorOps.undo()");
        js(QString("SlideOps.setHotKey('%1', %2, '')").arg(f).arg(refs[2].cueIndex));
        // a live slide: what is on air changes when the window is closed
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        click(tile(1));
        QVERIFY(slideMenu(app->liveCue(), {"Quick Edit…"}));
        QVERIFY(QTest::qWaitForWindowActive(w));
        for (char c : QByteArray("LiveFix")) QTest::keyClick(w, c);
        QVERIFY(!app->liveText().contains("LiveFix"));
        QMetaObject::invokeMethod(item("quickEditDone", w->contentItem()), "clicked");
        QTRY_VERIFY(app->liveText().contains("LiveFix"));
        js("EditorOps.undo()");
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    // U2: colour, name and timer of a header are changed in place; what the file had stays
    void headerSettingsKeepItsActions()
    {
        const QString pl = app->createPlaylist("Headers");
        app->setCurrentPlaylist(pl);
        app->addHeader("Welcome", QColor("#204060"));
        app->addPlaceholder("Song of the day");
        app->addToPlaylist(lib("It Is Well"));
        auto *items = app->playlistNode(pl)->mutable_items();
        // as another program might have left it: an action this app knows, and one from the future
        rv::data::Action clear = Actions::fromMap(Actions::newAction("clear")), future;
        pro::newUuid(future.mutable_uuid());
        future.set_isenabled(true);
        future.GetReflection()->MutableUnknownFields(&future)->AddLengthDelimited(900, "from the future");
        *items->mutable_items(0)->mutable_header()->add_actions() = future;
        *items->mutable_items(0)->mutable_header()->add_actions() = clear;
        app->commitPlaylists();
        const std::string uuid = items->items(0).uuid().string(), placeholder = items->items(1).uuid().string();
        const QString timer = js("Timers.add('Service')").toString();

        app->setSelectedItem(0);
        QQuickItem *bar = nullptr;
        QTRY_VERIFY((bar = item("itemBar")) && bar->isVisible() && bar->property("isHeader").toBool());
        QCOMPARE(bar->property("color").value<QColor>(), QColor("#204060"));
        QCOMPARE(app->selectedPath(), QString());   // its slides are not some other presentation's
        click(item("headerGear", bar));
        auto *pop = bar->findChild<QObject *>("headerSettings");
        QTRY_VERIFY(pop && pop->property("opened").toBool());
        auto field = [&](const char *n) { return item(n, pop->property("contentItem").value<QQuickItem *>()); };
        QQuickItem *name = field("headerName");
        QVERIFY(name);
        name->forceActiveFocus();
        QTRY_VERIFY(win->isActive() && name->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_A, Qt::ControlModifier);
        for (char c : QByteArray("Doors 9")) QTest::keyClick(win, c);
        QTest::keyClick(win, Qt::Key_Return);
        QCOMPARE(js("App.playlistItems[0].name").toString(), QString("Doors 9"));
        // choose the timer, Start, and a configuration
        const int at = js("Timers.list.findIndex(t => t.name === 'Service')").toInt() + 1;
        QMetaObject::invokeMethod(field("headerTimer"), "activated", Q_ARG(int, at));
        QMetaObject::invokeMethod(field("headerTimerOp"), "activated", Q_ARG(int, 3));
        js(QString("App.setHeaderTimer(0, Object.assign({}, App.playlistItems[0].actions.find(a => a.type === 'timer'), {setConfig: true, duration: '00:02:00'}))"));
        js("App.setHeaderColor(0, '#aa3300')");
        shot(win, "header");
        QMetaObject::invokeMethod(pop, "close");
        app->renamePlaylistItem(1, "Offering");

        rv::data::PlaylistDocument disk;
        QVERIFY(pro::loadPlaylist(tmp->filePath("root/Playlists/Library"), disk));
        const rv::data::Playlist *saved = nullptr;
        for (const auto &p : disk.root_node().playlists().playlists()) if (p.name() == "Headers") saved = &p;
        QVERIFY(saved);
        const auto &h = saved->items().items(0);
        QCOMPARE(h.uuid().string(), uuid);
        QCOMPARE(QString::fromStdString(h.name()), QString("Doors 9"));
        QCOMPARE(pro::color(h.header().color(), true).name(), QString("#aa3300"));
        QCOMPARE(h.header().actions_size(), 3);
        QCOMPARE(h.header().actions(0).SerializeAsString(), future.SerializeAsString());
        QCOMPARE(h.header().actions(1).SerializeAsString(), clear.SerializeAsString());
        QCOMPARE(int(h.header().actions(2).timer().action_type()), 3);
        QCOMPARE(h.header().actions(2).timer().timer_configuration().countdown().duration(), 120.0);
        QCOMPARE(saved->items().items(1).uuid().string(), placeholder);
        QVERIFY(saved->items().items(1).has_placeholder());
        // Trigger runs all of them
        app->trigger(lib("It Is Well"), 0, -1, 2);
        QVERIFY(app->slideLayer());
        app->setSelectedItem(0);
        QTRY_VERIFY(item("itemBar") && item("headerTrigger", item("itemBar"))->isVisible());
        QTest::qWait(50);
        click(item("headerTrigger", item("itemBar")));
        QTRY_VERIFY(!app->slideLayer());
        QTRY_VERIFY(js("Timers.seconds('" + timer + "')").toDouble() > 100);
        QVERIFY(js("Timers.seconds('" + timer + "')").toDouble() <= 120);
        js("App.setHeaderTimer(0, {})");
        QCOMPARE(js("App.playlistItems[0].actions.length").toInt(), 2);
        js("Timers.remove('" + timer + "')");
        app->deletePlaylist(pl);
    }

    // the sidebar's item menu: headers can be renamed and coloured, library presentations have their Arrangement submenu
    void sidebarItemMenu()
    {
        const QString f = lib("Amazing Grace");
        useMaster(f);
        const QString arr = js("LibraryOps.newArrangement('" + f + "', 'Short', false)").toString();
        useMaster(f);
        const char *run = R"((function(set, code) {
            for (const o of library.resources) if (o.hasOwnProperty("arrange") || o.arrange) {
                Object.assign(o, set)
                const by = {}
                for (let i = 0; i < o.count; ++i) { const it = o.itemAt(i); if (it && it.text) by[it.text] = it }
                return code(o, by)
            } return "no menu" })(%1, (menu, by) => %2))";
        app->setCurrentPlaylist({});
        QTRY_VERIFY(!js("library.playlistMode").toBool());
        QVERIFY(js(QString(run).arg("{index: 0, kind: 'presentation', path: '" + f + "'}", "by['Arrangement'].enabled")).toBool());
        js(QString(run).arg("{index: 0, kind: 'presentation', path: '" + f + "'}", "menu.arrange('" + arr + "')"));
        rv::data::Presentation disk;
        QVERIFY(pro::loadPresentation(f, disk));
        QCOMPARE(pro::uuid(disk.selected_arrangement()), arr);
        useMaster(f);
        js("LibraryOps.deleteArrangement('" + f + "', '" + arr + "')");
        const QString pl = app->createPlaylist("Menu");
        app->setCurrentPlaylist(pl);
        app->addHeader("H", Qt::red);
        const QVariantList on = js(QString(run).arg("{index: 0, kind: 'header', path: ''}", "[by['Rename'].enabled, by['Color…'].enabled, by['Arrangement'].enabled]")).toList();
        QCOMPARE(on, QVariantList({true, true, false}));
        app->deletePlaylist(pl);
        app->setCurrentPlaylist({});
    }

    // U1: the whole playlist in one list
    void continuousPlaylist()
    {
        const QString f = lib("Amazing Grace"), pl = app->createPlaylist("Everything");
        const auto *doc = DocStore::instance()->get(f);
        const QString g0 = pro::uuid(doc->cue_groups(0).group().uuid());
        const QString arr = js("LibraryOps.newArrangement('" + f + "', 'Twice', false)").toString();
        js(QString("LibraryOps.setArrangementGroups('%1','%2',['%3','%3'])").arg(f, arr, g0));
        useMaster(f);
        const int full = pro::slidesInOrder(*doc, "-").size(), half = doc->cue_groups(0).cue_identifiers_size();
        app->setCurrentPlaylist(pl);
        app->addHeader("Worship", Qt::darkGreen);                 // 0
        app->addToPlaylist(f);                                    // 1
        app->addToPlaylist(lib("It Is Well"));                    // 2
        app->addPlaceholder("Later");                             // 3
        app->addToPlaylist(f);                                    // 4
        app->addMediaToPlaylist({QUrl::fromLocalFile(tmp->filePath("root/Media/red.png")).toString()});   // 5
        for (int i = 0; i < 30; ++i) app->addToPlaylist(lib("Holy Holy Holy"));
        app->setPlaylistItemArrangement(4, arr);
        // choosing the playlist is enough to see it
        QQuickItem *feed = nullptr;
        QTRY_VERIFY((feed = item("playlistFeed")) && feed->isVisible());
        QCOMPARE(feed->property("count").toInt(), 36);
        int made = 0;
        for (auto *c : feed->property("contentItem").value<QQuickItem *>()->childItems()) made += c->property("itemIndex").isValid();
        QVERIFY2(made > 1 && made < 12, qPrintable(QString::number(made)));   // sections out of sight do not exist
        shot(win, "continuous");
        auto section = [&](int i) { QQuickItem *s = nullptr; QMetaObject::invokeMethod(feed, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, s), Q_ARG(int, i)); return s; };
        // the sidebar scrolls to the item
        app->setSelectedItem(4);
        QTRY_VERIFY(section(4) && qAbs(section(4)->mapToItem(feed, QPointF()).y()) < 2);
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), 2 * half);   // its own arrangement
        click(tile(half));
        QCOMPARE(app->livePath(), f);
        QCOMPARE(app->liveRow(), half);
        QCOMPARE(app->liveItem(), 4);
        QVERIFY(tile(half)->property("live").toBool());
        QVERIFY(!tile(0)->property("live").toBool());   // the same slide, first time round
        QCOMPARE(js("grid.section().live").toBool(), true);
        app->setSelectedItem(1);
        QTRY_VERIFY(section(1) && qAbs(section(1)->mapToItem(feed, QPointF()).y()) < 2);
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), full);
        QVERIFY(!section(1)->property("live").toBool());   // the other occurrence is not on air
        for (int i = 0; i < full; ++i) QVERIFY(!tile(i)->property("live").toBool());
        // Next goes on in the arrangement of the live one... or starts the item that was selected meanwhile
        app->next();
        QCOMPARE(app->liveItem(), 1);
        QCOMPARE(app->liveRow(), 0);
        for (int i = 1; i < full; ++i) app->next();
        QCOMPARE(app->liveRow(), full - 1);
        QCOMPARE(app->selectedItem(), 1);
        app->next();                                        // past the end: the next item, scrolled to
        QCOMPARE(app->selectedItem(), 2);
        QCOMPARE(app->liveItem(), 2);
        QTRY_VERIFY(section(2) && qAbs(section(2)->mapToItem(feed, QPointF()).y()) < 2);
        // a click in another section selects its item without moving the list
        js("grid.section(); 0");
        const double y = feed->property("contentY").toDouble();
        QQuickItem *other = section(3);
        QVERIFY(other);
        click(other);
        QCOMPARE(app->selectedItem(), 3);
        QTest::qWait(30);
        QCOMPARE(feed->property("contentY").toDouble(), y);
        QCOMPARE(js("grid.command('paste'); grid.path").toString(), QString());   // no slides here, nothing to paste into
        // the wheel scrolls the list, also over the slides
        QQuickItem *over = nullptr;
        QTRY_VERIFY((over = section(2)));
        const QPointF at = over->mapToScene(QPointF(60, 100));
        QTest::wheelEvent(win, at, QPoint(0, -240));   // twice: QTest's clicks run ahead of its wheel clock, Flickable drops a step from the past
        QTest::qWait(20);
        QTest::wheelEvent(win, at, QPoint(0, -240));
        QTRY_VERIFY(feed->property("contentY").toDouble() > y);
        js("grid.section(); 0");
        // Up/Down
        focusSlides();
        key(Qt::Key_Down);
        QCOMPARE(app->selectedItem(), 4);
        QTRY_VERIFY(section(4) && qAbs(section(4)->mapToItem(feed, QPointF()).y()) < 2);
        // a click on media plays it
        app->setSelectedItem(5);
        QTRY_VERIFY(item("itemBar") && item("itemBar")->property("isMedia").toBool());
        QTest::qWait(30);
        click(item("itemBar"));
        QTRY_VERIFY(app->mediaSource().endsWith("red.png"));
        // far down: the grid of a section shows its last tiles too
        app->setSelectedItem(30);
        QTRY_VERIFY(section(30));
        QTRY_VERIFY(tile(3));
        QCOMPARE(app->selectedPath(), lib("Holy Holy Holy"));
        click(tile(3));
        QCOMPARE(app->liveItem(), 30);
        QCOMPARE(app->liveRow(), 3);
        // the selection stays with its item when others move
        app->removePlaylistItem(6);
        QCOMPARE(app->selectedItem(), 29);
        QCOMPARE(app->liveItem(), 29);
        // Easy and Table
        app->setSelectedItem(1);
        for (const char *mode : {"easy", "table"}) {
            js(QString("grid.viewMode = '%1'").arg(mode));
            QTRY_VERIFY(item("playlistFeed") && section(1) && section(2));
            QTest::qWait(50);
            QVERIFY(section(2)->y() >= section(1)->y() + section(1)->height() - 1);
            shot(win, QString("continuous-") + mode);
        }
        js("grid.viewMode = 'grid'");
        // the menu command: off shows the selected item only; it is saved and can be mapped to a key
        QVERIFY(js("menuBar.commands.some(c => c.id === 'View/Continuous Playlist')").toBool() || js("(menuBar.applyKeys(), menuBar.commands.some(c => c.id === 'View/Continuous Playlist'))").toBool());
        js("menuBar.continuousRequested(false)");
        QCOMPARE(Prefs::instance()->value("show/continuousPlaylist", true).toBool(), false);
        QTRY_VERIFY(!item("playlistFeed"));
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), full);
        app->setSelectedItem(4);
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), 2 * half);
        js("menuBar.continuousRequested(true)");
        QTRY_VERIFY(item("playlistFeed"));
        // a library presentation is alone
        app->setSelectedPath(f);
        QTRY_VERIFY(!item("playlistFeed"));
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), full);
        js("LibraryOps.deleteArrangement('" + f + "', '" + arr + "')");
        app->deletePlaylist(pl);
    }

    // toolbar Content and Notifications
    void contentAndNotifications()
    {
        js("toolbar.mediaBinOpen = false; mediaBin.content = false");
        js("toolbar.contentRequested()");
        QVERIFY(js("toolbar.mediaBinOpen && mediaBin.content").toBool());
        js("mediaBin.content = false; toolbar.contentRequested()");
        QVERIFY(js("toolbar.mediaBinOpen && mediaBin.content").toBool());
        js("toolbar.contentRequested()");
        QVERIFY(!js("toolbar.mediaBinOpen").toBool());
        js("toolbar.mediaBinOpen = true; mediaBin.content = false");
        QVERIFY(QDir(tmp->filePath("root/Content")).exists());
        js("Notifications.clear()");
        js("LibraryOps.importFiles(['" + tmp->filePath("no-such-song.pro") + "'])");
        QTRY_COMPARE(js("Notifications.items.length").toInt(), 1);
        QCOMPARE(js("Notifications.items[0].kind").toString(), QString("import"));
        QVERIFY(js("Notifications.unread").toInt() > 0);
        QMetaObject::invokeMethod(item("notificationsButton"), "clicked");   // the import error dialog is modal over the window
        QCOMPARE(js("Notifications.unread").toInt(), 0);
        js("Notifications.clear()");
        key(Qt::Key_Escape);
    }

    static QQuickWindow *titled(const QString &title)
    {
        for (QWindow *w : QGuiApplication::allWindows()) if (w->isVisible() && w->title() == title) return qobject_cast<QQuickWindow *>(w);
        return nullptr;
    }
    // the item that shows this text
    static QQuickItem *labelled(const QString &text, QQuickItem *from)
    {
        if (from->isVisible() && from->property("text").toString() == text) return from;
        for (QQuickItem *c : from->childItems()) if (auto *r = labelled(text, c)) return r;
        return nullptr;
    }
    static void clickOn(QQuickWindow *w, QQuickItem *i)
    {
        QVERIFY(w && i);
        QTest::mouseClick(w, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint());
    }

    // a panel that has just opened is laid out in the next frames: wait until the item stays where it is
    static bool settled(QQuickItem *i)
    {
        QPointer<QQuickItem> held(i);   // a row may be made anew meanwhile
        return QTest::qWaitFor([&] { if (!held) return false; const QRectF r = i->mapRectToScene(i->boundingRect()); QTest::qWait(150); return held && !r.isEmpty() && r == i->mapRectToScene(i->boundingRect()); });
    }

    // F3: the button of the panel opens the transition window, and what is chosen there plays on the layer
    void layerTransitions_data()
    {
        QTest::addColumn<QString>("tab");
        QTest::addColumn<QString>("singleton");
        QTest::addColumn<QString>("title");
        QTest::newRow("props") << "props" << "Props" << "Props Transition";
        QTest::newRow("messages") << "messages" << "Messages" << "Messages Transition";
    }
    void layerTransitions()
    {
        QFETCH(QString, tab); QFETCH(QString, singleton); QFETCH(QString, title);
        const QVariantMap global = js("Transitions.slide").toMap();
        const QString id = js(singleton + ".add('MMMMMMMMMMMM')").toString();
        if (tab == "messages") js("Messages.setText('" + id + "', 'MMMMMMMMMMMM')");
        click(item("showTab_" + tab));
        if (tab == "messages") {   // with the settings of a message
            QTRY_VERIFY(labelled("MMMMMMMMMMMM", item("showControls")));
            QVERIFY(settled(labelled("MMMMMMMMMMMM", item("showControls"))));
            click(labelled("MMMMMMMMMMMM", item("showControls")));
            QTRY_VERIFY(item("messageEdit")->isEnabled() && settled(item("messageEdit")));
            click(item("messageEdit"));
        }
        QTRY_VERIFY(item(tab + "TransitionButton") && item(tab + "TransitionButton")->isVisible());
        shot(win, tab + "-panel");
        QVERIFY(settled(item(tab + "TransitionButton")));
        click(item(tab + "TransitionButton"));
        QTRY_VERIFY(titled(title));
        QQuickWindow *w = titled(title);
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY(labelled("Wipe", w->contentItem()));
        clickOn(w, labelled("Wipe", w->contentItem()));
        QTRY_COMPARE(js(singleton + ".transition.type").toString(), QString("wipe"));
        QCOMPARE(js("Transitions.slide").toMap(), global);
        shot(w, tab + "-transition");
        w->close();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));

        QQuickItem *p = item("preview");
        QImage empty;
        QTRY_VERIFY(([&] { empty = grabOf(p); QTest::qWait(300); return grabOf(p) == empty; })());   // what the test before left is gone
        // changed pixels left and right of the middle
        auto sides = [&] {
            const QImage i = grabOf(p);
            QPoint n;
            for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) if (i.pixel(x, y) != empty.pixel(x, y)) (x < i.width() / 2 ? n.rx() : n.ry())++;
            return n;
        };
        QImage full;
        QString missed;
        auto wipe = [&](double seconds) {   // in and out; false when `missed`
            missed.clear();
            js(singleton + ".transition = {type: 'wipe', name: 'Wipe', duration: " + QString::number(seconds) + ", direction: 'right'}");
            for (const bool in : {true, false}) {
                js(singleton + (in ? ".show('" : ".hide('") + id + "')");
                bool half = false;   // in: first only the left part is there; out: only the right part is left
                QPoint n;
                QElapsedTimer clock;
                clock.start();
                do { n = sides(); half |= in ? n.x() > 0 && n.y() == 0 : n.x() == 0 && n.y() > 0; } while (clock.elapsed() < seconds * 1000 + 200);
                if (!half) missed += in ? "in: never half way. " : "out: never half way. ";
                if (in) {
                    (void)QTest::qWaitFor([&] { full = grabOf(p); QTest::qWait(200); return grabOf(p) == full; });
                    n = sides();
                    if (const QString d = qEnvironmentVariable("OPENPRESENTER_E2E_SHOTS"); !d.isEmpty()) { empty.save(d + "/" + tab + "-before.png"); full.save(d + "/" + tab + "-after.png"); }
                    if (!n.x() || qAbs(n.x() - n.y()) >= n.x() / 3) missed += QString("in: not whole at the end (%1 left, %2 right of %3x%4, api %5). ").arg(n.x()).arg(n.y()).arg(full.width()).arg(full.height()).arg(int(win->rendererInterface()->graphicsApi()));
                } else if (!QTest::qWaitFor([&] { return sides() == QPoint(); })) missed += "out: something is left. ";
            }
            return missed.isEmpty();
        };
        QVERIFY2(wipe(0.5) || wipe(2), qPrintable(missed));   // a busy machine may miss the middle of a short one

        // every effect (one player for both layers) moves something between nothing and the slide, in both directions
        const bool shaders = win->rendererInterface()->graphicsApi() != QSGRendererInterface::Software;   // offscreen has none: tests/wayland.sh does
        const QStringList needShaders{"blur", "ripple", "mosaic", "pageCurl", "swap", "doorway", "lightLeak"};
        const QVariantList types = js("Transitions.types.map(t => t.type)").toList();
        for (const QVariant &t : types) {
            if (t == "cut" || tab != "props" || (!shaders && needShaders.contains(t.toString()))) continue;
            QString wrong;
            auto play = [&](double seconds) {   // in and out; false when `wrong`
                wrong.clear();
                js(singleton + ".transition = {type: '" + t.toString() + "', duration: " + QString::number(seconds) + ", color: '#3D8EF7', direction: 'left'}");
                for (const bool in : {true, false}) {
                    QSet<QByteArray> seen;
                    int grabs = 0;
                    js(singleton + (in ? ".show('" : ".hide('") + id + "')");
                    QElapsedTimer clock;
                    clock.start();
                    QImage end;   // looks until the time is over and the whole slide, or nothing, is there
                    do { ++grabs; end = grabOf(p); seen << QByteArray(reinterpret_cast<const char *>(end.constBits()), end.sizeInBytes()); } while (clock.elapsed() < 2000 && (end != (in ? full : empty) || clock.elapsed() < seconds * 1000));
                    if (end != (in ? full : empty)) wrong += t.toString() + (in ? " in: not the whole slide at the end. " : " out: something is left. ");
                    if (seen.size() <= 2) wrong += QString("%1 %2: %3 pictures of %4. ").arg(t.toString(), in ? "in" : "out").arg(seen.size()).arg(grabs);
                }
                return wrong.isEmpty();
            };
            QVERIFY2(play(0.12) || play(0.6), qPrintable(wrong));   // a busy machine may miss the middle of a short one
        }
        js(singleton + ".transition = {}; " + singleton + ".remove('" + id + "')");
    }

    void bibleTransitionButton()
    {
        win->setProperty("mode", "bible");
        QTRY_VERIFY(item("bibleTransition") && item("bibleTransition")->isVisible());
        const QVariantMap global = js("Transitions.slide").toMap();
        QVERIFY(settled(item("bibleTransition")));
        click(item("bibleTransition"));
        QTRY_VERIFY(titled("Bible Transition"));
        QQuickWindow *w = titled("Bible Transition");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY(labelled("Iris", w->contentItem()));
        clickOn(w, labelled("Iris", w->contentItem()));
        QTRY_COMPARE(js("Bibles.transition.type").toString(), QString("iris"));
        QCOMPARE(js("Transitions.slide").toMap(), global);
        shot(win, "bible");
        w->close();
        QTRY_VERIFY(QGuiApplication::focusWindow() != w);
        win->requestActivate();
        QTest::qWait(150);                                  // the changes of the active window that are still on their way
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    // the next reading is prepared while the current one is on screen
    void bibleLookupIsNotLive()
    {
        QVERIFY(js("Bibles.importFile('" FIXTURES "/bible/kjv-sample.json')").toBool());
        win->setProperty("mode", "bible");
        QTRY_VERIFY(item("biblePassage") && item("biblePassage")->isVisible());
        auto type = [&](const char *t) {
            auto *field = item("biblePassage");
            QTest::qWait(50);                               // the window of the test before may still be closing: a key was lost then
            QTRY_VERIFY(win->isActive());
            field->forceActiveFocus();
            QTRY_VERIFY(field->hasActiveFocus());
            QMetaObject::invokeMethod(field, "selectAll");
            QStringList seen;
            for (const char *c = t; *c; ++c) {
                auto *had = win->activeFocusItem();
                QTest::keyClick(win, *c);
                auto *now = win->activeFocusItem();
                seen << QString("%1 %2>%3 '%4' active:%5").arg(*c).arg(had ? had->objectName() : "none", now ? now->objectName() : "none", field->property("text").toString()).arg(win->isActive());
            }
            QVERIFY2(field->property("text").toString() == QString(t), qPrintable(seen.join("; ")));
            key(Qt::Key_Return);
        };
        auto verse = [&]() -> QQuickItem * { auto *g = item("bibleGrid"); QQuickItem *t = nullptr; if (g) QMetaObject::invokeMethod(g, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, t), Q_ARG(int, 0)); return t; };
        type("Psalm 23:1");
        QTRY_COMPARE(js("Bibles.reference").toString(), QString("Psalms 23:1"));
        QVERIFY(!item("bibleMissing")->isVisible());
        type("Psalm 23:999");                                  // says that the slides are the old ones
        QTRY_VERIFY(item("bibleMissing")->isVisible());
        QVERIFY(item("bibleMissing")->property("text").toString().contains("Psalms 23:1."));
        type("Psalm 23:1");
        QTRY_VERIFY(!item("bibleMissing")->isVisible());
        QTRY_VERIFY(verse());
        QTest::qWait(50);
        click(verse());
        QTRY_VERIFY(app->liveText().startsWith("1 The LORD"));
        QVERIFY(verse()->property("live").toBool());
        QTest::qWait(900);                                   // the transition is over
        const QImage before = grabOf(item("preview"));
        type("Psalm 23:2");
        QTRY_COMPARE(js("Bibles.reference").toString(), QString("Psalms 23:2"));
        QVERIFY(app->liveText().startsWith("1 The LORD"));
        QCOMPARE(grabOf(item("preview")), before);
        QTRY_VERIFY(verse() && !verse()->property("live").toBool());
        QTest::qWait(50);
        click(verse());
        QTRY_VERIFY(app->liveText().startsWith("2 He maketh"));
        QTRY_VERIFY(verse()->property("live").toBool());
        type("Psalm 23:1");
        QTRY_COMPARE(js("Bibles.reference").toString(), QString("Psalms 23:1"));
        QVERIFY(app->liveText().startsWith("2 He maketh"));
    }

    // a reference typed right after opening the Bible goes into its field, not to the song on air; a clicker still steps
    void bibleTakesWhatIsTyped()
    {
        win->setProperty("mode", "show");
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(tile(0));
        QCOMPARE(app->liveRow(), 0);
        focusSlides();
        QTRY_VERIFY(win->isActive());
        QTest::keyClick(win, Qt::Key_B, Qt::ControlModifier | Qt::AltModifier);
        QTRY_COMPARE(win->property("mode").toString(), QString("bible"));
        auto *field = item("biblePassage");
        QTRY_VERIFY(field->hasActiveFocus());
        for (const char *c = "Psalm 23 1"; *c; ++c) QTest::keyClick(win, *c);
        QCOMPARE(field->property("text").toString(), QString("Psalm 23 1"));
        QCOMPARE(app->liveRow(), 0);
        key(Qt::Key_PageDown);
        QTRY_COMPARE(app->liveRow(), 1);
        key(Qt::Key_PageUp);
        QTRY_COMPARE(app->liveRow(), 0);
        QCOMPARE(field->property("text").toString(), QString("Psalm 23 1"));
        win->setProperty("mode", "show");
    }

    // the window follows its slide when one before it is deleted, and closes when its own is
    void slideActionsWindowKeepsItsSlide()
    {
        app->setCurrentPlaylist({});
        select("Amazing Grace");
        const QString f = lib("Amazing Grace");
        useMaster(f);
        js("grid.viewMode = 'grid'");
        QTRY_VERIFY(tile(3));
        const std::string before = DocStore::instance()->get(f)->SerializeAsString();
        const int first = cueOf(f, 0), mine = cueOf(f, 2);
        const QStringList ids = DocStore::instance()->cueIds(f);
        QVERIFY(first < mine);
        QVERIFY(slideMenu(mine, {"Actions && Go to Next Timer…"}));
        const QString title = QString("Slide Actions — %1");
        QTRY_VERIFY(titled(title.arg(mine + 1)));
        QQuickWindow *w = titled(title.arg(mine + 1));
        QVERIFY(QTest::qWaitForWindowExposed(w));
        js(QString("grid.slideOp(() => { SlideOps.deleteSlide('%1', %2) })").arg(f).arg(first));
        QTRY_COMPARE(w->title(), title.arg(mine));
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);
        clickOn(w, item("goToNextSeconds", w->contentItem()));
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(w, '7');
        QTest::keyClick(w, Qt::Key_Return);
        const int now = DocStore::instance()->cueIds(f).indexOf(ids[mine]);
        QCOMPARE(now, mine - 1);
        QCOMPARE(Actions::instance()->goToNext(f, now)["seconds"].toDouble(), 7.0);
        QCOMPARE(Actions::instance()->goToNext(f, mine)["seconds"].toDouble(), 0.0);
        js(QString("grid.slideOp(() => { SlideOps.deleteSlide('%1', %2) })").arg(f).arg(now));
        QTRY_VERIFY(!w->isVisible());
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
        for (int i = 0; i < 3; ++i) js("EditorOps.undo('" + f + "')");
        QCOMPARE(DocStore::instance()->cueIds(f), ids);
        QCOMPARE(DocStore::instance()->get(f)->SerializeAsString().size(), before.size());
    }

    // the same for the transition and the media of a slide, through a deletion before it, a rename, and its own deletion
    void openWindowsKeepTheirSlide()
    {
        app->setCurrentPlaylist({});
        const QString src = lib("It Is Well"), f = QFileInfo(src).dir().filePath("Windows.pro");
        QVERIFY(QFile::copy(src, f));
        js("App.refreshLibrary()");
        app->setSelectedPath(f);
        useMaster(f);
        js("grid.viewMode = 'grid'");
        QTRY_VERIFY(tile(3));
        const int first = cueOf(f, 0), mine = cueOf(f, 2);
        QVERIFY(first < mine);
        QMimeData red, blue;
        red.setUrls({QUrl::fromLocalFile(tmp->filePath("root/Media/red.png"))});
        blue.setUrls({QUrl::fromLocalFile(tmp->filePath("root/Media/blue.png"))});
        drop(tile(2), &red);
        drop(tile(3), &blue);
        auto media = [&](const QString &p, int c) { return MediaPlaylists::instance()->slideMedia(p, c); };
        QTRY_COMPARE(media(f, cueOf(f, 3))["name"].toString(), QString("blue"));
        const QString id = DocStore::instance()->cueIds(f)[mine], next = DocStore::instance()->cueIds(f)[cueOf(f, 3)];
        auto at = [&](const QString &p, const QString &i) { return int(DocStore::instance()->cueIds(p).indexOf(i)); };
        auto type = [&](const QString &p, const QString &i) { return Transitions::instance()->slideTransition(p, at(p, i))["type"].toString(); };
        QVERIFY(slideMenu(mine, {"Transition…"}));
        QTRY_VERIFY(titled(QString("Transitions — Slide %1").arg(mine + 1)));
        QQuickWindow *t = titled(QString("Transitions — Slide %1").arg(mine + 1));
        js(QString("Screens.windowRequested('mediaInspector:%1')").arg(mine));
        QTRY_VERIFY(titled("Media Inspector — red"));
        QQuickWindow *m = titled("Media Inspector — red");
        QVERIFY(QTest::qWaitForWindowExposed(t) && QTest::qWaitForWindowExposed(m));

        js(QString("grid.slideOp(() => { SlideOps.deleteSlide('%1', %2) })").arg(f).arg(first));
        QTRY_COMPARE(t->title(), QString("Transitions — Slide %1").arg(mine));
        QCOMPARE(m->title(), QString("Media Inspector — red"));
        QTRY_VERIFY(labelled("Push", t->contentItem()));
        QTest::qWait(100);
        clickOn(t, labelled("Push", t->contentItem()));
        QVERIFY(!type(f, id).isEmpty());
        QCOMPARE(type(f, next), QString());
        QMetaObject::invokeMethod(m, "set", Q_ARG(QVariant, "flipH"), Q_ARG(QVariant, true));
        QVERIFY(media(f, at(f, id))["flipH"].toBool());
        QVERIFY(!media(f, at(f, next))["flipH"].toBool());

        QVERIFY(app->renamePresentation(f, "Windows two"));
        const QString g = lib("Windows two");
        const QString push = type(g, id);
        clickOn(t, labelled("Dissolve", t->contentItem()));
        QVERIFY(type(g, id) != push);
        QMetaObject::invokeMethod(m, "set", Q_ARG(QVariant, "flipH"), Q_ARG(QVariant, false));
        QVERIFY(!media(g, at(g, id))["flipH"].toBool());

        js(QString("SlideOps.deleteSlide('%1', %2)").arg(g).arg(at(g, id)));
        QTRY_VERIFY(!t->isVisible() && !m->isVisible());
        QCOMPARE(type(g, next), QString());
        select("It Is Well");
        QVERIFY(app->deletePresentation(g));
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
    }

    // settings that change elsewhere (Reset) show in drop-downs and text fields too, but not over what is being typed
    void openSettingsFollowTheirValues()
    {
        js("settingsWindow.show()");
        QTRY_VERIFY(titled("Settings"));
        QQuickWindow *w = titled("Settings");
        const auto shut = qScopeGuard([&] { js("Prefs.setValue('ccli/license', ''); Prefs.setValue('import/fgScale', 'Scale to Fit')"); w->close(); win->requestActivate(); });
        QObject *field = w->findChild<QObject *>("ccliLicense"), *box = w->findChild<QObject *>("importScale");
        QVERIFY(field && box);
        auto text = [&] { for (QObject *o : field->findChildren<QObject *>()) if (o->property("cursorPosition").isValid()) return o->property("text").toString(); return QString("?"); };
        auto choice = [&] { for (QObject *o : box->findChildren<QObject *>()) if (o->property("displayText").isValid()) return o->property("displayText").toString(); return QString("?"); };
        js("Prefs.setValue('ccli/license', '777'); Prefs.setValue('import/fgScale', 'Stretch to Fill')");
        QTRY_COMPARE(text(), QString("777"));
        QCOMPARE(choice(), QString("Stretch to Fill"));
        js("Prefs.setValue('ccli/license', ''); Prefs.setValue('import/fgScale', 'Scale to Fit')");
        QTRY_COMPARE(text(), QString());
        QCOMPARE(choice(), QString("Scale to Fit"));
    }

    // one click selects another screen, also when it ends the typing of a name
    void oneClickSelectsAnotherScreen()
    {
        auto *s = Screens::instance();
        const QString a = s->addScreen("audience", "single", {}, "First one"), b = s->addScreen("audience", "single", {}, "Second one");
        js("Screens.windowRequested('screens')");
        QTRY_VERIFY(titled("Screens"));
        QQuickWindow *w = titled("Screens");
        const auto shut = qScopeGuard([&] { w->close(); s->removeScreen(a); s->removeScreen(b); win->requestActivate(); });
        QVERIFY(QTest::qWaitForWindowExposed(w));
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);
        w->setProperty("sel", a);
        QTRY_VERIFY(item("screenName", w->contentItem()));
        QQuickItem *name = item("screenName", w->contentItem());
        QTRY_COMPARE(name->property("text").toString(), QString("First one"));
        name->forceActiveFocus();
        QMetaObject::invokeMethod(name, "selectAll");
        for (const char *c = "Hall"; *c; ++c) QTest::keyClick(w, *c);
        QTRY_VERIFY(labelled("Second one", w->contentItem()));
        clickOn(w, labelled("Second one", w->contentItem()));
        QTRY_COMPARE(w->property("sel").toString(), b);
        QCOMPARE(s->screen(a)["name"].toString(), QString("Hall"));
        QCOMPARE(s->screen(b)["name"].toString(), QString("Second one"));
    }

    // a message can take any slide of a theme, and stays with it
    void messagesTakeAThemeSlide()
    {
        const QString theme = js("Themes.add('Church')").toString(), m = js("Messages.add('Car')").toString();
        const auto gone = qScopeGuard([&] { js("Messages.remove('" + m + "'); Themes.remove('" + theme + "')"); });
        const int n = js("Themes.themes.find(t => t.name === 'Church').slides.length").toInt();
        QVERIFY(n > 1);
        js(QString("Messages.setTheme('%1', 'Church', %2)").arg(m).arg(n - 1));
        QCOMPARE(js("Messages.themeSlideIndex('" + m + "')").toInt(), n - 1);
        js("SlideOps.deleteSlide('" + theme + "', 0)");
        js("DocStore.save('" + theme + "')");
        QTRY_COMPARE(js("Themes.themes.find(t => t.name === 'Church').slides.length").toInt(), n - 1);
        QCOMPARE(js("Messages.themeSlideIndex('" + m + "')").toInt(), n - 2);
        // a duplicate lies last in the list and second in the file: what is chosen by name is what is drawn
        js("SlideOps.duplicateSlide('" + theme + "', 0)");
        js("DocStore.save('" + theme + "')");
        auto id = [&](int cue) { return pro::uuid(pro::slideOf(DocStore::instance()->get(theme)->cues(cue))->base_slide().uuid()); };
        QCOMPARE(js("Themes.themes.find(t => t.name === 'Church').slides.length").toInt(), n);
        for (int i = 0; i < n; ++i) {
            js(QString("Messages.setTheme('%1', 'Church', %2)").arg(m).arg(i));
            QCOMPARE(js("Messages.themeSlideIndex('" + m + "')").toInt(), i);
        }
        const QString last = id(n - 1);
        QVERIFY(last != id(0));
        DocStore::instance()->forget(theme);              // as after a restart: in the order of the file
        QCOMPARE(id(js("Messages.themeSlideIndex('" + m + "')").toInt()), last);
        QVERIFY(id(n - 1) != last);
    }

    // what cannot be read is kept and told, never written over in silence
    void damagedFilesAreKeptAndTold()
    {
        auto *news = Notifications::instance();
        auto told = [&](const QString &part) { for (const auto &v : news->items()) if (v.toMap()["text"].toString().contains(part)) return true; return false; };
        news->clear();
        const auto quiet = qScopeGuard([&] { news->clear(); });
        QDir lists(QDir(app->proRoot()).filePath("Playlists"));
        const QString pl = app->createPlaylist("Before the damage"), file = lists.filePath("Library");
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray good = f.readAll();
        f.close();
        auto write = [&](const QByteArray &bytes, int later) {   // replaced, as a sync program does: the watcher sees it
            QSaveFile o(file);
            QVERIFY(o.open(QIODevice::WriteOnly));
            o.write(bytes);
            o.flush();
            o.setFileTime(QDateTime::currentDateTime().addSecs(later), QFileDevice::FileModificationTime);
            QVERIFY(o.commit());
        };
        write(good.first(good.size() - 5), 10);
        QTRY_VERIFY(told("was not read"));
        app->createPlaylist("After");                     // writes the file
        const QStringList kept = lists.entryList({"Library.damaged-*"});
        QCOMPARE(kept.size(), 1);
        QFile k(lists.filePath(kept[0]));
        QVERIFY(k.open(QIODevice::ReadOnly));
        QCOMPARE(k.readAll(), good.first(good.size() - 5));
        k.remove();
        write(good, 20);
        QTRY_VERIFY([&] { for (const auto &v : app->playlists()) if (v.toMap()["uuid"].toString() == pl) return true; return false; }());
        app->deletePlaylist(pl);

        const QString song = QFileInfo(lib("It Is Well")).dir().filePath("Cut.pro");
        QFile whole(lib("It Is Well")), cut(song);
        QVERIFY(whole.open(QIODevice::ReadOnly) && cut.open(QIODevice::WriteOnly));
        cut.write(whole.read(700));
        cut.close();
        QVERIFY(!DocStore::instance()->get(song));
        QTRY_VERIFY(told("Cut.pro"));
        QVERIFY(cut.remove());

        QFile none(tmp->filePath("root/Media/none.png"));
        QVERIFY(none.open(QIODevice::WriteOnly));
        none.write("no picture");
        none.close();
        app->triggerMedia(none.fileName());
        QTRY_VERIFY(told("none.png"));
        app->clearMedia();
        none.remove();
#ifndef Q_OS_WIN
        const QString dir = QFileInfo(lib("It Is Well")).absolutePath();
        const auto was = QFile::permissions(dir);
        QVERIFY(QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const QString made = app->newPresentation("Nowhere");
        QFile::setPermissions(dir, was);
        if (!made.isEmpty()) app->deletePresentation(made);   // root may write anywhere
        else QTRY_VERIFY(told("Nowhere"));
#endif
    }

    // Return closes a box that only tells, and names a group at once
    void returnWorksInDialogs()
    {
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(tile(1));
        focusSlides();
        js("about.open()");
        QObject *about = js("about").value<QObject *>();
        QVERIFY(about);
        QTRY_VERIFY(about->property("opened").toBool());
        key(Qt::Key_Return);
        QTRY_VERIFY(!about->property("visible").toBool());
        QCOMPARE(app->liveRow(), 1);
        const QString f = lib("It Is Well");
        const int cue = cueOf(f, 3);
        QVERIFY(slideMenu(cue, {"Group", "Other…"}));
        QObject *field = win->findChild<QObject *>("otherGroup");
        QVERIFY(field);
        QTRY_VERIFY(field->property("activeFocus").toBool());
        for (const char *c = "Vamp"; *c; ++c) QTest::keyClick(win, *c);
        key(Qt::Key_Return);
        auto group = [&] { for (const auto &r : pro::slidesInOrder(*DocStore::instance()->get(f), app->arrangementOf(f))) if (r.cueIndex == cue) return r.groupName; return QString(); };
        QTRY_COMPARE(group(), QString("Vamp"));
        js("EditorOps.undo('" + f + "')");
        QVERIFY(group() != "Vamp");
    }

    // File > New asks for the name first: typed at the slides, it would step the show
    void newThingsAskForTheirName()
    {
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(tile(1));
        focusSlides();
        auto type = [&](const char *t) { for (; *t; ++t) QTest::keyClick(win, *t); };
        QObject *ask = win->findChild<QObject *>("newPresentationDialog"), *name = win->findChild<QObject *>("libraryNameDialog");
        QVERIFY(ask && name);
        key(Qt::Key_N, Qt::ControlModifier);
        QTRY_VERIFY(ask->property("opened").toBool());
        type("Be Thou My Vision");
        QCOMPARE(app->livePath(), lib("It Is Well"));
        QCOMPARE(app->liveRow(), 1);
        key(Qt::Key_Return);
        QTRY_VERIFY(!ask->property("visible").toBool());
        QCOMPARE(QFileInfo(app->selectedPath()).completeBaseName(), QString("Be Thou My Vision"));
        QCOMPARE(app->liveRow(), 1);
        QVERIFY(app->deletePresentation(app->selectedPath()));

        const int lists = app->playlists().size();
        js("menuBar.newRequested('playlist')");
        QTRY_VERIFY(name->property("opened").toBool());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!name->property("visible").toBool());
        QCOMPARE(app->playlists().size(), lists);          // cancelled: nothing made
        js("menuBar.newRequested('playlist')");
        QTRY_VERIFY(name->property("opened").toBool());
        type("Youth night");                               // replaces the suggested name
        key(Qt::Key_Return);
        QTRY_COMPARE(app->playlists().size(), lists + 1);
        const QString pl = app->currentPlaylist();
        QString made;
        for (const auto &p : app->playlists()) if (p.toMap()["uuid"].toString() == pl) made = p.toMap()["name"].toString();
        QCOMPARE(made, QString("Youth night"));
        app->deletePlaylist(pl);
        app->setCurrentPlaylist({});
    }

    // "+" of the panels gives the keyboard to the name of what was made
    void plusPutsTheCursorInTheName()
    {
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(tile(1));
        const int row = app->liveRow();
        for (const char *kind : {"timers", "messages", "audio"}) {
            click(item(QByteArray("showTab_") + kind));
            click(item("showControlsAdd"));
            QTRY_VERIFY2(win->activeFocusItem() && win->activeFocusItem()->property("selectedText").toString().size(), kind);
            for (const char *t = "go on now"; *t; ++t) QTest::keyClick(win, *t);
            key(Qt::Key_Return);
            QVERIFY2(app->liveRow() == row, kind);
            auto named = [&] {
                const QVariantList l = kind == QByteArray("timers") ? js("Timers.list").toList() : js(kind == QByteArray("audio") ? "AudioPlaylists.playlists" : "Messages.list").toList();
                for (const auto &v : l) { const auto m = v.toMap(); if (m["name"].toString() == "go on now" || m["title"].toString() == "go on now") return m["uuid"].toString(); }
                return QString();
            };
            QTRY_VERIFY2(!named().isEmpty(), kind);
            js(QString(kind == QByteArray("timers") ? "Timers.remove('%1')" : kind == QByteArray("audio") ? "AudioPlaylists.deletePlaylist('%1')" : "Messages.remove('%1')").arg(named()));
            QTRY_VERIFY2(named().isEmpty(), kind);
        }
    }

    // a long menu is reached to its end by the wheel
    void longMenusScrollToTheirEnd()
    {
        app->setCurrentPlaylist({});
        select("It Is Well");
        const QVariantList groups = Prefs::instance()->groups();
        const QSize size = win->size();
        const auto restore = qScopeGuard([&] { Prefs::instance()->setProperty("groups", groups); win->resize(size); });
        win->resize(1280, 720);
        for (int n : {40, 50}) {
            QVariantList many;
            for (int i = 0; i < n; ++i) many << QVariantMap{{"uuid", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"name", QString("Grp %1").arg(i)}, {"color", "#3E90DF"}, {"hotKey", ""}};
            Prefs::instance()->setProperty("groups", many);
            QObject *menu = win->findChild<QObject *>("slideGroupMenu");
            QTRY_VERIFY(menu && menu->property("count").toInt() > n);
            clickWith(tile(1), {}, Qt::RightButton);
            QQuickItem *entry = nullptr;                    // the row that opens it
            QTRY_VERIFY((entry = js(R"((function() { for (const o of grid.resources) if (o.hasOwnProperty("cue") && o.popup)
                for (let i = 0; i < o.count; ++i) { const it = o.itemAt(i); if (it && it.text === "Group") return it } return null })())").value<QQuickItem *>()) && entry->isVisible());
            QTest::qWait(150);
            click(entry);
            QTRY_VERIFY(menu->property("opened").toBool());
            auto *view = menu->property("contentItem").value<QQuickItem *>();
            const QPointF at = view->mapToScene(QPointF(40, 60));
            double y = -1;
            for (int i = 0; i < 60; ++i) {
                QTest::wheelEvent(win, at, QPoint(0, -240));
                QTest::qWait(20);
                const double now = view->property("contentY").toDouble();
                QVERIFY2(now >= y - 1, qPrintable(QString("%1 back from %2 to %3").arg(n).arg(y).arg(now)));
                y = now;
            }
            QQuickItem *last = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, last), Q_ARG(int, menu->property("count").toInt() - 1));
            QVERIFY(last);
            QTRY_VERIFY2(last->mapToScene(QPointF(0, last->height())).y() <= win->height() + 1, qPrintable(QString::number(last->mapToScene({}).y())));
            key(Qt::Key_Escape);
            key(Qt::Key_Escape);
            QTRY_VERIFY(!menu->property("visible").toBool() && !entry->isVisible());
        }
    }

    // letter spacing is drawn; a text scaled to its box is so while it is edited too
    void spacingAndFitOfTexts()
    {
        const QString f = tmp->filePath("root/Libraries/Default/Fit Me.pro");
        rv::data::Presentation p = pro::newPresentation("Fit Me");
        p.clear_cues(); p.clear_cue_groups();
        pro::addTextSlide(p, "one\ntwo\nthree\nfour\nfive");
        QVERIFY(pro::savePresentation(f, p));
        app->setCurrentPlaylist({});
        app->refreshLibrary();
        app->setSelectedPath(f);
        js("win.setMode('edit')");
        QQuickItem *canvas = item("editCanvas");
        QTRY_VERIFY(canvas->width() > 100 && js("EditorOps.elements.length").toInt() == 1);
        auto now = [&]() -> rv::data::Slide { return pro::slideOf(DocStore::instance()->get(f)->cues(0))->base_slide(); };
        auto ink = [&] {                                    // how wide the text is drawn
            const QImage i = render::slideImage(now(), {960, 540});
            int l = i.width(), r = 0;
            for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) if (qGray(i.pixel(x, y)) > 100) { l = std::min(l, x); r = std::max(r, x); }
            return r - l;
        };
        js("EditorOps.selection = [0]; EditorOps.setProp('kerning', 0)");
        const int tight = ink();
        js("EditorOps.setProp('kerning', 40)");
        QVERIFY2(ink() > tight + 50, qPrintable(QString("%1 -> %2").arg(tight).arg(ink())));   // 3 gaps or more of 20 px
        js("EditorOps.setProp('kerning', 0); EditorOps.setProp('font.size', 300)");
        const int behavior = now().elements(0).element().text().scale_behavior();
        QCOMPARE(behavior, int(rv::data::Graphics::Text::SCALE_BEHAVIOR_SCALE_FONT_DOWN));
        const double scale = render::textScale(now().elements(0).element());
        QVERIFY(scale < 0.9);
        QTest::mouseDClick(win, Qt::LeftButton, {}, canvas->mapToScene(QPointF(canvas->width() / 2, canvas->height() / 2)).toPoint());
        QTRY_VERIFY(item("canvasTextEdit") && item("canvasTextEdit")->hasActiveFocus());
        QQuickItem *te = item("canvasTextEdit");
        QTRY_COMPARE(te->property("fit").toDouble(), scale);
        QTRY_VERIFY(te->property("contentHeight").toDouble() <= te->height() + 2);   // all lines are in the box
        key(Qt::Key_End, Qt::ControlModifier);
        key(Qt::Key_Return);
        for (Qt::Key k : {Qt::Key_S, Qt::Key_I, Qt::Key_X}) key(k);                       // and it follows what is typed
        QTRY_VERIFY(te->property("fit").toDouble() < scale - 0.01);
        QTRY_VERIFY(te->property("contentHeight").toDouble() <= te->height() + 2);
        const double typed = te->property("fit").toDouble();
        key(Qt::Key_Escape);
        QTRY_VERIFY(!item("canvasTextEdit"));
        QCOMPARE(render::textScale(now().elements(0).element()), typed);
        js("win.setMode('show')");
        QVERIFY(app->deletePresentation(f));
    }

    // a drag is one step however long it takes; resizing snaps; turned objects are aligned and chosen as they are seen
    void draggingAndTurnedObjects()
    {
        const QString f = tmp->filePath("root/Libraries/Default/Turn Me.pro");
        rv::data::Presentation p = pro::newPresentation("Turn Me");
        p.clear_cues(); p.clear_cue_groups();
        pro::addTextSlide(p, "x");
        QVERIFY(pro::savePresentation(f, p));
        app->setCurrentPlaylist({});
        app->refreshLibrary();
        app->setSelectedPath(f);
        js("win.setMode('edit')");
        QQuickItem *canvas = item("editCanvas");
        QTRY_VERIFY(canvas->width() > 100 && js("EditorOps.elements.length").toInt() == 1);
        auto box = [&] { const auto &b = pro::slideOf(DocStore::instance()->get(f)->cues(0))->base_slide().elements(0).element().bounds(); return QRectF(b.origin().x(), b.origin().y(), b.size().width(), b.size().height()); };
        QVERIFY(settled(item("editPage")));
        auto at = [&](double x, double y) {                 // a place on the slide
            QQuickItem *page = item("editPage");
            const double zoom = page->width() / 1920;
            return page->mapToScene(QPointF(x * zoom, y * zoom)).toPoint();
        };
        auto go = [&](QPoint a, QPoint b, Qt::KeyboardModifiers m = {}) { for (int i = 1; i <= 6; ++i) { QTest::mouseMove(win, a + (b - a) * i / 6); QTest::qWait(8); } Q_UNUSED(m) };
        js("EditorOps.selection = [0]; EditorOps.setGeometry(0, 600, 400, 400, 200)");
        QTest::qWait(1600);
        const QPoint a = at(800, 500), b = at(850, 540), c = at(905, 575);
        QTest::mousePress(win, Qt::LeftButton, {}, a);
        go(a, b);
        QTest::qWait(1700);                                 // the hand rests
        go(b, c);
        QTest::mouseRelease(win, Qt::LeftButton, {}, c);
        QVERIFY2(box().x() > 680, qPrintable(QString("%1").arg(box().x())));
        js("EditorOps.undo()");
        QCOMPARE(box(), QRectF(600, 400, 400, 200));
        // the right handle
        const QPoint h = at(1000, 500), edge = at(1914, 500);
        js("EditorOps.selection = [0]");
        QTest::qWait(60);
        QTest::mousePress(win, Qt::LeftButton, {}, h);
        go(h, edge);
        QCOMPARE(item("editorCanvas")->property("snapX").toDouble(), 1920.0);
        QTest::mouseRelease(win, Qt::LeftButton, {}, edge);
        QCOMPARE(box(), QRectF(600, 400, 1320, 200));
        QVERIFY(item("editorCanvas")->property("snapX").isNull());
        js("EditorOps.undo()");
        // a bar on its end: seen from 950 to 1050 and from 150 to 950
        js("EditorOps.setGeometry(0, 600, 500, 800, 100); EditorOps.setRotation(0, 90)");
        auto marquee = [&](double x0, double y0, double x1, double y1) {
            js("EditorOps.selection = []");
            QTest::mousePress(win, Qt::LeftButton, {}, at(x0, y0));
            go(at(x0, y0), at(x1, y1));
            QTest::mouseRelease(win, Qt::LeftButton, {}, at(x1, y1));
            return js("EditorOps.selection.length").toInt();
        };
        QCOMPARE(marquee(900, 100, 1100, 300), 1);
        QCOMPARE(marquee(500, 450, 700, 650), 0);
        js("EditorOps.setRotation(0, 45)");
        QCOMPARE(marquee(720, 780, 800, 840), 0);           // in the box around it, not on it
        js("EditorOps.setRotation(0, 90); EditorOps.selection = [0]; EditorOps.align('left')");
        QCOMPARE(box(), QRectF(-350, 500, 800, 100));       // seen from 0 to 100
        js("EditorOps.align('bottom')");
        QCOMPARE(box(), QRectF(-350, 630, 800, 100));       // and from 280 to 1080
        js("EditorOps.setRotation(0, 0); EditorOps.align('left')");
        QCOMPARE(box().x(), 0.0);
        js("win.setMode('show')");
        QVERIFY(app->deletePresentation(f));
    }

    // passages stand in the playlist in the order they were saved; Return shows a media item, like Space
    void passagesInOrderAndReturnOnMedia()
    {
        QVERIFY(js("Bibles.importFile('" FIXTURES "/bible/kjv-sample.json')").toBool());
        const QString pl = app->createPlaylist("Readings"), before = app->currentPlaylist();
        app->setCurrentPlaylist(pl);
        app->addToPlaylist(lib("It Is Well"));
        app->addMediaToPlaylist({QUrl::fromLocalFile(tmp->filePath("root/Media/red.png")).toString()});
        app->setSelectedItem(0);
        QStringList made;
        for (const char *v : {"Psalm 23:1", "Psalm 23:2", "Psalm 23:1-2"}) {
            QVERIFY(js(QString("Bibles.show('%1')").arg(v)).toBool());
            QVERIFY(js("Bibles.saveToPlaylist()").toBool());
            made << js("Bibles.reference").toString();
        }
        QCOMPARE(app->selectedItem(), 0);
        QStringList names;
        for (const QVariant &i : app->playlistItems()) names << i.toMap()["name"].toString();
        QCOMPARE(names.size(), 5);
        for (int i = 0; i < 3; ++i) QVERIFY2(names[i + 1].startsWith(made[i] + " ("), qPrintable(names.join(" | ")));
        app->clearAll();
        js("win.setMode('show')");
        focusSlides();
        for (int i = 0; i < 4; ++i) key(Qt::Key_Down);
        QTRY_COMPARE(app->selectedItem(), 4);
        QVERIFY(app->mediaSource().isEmpty());
        key(Qt::Key_Return);
        QTRY_VERIFY(app->mediaSource().contains("red"));
        app->clearAll();
        for (const QVariant &i : app->playlistItems()) if (const QString f = i.toMap()["path"].toString(); f.contains("23")) QVERIFY(app->deletePresentation(f));
        app->setCurrentPlaylist(before);
    }

    // another playlist is only looked at: Next goes on in the one of the song on air
    void nextStaysInThePlaylistOnAir()
    {
        const QString before = app->currentPlaylist();
        const QString week = app->createPlaylist("Next Week"), sunday = app->createPlaylist("Sunday");
        app->setCurrentPlaylist(week);
        app->addToPlaylist(lib("It Is Well"));
        app->setCurrentPlaylist(sunday);
        app->addToPlaylist(lib("Amazing Grace"));
        app->addHeader("Then", Qt::blue);
        app->addToPlaylist(lib("Holy Holy Holy"));
        auto last = [&](const QString &song) { app->setSelectedItem(song == "Amazing Grace" ? 0 : 2); const int n = int(pro::slidesInOrder(*DocStore::instance()->get(lib(song)), app->itemArrangement(app->selectedItem())).size()); app->trigger(lib(song), pro::slidesInOrder(*DocStore::instance()->get(lib(song)), app->itemArrangement(app->selectedItem()))[n - 1].cueIndex, n - 1); };
        js("win.setMode('show')");
        last("Amazing Grace");
        app->setCurrentPlaylist(week);
        QCOMPARE(app->itemName(2), QString("holy-holy-holy"));
        focusSlides();
        key(Qt::Key_Right);
        QCOMPARE(app->livePath(), lib("Holy Holy Holy"));
        QCOMPARE(app->liveRow(), 0);
        QCOMPARE(app->currentPlaylist(), sunday);           // and is shown there
        QCOMPARE(app->selectedItem(), 2);
        last("Holy Holy Holy");
        app->setCurrentPlaylist(week);
        const int row = app->liveRow();
        key(Qt::Key_Right);                                 // the end of the service: nothing
        QCOMPARE(app->livePath(), lib("Holy Holy Holy"));
        QCOMPARE(app->liveRow(), row);
        QCOMPARE(app->currentPlaylist(), week);
        app->setSelectedItem(0);                            // chosen on purpose
        key(Qt::Key_Right);
        QCOMPARE(app->livePath(), lib("It Is Well"));
        app->clearAll();
        app->setCurrentPlaylist(before);
    }

    // an item sent to Announcements in the playlist leaves the song on screen, and Next gets past it
    void announcementItemsOfAPlaylist()
    {
        const QString before = app->currentPlaylist();
        app->setCurrentPlaylist(app->createPlaylist("With notices"));
        for (const char *s : {"Amazing Grace", "Holy Holy Holy", "It Is Well"}) app->addToPlaylist(lib(s));
        js("win.setMode('show')");
        js("LibraryOps.setItemDestination(1, true)");
        auto rows = [&](const QString &song) { return int(pro::slidesInOrder(*DocStore::instance()->get(lib(song)), app->itemArrangement(app->selectedItem())).size()); };
        auto *scr = Screens::instance();
        app->setSelectedItem(0);
        const int n = rows("Amazing Grace");
        app->trigger(lib("Amazing Grace"), pro::slidesInOrder(*DocStore::instance()->get(lib("Amazing Grace")), app->itemArrangement(0))[n - 1].cueIndex, n - 1);
        focusSlides();
        key(Qt::Key_Right);
        QCOMPARE(scr->announcementPath(), lib("Holy Holy Holy"));
        QCOMPARE(app->livePath(), lib("Amazing Grace"));
        const int notices = rows("Holy Holy Holy");
        for (int i = 1; i < notices; ++i) { key(Qt::Key_Right); QCOMPARE(app->livePath(), lib("Amazing Grace")); }
        key(Qt::Key_Right);                                  // past its last slide
        QCOMPARE(app->livePath(), lib("It Is Well"));
        QCOMPARE(app->liveRow(), 0);
        QCOMPARE(scr->announcementPath(), lib("Holy Holy Holy"));
        // a click on its slide, too
        app->setSelectedItem(1);
        QTRY_VERIFY(tile(0) && settled(tile(0)));
        click(tile(0));
        QCOMPARE(app->livePath(), lib("It Is Well"));
        app->clearAll();
        // the same song without that destination goes to the main layer
        js("LibraryOps.setItemDestination(1, false)");
        app->setSelectedItem(1);
        app->startSelected();
        QCOMPARE(app->livePath(), lib("Holy Holy Holy"));
        app->clearAll();
        app->setCurrentPlaylist(before);
    }

    // the same song on both layers: the arrows, a remote and the button above the slides mean the item
    void announcementItemOfTheSameSong()
    {
        const QString before = app->currentPlaylist();
        app->setCurrentPlaylist(app->createPlaylist("Twice"));
        for (const char *s : {"Holy Holy Holy", "Holy Holy Holy", "It Is Well"}) app->addToPlaylist(lib(s));
        js("win.setMode('show')");
        auto *scr = Screens::instance();
        app->setSelectedItem(1);
        // the button above the slides sets the item, not the song
        js("Screens.setDestination(App.selectedPath, true, App.selectedItem)");
        QVERIFY(!scr->isAnnouncement(lib("Holy Holy Holy")));
        QTRY_VERIFY(item("destination") && item("destination")->property("ann").toBool());
        QVERIFY(!app->playlistItems().at(0).toMap()["announcements"].toBool());
        app->setSelectedItem(0);
        QTRY_VERIFY(item("destination") && !item("destination")->property("ann").toBool());
        app->startSelected();
        app->setSelectedItem(1);
        app->startSelected();
        QCOMPARE(app->liveRow(), 0);
        QCOMPARE(scr->announcementRow(), 0);
        focusSlides();
        for (int i = 1; i < 4; ++i) { key(Qt::Key_Right); QCOMPARE(scr->announcementRow(), i); QCOMPARE(app->liveRow(), 0); }
        key(Qt::Key_Left);
        QCOMPARE(scr->announcementRow(), 2);
        QCOMPARE(app->liveRow(), 0);
        // a remote
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost));
        const int port = probe.serverPort();
        probe.close();
        Prefs::instance()->setValue("network/port", port);
        Prefs::instance()->setValue("network/enabled", true);
        QVERIFY(NetworkApi::instance()->running());
        auto value = [&](const QByteArray &path) { const QByteArray r = get(path); return QJsonDocument::fromJson("[" + r.mid(r.indexOf("\r\n\r\n") + 4) + "]").array().at(0); };
        auto done = [&](const QByteArray &path) { return get(path).startsWith("HTTP/1.1 204"); };
        QVERIFY(done("/v1/presentation/focused/next/trigger"));
        QCOMPARE(scr->announcementRow(), 3);
        QVERIFY(done("/v1/presentation/focused/previous/trigger"));
        QCOMPARE(scr->announcementRow(), 2);
        QVERIFY(done("/v1/announcement/active/next/trigger"));
        QCOMPARE(value("/v1/announcement/slide_index")["announcement_index"]["index"].toInt(), 3);
        QVERIFY(done("/v1/announcement/active/previous/trigger") && done("/v1/announcement/active/previous/trigger"));
        QCOMPARE(scr->announcementRow(), 1);
        QVERIFY(done("/v1/announcement/active/4/trigger"));
        QCOMPARE(scr->announcementRow(), 4);
        QVERIFY(done("/v1/announcement/active/trigger"));
        QCOMPARE(scr->announcementRow(), 0);
        QCOMPARE(value("/v1/announcement/active")["announcement"]["id"]["name"].toString(), QString("holy-holy-holy"));
        for (const char *bad : {"99/trigger", "-1/trigger", "x/trigger", "next", "x"}) QVERIFY(get("/v1/announcement/active/" + QByteArray(bad)).startsWith("HTTP/1.1 404"));
        QCOMPARE(app->liveRow(), 0);
        // the main item again
        app->setSelectedItem(0);
        key(Qt::Key_Right);
        QCOMPARE(scr->announcementRow(), 0);
        scr->clearAnnouncements();
        QVERIFY(value("/v1/announcement/active")["announcement"].isNull());
        QVERIFY(get("/v1/announcement/active/next/trigger").startsWith("HTTP/1.1 404"));
        Prefs::instance()->setValue("network/enabled", false);
        app->setSelectedItem(1);
        js("Screens.setDestination(App.selectedPath, false, App.selectedItem)");
        QTRY_VERIFY(item("destination") && !item("destination")->property("ann").toBool());
        app->clearAll();
        app->setCurrentPlaylist(before);
    }

    // Check Playlist finds what would go wrong, and shows it without putting anything on air
    // Return before the search has caught up opens what the words say now, not the result of the words before
    void quickSearchReturnFollowsTheWords()
    {
        select("It Is Well");
        js("quickSearch.open()");
        QTRY_VERIFY(js("typing").toBool());
        QQuickWindow *w = QGuiApplication::focusWindow() ? qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow()) : win;
        for (char ch : QByteArray("holy")) QTest::keyClick(w, ch);
        QTRY_VERIFY(js("quickSearch.results.length > 0").toBool());
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        for (char ch : QByteArray("plain song")) QTest::keyClick(w, ch);
        QTest::keyClick(w, Qt::Key_Return);
        QTRY_VERIFY(app->selectedPath().contains("Plain Song"));
        QTRY_VERIFY(!js("quickSearch.visible").toBool());
    }

    // songs from the desktop: anywhere on the list of a library, and on a row of a playlist, before that item
    void filesDroppedOnTheLists()
    {
        const QString before = app->currentPlaylist();
        auto text = [&](const char *name) { const QString f = tmp->filePath(QString(name) + ".txt"); QFile o(f); if (o.open(QIODevice::WriteOnly)) o.write("One\n\nTwo"); return QUrl::fromLocalFile(f); };
        app->setCurrentPlaylist({});
        QQuickItem *list = item("detailList");
        QVERIFY(list);
        settled(list);
        QVERIFY(list->property("contentHeight").toDouble() > list->height());   // no room below the last row
        QMimeData one; one.setUrls({text("Dropped In")});
        drop(list, &one);
        QTRY_VERIFY(QFile::exists(tmp->filePath("root/Libraries/Default/Dropped In.pro")));
        const QString pl = app->createPlaylist("Drops");
        app->setCurrentPlaylist(pl);
        app->addToPlaylist(lib("Holy Holy Holy"));
        app->addToPlaylist(lib("It Is Well"));
        settled(list);
        QMimeData two; two.setUrls({text("Second"), text("Third")});
        drop(list->mapToScene(QPointF(60, list->property("contentHeight").toDouble() * 0.75)), &two);
        QTRY_COMPARE(app->playlistItems().size(), 4);
        QStringList names;
        for (const auto &i : app->playlistItems()) names << i.toMap()["name"].toString();
        QCOMPARE(names, QStringList({"holy-holy-holy", "Second", "Third", "It Is Well"}));
        // slides: a question first, which Return answers
        js("porter.bring(['file:///nowhere/deck.pptx'], true)");
        QTRY_VERIFY(item("pptxWith") && item("pptxWith")->hasActiveFocus());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!item("pptxWith") || !item("pptxWith")->isVisible());
        app->deletePlaylist(pl);
        app->setCurrentPlaylist(before);
    }

    // drawn while it is shown, kept as a picture with its recipe: bin, edit, on air, damaged files
    void motionBackgrounds()
    {
        MediaPlaylists::instance()->createPlaylist("Drawn");
        js("mediaBin.findBackgrounds().openNew()");
        QTRY_VERIFY(titled("New Motion Background"));
        QQuickWindow *w = titled("New Motion Background");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        clickOn(w, item("type_orb", w->contentItem()));
        js("mediaBin.findBackgrounds().set('speed', 99)");   // outside its limits
        shot(w, "backgrounds");
        clickOn(w, item("backgroundSave", w->contentItem()));
        QTRY_COMPARE(MediaPlaylists::instance()->items().size(), 1);
        const QVariantMap cue = MediaPlaylists::instance()->items()[0].toMap();
        const QString f = cue["file"].toString();
        QCOMPARE(QFileInfo(f).fileName(), QString("Orb.png"));
        QCOMPARE(QImage(f).size(), QSize(1920, 1080));   // what other programs show
        QCOMPARE(js("Backgrounds.read('" + f + "').type").toString(), QString("orb"));
        QCOMPARE(js("Backgrounds.read('" + f + "').speed").toDouble(), 4.0);
        // on air it is drawn, in the preview and wherever the cue is shown
        QVERIFY(!win->findChild<QQuickItem *>("generatedOnAir"));
        MediaPlaylists::instance()->trigger(0);
        QTRY_VERIFY(win->findChild<QQuickItem *>("generatedOnAir"));
        QTRY_COMPARE(js("Backgrounds.read(MediaEngine.current.source).type").toString(), QString("orb"));
        auto *drawn = win->findChild<QQuickItem *>("generatedOnAir");
        const double then = drawn->property("now").toDouble();
        QTRY_VERIFY(drawn->property("now").toDouble() > then);
        shot(win, "background-on-air");
        // edited: the same file, everywhere at once
        js("mediaBin.findBackgrounds().edit('" + f + "', 'Orb')");
        QTRY_VERIFY(w->isVisible());
        js("mediaBin.findBackgrounds().set('dim', 0.5)");
        clickOn(w, item("backgroundSave", w->contentItem()));
        QTRY_COMPARE(drawn->property("recipe").toMap()["dim"].toDouble(), 0.5);
        QCOMPARE(MediaPlaylists::instance()->items().size(), 1);
        // the fluid is simulated: it can be kept once there is something in it
        js("mediaBin.findBackgrounds().openNew()");
        QTRY_VERIFY(w->isVisible());
        QCOMPARE(js("mediaBin.findBackgrounds().recipe.type").toString(), QString("fluid"));
        QTRY_VERIFY_WITH_TIMEOUT(item("backgroundSave", w->contentItem())->isEnabled(), 15000);
        shot(w, "background-fluid");
        clickOn(w, item("backgroundSave", w->contentItem()));
        QTRY_COMPARE(MediaPlaylists::instance()->items().size(), 2);
        QTRY_VERIFY(!w->isVisible());
        // the clock they share starts again when none is shown: one that comes later must not wait for the time of the last
        app->clearAll();
        QTRY_VERIFY(!win->findChild<QQuickItem *>("generatedOnAir"));
        QTest::qWait(1500);
        MediaPlaylists::instance()->trigger(1);
        QTRY_VERIFY(win->findChild<QQuickItem *>("generatedOnAir"));
        drawn = win->findChild<QQuickItem *>("generatedOnAir");
        QCOMPARE(drawn->property("recipe").toMap()["type"].toString(), QString("fluid"));
        QTest::qWait(600);
        QVERIFY2(drawn->property("begun").toDouble() <= drawn->property("now").toDouble(), qPrintable(QString("%1 %2").arg(drawn->property("begun").toDouble()).arg(drawn->property("now").toDouble())));
        // a recipe nobody should follow, and a common picture
        QImage bad(8, 8, QImage::Format_RGB32);
        bad.setText("OpenPresenter-Background", R"({"type":"../../x","speed":1})");
        QVERIFY(bad.save(tmp->filePath("bad.png")));
        QVERIFY(js("Backgrounds.read('" + tmp->filePath("bad.png") + "').type").isNull());
        bad.setText("OpenPresenter-Background", R"({"type":"haze","colors":["no",7],"size":"big","amount":-3})");
        QVERIFY(bad.save(tmp->filePath("odd.png")));
        const QVariantMap odd = js("Backgrounds.read('" + tmp->filePath("odd.png") + "')").toMap();
        QCOMPARE(odd["size"].toDouble(), 0.5);
        QCOMPARE(odd["amount"].toDouble(), 0.0);
        QCOMPARE(odd["colors"].toList().size(), 4);
        QVERIFY(QColor(odd["colors"].toList()[0].toString()).isValid());
        app->clearAll();
        QTRY_VERIFY(!win->findChild<QQuickItem *>("generatedOnAir"));
        QTRY_VERIFY((win->requestActivate(), QGuiApplication::focusWindow() == win));
    }

    void importAsksForFontsNotInstalled()
    {
        if (QFontDatabase::families().isEmpty()) QSKIP("no fonts here: there is nothing to choose");
        for (QObject *d : win->findChildren<QObject *>("missingFonts")) QMetaObject::invokeMethod(d, "close");   // of the imports before, where Arial is missing
        const QString before = app->selectedPath();
        auto bring = [&](const QString &name) {
            rv::data::Presentation p = pro::newPresentation(name);
            p.clear_cues(); p.clear_cue_groups();
            pro::addTextSlide(p, "Letters");
            pro::mutableSlideOf(p.mutable_cues(0))->mutable_base_slide()->mutable_elements(0)->mutable_element()->mutable_text()->set_rtf_data("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil NoSuchFont;}\\f0\\fs120 Letters}");
            const QString f = tmp->filePath(name + ".pro");
            if (pro::savePresentation(f, p)) js("porter.bring(['" + QUrl::fromLocalFile(f).toString() + "'], false)");
        };
        auto lost = [&](const QString &name) { return js("LibraryOps.missingFonts(['" + lib(name) + "'])").toStringList(); };
        const QStringList font{"No Such Font"};
        auto shown = [&] { auto *b = item("replaceFonts"); return b && b->isVisible(); };
        // Escape leaves them
        bring("Lost Letters");
        QTRY_VERIFY(shown());
        QVERIFY(!item("replaceFonts")->isEnabled());
        QTRY_VERIFY(item("leaveFonts")->hasActiveFocus());   // open, not only on its way
        shot(win, "missing-fonts");
        key(Qt::Key_Escape);
        QTRY_VERIFY2(!shown(), "Escape");
        QCOMPARE(lost("Lost Letters"), font);
        // chosen from the list: only the one that came now
        bring("Found Letters");
        QTRY_VERIFY(shown());
        QTRY_VERIFY(item("fontFor No Such Font") && item("leaveFonts")->hasActiveFocus());
        QQuickItem *box = item("fontFor No Such Font");
        box->forceActiveFocus();
        key(Qt::Key_Down);
        QTRY_VERIFY(item("replaceFonts")->isEnabled());
        settled(item("replaceFonts"));
        click(item("replaceFonts"));
        QTRY_VERIFY2(!shown(), "Replace");
        QCOMPARE(lost("Found Letters"), QStringList());
        QCOMPARE(lost("Lost Letters"), font);
        for (const char *n : {"Lost Letters", "Found Letters"}) QFile::remove(lib(n));
        app->refreshLibrary();
        app->setSelectedPath(before);
    }

    void checkPlaylistFindsWhatIsWrong()
    {
        const QString before = app->currentPlaylist(), f = tmp->filePath("root/Libraries/Default/Broken.pro");
        rv::data::Presentation p = pro::newPresentation("Broken");
        p.clear_cues(); p.clear_cue_groups();
        pro::addTextSlide(p, "Fine");
        pro::addTextSlide(p, QStringList(60, "far too long").join('\n'));
        pro::addTextSlide(p, "Picture");
        pro::addTextSlide(p, "Letters");
        auto element = [&](int i) { return pro::mutableSlideOf(p.mutable_cues(i))->mutable_base_slide()->mutable_elements(0)->mutable_element(); };
        element(1)->mutable_text()->set_scale_behavior(rv::data::Graphics::Text::SCALE_BEHAVIOR_NONE);
        element(2)->mutable_fill()->set_enable(true);
        pro::setFileUrl(element(2)->mutable_fill()->mutable_media()->mutable_url(), "/nowhere/lost.png");
        element(3)->mutable_text()->set_rtf_data("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil NoSuchFont;}\\f0\\fs120 Letters}");
        QVERIFY(pro::savePresentation(f, p));
        app->refreshLibrary();
        const QString good = app->createPlaylist("All good"), bad = app->createPlaylist("Not ready");
        app->setCurrentPlaylist(good);
        app->addHeader("Start", Qt::blue);
        app->setCurrentPlaylist(bad);
        app->addToPlaylist(lib("Amazing Grace"));
        app->addToPlaylist(f);
        js("win.setMode('edit')");
        app->setCurrentPlaylist(good);
        app->clearAll();
        const QVariantMap r = js("LibraryOps.checkPlaylist('" + bad + "')").toMap();
        QMap<QString, int> rows;
        for (const auto &v : r["problems"].toList()) if (const auto m = v.toMap(); m["name"].toString() == "Broken" && (m["kind"] != "font" || m["text"].toString().contains("No Such Font"))) rows[m["kind"].toString()] = m["row"].toInt();
        QCOMPARE(rows, (QMap<QString, int>{{"missing", 2}, {"cut", 1}, {"font", 3}}));
        for (const auto &v : r["problems"].toList()) QVERIFY(v.toMap()["kind"] == "font" || v.toMap()["name"] == "Broken");   // nothing about the good song
        // the window: a click shows the slide in the show, not on air
        js("checker.ask('" + bad + "')");
        QTRY_VERIFY(titled("Check Playlist: Not ready"));
        QQuickWindow *w = titled("Check Playlist: Not ready");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY(labelled("The text runs off the screen", w->contentItem()));
        shot(w, "playlist-check");
        clickOn(w, labelled("The text runs off the screen", w->contentItem()));
        QTRY_COMPARE(app->currentPlaylist(), bad);
        QCOMPARE(app->selectedItem(), 1);
        QCOMPARE(js("win.mode").toString(), QString("show"));
        QTRY_COMPARE(js("grid.selectedRow").toInt(), 1);
        QVERIFY(app->livePath().isEmpty() || app->liveRow() < 0 || !app->slideLayer());
        // mended and checked again
        js("App.removePlaylistItem(1)");
        clickOn(w, item("checkAgain", w->contentItem()));
        QTRY_VERIFY(!labelled("The text runs off the screen", w->contentItem()));
        js("checker.ask('" + good + "')");
        QTRY_VERIFY(labelled("Nothing to fix", w->contentItem()));
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!w->isVisible());
        QTRY_VERIFY((win->requestActivate(), QGuiApplication::focusWindow() == win));   // the window is a child of the main one: "active" says nothing
        app->setCurrentPlaylist(before);
        QFile::remove(f);
        app->refreshLibrary();
    }

    // the item on air is removed: at its end what followed it comes, not the first song again
    void nextAfterTheItemOnAirWasRemoved()
    {
        const QString before = app->currentPlaylist();
        app->setCurrentPlaylist(app->createPlaylist("Tidied"));
        for (const char *s : {"Amazing Grace", "It Is Well", "Holy Holy Holy", "Amazing Grace"}) app->addToPlaylist(lib(s));
        js("win.setMode('show')");
        auto last = [&](int item, const QString &song) {
            app->setSelectedItem(item);
            const auto order = pro::slidesInOrder(*DocStore::instance()->get(lib(song)), app->itemArrangement(item));
            app->trigger(lib(song), order.last().cueIndex, int(order.size()) - 1);
        };
        last(1, "It Is Well");
        app->removePlaylistItem(1);
        app->removePlaylistItem(1);                          // what followed goes as well: the one after it
        focusSlides();
        key(Qt::Key_Right);
        QCOMPARE(app->livePath(), lib("Amazing Grace"));
        QCOMPARE(app->selectedItem(), 1);
        last(1, "Amazing Grace");
        app->removePlaylistItem(1);                          // the last one: nothing follows
        const int row = app->liveRow();
        key(Qt::Key_Right);
        QCOMPARE(app->liveRow(), row);
        QCOMPARE(app->selectedItem(), -1);
        app->clearAll();
        app->setCurrentPlaylist(before);
    }

    static QObject *slideDrag(QQuickItem *tile)
    {
        for (QObject *o : tile->findChildren<QObject *>()) if (QByteArray(o->metaObject()->className()).startsWith("SlideDrag")) return o;
        return nullptr;
    }

    // slides are put in another order with the mouse; a whole group stays a group
    void slidesMoveByDragging()
    {
        const QString f = tmp->filePath("root/Libraries/Default/Move Me.pro");
        rv::data::Presentation p = pro::newPresentation("Move Me");
        p.clear_cues(); p.clear_cue_groups(); p.clear_arrangements();
        const QList<QPair<QString, QStringList>> song{{"V1", {"a", "b", "c"}}, {"C", {"d"}}, {"V2", {"e", "f"}}};
        for (const auto &[name, slides] : song) for (const QString &t : slides) pro::addTextSlide(p, t);
        p.clear_cue_groups();
        int next = 0;
        for (const auto &[name, slides] : song) {
            auto *g = p.add_cue_groups();
            pro::newUuid(g->mutable_group()->mutable_uuid());
            g->mutable_group()->set_name(name.toStdString());
            for (int i = 0; i < slides.size(); ++i) *g->add_cue_identifiers() = p.cues(next++).uuid();
        }
        auto *arr = p.add_arrangements();
        pro::newUuid(arr->mutable_uuid());
        arr->set_name("Twice");
        for (int g : {0, 1, 2, 1}) *arr->add_group_identifiers() = p.cue_groups(g).group().uuid();
        const QString twice = pro::uuid(arr->uuid());
        QVERIFY(pro::savePresentation(f, p));
        app->setCurrentPlaylist({});
        app->refreshLibrary();
        app->setSelectedPath(f);
        js("win.setMode('show'); grid.viewMode = 'grid'");
        auto calm = [&] {                                   // the slides are made anew after a change: wait for the last ones
            return QTest::qWaitFor([&] {
                const QPointer<QQuickItem> t = tile(5);
                if (!t) return false;
                const QRectF r = t->mapRectToScene(t->boundingRect());
                QTest::qWait(150);
                const QPointer<QQuickItem> now = tile(5);   // may wait: both can be gone by then
                return t && now == t && !r.isEmpty() && r == t->mapRectToScene(t->boundingRect());
            });
        };
        QTRY_VERIFY(tile(5));
        QVERIFY(calm());
        auto order = [&](const QString &a = "-") {          // V1:abc C:d V2:ef
            QString s, last;
            const auto *d = DocStore::instance()->get(f);
            for (const auto &r : pro::slidesInOrder(*d, a)) { if (r.groupName != last) s += (s.isEmpty() ? "" : " ") + r.groupName + ":"; last = r.groupName; s += pro::slideText(pro::slideOf(d->cues(r.cueIndex))->base_slide()); }
            return s;
        };
        auto drag = [&](int from, int to, int side) {
            QByteArray data;
            for (int n = 0; n < 5 && data.isEmpty(); ++n) {   // the grid may make its slides anew under the press
                QVERIFY(calm());
                const QPointer<QQuickItem> t = tile(from);
                QVERIFY(t);
                QTest::mousePress(win, Qt::LeftButton, {}, t->mapToScene(QPointF(t->width() / 2, 20)).toPoint());
                if (const QObject *d = t ? slideDrag(t) : nullptr) data = d->property("payload").toByteArray();
                // outside of it: neither a click nor, as in one step, a drag of the system
                QTest::mouseRelease(win, Qt::LeftButton, {}, QPoint(5, 5));
            }
            QVERIFY(!data.isEmpty());
            QMimeData mime;
            mime.setData("application/x-openpresenter-slides", data);
            drop(edge(tile(to), side), &mime);
        };
        QCOMPARE(order(), QString("V1:abc C:d V2:ef"));
        QVERIFY(calm());
        click(tile(1));                                     // b is on air
        QCOMPARE(app->liveRow(), 1);
        drag(0, 2, 1);                                      // inside its group
        QCOMPARE(order(), QString("V1:bca C:d V2:ef"));
        QCOMPARE(app->liveRow(), 0);                        // still b
        focusSlides();
        key(Qt::Key_Right);
        QCOMPARE(app->liveRow(), 1);                        // and then what follows it now
        js("EditorOps.undo('" + f + "')");
        QCOMPARE(order(), QString("V1:abc C:d V2:ef"));
        drag(1, 4, 1);                                      // into another group
        QCOMPARE(order(), QString("V1:ac C:d V2:ebf"));
        js("EditorOps.undo('" + f + "')");
        drag(3, 0, -1);                                     // the only slide of a group, before a group: the group moves
        QCOMPARE(order(), QString("C:d V1:abc V2:ef"));
        QCOMPARE(order(twice), QString("V1:abc C:d V2:ef C:d"));   // an arrangement has its own order
        js("EditorOps.undo('" + f + "')");
        drag(3, 4, 1);                                      // in the middle of one it joins it
        QCOMPARE(order(), QString("V1:abc V2:edf"));
        js("EditorOps.undo('" + f + "')");
        QCOMPARE(order(twice), QString("V1:abc C:d V2:ef C:d"));
        QVERIFY(calm());
        clickWith(tile(0), {});                             // several at once, from the selection
        clickWith(tile(2), Qt::ControlModifier);
        drag(2, 5, 1);
        QCOMPARE(order(), QString("V1:b C:d V2:efac"));
        QTRY_COMPARE(js("grid.rows.length").toInt(), 2);
        js("EditorOps.undo('" + f + "')");
        const QString same = order();
        const bool undo = js("EditorOps.canUndo").toBool();
        drag(1, 0, 1);                                      // to where it is: nothing, no step to undo
        QCOMPARE(order(), same);
        QCOMPARE(js("EditorOps.canUndo").toBool(), undo);
        // moving the mouse with the button down starts it (the drag of the system itself does not exist offscreen)
        if (QGuiApplication::platformName() == "offscreen") {
            js("grid.select([0], 0)");
            const int live = app->liveRow();
            bool dragged = false;
            for (int n = 0; n < 5 && !dragged; ++n) {     // again when the slides were made anew under the press
                QVERIFY(calm());
                const QPointer<QQuickItem> t = tile(0);
                const QPointer<QObject> start = t ? slideDrag(t) : nullptr;
                QVERIFY(start);
                const QPoint from = t->mapToScene(QPointF(t->width() / 2, 20)).toPoint();
                QTest::mouseMove(win, from);
                QTest::qWait(50);
                QTest::mousePress(win, Qt::LeftButton, {}, from);
                QVERIFY(!start || !start->property("dragging").toBool());
                for (int i = 1; i < 6; ++i) QTest::mouseMove(win, from + QPoint(0, 6 * i));   // upright, where a list would flick
                dragged = start && start->property("dragging").toBool();
                QTest::mouseRelease(win, Qt::LeftButton, {}, QPoint(5, 5));
                QVERIFY(!start || !start->property("dragging").toBool());
            }
            QVERIFY(dragged);
            QCOMPARE(app->liveRow(), live);
        }
        // a finger scrolls
        js("grid.columns = 1");
        QTRY_VERIFY(tile(1) && settled(tile(1)));
        QQuickItem *list = item("slideGrid");
        QTest::qWait(300);                                  // the slide on air is brought into view first
        list->setProperty("contentY", 100);
        QTest::qWait(100);
        const double top = list->property("contentY").toDouble();
        QTest::mouseMove(win, QPoint(5, 5));
        QTest::qWait(50);
        static QPointingDevice *finger = QTest::createTouchDevice();
        const QPoint at = list->mapToScene(QPointF(list->width() / 2, list->height() / 2 + 60)).toPoint();
        QTest::touchEvent(win, finger).press(0, at, win);
        for (int i = 1; i <= 8; ++i) { QTest::touchEvent(win, finger).move(0, at - QPoint(0, 15 * i), win); QTest::qWait(16); }
        QTest::touchEvent(win, finger).release(0, at - QPoint(0, 120), win);
        QTRY_VERIFY(list->property("contentY").toDouble() > top + 40);
        js("grid.columns = 4");
        QCOMPARE(order(), same);
        // in an arrangement its groups move there and nowhere else
        QVERIFY(!SlideOps().moveSlides(f, {6}, 0, -1, twice).isEmpty());
        QCOMPARE(order(twice), QString("C:d V1:abc C:d V2:ef"));
        QCOMPARE(order(), same);
        // a damaged file: two groups with one uuid, and an arrangement that names one that is not there
        auto *d = DocStore::instance()->get(f);
        *d->mutable_cue_groups(1)->mutable_group()->mutable_uuid() = d->cue_groups(0).group().uuid();
        d->mutable_arrangements(0)->mutable_group_identifiers(2)->set_string("00000000-0000-0000-0000-000000000000");
        for (const QString &a : {QString("-"), QString(), twice}) {
            const int rows = int(pro::slidesInOrder(*d, a).size());
            for (int r = 0; r < rows; ++r) for (int to = 0; to < rows; ++to) {
                const auto before = d->cues_size();
                SlideOps().moveSlides(f, {r}, to, 1, a);
                QCOMPARE(d->cues_size(), before);           // nothing is lost
            }
        }
        app->clearAll();
        QVERIFY(app->deletePresentation(f));
    }

    // rows made after the menu itself stay above the fixed ones
    void menusKeepTheirOrder()
    {
        app->setCurrentPlaylist({});
        select("It Is Well");
        const QString f = lib("It Is Well");
        auto texts = [&](const char *menu) {
            QStringList l;
            QObject *m = win->findChild<QObject *>(menu);
            for (int i = 0; m && i < m->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(m, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                if (it && it->property("text").isValid()) l << it->property("text").toString();
            }
            return l;
        };
        const QVariantList groups = Prefs::instance()->groups();
        const QStringList before = texts("slideGroupMenu");
        QVERIFY(before.size() > 2);
        QCOMPARE(before.last(), QString("Other…"));
        js("grid.slideOp(() => { grid.assignOtherGroup(" + QString::number(cueOf(f, 1)) + ", 'Vamp') })");
        QTRY_VERIFY(texts("slideGroupMenu").contains("Vamp"));
        QCOMPARE(texts("slideGroupMenu").last(), QString("Other…"));
        QCOMPARE(texts("slideGroupMenu").first(), before.first());
        js("EditorOps.undo('" + f + "')");
        Prefs::instance()->setProperty("groups", groups);
        QTRY_COMPARE(texts("slideGroupMenu"), before);
    }

    // the keys of an open question are not for the show behind it; the clears stay for an emergency
    void aQuestionStopsTheShowKeys()
    {
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(tile(1));
        QCOMPARE(app->liveRow(), 1);
        focusSlides();
        QObject *ask = win->findChild<QObject *>("deletePlaylistDialog");
        QVERIFY(ask);
        QVERIFY(QMetaObject::invokeMethod(ask, "open"));
        QTRY_VERIFY(ask->property("opened").toBool());
        for (Qt::Key k : {Qt::Key_Right, Qt::Key_Left, Qt::Key_PageDown, Qt::Key_Down, Qt::Key_Up, Qt::Key_3}) {
            key(k);
            QVERIFY2(app->liveRow() == 1 && app->selectedPath() == lib("It Is Well"), qPrintable(QKeySequence(k).toString()));
        }
        key(Qt::Key_F2);
        QTRY_VERIFY(!app->slideLayer());
        QVERIFY(ask->property("opened").toBool());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!ask->property("visible").toBool());
        click(tile(1));
        focusSlides();
        key(Qt::Key_Right);
        QCOMPARE(app->liveRow(), 2);
    }

    // a click that ends the typing of a group's name does what it was made for
    void groupRowsKeepTheClick()
    {
        const QVariant was = js("Prefs.groups");
        js("Prefs.groups = [{uuid: '', name: 'One', color: '#ff0000', hotKey: ''}, {uuid: '', name: 'Two', color: '#00ff00', hotKey: ''}, {uuid: '', name: 'Three', color: '#0000ff', hotKey: ''}]");
        js("settingsWindow.tab = settingsWindow.tabs.findIndex(t => t.k === 'groups'); settingsWindow.show()");
        QTRY_VERIFY(titled("Settings"));
        QQuickWindow *w = titled("Settings");
        const auto shut = qScopeGuard([&] { QQmlProperty(js("Prefs").value<QObject *>(), "groups").write(was); w->close(); win->requestActivate(); });
        QVERIFY(QTest::qWaitForWindowExposed(w));
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);
        QTRY_VERIFY(labelled("One", w->contentItem()) && labelled("Three", w->contentItem()));
        QTest::qWait(100);
        QQuickItem *one = labelled("One", w->contentItem()), *three = labelled("Three", w->contentItem());
        clickOn(w, one);
        QTRY_VERIFY(one->hasActiveFocus());
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        for (const char *c = "Zed"; *c; ++c) QTest::keyClick(w, *c);
        clickOn(w, three);
        QTRY_VERIFY(three->hasActiveFocus());
        QCOMPARE(js("Prefs.groups.map(g => g.name).join()").toString(), QString("Zed,Two,Three"));
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        for (const char *c = "Last"; *c; ++c) QTest::keyClick(w, *c);
        QQuickItem *up = nullptr;                          // of the second row
        for (QQuickItem *i : labelled("Two", w->contentItem())->parentItem()->childItems()) if (i->property("text").toString() == "▲") up = i;
        clickOn(w, up);
        QTRY_COMPARE(js("Prefs.groups.map(g => g.name).join()").toString(), QString("Two,Zed,Last"));
    }

    // the playlist row shows the name an arrangement has now
    void renamedArrangementIsRenamedInThePlaylist()
    {
        const QString f = lib("Amazing Grace"), was = app->currentPlaylist(), list = app->createPlaylist("Arranged");
        const QString a = js("LibraryOps.newArrangement('" + f + "', 'Short', false)").toString();
        app->setCurrentPlaylist(list);
        app->addToPlaylist(f);
        app->setPlaylistItemArrangement(0, a);
        auto name = [&] { return app->playlistItems()[0].toMap()["arrangementName"].toString(); };
        QCOMPARE(name(), QString("Short"));
        js("LibraryOps.renameArrangement('" + f + "', '" + a + "', 'Evening')");
        QCOMPARE(name(), QString("Evening"));
        app->deletePlaylist(list);
        app->setCurrentPlaylist(was);
        js("LibraryOps.deleteArrangement('" + f + "', '" + a + "')");
    }

    // a prop is deleted from the editor as a prop, its neighbours keep their slides, and the keyboard works there
    void propsEditorKeepsEachPropsSlide()
    {
        const QString a = js("Props.add('One')").toString(), b = js("Props.add('Two')").toString();
        auto text = [&](const QString &id) { return pro::slideText(pro::slideOf(DocStore::instance()->get(js("Props.renderPath").toString())->cues(js("Props.indexOf('" + id + "')").toInt()))->base_slide()); };
        const QString own = text(b);
        QVERIFY(own != text(a));
        js("SlideOps.deleteSlide(Props.renderPath, Props.indexOf('" + a + "'))");     // whatever takes a slide out of the drawn document
        js("Props.rename('" + b + "', 'Two')");                                         // drawn again from the props
        QCOMPARE(text(b), own);
        QVERIFY(text(a) != own);

        js("Props.openEditor('" + a + "')");
        QTRY_VERIFY(titled("Props Editor — One"));
        QPointer<QQuickWindow> w = titled("Props Editor — One");
        const auto shut = qScopeGuard([&] { if (w && w->isVisible()) w->close(); });   // modal: it would stop the tests after this one
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);   // "active" would be true for the main window
        const int all = js("Props.allProps.length").toInt(), n = js("EditorOps.elements.length").toInt();
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        QTRY_COMPARE(js("EditorOps.selection.length").toInt(), n);
        QTest::keyClick(w, Qt::Key_D, Qt::ControlModifier);
        QTRY_COMPARE(js("EditorOps.elements.length").toInt(), 2 * n);
        const double y = js("EditorOps.elements[EditorOps.selection[0]].y").toDouble();
        QTest::keyClick(w, Qt::Key_Down, Qt::ShiftModifier);
        QTRY_COMPARE(js("EditorOps.elements[EditorOps.selection[0]].y").toDouble(), y + 10);
        QTest::keyClick(w, Qt::Key_Delete);
        QTRY_COMPARE(js("EditorOps.elements.length").toInt(), n);
        // a new name leaves what was drawn undoable
        QTRY_VERIFY(js("EditorOps.canUndo").toBool());
        js("Props.rename('" + a + "', 'Uno')");
        QTRY_VERIFY(titled("Props Editor — Uno"));
        QVERIFY(js("EditorOps.canUndo").toBool());
        QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(js("EditorOps.elements.length").toInt(), 2 * n);
        QCOMPARE(js("Props.allProps.find(p => p.uuid === '" + a + "').name").toString(), QString("Uno"));
        // Delete asks first
        clickOn(w, labelled("Delete", w->contentItem()));
        QObject *ask = w->findChild<QObject *>("propEditorDelete");
        QVERIFY(ask);
        QTRY_VERIFY(ask->property("opened").toBool());
        QVERIFY(ask->property("title").toString().contains("Uno"));
        QVERIFY(js("Props.indexOf('" + a + "')").toInt() >= 0);
        QVERIFY(QMetaObject::invokeMethod(ask, "accept"));
        QCOMPARE(js("Props.allProps.length").toInt(), all - 1);
        QCOMPARE(js("Props.indexOf('" + a + "')").toInt(), -1);
        QCOMPARE(text(b), own);
        w->close();
        js("Props.remove('" + b + "')");
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    // with an announcement selected, Next and Previous move the same layer
    void previousGoesBackInTheAnnouncement()
    {
        auto *s = Screens::instance();
        const QString song = lib("Holy Holy Holy"), ann = lib("Amazing Grace");
        const auto restore = qScopeGuard([&] { app->clearAll(); s->setDestination(ann, false); });
        s->setDestination(ann, true);
        app->trigger(song, 2, 2);
        app->setSelectedPath(ann);
        app->next();
        const int first = s->announcementSlide();
        app->next();
        QVERIFY(s->announcementSlide() != first);
        app->previous();
        QCOMPARE(s->announcementSlide(), first);
        QCOMPARE(app->livePath(), song);
        QCOMPARE(app->liveRow(), 2);
    }

    // a clicker goes through the verses, and never from the last one to a song
    void keysStepThroughTheVerses()
    {
        select("Amazing Grace");
        QVERIFY(js("Bibles.importFile('" FIXTURES "/bible/kjv-sample.json')").toBool());
        win->setProperty("mode", "bible");
        QTRY_VERIFY(item("biblePassage") && item("biblePassage")->isVisible());
        app->clearAll();
        QQuickItem *field = item("biblePassage"), *tile = nullptr;
        field->forceActiveFocus();
        QMetaObject::invokeMethod(field, "selectAll");
        for (const char c : QByteArray("Psalm 23:1-2")) QTest::keyClick(win, c);
        key(Qt::Key_Return);
        QTRY_VERIFY((QMetaObject::invokeMethod(item("bibleGrid"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, tile), Q_ARG(int, 0)), tile));
        QTest::qWait(50);
        const QString passage = field->property("text").toString();
        click(tile);
        QTRY_VERIFY(app->liveText().startsWith("1 The LORD"));
        key(Qt::Key_Space);
        QTRY_VERIFY(app->liveText().startsWith("2 He maketh"));
        QCOMPARE(field->property("text").toString(), passage);
        key(Qt::Key_Left);
        QTRY_VERIFY(app->liveText().startsWith("1 The LORD"));
        key(Qt::Key_PageDown);
        QTRY_VERIFY(app->liveText().startsWith("2 He maketh"));
        const QString selected = app->selectedPath();
        for (auto k : {Qt::Key_Right, Qt::Key_Down, Qt::Key_Return}) key(k);
        QVERIFY(app->liveText().startsWith("2 He maketh"));
        QCOMPARE(app->selectedPath(), selected);
        app->clearAll();
        win->setProperty("mode", "show");
    }

    // Next moves the view too, or the slide on air goes out of sight
    void theViewFollowsTheLiveSlide()
    {
        select("Amazing Grace");
        const int columns = js("grid.columns").toInt();
        js("grid.columns = 2");
        for (const QString &mode : {"grid", "table"}) {
            js(QString("grid.viewMode = '%1'").arg(mode));
            const char *name = mode == "grid" ? "slideGrid" : "slideTable";
            QTRY_VERIFY(item(name) && item(name)->isVisible());
            js("grid.showRow(0)");
            js("App.trigger(App.selectedPath, 0, 0)");
            const int last = item(name)->property("count").toInt() - 1;
            for (int i = 0; i < last; ++i) app->next();
            QTRY_COMPARE(app->liveRow(), last);
            auto shown = [&] {
                QQuickItem *row = nullptr;
                QMetaObject::invokeMethod(item(name), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, last));
                return row && row->mapToScene({0, row->height()}).y() <= item("slideFooter")->mapToScene({}).y() + 1;
            };
            QTRY_VERIFY2(shown(), qPrintable(mode));
        }
        js("grid.viewMode = 'grid'");
        js(QString("grid.columns = %1").arg(columns));
        app->clearAll();
    }

    // Next goes on to an item of a long playlist that is out of sight: the list shows it
    void thePlaylistFollowsTheLiveItem()
    {
        const QString pl = app->createPlaylist("Long");
        app->setCurrentPlaylist(pl);
        for (int i = 0; i < 40; ++i) app->addToPlaylist(lib("It Is Well"));
        QTRY_COMPARE(item("detailList")->property("count").toInt(), 40);
        QQuickItem *list = item("detailList");
        app->setSelectedItem(0);
        app->next();
        for (int guard = 0; app->liveItem() < 30 && guard < 400; ++guard) app->next();
        QCOMPARE(app->liveItem(), 30);
        QTRY_VERIFY(([&] {
            QQuickItem *row = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 30));
            const double y = row ? row->mapToItem(list, QPointF()).y() : -1;
            return y >= -1 && row && y + row->height() <= list->height() + 1;
        })());
        app->clearAll();
        app->deletePlaylist(pl);
    }

    // a date that is none does not take the other changes with it, nor does a click on another event
    void calendarKeepsWhatIsTyped()
    {
        auto *cal = CalendarSchedule::instance();
        const QString a = cal->add(), b = cal->add();
        const auto gone = qScopeGuard([&] { cal->remove(a); cal->remove(b); });
        const QDateTime day(QDate(2031, 2, 3), QTime(10, 30));
        cal->setInfo(a, "A", "", day);
        cal->setInfo(b, "B", "", day);
        auto get = [&](const QString &id, const char *k) { return js(QString("CalendarSchedule.events.find(e => e.uuid === '%1').%2").arg(id, k)); };
        js("CalendarSchedule.openWindow()");
        QTRY_VERIFY(titled("Calendar"));
        QQuickWindow *w = titled("Calendar");
        const auto shut = qScopeGuard([&] { w->close(); });
        w->setProperty("pick", a);
        QQuickItem *date = item("calendarDate", w->contentItem()), *name = item("calendarName", w->contentItem());
        QTRY_COMPARE(name->property("text").toString(), QString("A"));
        name->setProperty("text", "Renamed");
        date->setProperty("text", "2031-02-31 10:30");
        QVERIFY(QMetaObject::invokeMethod(w, "saveInfo"));
        QCOMPARE(get(a, "name").toString(), QString("Renamed"));
        QCOMPARE(get(a, "date").toDateTime(), day);
        QCOMPARE(date->property("text").toString(), QString("2031-02-03 10:30"));
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);
        name->forceActiveFocus();
        name->setProperty("text", "Typed");
        QTRY_VERIFY(labelled("B", w->contentItem()));
        clickOn(w, labelled("B", w->contentItem()));
        QTRY_COMPARE(name->property("text").toString(), QString("B"));
        QCOMPARE(get(a, "name").toString(), QString("Typed"));
        QCOMPARE(get(b, "name").toString(), QString("B"));
    }

    // a countdown that ran out starts again from its duration
    void startAfterTheEndStartsAgain()
    {
        const QString t = js("Timers.add('Again')").toString();
        const auto gone = qScopeGuard([&] { js("Timers.remove('" + t + "')"); });
        js("Timers.setType('" + t + "', 'countdown')");
        js("Timers.setDuration('" + t + "', '0:01')");
        js("Timers.start('" + t + "')");
        QTRY_VERIFY(!js("Timers.isRunning('" + t + "')").toBool());
        QCOMPARE(js("Timers.seconds('" + t + "')").toDouble(), 0.0);
        js("Timers.start('" + t + "')");
        QVERIFY(js("Timers.isRunning('" + t + "')").toBool());
        QVERIFY(js("Timers.seconds('" + t + "')").toDouble() > 0.5);
    }

    void dropDownsDoNotCutTheText()
    {
        QQmlComponent c(qmlEngine(win));
        c.setData("import OpenPresenter\nComboBox { model: ['Stage gpqy'] }", {});
        QScopedPointer<QObject> box(c.create());
        QVERIFY2(box, qPrintable(c.errorString()));
        const QObject *t = box->property("contentItem").value<QObject *>();
        QVERIFY(t);
        box->setProperty("height", 24);
        QVERIFY(t->property("height").toDouble() - t->property("topPadding").toDouble() - t->property("bottomPadding").toDouble() >= t->property("contentHeight").toDouble());
    }

    // the stage names the item that is on, not the one the operator clicked to look ahead
    void stageNamesTheLiveItem()
    {
        auto *st = StageLayouts::instance();
        const QString l = st->addLayout("blank", "Items"), was = app->currentPlaylist();
        QStringList made;
        const auto restore = qScopeGuard([&] { app->clearAll(); for (const QString &p : made) app->deletePlaylist(p); app->setCurrentPlaylist(was); st->removeLayout(l); });
        st->addObject(l, "playlistItem");
        st->addObject(l, "nextPlaylistItem");
        auto names = [&] {
            rv::data::Slide s = st->layout(l)->slide();
            StageLayouts::resolve(&s);
            QStringList out;
            for (const auto &e : s.elements()) out << rtf::toPlainText(QByteArray::fromStdString(e.element().text().rtf_data()));
            return out.join(" > ");
        };
        for (const char *n : {"Sunday", "Evening"}) made << app->createPlaylist(n);
        app->setCurrentPlaylist(made[0]);
        for (const char *n : {"Amazing Grace", "Holy Holy Holy", "It Is Well"}) app->addToPlaylist(lib(n));
        app->addMediaToPlaylist({tmp->filePath("root/Media/red.png")});
        for (int i = 0; i < 3; ++i) app->renamePlaylistItem(i, QString("item %1").arg(i));
        app->addToPlaylist(lib("Plain Song"), -1, made[1]);
        app->setSelectedItem(0);
        app->startSelected();
        QCOMPARE(names(), QString("item 0 > item 1"));
        app->setSelectedItem(1);                             // a click ahead
        QCOMPARE(names(), QString("item 0 > item 1"));
        app->setCurrentPlaylist(made[1]);                    // another playlist in the sidebar
        app->setSelectedItem(0);
        QCOMPARE(names(), QString("item 0 > item 1"));
        app->setCurrentPlaylist(made[0]);
        app->movePlaylistItem(0, 1);
        QCOMPARE(names(), QString("item 0 > item 2"));
        app->setSelectedItem(2);
        app->next();                                         // now the next song has started
        QCOMPARE(names(), QString("item 2 > red"));
        app->triggerItem(3);
        QCOMPARE(names(), QString("red > "));
        app->trigger(lib("Plain Song"), 0);                  // from the library: in no item of this playlist
        QCOMPARE(names(), QString(" > "));
    }

    // U2: the Text and Shape tabs of the Edit inspector work on stage objects
    void stageEditorInspector()
    {
        js("Screens.openWindow('stageEditor')");
        QTRY_VERIFY(titled("Stage Editor"));
        QQuickWindow *w = titled("Stage Editor");
        w->resize(1240, 1000);   // all the fields used here in view
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QString l = js("StageLayouts.addLayout('blank', 'Look')").toString();
        js("StageLayouts.addObject('" + l + "', 'clock')");
        QVERIFY(QQmlProperty::write(w, "sel", l));   // as a click does: no longer bound to the first layout
        QTRY_VERIFY(item("stageInspector", w->contentItem()) && item("stageInspector", w->contentItem())->isVisible());
        QQuickItem *insp = item("stageInspector", w->contentItem());
        auto prop = [&](const QString &k) { return js("StageLayouts.elementProps('" + l + "', 0)['" + k + "']"); };
        QVERIFY(!prop("bold").toBool());
        clickOn(w, labelled("B", insp));
        QTRY_VERIFY(prop("bold").toBool());
        clickOn(w, labelled("Bottom", insp));
        QTRY_COMPARE(prop("valign").toInt(), 2);
        shot(w, "stage-text");
        clickOn(w, item("inspectorTab1", insp));
        QTRY_COMPARE(insp->property("shownTab").toInt(), 1);
        shot(w, "stage-shape");
        clickOn(w, item("stageUndo", w->contentItem()));
        QTRY_COMPARE(prop("valign").toInt(), 1);
        QVERIFY(prop("bold").toBool());
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w));
        QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(!prop("bold").toBool());
        QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(prop("bold").toBool());
        // with another layout in view, the one that is changed comes into view
        QVERIFY(QQmlProperty::write(w, "sel", js("StageLayouts.layouts[0].uuid")));
        QVERIFY(w->property("sel").toString() != l);
        QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(!prop("bold").toBool());
        QCOMPARE(w->property("sel").toString(), l);
        QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(prop("bold").toBool());
        QCOMPARE(w->property("sel").toString(), l);
        // a slide picture has no text to style
        js("StageLayouts.addObject('" + l + "', 'currentSlide')");
        w->setProperty("elIdx", 1);
        QTRY_VERIFY(!item("inspectorTab0", insp)->isVisible());
        QCOMPARE(insp->property("shownTab").toInt(), 1);
        js("StageLayouts.removeLayout('" + l + "')");
        w->close();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    void toolTipsArePlainText() { QCOMPARE(js("toolbar.ToolTip.toolTip.contentItem.textFormat"), QVariant(int(Qt::PlainText))); }

    void sidebarFoldsIntoADropDown()
    {
        js("library.outlineCollapsed = true");
        QTRY_VERIFY(item("outlineNavigator")->isVisible());
        QVERIFY(item("outlineNavigator")->property("count").toInt() >= app->libraries().size());
        shot(win, "folded");
        js("library.outlineCollapsed = false");
        QTRY_VERIFY(!item("outlineNavigator")->isVisible());
    }

    // U3: Reflow shows one block per slide, edited with the keyboard
    void reflowBlocks()
    {
        const QString f = lib("Holy Holy Holy");
        key(Qt::Key_Escape);   // a popover left open by the test before
        select("Holy Holy Holy");
        const auto *doc = DocStore::instance()->get(f);
        const std::string before = [&] { std::string s; for (const auto &c : doc->cues()) s += c.SerializeAsString(); return s; }();
        win->setProperty("mode", "reflow");
        QQuickItem *list = item("reflowList"), *thumbs = item("reflowThumbs");
        QVERIFY(list && thumbs);
        const int n = pro::slidesInOrder(*doc, "-").size();
        QTRY_COMPARE(list->property("count").toInt(), n);
        auto part = [&](int row, const char *name) {
            QQuickItem *b = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, b), Q_ARG(int, row));
            return b ? item(name, b) : nullptr;
        };
        auto text = [&](int row) { auto *t = part(row, "reflowText"); return t ? t->property("text").toString() : QString("no block"); };
        QTRY_VERIFY(part(1, "reflowText"));
        const QString first = text(0), second = text(1);
        QVERIFY(first.size() > 2 && !first.contains('['));
        QCOMPARE(part(1, "reflowNumber")->property("text").toString(), QString("2"));
        QCOMPARE(part(0, "reflowGroup")->property("text").toString(), pro::slidesInOrder(*doc, "-")[0].groupName);
        shot(win, "reflow");

        // one click is enough in any block
        for (const int row : {1, 0}) {
            click(part(row, "reflowText"));
            QTRY_VERIFY(part(row, "reflowText")->hasActiveFocus());
            QTest::qWait(50);
            QVERIFY(part(row, "reflowText")->hasActiveFocus());
        }
        // split at the cursor, then join again
        click(part(0, "reflowText"));
        QTRY_VERIFY(part(0, "reflowText")->hasActiveFocus());
        key(Qt::Key_Home, Qt::ControlModifier);
        key(Qt::Key_Right); key(Qt::Key_Right);
        key(Qt::Key_Return, Qt::AltModifier);
        QTRY_COMPARE(list->property("count").toInt(), n + 1);
        QCOMPARE(thumbs->property("count").toInt(), n + 1);
        QCOMPARE(text(0), first.left(2));
        QCOMPARE(text(1), first.mid(2));
        QTRY_VERIFY(part(1, "reflowText")->hasActiveFocus());
        QCOMPARE(part(1, "reflowText")->property("cursorPosition").toInt(), 0);
        key(Qt::Key_Backspace);
        QTRY_COMPARE(list->property("count").toInt(), n);
        QCOMPARE(text(0), first.left(2) + "\n" + first.mid(2));
        QTRY_VERIFY(part(0, "reflowText")->hasActiveFocus());
        QCOMPARE(part(0, "reflowText")->property("cursorPosition").toInt(), 3);
        key(Qt::Key_Z, Qt::ControlModifier);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(text(0), first);
        key(Qt::Key_Y, Qt::ControlModifier);
        QTRY_COMPARE(list->property("count").toInt(), n + 1);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(list->property("count").toInt(), n);

        // the button does the same
        key(Qt::Key_Home, Qt::ControlModifier);
        key(Qt::Key_Right);
        click(item("reflowSplit"));
        QTRY_COMPARE(text(0), first.left(1));
        click(item("reflowUndo"));
        QTRY_COMPARE(text(0), first);
        QTRY_VERIFY(part(0, "reflowText")->hasActiveFocus());
        QCOMPARE(part(0, "reflowText")->property("cursorPosition").toInt(), 1);

        // Down and Up cross between blocks; a blank line stays in its slide
        key(Qt::Key_End, Qt::ControlModifier);
        key(Qt::Key_Down);
        QTRY_VERIFY(part(1, "reflowText")->hasActiveFocus());
        key(Qt::Key_Home, Qt::ControlModifier);
        key(Qt::Key_Up);
        QTRY_VERIFY(part(0, "reflowText")->hasActiveFocus());
        key(Qt::Key_End, Qt::ControlModifier);
        key(Qt::Key_Return); key(Qt::Key_Return);
        for (char c : QByteArray("[x] ---")) QTest::keyClick(win, c);
        QCOMPARE(text(0), first + "\n\n[x] ---");
        QCOMPARE(text(1), second);
        QCOMPARE(list->property("count").toInt(), n);
        QTRY_VERIFY(([&] { rv::data::Presentation p; return pro::loadPresentation(f, p) && pro::slideText(pro::slideOf(p.cues(pro::slidesInOrder(p, "-")[0].cueIndex))->base_slide()).contains("\n\n[x] ---"); }()));
        for (int i = 0; i < 20 && text(0) != first; ++i) key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(text(0), first);

        // the arrow opens the menu of that slide
        const std::string id = doc->cues(pro::slidesInOrder(*doc, "-")[1].cueIndex).uuid().string();
        const char *pick = R"((function(path) {
            const find = (o) => { for (const r of o.resources || []) if (r.objectName === "reflowMenu") return r
                                  for (const c of o.children || []) { const m = find(c); if (m) return m } return null }
            const menu = find(win.contentItem)
            if (!menu || !menu.opened) return "closed"
            const items = (m) => { const l = []; for (let i = 0; i < m.count; ++i) l.push(m.itemAt(i)); return l }
            let m = menu, it = null
            for (const name of path) { it = items(m).find(x => name === "*" || x.text === name); if (!it) return "no " + name; m = it.subMenu }
            if (it) { it.triggered(); menu.close() }
            return items(menu).map(x => x.text).join() })([%1]))";
        auto cueOf = [&]() -> const rv::data::Cue & { for (const auto &c : doc->cues()) if (c.uuid().string() == id) return c; return rv::data::Cue::default_instance(); };
        auto groupOf = [&] { for (const auto &g : doc->cue_groups()) for (const auto &c : g.cue_identifiers()) if (c.string() == id) return QString::fromStdString(g.group().name()); return QString(); };
        const QString own = groupOf(), all = "Group,Label,Theme,Transition…";
        QString other;
        for (const auto &g : doc->cue_groups()) if (other = QString::fromStdString(g.group().name()); !other.isEmpty() && other != own) break;
        QVERIFY(other != own);
        const QString theme = js("Themes.add('Reflow theme')").toString();
        QVERIFY(!theme.isEmpty());
        const QString label = "Reflow label";
        const QVariantList labels = Prefs::instance()->labels();
        Prefs::instance()->setLabels(labels + QVariantList{QVariantMap{{"name", label}, {"color", QColor("#12A4B6")}}});
        const std::string cueBefore = cueOf().SerializeAsString();
        auto choose = [&](const QString &path) {   // the chosen slide keeps the cursor, and Ctrl+Z takes the change back
            const int row = [&] { const auto o = pro::slidesInOrder(*doc, "-"); for (int i = 0; i < o.size(); ++i) if (doc->cues(o[i].cueIndex).uuid().string() == id) return i; return -1; }();
            click(part(row, "reflowMenuButton"));
            QTRY_COMPARE(js(QString(pick).arg("")).toString(), all);
            if (path.contains("Group")) shot(win, "reflow-menu");
            QCOMPARE(js(QString(pick).arg(path)).toString(), all);
            QTRY_VERIFY(([&] { auto *t = part(list->property("currentIndex").toInt(), "reflowText"); return t && t->hasActiveFocus(); }()));
            QCOMPARE(doc->cues(pro::slidesInOrder(*doc, "-")[list->property("currentIndex").toInt()].cueIndex).uuid().string(), id);
        };
        choose("'Group','" + other + "'");
        QCOMPARE(groupOf(), other);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(groupOf(), own);
        choose("'Label','" + label + "'");
        QCOMPARE(pro::slidesInOrder(*doc, "-")[1].label, label);
        QCOMPARE(part(1, "reflowText")->parentItem()->property("label").toString(), label);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(cueOf().SerializeAsString() == cueBefore);
        choose("'Theme','Reflow theme','*'");
        QVERIFY(cueOf().SerializeAsString() != cueBefore);
        QCOMPARE(text(1), second);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(cueOf().SerializeAsString() == cueBefore);
        QCOMPARE(QFileInfo(theme).fileName(), QString("Theme"));
        QVERIFY(QDir(QFileInfo(theme).path()).removeRecursively());
        js("Themes.refresh()");
        Prefs::instance()->setLabels(labels);
        std::string after;
        for (const auto &c : doc->cues()) after += c.SerializeAsString();
        QVERIFY(after == before);
    }

    // a long presentation: only the blocks on screen exist, and typing stays quick
    void reflowIsLazy()
    {
        QString all;
        for (int i = 0; i < 600; ++i) all += QString("Line %1\nmore words\n\n").arg(i);
        const QString f = js("LibraryOps.importText('Long', " + QString::fromUtf8(QJsonDocument(QJsonArray{all}).toJson(QJsonDocument::Compact)) + "[0])").toString();
        QVERIFY(!f.isEmpty());
        app->setSelectedPath(f);
        win->setProperty("mode", "reflow");
        QQuickItem *list = item("reflowList");
        QTRY_COMPARE(list->property("count").toInt(), 600);
        auto alive = [&] { int n = 0; for (auto *c : list->property("contentItem").value<QQuickItem *>()->childItems()) n += item("reflowText", c) != nullptr; return n; };
        QTRY_VERIFY(alive() > 3);
        QVERIFY2(alive() < 60, qPrintable(QString::number(alive())));
        QTest::qWait(100);
        click(item("reflowText", list));
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 20; ++i) QTest::keyClick(win, 'a');
        qInfo() << "ms per key:" << t.elapsed() / 20.0;
        QVERIFY(t.elapsed() < 4000);
        app->setSelectedPath(lib("Amazing Grace"));
        QVERIFY(QFile::remove(f));
        app->refreshLibrary();
    }

    void showControlsDropOnSlides()
    {
        const QString f = lib("Amazing Grace");
        useMaster(f);
        select("Amazing Grace");
        for (int i = 0; i < DocStore::instance()->get(f)->cues_size(); ++i) Actions::instance()->setSlideActions(f, i, {});   // left by earlier tests
        js("EditorOps.path = ''; EditorOps.path = App.selectedPath");
        const QString macro = js("Macros.add('Lights & Fog')").toString();
        js("Props.add('Bug'); Timers.add('Sermon Time'); Messages.add('Nursery Call')");
        const QString layout = js("StageLayouts.layouts[0].name").toString();
        for (const char *t : {"stage", "timers", "messages", "props", "macros"}) { js(QString("Actions.showTab('%1')").arg(t)); QTest::qWait(30); }
        int ran = 0;
        const auto watch = connect(Macros::instance(), &Macros::triggered, this, [&] { ++ran; });
        const QList<QStringList> all = {{"macro", "Lights & Fog", "Macro: Lights & Fog"}, {"prop", "Bug", "Prop: Bug"}, {"timer", "Sermon Time", "Timer: Start Sermon Time"},
                                        {"message", "Nursery Call", "Message: Nursery Call"}, {"stageLayout", layout, "Stage Layout: Current/Next"}};
        for (const char *mode : {"grid", "easy", "table"}) {
            js(QString("grid.viewMode = '%1'").arg(mode));
            js("grid.select([], -1)");
            const int cue = cueOf(f, 1);
            for (const auto &a : all) {
                QString p;
                QTRY_VERIFY2(!(p = payload(a[0], a[1])).isEmpty(), qPrintable(a[0]));
                QMimeData m;
                m.setData("application/x-openpresenter-target", p.toUtf8());
                if (qstrcmp(mode, "table")) drop(tile(1), &m);
                else { QTRY_VERIFY(item("slideTable") && item("tableRow", item("slideTable"))); QQuickItem *t = nullptr; QMetaObject::invokeMethod(item("slideTable"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, t), Q_ARG(int, 1)); drop(t, &m); }
                QCOMPARE(described(f, cue), QStringList{a[2]});
                const QVariantMap made = Actions::instance()->slideActions(f, cue)[0].toMap();
                if (a[0] == "stageLayout") QCOMPARE(made["assignments"].toList()[0].toMap()["layout"].toMap()["targetName"].toString(), layout);
                else QVERIFY(!made["target"].toString().isEmpty());
                QVERIFY(!win->findChild<QQuickWindow *>("slideActions")->isVisible());
                js("EditorOps.undo()");   // one step
                QCOMPARE(described(f, cue), QStringList());
            }
        }
        js("grid.viewMode = 'grid'");
        // on a selected slide it is for all of them, elsewhere for that one
        QMimeData m;
        m.setData("application/x-openpresenter-target", payload("macro", "Lights & Fog").toUtf8());
        QVERIFY(tile(3));
        js("grid.select([0, 2], 0)");
        drop(tile(2), &m);
        QCOMPARE(described(f, cueOf(f, 0)).size(), 1);
        QCOMPARE(described(f, cueOf(f, 1)).size(), 0);
        QCOMPARE(described(f, cueOf(f, 2)).size(), 1);
        QVERIFY(Actions::instance()->slideActions(f, cueOf(f, 0))[0].toMap()["uuid"] != Actions::instance()->slideActions(f, cueOf(f, 2))[0].toMap()["uuid"]);
        js("EditorOps.undo()");
        QCOMPARE(described(f, cueOf(f, 0)).size() + described(f, cueOf(f, 2)).size(), 0);
        // the empty area takes media only
        QMimeData again;
        again.setData("application/x-openpresenter-target", payload("macro", "Lights & Fog").toUtf8());
        const int cues = DocStore::instance()->get(f)->cues_size();
        drop(item("slideDrops")->mapToScene(QPointF(item("slideDrops")->width() / 2, item("slideDrops")->height() - 4)), &again);
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), cues);
        QCOMPARE(ran, 0);

        // the gesture starts a drag in any direction, a plain click still triggers. Where it ends is up to the platform: offscreen
        // refuses every drag, and Wayland one without a real press, so the drops above are sent to the window.
        js("Actions.showTab('macros')");
        std::function<QQuickItem *(QQuickItem *)> source = [&](QQuickItem *i) -> QQuickItem * {
            if (i->isVisible() && i->property("payload").toString().contains(macro)) return i;
            for (auto *c : i->childItems()) if (auto *r = source(c)) return r;
            return nullptr;
        };
        QQuickItem *from = nullptr;
        QTRY_VERIFY((from = source(item("showControls"))));
        QTest::qWait(50);
        click(from->parentItem());
        QCOMPARE(ran, 1);
        if (QGuiApplication::platformName() == "offscreen") {
            const QPoint a = from->parentItem()->mapToScene(QPointF(40, 40)).toPoint();
            for (const QPoint d : {QPoint(-4, 0), QPoint(-1, -4), QPoint(-1, 4)}) {
                bool dragged = false;
                QTest::mousePress(win, Qt::LeftButton, {}, a);
                for (int i = 1; i <= 10; ++i) { QTest::mouseMove(win, a + d * i); dragged |= from->property("dragging").toBool(); }
                QTest::mouseRelease(win, Qt::LeftButton, {}, a + d * 10);
                QVERIFY(dragged);
            }
            QCOMPARE(ran, 1);
        }
        QTRY_VERIFY((from = source(item("showControls"))));
        click(from->parentItem());
        QCOMPARE(ran, 2);
        disconnect(watch);
        js("Macros.remove('" + macro + "'); Props.allProps.filter(p => p.name === 'Bug').forEach(p => Props.remove(p.uuid)); Timers.remove(Timers.uuidByName('Sermon Time')); Messages.list.filter(m => m.title === 'Nursery Call').forEach(m => Messages.remove(m.uuid))");
    }

    void mediaDropsMakeSlides()
    {
        auto *bin = MediaPlaylists::instance();
        const QString f = lib("Amazing Grace");
        useMaster(f);
        select("Amazing Grace");
        for (int i = 0; i < DocStore::instance()->get(f)->cues_size(); ++i) Actions::instance()->setSlideActions(f, i, {});   // left by earlier tests
        js("EditorOps.path = ''; EditorOps.path = App.selectedPath");
        bin->setCurrent(bin->createPlaylist("Slides"));
        bin->addFiles({QUrl::fromLocalFile(tmp->filePath("root/Media/red.png"))});
        QTRY_COMPARE(bin->items().size(), 1);
        const auto *doc = DocStore::instance()->get(f);
        const int n = doc->cues_size();
        const QByteArray before = QByteArray::fromStdString(doc->SerializeAsString());
        auto order = [&] { QStringList out; const auto *p = DocStore::instance()->get(f); for (const auto &r : pro::slidesInOrder(*p, "-")) out << pro::uuid(p->cues(r.cueIndex).uuid()); return out; };
        const QStringList slides = order();
        auto isMedia = [&](int row, const QString &name, bool foreground) {
            const int cue = cueOf(f, row);
            const QVariantMap m = bin->slideMedia(f, cue);
            return m["name"] == name && m["foreground"].toBool() == foreground && pro::slideOf(DocStore::instance()->get(f)->cues(cue)) != nullptr;
        };
        QMimeData cue;
        cue.setData("application/x-openpresenter-media", "0");
        // over the gap a line shows where it goes
        const QPoint gap = edge(tile(1), -1).toPoint();
        QDragEnterEvent enter(gap, Qt::CopyAction, &cue, Qt::LeftButton, {});
        QCoreApplication::sendEvent(win, &enter);
        QTRY_VERIFY(item("dropMark") && js("grid.section()").isValid());
        QQuickItem *mark = item("dropMark", item("slideDrops"));
        QVERIFY(mark && mark->isVisible());
        QCOMPARE(mark->width(), 4.0);
        shot(win, "dropline");
        QDragLeaveEvent leave;
        QCoreApplication::sendEvent(win, &leave);
        QVERIFY(!mark->isVisible());
        // before a slide
        drop(edge(tile(1), -1), &cue);
        QCOMPARE(order().size(), n + 1);
        QVERIFY(isMedia(1, "red", true));
        QCOMPARE(order()[0], slides[0]);
        QCOMPARE(order()[2], slides[1]);
        QCOMPARE(rows(), QVariantList{QVariant(1)});
        shot(win, "mediaslide");
        js("EditorOps.undo()");
        QCOMPARE(order(), slides);
        QVERIFY(QByteArray::fromStdString(DocStore::instance()->get(f)->SerializeAsString()) == before);
        // after the last slide of a group, in that group
        drop(edge(tile(0), 1), &cue);
        QVERIFY(isMedia(1, "red", true));
        click(tile(1));
        QVERIFY(app->mediaSource().endsWith("red.png"));
        js("EditorOps.undo()");
        // the empty area: at the end
        QQuickItem *area = item("slideDrops");
        drop(area->mapToScene(QPointF(area->width() / 2, area->height() - 4)), &cue);
        QCOMPARE(order().size(), n + 1);
        QVERIFY(isMedia(n, "red", true));
        js("EditorOps.undo()");
        // files are imported first; several make several slides, wherever they are dropped
        QImage pic(32, 18, QImage::Format_RGB32);
        pic.fill(Qt::green);
        QDir().mkpath(tmp->filePath("outside"));
        const QString g1 = tmp->filePath("outside/green 1.png"), g2 = tmp->filePath("outside/green 2.png"), txt = tmp->filePath("outside/notes.txt");
        QVERIFY(pic.save(g1));
        pic.fill(Qt::yellow);
        QVERIFY(pic.save(g2));
        QFile t(txt);
        QVERIFY(t.open(QIODevice::WriteOnly) && t.write("x") == 1);
        t.close();
        QMimeData files;
        files.setUrls({QUrl::fromLocalFile(g1), QUrl::fromLocalFile(txt), QUrl::fromLocalFile(g2)});
        drop(edge(tile(2), -1), &files);
        QTRY_COMPARE(order().size(), n + 2);
        QVERIFY(isMedia(2, "green 1", true) && isMedia(3, "green 2", true));
        QCOMPARE(order()[4], slides[2]);
        QCOMPARE(bin->slideMedia(f, cueOf(f, 2))["file"].toString(), tmp->filePath("root/Media/green 1.png"));
        QCOMPARE(rows(), QVariantList({2, 3}));
        js("EditorOps.undo()");
        QCOMPARE(order(), slides);
        // one file on a slide: its background
        QMimeData one;
        one.setUrls({QUrl::fromLocalFile(g1)});
        drop(tile(1), &one);
        QTRY_VERIFY(isMedia(1, "green 1", false));
        QCOMPARE(order(), slides);
        js("EditorOps.undo()");
        QVERIFY(bin->slideMedia(f, cueOf(f, 1)).isEmpty());
        // nothing else gets in
        for (const QUrl &u : {QUrl("https://example.com/a.png"), QUrl::fromLocalFile(txt), QUrl::fromLocalFile(tmp->filePath("outside")), QUrl::fromLocalFile(tmp->filePath("none.png"))}) {
            QMimeData bad;
            bad.setUrls({u});
            drop(edge(tile(1), -1), &bad);
            drop(tile(1), &bad);
        }
        QTest::qWait(100);
        QCOMPARE(bin->importing(), 0);
        QVERIFY(QByteArray::fromStdString(DocStore::instance()->get(f)->SerializeAsString()) == before);

        // table view: between two rows
        js("grid.viewMode = 'table'");
        auto row = [&](int i) { QQuickItem *r = nullptr; QMetaObject::invokeMethod(item("slideTable"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i)); return r; };
        QTRY_VERIFY(item("slideTable") && row(1));
        drop(row(1)->mapToScene(QPointF(200, 4)), &cue);
        QVERIFY(isMedia(1, "red", true));
        js("EditorOps.undo(); grid.viewMode = 'grid'");

        // in a playlist, with a group that repeats: the new slide belongs to the group, so it comes twice
        const QString pl = app->createPlaylist("Drops"), g0 = pro::uuid(DocStore::instance()->get(f)->cue_groups(0).group().uuid());
        const int half = DocStore::instance()->get(f)->cue_groups(0).cue_identifiers_size();
        const QString arr = js("LibraryOps.newArrangement('" + f + "', 'Double', false)").toString();
        js(QString("LibraryOps.setArrangementGroups('%1','%2',['%3','%3'])").arg(f, arr, g0));
        useMaster(f);
        app->setCurrentPlaylist(pl);
        app->addToPlaylist(lib("It Is Well"));
        app->addToPlaylist(f);
        app->setPlaylistItemArrangement(1, arr);
        app->setSelectedItem(1);
        QTRY_VERIFY(item("playlistFeed") && item("playlistFeed")->isVisible());
        QTRY_COMPARE(item("slideGrid") ? item("slideGrid")->property("count").toInt() : 0, 2 * half);
        QTRY_VERIFY(tile(0));
        QTest::qWait(100);
        drop(edge(tile(0), 1), &cue);
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), 2 * half + 2);
        const auto refs = pro::slidesInOrder(*DocStore::instance()->get(f), arr);
        QCOMPARE(refs[1].cueIndex, refs[half + 2].cueIndex);
        QCOMPARE(refs[1].cueIndex, n);   // added at the end of the file: the index of a slide on air does not move
        // the space under the last item belongs to it
        QTRY_VERIFY(item("slideDrops") && item("slideDrops")->property("lastInFeed").toBool());
        QQuickItem *feed = item("playlistFeed");
        drop(feed->mapToScene(QPointF(feed->width() / 2, feed->height() - 6)), &cue);
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), 2 * half + 4);
        js("EditorOps.undo(); EditorOps.undo()");
        QTRY_COMPARE(item("slideGrid")->property("count").toInt(), 2 * half);
        app->setCurrentPlaylist({});
        js("LibraryOps.deleteArrangement('" + f + "', '" + arr + "')");
        useMaster(f);
        app->clearAll();
    }

    void slideMenuActions()
    {
        const QString f = lib("Holy Holy Holy");
        useMaster(f);
        select("Holy Holy Holy");
        for (int i = 0; i < DocStore::instance()->get(f)->cues_size(); ++i) Actions::instance()->setSlideActions(f, i, {});   // left by earlier tests
        js("EditorOps.path = ''; EditorOps.path = App.selectedPath");
        const QString macro = js("Macros.add('Lights & Fog')").toString();
        js("Timers.add('Sermon Time')");
        const int a = cueOf(f, 0), b = cueOf(f, 1), c = cueOf(f, 2);
        auto *w = win->findChild<QQuickWindow *>("slideActions");
        w->close();
        QVERIFY(tile(2));
        js("grid.select([0, 1], 0)");
        QVERIFY(slideMenu(a, {"Add Action", "Control", "Macro", "Lights && Fog"}));
        QCOMPARE(described(f, a), QStringList{"Macro: Lights & Fog"});
        QCOMPARE(described(f, b), QStringList{"Macro: Lights & Fog"});
        QCOMPARE(described(f, c), QStringList());
        QVERIFY(!w->isVisible());
        js("EditorOps.undo()");
        QCOMPARE(described(f, a) + described(f, b), QStringList());
        js("EditorOps.redo()");
        QVERIFY(slideMenu(a, {"Add Action", "Control", "Timer", "Sermon Time"}));
        QVERIFY(slideMenu(a, {"Add Action", "Layers", "Clear", "Audio"}));
        QVERIFY(slideMenu(a, {"Add Action", "Screens", "Audience Look", js("Screens.looks[0].name").toString()}));
        QVERIFY(slideMenu(a, {"Add Action", "Screens", "Stage Layout", js("StageLayouts.layouts[1].name").toString()}));
        QCOMPARE(described(f, b).size(), 5);
        QCOMPARE(Actions::instance()->slideActions(f, b)[4].toMap()["assignments"].toList()[0].toMap()["layout"].toMap()["targetName"].toString(), js("StageLayouts.layouts[1].name").toString());
        // a slide outside the selection is on its own
        QVERIFY(slideMenu(c, {"Add Action", "Layers", "Clear", "Slide"}));
        QCOMPARE(described(f, c), QStringList{"Clear: Slide"});
        QCOMPARE(described(f, b).size(), 5);
        // remove one, then all; each is one step
        js("grid.select([0, 1], 0)");
        QCOMPARE(js(QString(R"((() => { const o = grid.resources.find(o => o.hasOwnProperty('cue') && o.popup); o.cue = %1
            for (let i = 0; i < o.count; ++i) { const m = o.itemAt(i); if (m && m.text === 'Remove Action') return Array.from({ length: m.subMenu.count }, (_, k) => m.subMenu.itemAt(k).text) } })())").arg(a)).toStringList(),
                 QStringList({"Macro: Lights && Fog", "Timer: Start Sermon Time", "Clear: Audio", described(f, a)[3], described(f, a)[4], "Remove All"}));
        QVERIFY(slideMenu(a, {"Remove Action", "Timer: Start Sermon Time"}));
        QCOMPARE(described(f, a).size(), 4);
        QCOMPARE(described(f, a), described(f, b));
        QVERIFY(!described(f, a).contains("Timer: Start Sermon Time"));
        // Edit Action: the editor opens on it, and the edit is for the selection
        QVERIFY(slideMenu(a, {"Edit Action", "Clear: Audio"}));
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *editor = nullptr;
        for (QObject *o : w->findChildren<QObject *>()) if (o->property("act").isValid() && o->metaObject()->indexOfMethod("edited(QVariant)") >= 0) editor = o;
        QVERIFY(editor);
        QCOMPARE(editor->property("current").toInt(), 1);
        QMetaObject::invokeMethod(editor, "set", Q_ARG(QVariant, "layer"), Q_ARG(QVariant, 7));
        QCOMPARE(described(f, a)[1], QString("Clear: Messages"));
        QCOMPARE(described(f, b)[1], QString("Clear: Messages"));
        js("EditorOps.undo()");
        QCOMPARE(described(f, a)[1], QString("Clear: Audio"));
        QCOMPARE(described(f, b)[1], QString("Clear: Audio"));
        w->close();
        // a type without a list of targets: its form
        js("grid.select([0, 1], 0)");
        QVERIFY(slideMenu(a, {"Add Action", "Media", "Audio…"}));
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QCOMPARE(described(f, b).size(), 5);
        QCOMPARE(editor->property("current").toInt(), 4);
        w->close();
        js("grid.select([0, 1], 0)");
        QVERIFY(slideMenu(a, {"Remove Action", "Remove All"}));
        QCOMPARE(described(f, a) + described(f, b), QStringList());
        QCOMPARE(described(f, c).size(), 1);
        js("EditorOps.undo()");
        QCOMPARE(described(f, b).size(), 5);
        js("EditorOps.redo()");
        QVERIFY(slideMenu(c, {"Remove Action", "Remove All"}));
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));

        // with the keyboard, as shown: the levels are built on the way
        clickWith(tile(0), {}, Qt::RightButton);
        QObject *menu = nullptr;
        QTRY_VERIFY((menu = js("grid.resources.find(o => o.hasOwnProperty('cue') && o.popup && o.opened) || null").value<QObject *>()));
        auto type = [&](const QString &text) {   // down to the item with this text, then into it
            for (int i = 0; i < 60; ++i) {
                auto *it = menu->property("currentIndex").toInt() < 0 ? nullptr : [&] { QQuickItem *r = nullptr; QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, menu->property("currentIndex").toInt())); return r; }();
                if (it && it->property("text").toString() == text) {
                    menu = it->property("subMenu").value<QObject *>();
                    key(Qt::Key_Return);
                    return menu ? QTest::qWaitFor([&] { return menu->property("opened").toBool(); }, 2000) : true;
                }
                key(Qt::Key_Down);
            }
            return false;
        };
        QVERIFY(type("Add Action") && type("Control") && type("Macro"));
        shot(win, "addaction");
        QTRY_COMPARE(menu->property("currentIndex").toInt(), 0);
        while (js("Macros.allMacros.length").toInt() > 1 && menu->property("currentIndex").toInt() < js("Macros.allMacros.findIndex(m => m.uuid === '" + macro + "')").toInt()) key(Qt::Key_Down);
        key(Qt::Key_Return);
        QTRY_COMPARE(described(f, a), QStringList{"Macro: Lights & Fog"});
        js("EditorOps.undo()");
        js("Macros.remove('" + macro + "'); Timers.remove(Timers.uuidByName('Sermon Time'))");
    }

    void macroIconsShowTheMacro()
    {
        const QString f = lib("Amazing Grace");
        useMaster(f);
        select("Amazing Grace");
        const QString one = js("Macros.add('One')").toString(), two = js("Macros.add('Two')").toString();
        js("Macros.setColor('" + one + "', '#ff0000'); Macros.setColor('" + two + "', '#ffff00'); Macros.setIcon('" + two + "', Macros.iconNames.indexOf('LetterB'))");
        const int cue = cueOf(f, 0);
        auto action = [](const QString &id) { QVariantMap m = Actions::newAction("macro"); m["target"] = id; return m; };
        Actions::instance()->setSlideActions(f, cue, {action(one), action(two), action(one), Actions::newAction("clear")});
        QTRY_COMPARE(tile(0)->property("actions").toList().size(), 3);   // one per macro
        auto icons = [&] {
            QList<QQuickItem *> out;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) { if (i->objectName() == "macroIcon") out << i; for (auto *c : i->childItems()) walk(c); };
            walk(tile(0));
            return out;
        };
        QTRY_COMPARE(icons().size(), 2);
        QCOMPARE(icons()[0]->property("tint").value<QColor>(), QColor("#ff0000"));
        QCOMPARE(icons()[1]->property("tint").value<QColor>(), QColor("#ffff00"));
        QCOMPARE(icons()[1]->property("color").value<QColor>(), QColor("black"));
        QCOMPARE(icons()[1]->childItems()[0]->property("text").toString(), QString("B"));
        const QImage pic = grabOf(icons()[1]);
        int yellow = 0;
        for (int y = 0; y < pic.height(); ++y) for (int x = 0; x < pic.width(); ++x) yellow += pic.pixelColor(x, y).red() > 180 && pic.pixelColor(x, y).green() > 180 && pic.pixelColor(x, y).blue() < 80;
        QVERIFY2(yellow > 5, qPrintable(QString::number(yellow)));
        shot(win, "macroicons");
        // it follows the macro, also with Slides by Group
        for (const char *grouped : {"false", "true"}) {
            js(QString("grid.setOpt('grid', 'byGroup', %1)").arg(grouped));
            js("Macros.setColor('" + two + "', '#0000ff')");
            QTRY_VERIFY(icons().size() == 2 && icons()[1]->property("tint").value<QColor>() == QColor("#0000ff"));
            QCOMPARE(icons()[1]->property("color").value<QColor>(), QColor("white"));
            js("Macros.setColor('" + two + "', '#ffff00')");
            QTRY_VERIFY(icons().size() == 2 && icons()[1]->property("tint").value<QColor>() == QColor("#ffff00"));
        }
        js("grid.setOpt('grid', 'byGroup', false)");
        js("Macros.remove('" + two + "')");
        QTRY_COMPARE(icons().size(), 1);   // the action stays, with the plain icon
        QCOMPARE(tile(0)->property("actions").toList().size(), 3);
        Actions::instance()->setSlideActions(f, cue, {});
        js("Macros.remove('" + one + "')");
        QTRY_COMPARE(tile(0)->property("actions").toList().size(), 0);
    }

    // ---- bins
    QList<QQuickItem *> all(const QString &name, QQuickItem *from = nullptr)
    {
        if (!from) from = win->contentItem();
        QList<QQuickItem *> l;
        if (from->objectName() == name && from->isVisible()) l << from;
        for (QQuickItem *c : from->childItems()) l += all(name, c);
        return l;
    }
    QQuickItem *cell(const QString &name)
    {
        for (auto *i : all("mediaCell")) if (i->property("modelData").toMap()["name"] == name) return i;
        return nullptr;
    }
    static QObject *entry(QObject *menu, const QString &text)   // the row of an open or closed menu
    {
        for (int i = 0; menu && i < menu->property("count").toInt(); ++i) {
            QQuickItem *it = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
            if (it && it->property("text").toString() == text) return it;
        }
        return nullptr;
    }
    static bool choose(QObject *menu, const QStringList &path)
    {
        for (const QString &t : path) {
            QObject *it = entry(menu, t);
            if (!it || !it->property("enabled").toBool()) return false;
            if (t == path.last()) { QMetaObject::invokeMethod(menu, "close"); return QMetaObject::invokeMethod(it, "triggered"); }
            menu = it->property("subMenu").value<QObject *>();
        }
        return false;
    }
    QString picked() { QStringList l; for (const auto &i : js("mediaBin.selection").toList()) l << i.toMap()["name"].toString(); return l.join(","); }
    QString binNames() { QStringList l; for (const auto &i : MediaPlaylists::instance()->items()) l << i.toMap()["name"].toString(); return l.join(","); }
    bool fillBin(const QString &playlist)
    {
        auto *bin = MediaPlaylists::instance();
        js("toolbar.mediaBinOpen = true; mediaBin.content = false; mediaBin.inputs = false; mediaBin.listView = false; mediaBin.thumb = 90");
        bin->setCurrent(bin->createPlaylist(playlist));
        QVariantList files;
        QDir().mkpath(tmp->filePath("set"));
        for (const char *n : {"s1", "s2", "s3", "s4", "s5"}) {
            const QString f = tmp->filePath(QString("set/%1.png").arg(n));
            QImage i(32, 18, QImage::Format_RGB32);
            i.fill(QColor::fromHsv(60 * n[1] % 360, 200, 200));
            i.save(f);
            files << QUrl::fromLocalFile(f);
        }
        bin->addFiles(files);
        return QTest::qWaitFor([&] { return bin->items().size() == 5 && cell("s5") != nullptr; });
    }

    // F2: modifiers select without going on air; commands are for the selection
    // the footer is glass over the list: the slide that is shown is never behind it
    void theFooterHidesNoSlide()
    {
        app->setSelectedPath(lib("Amazing Grace"));
        const QVariant columns = js("grid.columns");
        js("grid.columns = 2");
        for (const QString &mode : {"grid", "table"}) {
            js(QString("grid.viewMode = '%1'").arg(mode));
            const char *name = mode == "grid" ? "slideGrid" : "slideTable";
            QTRY_VERIFY(item(name) && item(name)->isVisible());
            QQuickItem *view = item(name), *row = nullptr;
            const int last = view->property("count").toInt() - 1;
            QVERIFY(last > 3);
            js("grid.showRow(0)");
            QTRY_VERIFY((js(QString("grid.showRow(%1)").arg(last)),
                         QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, last)), row));
            const double footer = item("slideFooter")->mapToScene({}).y();
            QVERIFY2(row->mapToScene({0, row->height()}).y() <= footer + 1, qPrintable(mode));
            QVERIFY(view->mapToScene({0, view->height()}).y() > footer);   // and the list does run under it
        }
        js("grid.viewMode = 'grid'");
        js(QString("grid.columns = %1").arg(columns.toInt()));
    }

    void severalCuesCanBeSelected()
    {
        auto *bin = MediaPlaylists::instance();
        useMaster(lib("Amazing Grace"));
        select("Amazing Grace");
        QVERIFY(fillBin("Set"));
        clickWith(cell("s2"), Qt::ControlModifier);
        clickWith(cell("s4"), Qt::ControlModifier);
        QCOMPARE(picked(), QString("s2,s4"));
        QVERIFY(app->mediaSource().isEmpty());
        clickWith(cell("s2"), Qt::ControlModifier);
        QCOMPARE(picked(), QString("s4"));
        clickWith(cell("s2"), Qt::ShiftModifier);
        QCOMPARE(picked(), QString("s2,s3,s4"));
        QVERIFY(app->mediaSource().isEmpty());
        QVERIFY(item("mediaSelectionCount")->isVisible());
        shot(win, "binselection");
        click(cell("s1"));            // alone: selects and shows
        QCOMPARE(picked(), QString("s1"));
        QVERIFY(app->mediaSource().endsWith("s1.png"));
        app->clearAll();

        // Ctrl+A is for the bin while it has the focus, for the slides otherwise
        js("grid.selectedRow = -1");
        key(Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(picked(), QString("s1,s2,s3,s4,s5"));
        QVERIFY(rows().isEmpty());
        clickWith(tile(0), Qt::ControlModifier);
        key(Qt::Key_A, Qt::ControlModifier);
        QVERIFY(rows().size() > 1);
        js("grid.selectedRow = -1");

        // hidden by the filter: left alone
        js("mediaBin.filter = 's3'");
        QCOMPARE(picked(), QString("s3"));
        js("mediaBin.filter = ''");

        // menu: on a cue of the selection it is for all of them, on another one for that alone
        QObject *menu = win->findChild<QObject *>("mediaCueMenu");
        QVERIFY(menu);
        clickWith(cell("s1"), Qt::ControlModifier);   // off
        clickWith(cell("s2"), Qt::ControlModifier);
        QCOMPARE(picked(), QString("s3,s4,s5"));
        clickWith(cell("s4"), {}, Qt::RightButton);
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(!entry(menu, "Rename…")->property("enabled").toBool());
        QVERIFY(choose(menu, {"Layer", "Foreground"}));
        auto count = [&](const char *k, const QVariant &v) { int n = 0; for (const auto &i : bin->items()) n += i.toMap()[k] == v; return n; };
        QCOMPARE(count("foreground", true), 3);
        QCOMPARE(picked(), QString("s3,s4,s5"));
        QTRY_VERIFY(!menu->property("visible").toBool() && cell("s1"));
        clickWith(cell("s1"), {}, Qt::RightButton);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(picked(), QString("s1"));
        QVERIFY(choose(menu, {"Scaling", "Stretch to Fill"}));
        QCOMPARE(count("scaling", "stretch"), 1);
        QTRY_VERIFY(!menu->property("visible").toBool());

        // the inspector lists the selected ones, and stays on its cue when others go
        clickWith(cell("s3"), Qt::ControlModifier);
        clickWith(cell("s5"), Qt::ControlModifier);
        clickWith(cell("s5"), {}, Qt::RightButton);
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(choose(menu, {"Inspector…"}));
        QTRY_VERIFY(titled("Media Inspector — s5"));
        QQuickWindow *w = titled("Media Inspector — s5");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *box = item("inspectorItems", w->contentItem());
        QVERIFY(box);
        QCOMPARE(box->property("count").toInt(), 3);
        QCOMPARE(box->property("displayText").toString(), QString("s5"));
        shot(w, "inspector");
        bin->removeItems({1});   // s2
        QCOMPARE(w->title(), QString("Media Inspector — s5"));
        QCOMPARE(picked(), QString("s1,s3,s5"));
        QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, 0)));
        QCOMPARE(w->title(), QString("Media Inspector — s1"));
        w->close();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));

        // dragged: all of them, in the order of the bin
        const QString mime = js("mediaBin.targets(MediaPlaylists.items[1]).map(i => i.index).join()").toString();
        QCOMPARE(mime, QString("0,1,3"));
        QMimeData cues;
        cues.setData("application/x-openpresenter-media", mime.toLatin1());
        const QString f = lib("Amazing Grace");
        const int n = DocStore::instance()->get(f)->cues_size();
        drop(tile(1), &cues);        // on a slide: a slide each, like files
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), n + 3);
        QStringList made;
        for (const QVariant &r : rows()) made << bin->slideMedia(f, cueOf(f, r.toInt()))["name"].toString();
        QCOMPARE(made.join(","), QString("s1,s3,s5"));
        js("EditorOps.undo()");
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), n);

        // Delete in the bin deletes there, never slides
        grabFocus(cell("s4"));
        QCOMPARE(picked(), QString("s1,s3,s4,s5"));
        clickWith(cell("s1"), Qt::ControlModifier);
        clickWith(cell("s5"), Qt::ControlModifier);
        key(Qt::Key_X, Qt::ControlModifier);
        QCOMPARE(binNames(), QString("s1,s3,s4,s5"));
        key(Qt::Key_Delete);
        QCOMPARE(binNames(), QString("s1,s5"));
        key(Qt::Key_Z, Qt::ControlModifier);                 // back where they were; the slides are left alone
        QCOMPARE(binNames(), QString("s1,s3,s4,s5"));
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), n);
        click(cell("s3"));
        clickWith(cell("s4"), Qt::ControlModifier);
        key(Qt::Key_Delete);
        QCOMPARE(binNames(), QString("s1,s5"));
        QCOMPARE(picked(), QString());
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), n);

        // to another playlist
        const QString here = bin->current(), other = bin->createPlaylist("Elsewhere");
        bin->setCurrent(here);
        cues.setData("application/x-openpresenter-media", "0,1");
        QQuickItem *outline = item("mediaOutline");
        int at = 0;
        for (const auto &p : outline->property("model").toList()) { if (p.toMap()["uuid"] == other) break; ++at; }
        QMetaObject::invokeMethod(outline, "positionViewAtIndex", Q_ARG(int, at), Q_ARG(int, 0));
        QQuickItem *place = nullptr;
        QTRY_VERIFY((QMetaObject::invokeMethod(outline, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, place), Q_ARG(int, at)), place != nullptr));
        QTRY_VERIFY(outline->mapRectToScene(outline->boundingRect()).contains(place->mapToScene(QPointF(10, place->height() / 2))));
        drop(place, &cues);
        QTRY_COMPARE(binNames(), QString());
        bin->setCurrent(other);
        QCOMPARE(binNames(), QString("s1,s5"));
        bin->deletePlaylist(other);
        bin->deletePlaylist(here);
        js("mediaBin.thumb = 150");
    }
    void grabFocus(QQuickItem *i) { clickWith(i, Qt::ControlModifier); }

    // U1: the outline folded away
    void mediaBinNavigator()
    {
        auto *bin = MediaPlaylists::instance();
        js("toolbar.mediaBinOpen = true; mediaBin.content = false; mediaBin.inputs = false");
        const QString folder = bin->createPlaylist("Shut", "folder"), a = bin->createPlaylist("Loops & <b>more</b>", "playlist", folder), b = bin->createPlaylist("Stills");
        bin->toggleExpanded(folder);
        QVERIFY(!item("mediaNavigator")->isVisible());
        js("mediaBin.outlineOpen = false");
        QQuickItem *box = item("mediaNavigator");
        QTRY_VERIFY(box->isVisible());
        QCOMPARE(box->property("displayText").toString(), QString("Stills"));
        auto pick = [&](const QString &name) {
            const int i = box->property("model").toStringList().indexOf(name);
            if (i >= 0) { box->setProperty("currentIndex", i); QMetaObject::invokeMethod(box, "activated", Q_ARG(int, i)); }
            return i >= 0;
        };
        shot(win, "binfolded");
        QVERIFY(pick("Video Inputs"));
        QTRY_VERIFY(item("liveVideoGrid")->isVisible());
        QVERIFY(pick("Content"));
        QTRY_VERIFY(item("contentGrid")->isVisible());
        QVERIFY(!pick("Shut"));
        QVERIFY(pick("Loops & <b>more</b>"));   // in a closed folder
        QCOMPARE(bin->current(), a);
        QTRY_VERIFY(item("mediaGrid")->isVisible());
        js("mediaBin.outlineOpen = true");
        QTRY_VERIFY(!box->isVisible());
        bin->deletePlaylist(folder);
        bin->deletePlaylist(b);
    }

    // the scrubber of an audio track shows its waveform: silent first half, loud second half
    void audioWaveform()
    {
        const QString wav = silence(tmp->filePath("root/Media/half.wav"), 2000);
        auto loud = [&](double from) {
            QFile f(wav);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QByteArray b = f.readAll();
            for (qsizetype i = 44 + qsizetype((b.size() - 44) * from) / 2 * 2; i + 1 < b.size(); i += 2) { const qint16 v = i % 4 ? 16384 : -16384; memcpy(b.data() + i, &v, 2); }
            f.seek(0);
            f.write(b);
        };
        loud(0.5);
        const QString list = js("AudioPlaylists.createPlaylist('Waves')").toString();
        js("AudioPlaylists.addFiles(['" + wav + "'])");
        QTRY_COMPARE(js("AudioPlaylists.tracks[0].duration").toInt(), 2000);
        js("Screens.openWindow('mediaInspector:audio:0')");
        QTRY_VERIFY(titled("Media Inspector — half"));
        QQuickWindow *w = titled("Media Inspector — half");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *wave = item("waveform", w->contentItem());
        QVERIFY(wave);
        auto peaks = [&] { return wave->property("peaks").value<QList<float>>(); };
        QTRY_VERIFY(!peaks().isEmpty());
        const QList<float> p = peaks();
        QVERIFY2(p.size() >= 1000 && p.size() <= 2000, qPrintable(QString::number(p.size())));
        const qsizetype half = p.size() / 2;
        QVERIFY(*std::max_element(p.begin(), p.begin() + half - 5) < 0.01f);
        QVERIFY(*std::min_element(p.begin() + half + 5, p.end() - 1) > 0.45f && *std::max_element(p.begin(), p.end()) < 0.55f);
        // painted: the loud half is tall, the silent one a line
        const QImage shown = grabOf(w->contentItem());
        const qreal k = shown.width() / qreal(w->width());
        auto at = [&](qreal fx, qreal fy) { return shown.pixelColor((wave->mapToScene({wave->width() * fx, wave->height() * fy}) * k).toPoint()).lightness(); };
        QVERIFY2(at(0.75, 0.35) > at(0.25, 0.35) + 40, qPrintable(QString("%1 %2").arg(at(0.75, 0.35)).arg(at(0.25, 0.35))));
        shot(w, "waveform");
        // a click still moves the playhead
        QTest::mouseClick(w, Qt::LeftButton, {}, wave->mapToScene({wave->width() / 2, wave->height() / 2}).toPoint());
        QTRY_VERIFY(labelled("0:01.00", w->contentItem()) || labelled("0:00.99", w->contentItem()));
        // written again: read again, not taken from memory; no sound in it or no file: the plain bar
        QQmlProperty::write(wave, "file", QString());
        QVERIFY(peaks().isEmpty());
        loud(0);
        QQmlProperty::write(wave, "file", wav);
        QTRY_VERIFY(!peaks().isEmpty());
        QVERIFY(peaks().first() > 0.45f);
        const QString text = tmp->filePath("root/Media/broken.wav");
        QFile f(text);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("not a sound") > 0);
        f.close();
        for (const QString &bad : {text, tmp->filePath("root/Media/none.wav")}) {
            QQmlProperty::write(wave, "file", bad);
            QVERIFY(peaks().isEmpty());
            QTRY_VERIFY(wave->findChildren<QThread *>().isEmpty());
            QVERIFY(peaks().isEmpty());
        }
        w->close();
        js("AudioPlaylists.deletePlaylist('" + list + "')");
    }

    // F1, U2, U3: a track of the Audio Bin in the inspector, what the lists say, the meters
    void audioBinInspector()
    {
        js("Actions.showTab('audio')");
        const QString wav = silence(tmp->filePath("root/Media/long.wav"), 4000);
        const QString list = js("AudioPlaylists.createPlaylist('Walk-in')").toString();
        js("AudioPlaylists.addFiles(['" + wav + "', '" + wav + "'])");
        QTRY_COMPARE(js("AudioPlaylists.tracks[1].duration").toInt(), 4000);
        auto total = [&] { QStringList l; for (auto *i : all("audioListTotal")) l << i->property("text").toString(); return l; };
        QTRY_VERIFY2(total().contains("2 · 0:08"), qPrintable(total().join("|")));
        QQuickItem *track = labelled("long", item("showControls"));
        QTRY_VERIFY(track && settled(track));
        track = labelled("long", item("showControls"));
        clickWith(track, {}, Qt::RightButton);
        QObject *menu = nullptr;
        QTRY_VERIFY(([&] { for (QQuickItem *p = labelled("long", item("showControls")); p && !menu; p = p->parentItem()) menu = p->findChild<QObject *>("audioTrackMenu", Qt::FindDirectChildrenOnly); return menu && menu->property("opened").toBool(); })());
        QVERIFY(app->audioSource().isEmpty());
        QVERIFY(choose(menu, {"Inspector…"}));
        QTRY_VERIFY(titled("Media Inspector — long"));
        QQuickWindow *w = titled("Media Inspector — long");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        w->setProperty("tab", 1);
        QTRY_VERIFY(labelled("Fade In / Out", w->contentItem()) && labelled("Play Rate", w->contentItem()));
        QVERIFY(!labelled("Scaling", w->contentItem()) && !labelled("Alignment", w->contentItem()) && !labelled("End Behavior", w->contentItem()));
        QVERIFY(!labelled("Effects", w->contentItem())->isEnabled());
        shot(w, "audioinspector");
        for (const char *c : {"set('in', 1)", "set('out', 3)", "set('rate', 2)", "set('fadeIn', true)", "set('volume', 0.5)", "set('delay', 0)"}) {
            QQmlExpression e(qmlContext(w), w, c);
            e.evaluate();
            QVERIFY2(!e.hasError(), qPrintable(e.error().toString()));
        }
        QCOMPARE(js("AudioPlaylists.tracks[0].in + ' ' + AudioPlaylists.tracks[0].out + ' ' + AudioPlaylists.tracks[0].volume").toString(), QString("1 3 0.5"));
        QCOMPARE(js("AudioPlaylists.tracks[0].duration").toInt(), 1000);
        QTRY_VERIFY(total().contains("2 · 0:05"));
        w->close();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        // the meters measure only while they can be seen
        QTRY_VERIFY(js("MediaEngine.metering").toBool());
        js("AudioPlaylists.play(0)");
        QTRY_VERIFY(js("MediaEngine.audioPlaying").toBool());
        QVERIFY(js("MediaEngine.audioPosition").toInt() >= 900);
        QCOMPARE(all("audioLevel").size(), 2);
        QCOMPARE(all("audioLevel")[0]->width(), 0.0);
        {   // a tone that goes to no speaker: decoded for the meters only
            const auto src = MediaEngine::instance()->audioSources()[2];
            app->clearAll();
            src.first->setAudioOutput(nullptr);
            const QString tone = tmp->filePath("root/Media/tone.wav");
            QVERIFY(QFile::copy(wav, tone) || QFile::exists(tone));
            QFile f(tone);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QByteArray b = f.readAll();
            for (qsizetype i = 44; i + 1 < b.size(); i += 2) { const qint16 v = qint16(8000 * std::sin(i * 0.2)); memcpy(b.data() + i, &v, 2); }
            f.seek(0);
            f.write(b);
            f.close();
            MediaEngine::instance()->hold(2, MediaEngine::Recorder, true);   // without a speaker the tap has to be there from the start
            app->triggerAudio(tone);
            QTRY_VERIFY(all("audioLevel")[0]->width() > item("audioMeters")->width() / 2);
            shot(win, "audiobin");
            MediaEngine::instance()->hold(2, MediaEngine::Recorder, false);
            app->clearAll();
            src.first->setAudioOutput(src.second);
        }
        js("Actions.showTab('timers')");
        QTRY_VERIFY(!js("MediaEngine.metering").toBool());
        app->clearAll();
        js("AudioPlaylists.deletePlaylist('" + list + "')");
    }

    // F3
    void goToEndOffset()
    {
        const QString wav = silence(tmp->filePath("root/Media/long.wav"), 4000);
        QObject *menu = win->findChild<QObject *>("goToEndMenu");
        QVERIFY(menu);
        QCOMPARE(menu->property("count").toInt(), 5);
        QVERIFY(entry(menu, "-0 seconds")->property("checked").toBool());
        clickWith(item("goToEnd"), {}, Qt::RightButton);
        QTRY_VERIFY(menu->property("opened").toBool());
        shot(win, "gotoend");
        QVERIFY(choose(menu, {"-10 seconds"}));
        QTRY_VERIFY(!menu->property("visible").toBool());
        QVERIFY(entry(menu, "-10 seconds")->property("checked").toBool() && !entry(menu, "-0 seconds")->property("checked").toBool());
        QCOMPARE(Prefs::instance()->value("transport/secondsFromEnd").toInt(), 10);
        app->triggerAudio(wav);
        QTRY_VERIFY(js("MediaEngine.audioPlaying").toBool());
        js("MediaEngine.togglePlay('audio'); MediaEngine.seek('audio', 2000)");
        QTRY_COMPARE(js("MediaEngine.audioPosition").toInt(), 2000);
        click(labelled("Audio", win->contentItem()));   // the transport's layer
        click(item("goToEnd"));                          // the clip is shorter than that: its start
        QTRY_COMPARE(js("MediaEngine.audioPosition").toInt(), 0);
        QVERIFY(choose(menu, {"-0 seconds"}));
        QCOMPARE(Prefs::instance()->value("transport/secondsFromEnd").toInt(), 0);
        js("MediaEngine.toEnd('audio', 1000)");
        QTRY_COMPARE(js("MediaEngine.audioPosition").toInt(), 3000);
        click(labelled("Presentation", win->contentItem()));
    }

    // the main window is behind a tool window: its edit shortcuts leave the presentation alone
    void toolWindowsKeepTheirKeys()
    {
        const QString f = lib("Plain Song");
        select("Plain Song");
        clickWith(tile(0), Qt::ControlModifier);
        const int n = DocStore::instance()->get(f)->cues_size();
        key(Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), n + 1);
        js("Screens.openWindow('looks')");
        QTRY_VERIFY(QGuiApplication::focusWindow() && QGuiApplication::focusWindow()->title().contains("Look"));
        QWindow *w = QGuiApplication::focusWindow();
        const QByteArray before = QByteArray::fromStdString(DocStore::instance()->get(f)->SerializeAsString());
        const auto selected = rows();
        for (Qt::Key k : {Qt::Key_Z, Qt::Key_X, Qt::Key_D, Qt::Key_V, Qt::Key_A, Qt::Key_Y}) QTest::keyClick(w, k, Qt::ControlModifier);
        QTest::keyClick(w, Qt::Key_Delete);
        QVERIFY(QByteArray::fromStdString(DocStore::instance()->get(f)->SerializeAsString()) == before);
        QCOMPARE(rows(), selected);
        QSignalSpy quit(qmlEngine(win), &QQmlEngine::quit);
        QTest::keyClick(w, Qt::Key_W, Qt::ControlModifier);   // Close Window: this one, not the program
        QTRY_VERIFY(!w->isVisible());
        QCOMPARE(quit.count(), 0);
        QVERIFY(win->isVisible());
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        focusSlides();
        key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(DocStore::instance()->get(f)->cues_size(), n);
    }

    // the visible icons that say "the calendar starts this"
    int scheduledIcons(QQuickItem *from = nullptr)
    {
        if (!from) from = win->contentItem();
        int n = from->objectName() == "scheduledIcon" && from->isVisible();
        for (QQuickItem *c : from->childItems()) n += scheduledIcons(c);
        return n;
    }

    // round 5, F1 and U2
    void calendarStartsWithAnotherLibraryOpen()
    {
        auto *cal = CalendarSchedule::instance();
        const QString before = app->currentLibrary(), old = cal->events()[0].toMap()["uuid"].toString();
        const QString song = lib("It Is Well"), loop = lib("Holy Holy Holy"), image = tmp->filePath("root/Media/blue.png");
        QCOMPARE(app->createLibrary("Other"), QString("Other"));
        app->setCurrentLibrary("Other");
        QCOMPARE(app->documents().size(), 0);
        const QString pl = app->createPlaylist("Loop"), empty = app->createPlaylist("Nothing");
        app->setCurrentPlaylist(pl);
        app->addHeader("H", Qt::red);
        app->addPlaceholder("P");
        app->addToPlaylist(song);
        app->addMediaToPlaylist({image});
        app->addToPlaylist(loop);
        const QVariantList items = app->playlistItems();
        auto idOf = [&](int i) { return items[i].toMap()["uuid"].toString(); };

        const QString ev = cal->add("Sunday");   // in an hour
        cal->setActive(true);
        auto fire = [&](const QVariantMap &values) {
            app->clearAll();
            app->setCurrentPlaylist({});
            app->setSelectedPath({});
            js("Notifications.clear()");
            cal->setActions(ev, QVariantList{Actions::toMap(Actions::fromMap(values))});
            cal->check(QDateTime::currentDateTime());
            cal->check(QDateTime::currentDateTime().addSecs(7200));   // its time comes
            cal->check(QDateTime::currentDateTime());
            QCoreApplication::processEvents();
        };
        const QVariantMap list{{"type", "libraryPlaylist"}, {"playlist", pl}, {"playlistName", "Loop"}};
        auto with = [](QVariantMap m, const QVariantMap &more) { m.insert(more); return m; };

        fire(list);
        QCOMPARE(app->livePath(), song);
        QCOMPARE(app->selectedItem(), 2);
        QVERIFY(app->slideLayer());
        QCOMPARE(cal->starts(), QStringList({pl, idOf(2)}));
        QTRY_COMPARE(scheduledIcons(), 2);     // the playlist and its item
        cal->setActive(false);
        QTRY_COMPARE(scheduledIcons(), 0);
        cal->setActive(true);

        fire(with(list, {{"item", idOf(4)}, {"itemName", "Holy Holy Holy"}}));
        QCOMPARE(app->livePath(), loop);
        fire(with(list, {{"item", idOf(3)}, {"itemName", "blue"}}));
        QCOMPARE(QUrl(app->mediaSource()).toLocalFile(), image);
        // written on another computer: only the names are the same
        fire({{"type", "libraryPlaylist"}, {"playlist", "AAAAAAAA-1111-4222-8333-444444444444"}, {"playlistName", "Loop"},
              {"item", "BBBBBBBB-1111-4222-8333-444444444444"}, {"itemName", items[4].toMap()["name"]}});
        QCOMPARE(app->livePath(), loop);
        QVERIFY(app->slideLayer());

        fire({{"type", "presentation"}, {"target", ""}, {"targetName", "Amazing Grace"}});
        QCOMPARE(app->livePath(), lib("Amazing Grace"));
        QVERIFY(app->slideLayer());
        QCOMPARE(js("Notifications.items.length").toInt(), 0);
        // the open library first, but the uuid decides
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(lib("Amazing Grace"), p));
        const QString id = pro::uuid(p.uuid()), twin = tmp->filePath("root/Libraries/Other/Amazing Grace.pro");
        pro::newUuid(p.mutable_uuid());
        QVERIFY(pro::savePresentation(twin, p));
        QCOMPARE(app->findPresentation("Amazing Grace"), twin);
        QCOMPARE(app->findPresentation("Amazing Grace", id), lib("Amazing Grace"));
        QCOMPARE(app->findPresentation("Renamed since", pro::uuid(p.uuid())), twin);
        QCOMPARE(app->findPresentation("Renamed since", id), QString());   // two fixtures have this uuid
        QCOMPARE(app->findPresentation("../Default/Amazing Grace"), QString());
        QVERIFY(QFile::remove(twin));

        fire({{"type", "presentation"}, {"target", ""}, {"targetName", "Amazing Grace"}, {"announcements", true}});
        QCOMPARE(Screens::instance()->announcementPath(), lib("Amazing Grace"));
        QVERIFY(Screens::instance()->announcementCue() >= 0);

        // nothing to start: the operator is told
        for (const QVariantMap &m : {QVariantMap{{"type", "presentation"}, {"target", ""}, {"targetName", "Gone"}}, QVariantMap{{"type", "libraryPlaylist"}, {"playlistName", "Gone"}},
                                     QVariantMap{{"type", "libraryPlaylist"}, {"playlist", empty}, {"playlistName", "Nothing"}}, with(list, {{"itemName", "Gone"}})}) {
            fire(m);
            QVERIFY(!app->slideLayer());
            QTRY_COMPARE(js("Notifications.items.length").toInt(), 1);
        }
        js("Notifications.clear()");

        // a slide that starts its own playlist does not go on for ever
        const int first = cueOf(song, 0);
        const QVariantList had = Actions::instance()->slideActions(song, first);
        Actions::instance()->setSlideActions(song, first, QVariantList{Actions::toMap(Actions::fromMap(list))});
        fire(list);
        QCOMPARE(app->livePath(), song);
        Actions::instance()->setSlideActions(song, first, had);

        // the old form of an event starts its playlist too, and shows as an action
        app->playlistNode(pl)->mutable_uuid()->set_string("0F0F0F0F-1111-4222-8333-444444444444");
        app->commitPlaylists();
        app->clearAll();
        app->setCurrentPlaylist({});
        QCOMPARE(cal->actions(old).size(), 1);
        cal->test(old);
        QCOMPARE(app->livePath(), song);
        QVERIFY(app->slideLayer());

        cal->remove(ev);
        cal->setActive(false);
        app->clearAll();
        app->setCurrentPlaylist({});
        app->deletePlaylist("0F0F0F0F-1111-4222-8333-444444444444");
        app->deletePlaylist(empty);
        app->setCurrentLibrary(before);
    }

    // round 5, U1: what the editor of the event shows is what the event has
    void actionPickersShowTheChoice()
    {
        auto *cal = CalendarSchedule::instance();
        const QString pl = app->createPlaylist("Picked"), other = app->createPlaylist("Not this");
        app->addToPlaylist(lib("It Is Well"), -1, pl);
        app->addToPlaylist(lib("Holy Holy Holy"), -1, pl);
        const QVariantList items = app->itemsOf(pl);
        const QString ev = cal->add("Pick");
        js("CalendarSchedule.openWindow()");
        QTRY_VERIFY(titled("Calendar"));
        QQuickWindow *w = titled("Calendar");
        w->setProperty("pick", ev);
        auto show = [&](const QVariantMap &m) { cal->setActions(ev, QVariantList{Actions::toMap(Actions::fromMap(m))}); };
        auto text = [&](const char *box) { QQuickItem *i = item(box, w->contentItem()); return i && i->isVisible() ? i->property("displayText").toString() : QString("(hidden)"); };
        auto pick = [&](const char *box, int i) { QQuickItem *c = item(box, w->contentItem()); c->setProperty("currentIndex", i); QMetaObject::invokeMethod(c, "activated", Q_ARG(int, i)); };

        show({{"type", "presentation"}, {"target", ""}, {"targetName", "Holy Holy Holy"}});
        QTRY_COMPARE(text("actionPresentation"), QString("Holy Holy Holy"));
        show({{"type", "presentation"}, {"target", "AAAAAAAA-1111-4222-8333-444444444444"}, {"targetName", "Plain Song"}});   // by ProPresenter
        QTRY_COMPARE(text("actionPresentation"), QString("Plain Song"));
        show({{"type", "presentation"}, {"target", ""}, {"targetName", "In another library"}});
        QTRY_COMPARE(text("actionPresentation"), QString("In another library"));
        shot(w, "calendar-picker");

        const QString look = Screens::instance()->addLook("Second look"), mask = js("Screens.addMask('Round')").toString();
        show({{"type", "look"}, {"target", look}, {"targetName", "Second look"}});
        QTRY_COMPARE(text("actionLookMask"), QString("Second look"));
        if (!mask.isEmpty()) {
            show({{"type", "mask"}, {"target", mask}, {"targetName", "Round"}});
            QTRY_COMPARE(text("actionLookMask"), QString("Round"));
        }
        show({{"type", "mask"}});
        QTRY_COMPARE(text("actionLookMask"), QString("None"));
        show({{"type", "look"}, {"target", ""}, {"targetName", "Second look"}});
        QTRY_COMPARE(text("actionLookMask"), QString("Second look"));

        show({{"type", "libraryPlaylist"}});
        QTRY_COMPARE(text("actionPlaylist"), QString());   // none chosen yet, not the first one
        pick("actionPlaylist", js("App.playlists.filter(p => !p.folder).findIndex(p => p.uuid === '" + pl + "')").toInt());
        QTRY_COMPARE(text("actionPlaylist"), QString("Picked"));
        QTRY_COMPARE(text("actionItem"), QString("First Item"));
        pick("actionItem", 2);
        const QString second = items[1].toMap()["name"].toString();
        QTRY_COMPARE(text("actionItem"), second);
        QVariantMap a = cal->actions(ev)[0].toMap();
        QCOMPARE(a["item"], items[1].toMap()["uuid"]);
        QCOMPARE(a["itemName"].toString(), second);
        shot(w, "calendar-item");
        pick("actionPlaylist", js("App.playlists.filter(p => !p.folder).findIndex(p => p.uuid === '" + other + "')").toInt());
        QTRY_COMPARE(text("actionItem"), QString("First Item"));
        QCOMPARE(cal->actions(ev)[0].toMap()["item"].toString(), QString());

        cal->remove(ev);
        w->close();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        // the slide menu offers the items too
        const QString f = lib("Plain Song");
        select("Plain Song");
        const int cue = cueOf(f, 0);
        const QVariantList had = Actions::instance()->slideActions(f, cue);
        Actions::instance()->setSlideActions(f, cue, {});
        QVERIFY(slideMenu(cue, {"Add Action", "Presentation", "Library Playlist", "Picked", items[0].toMap()["name"].toString()}));
        QVERIFY(slideMenu(cue, {"Add Action", "Presentation", "Library Playlist", "Picked", "First Item"}));
        QCOMPARE(Actions::instance()->slideActions(f, cue)[0].toMap()["item"], items[0].toMap()["uuid"]);
        QCOMPARE(Actions::instance()->slideActions(f, cue)[1].toMap()["item"].toString(), QString());
        Actions::instance()->setSlideActions(f, cue, had);
        js("Screens.removeLook('" + look + "')");
        app->deletePlaylist(pl);
        app->deletePlaylist(other);
    }

    // An arrangement that does not play the last group: a new slide goes where it is seen
    void newSlidesAreSeen()
    {
        const QString f = lib("Amazing Grace"), list = app->createPlaylist("Arranged");
        const auto restore = qScopeGuard([&, was = DocStore::instance()->get(f)->SerializeAsString()] {
            app->deletePlaylist(list);
            app->setCurrentPlaylist({});
            DocStore::instance()->get(f)->ParseFromString(was);
            DocStore::instance()->touch(f);
            DocStore::instance()->save(f);
        });
        const auto *p = DocStore::instance()->get(f);
        QVERIFY(p->cue_groups_size() > 2);
        const QString g0 = pro::uuid(p->cue_groups(0).group().uuid()), g1 = pro::uuid(p->cue_groups(1).group().uuid());
        const QString arr = js("LibraryOps.newArrangement('" + f + "', 'Short', false)").toString();
        js(QString("LibraryOps.setArrangementGroups('%1','%2',['%3','%4'])").arg(f, arr, g1, g0));
        app->setCurrentPlaylist(list);
        app->addToPlaylist(f);
        app->setPlaylistItemArrangement(0, arr);
        app->setSelectedItem(0);
        js("grid.viewMode = 'grid'");
        const int n = p->cue_groups(0).cue_identifiers_size() + p->cue_groups(1).cue_identifiers_size();
        auto shown = [&] { return item("slideGrid") ? item("slideGrid")->property("count").toInt() : -1; };
        QTRY_COMPARE(shown(), n);
        focusSlides();
        js("grid.command('deselect')");
        key(Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(shown(), n + 1);
        QTRY_COMPARE(js("grid.selectedRow").toInt(), n);          // at the end, selected
        js("grid.command('copy'); grid.command('deselect'); grid.command('paste')");
        QTRY_COMPARE(shown(), n + 2);
        js("EditorOps.undo('" + f + "')");
        js("EditorOps.undo('" + f + "')");
        QTRY_COMPARE(shown(), n);
    }

    // Go to Next and Transition of the slide menu are for the selection; a duplicate has no hot key of its own
    void slideMenuIsForTheSelection()
    {
        app->setCurrentPlaylist({});
        select("Amazing Grace");
        const QString f = lib("Amazing Grace");
        useMaster(f);
        js("grid.viewMode = 'grid'");
        QTRY_VERIFY(tile(4));
        const std::string before = DocStore::instance()->get(f)->SerializeAsString();
        const int one = cueOf(f, 1), two = cueOf(f, 2), three = cueOf(f, 3), outside = cueOf(f, 0);
        auto seconds = [&](int c) { return Actions::instance()->goToNext(f, c)["seconds"].toDouble(); };
        auto transition = [&](int c) { return Transitions::instance()->slideTransition(f, c)["type"].toString(); };
        js("grid.select([1, 2, 3], 2)");
        QVERIFY(slideMenu(two, {"Actions && Go to Next Timer…"}));
        QTRY_VERIFY(titled("Slide Actions — 3 slides"));
        QQuickWindow *w = titled("Slide Actions — 3 slides");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);
        clickOn(w, item("goToNextSeconds", w->contentItem()));
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(w, '5');
        QTest::keyClick(w, Qt::Key_Return);
        for (int c : {one, two, three}) QCOMPARE(seconds(c), 5.0);
        QCOMPARE(seconds(outside), 0.0);
        w->close();
        js("EditorOps.undo()");
        for (int c : {one, two, three}) QCOMPARE(seconds(c), 0.0);
        js("grid.select([1, 2, 3], 2)");
        QVERIFY(slideMenu(two, {"Transition…"}));
        QTRY_VERIFY(titled("Transitions — 3 slides"));
        w = titled("Transitions — 3 slides");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY(labelled("Dissolve", w->contentItem()));
        QTest::qWait(350);
        clickOn(w, labelled("Dissolve", w->contentItem()));
        const QString set = transition(two);
        QVERIFY(!set.isEmpty());
        QCOMPARE(transition(one), set);
        QCOMPARE(transition(three), set);
        QCOMPARE(transition(outside), QString());
        w->close();
        js("EditorOps.undo()");
        for (int c : {one, two, three}) QCOMPARE(transition(c), QString());
        // a slide outside the selection is on its own
        js("grid.select([1, 2, 3], 2)");
        QVERIFY(slideMenu(outside, {"Transition…"}));
        const QString single = QString("Transitions — Slide %1").arg(outside + 1);
        QTRY_VERIFY(titled(single));
        titled(single)->close();
        // Duplicate
        js(QString("SlideOps.setHotKey('%1', %2, 'Q')").arg(f).arg(two));
        const int copy = js(QString("SlideOps.duplicateSlide('%1', %2)").arg(f).arg(two)).toInt();
        const auto *p = DocStore::instance()->get(f);
        QVERIFY(p->cues(two).hot_key().code() != 0);
        QVERIFY(copy >= 0 && !p->cues(copy).has_hot_key());
        DocStore::instance()->get(f)->ParseFromString(before);
        DocStore::instance()->touch(f);
        DocStore::instance()->save(f);
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
    }

    // a playlist made just now, scrolled into view: a long list is cut off, and the mouse would be on what lies below it
    QQuickItem *lastPlaylists(const QString &name)
    {
        QQuickItem *list = item("outlineList");
        QMetaObject::invokeMethod(list, "positionViewAtEnd");
        return labelled(name, list);
    }

    void mediaDropsKeepWhatWasSet()
    {
        auto *bin = MediaPlaylists::instance();
        const QString binWas = bin->current(), list = bin->createPlaylist("Dropped"), png = tmp->filePath("root/Media/red.png");
        const QString open = app->createPlaylist("Open one"), shut = app->createPlaylist("Shut one"), f = lib("Amazing Grace");
        const auto restore = qScopeGuard([&] { bin->deletePlaylist(list); bin->setCurrent(binWas); app->deletePlaylist(open); app->deletePlaylist(shut); app->clearAll(); });
        bin->setCurrent(list);
        bin->addFiles({png, png});
        QTRY_COMPARE(bin->items().size(), 2);
        bin->setItem(0, "name", "Welcome loop");
        bin->setItem(0, "foreground", true);
        bin->setItem(1, "name", "Second");
        QMimeData cue, cues, file;
        cue.setData("application/x-openpresenter-media", "0");
        cues.setData("application/x-openpresenter-media", "0,1");
        file.setUrls({QUrl::fromLocalFile(png)});
        // on the name of a playlist that is not open
        app->setCurrentPlaylist(open);
        QQuickItem *name = nullptr;
        QTRY_VERIFY((name = lastPlaylists("Shut one")) && settled(name));
        drop(name, &cues);
        QTRY_VERIFY((name = lastPlaylists("Shut one")) && settled(name));   // the rows are made anew
        drop(name, &file);
        QCOMPARE(app->playlistItems().size(), 0);
        app->setCurrentPlaylist(shut);
        QStringList names;
        for (const auto &i : app->playlistItems()) names << i.toMap()["name"].toString();
        QCOMPARE(names, (QStringList{"Welcome loop", "Second", "red"}));
        app->triggerItem(0);
        QTRY_VERIFY(MediaEngine::instance()->foreground());
        // Content is a folder of files, not a playlist
        QQuickItem *content = nullptr;
        QTRY_VERIFY((content = labelled("Content", item("mediaOutline"))) && settled(content));
        drop(content, &file);
        QTest::qWait(150);
        QCOMPARE(bin->items().size(), 2);
        // two on an empty timeline: in order, a second apart, on the minute that is shown
        app->setCurrentPlaylist({});
        select("Amazing Grace");
        DocStore::instance()->get(f)->clear_timeline();   // an earlier test gave it a minute
        DocStore::instance()->touch(f);
        const auto was = *DocStore::instance()->get(f);
        click(item("timelineButton"));
        QTRY_VERIFY(item("timelinePanel")->isVisible());
        QTest::qWait(50);
        QCOMPARE(Timeline::instance()->state(f)["duration"].toDouble(), 0.0);
        drop(item("timelinePanel"), &cues);
        const auto made = Timeline::instance()->cues(f);
        QCOMPARE(made.size(), 2);
        QCOMPARE(made[0].toMap()["name"].toString(), QString("Welcome loop"));
        const double at = made[0].toMap()["time"].toDouble();
        QVERIFY(at > 15 && at < 45);
        QCOMPARE(made[1].toMap()["time"].toDouble(), at + 1);
        QCOMPARE(Timeline::instance()->state(f)["duration"].toDouble(), 60.0);
        js("EditorOps.undo()");
        QCOMPARE(DocStore::instance()->get(f)->timeline().SerializeAsString(), was.timeline().SerializeAsString());
        click(item("timelineButton"));
    }

    // round 5, U3
    void timelineShowsItsAudio()
    {
        const QString f = lib("It Is Well"), wav = silence(tmp->filePath("root/Media/backing.wav"), 400);
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(item("timelineButton"));
        QTRY_VERIFY(item("timelinePanel")->isVisible());
        QTest::qWait(50);
        QVERIFY(!item("timelineAudio")->isVisible());
        auto audio = [&] { return Timeline::instance()->state(f)["audio"].toString(); };
        QMimeData image, sound;
        image.setUrls({QUrl::fromLocalFile(tmp->filePath("root/Media/red.png"))});
        sound.setUrls({QUrl::fromLocalFile(wav)});
        drop(item("timelinePanel"), &image);
        QCOMPARE(audio(), QString());
        drop(item("timelinePanel"), &sound);
        QCOMPARE(audio(), QString("backing.wav"));
        QQuickItem *bar = item("timelineAudio");
        QTRY_VERIFY(bar->isVisible() && bar->width() > 100 && bar->height() > 4);
        QVERIFY(labelled("backing.wav", bar));
        shot(win, "timeline-audio");
        js("EditorOps.undo()");
        QCOMPARE(audio(), QString());
        // on the transport row as well
        drop(item("timelinePlay"), &sound);
        QCOMPARE(audio(), QString("backing.wav"));
        // the button with its name takes nothing away: the same menu as a right click on the track
        QTRY_VERIFY(bar->isVisible());
        QObject *menu = item("timelinePanel")->findChild<QObject *>("timelineAudioMenu");
        QVERIFY(menu);
        click(item("timelineAudioButton"));
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(audio(), QString("backing.wav"));
        key(Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        click(bar, Qt::RightButton);
        QTRY_VERIFY(menu->property("opened").toBool());
        QQuickItem *entry = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, 1));
        QCOMPARE(entry->property("text").toString(), QString("Remove"));
        click(entry);
        QTRY_COMPARE(audio(), QString());
        QTRY_VERIFY(!bar->isVisible());
        QTRY_VERIFY(!menu->property("visible").toBool());
        click(item("timelineButton"));
    }

    // Space, Enter and arrows in a tool window are its own
    void toolWindowsDoNotRunTheShow()
    {
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(tile(0));
        QCOMPARE(app->liveRow(), 0);
        key(Qt::Key_Space);
        QCOMPARE(app->liveRow(), 1);
        js("CalendarSchedule.openWindow()");
        QTRY_VERIFY(titled("Calendar"));
        QQuickWindow *w = titled("Calendar");
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);   // "active" would be true for the main window
        for (Qt::Key k : {Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter, Qt::Key_Right, Qt::Key_Left, Qt::Key_Up, Qt::Key_Down, Qt::Key_PageDown, Qt::Key_PageUp}) {
            QTest::keyClick(w, k);
            QVERIFY2(app->liveRow() == 1, qPrintable(QKeySequence(k).toString()));
            QCOMPARE(app->selectedPath(), lib("It Is Well"));
        }
        // its controls get them
        QQuickItem *box = item("calendarEnable", w->contentItem());
        const bool on = CalendarSchedule::instance()->active();
        box->forceActiveFocus();
        QTest::keyClick(w, Qt::Key_Space);
        QCOMPARE(CalendarSchedule::instance()->active(), !on);
        QCOMPARE(app->liveRow(), 1);
        CalendarSchedule::instance()->setActive(on);
        w->close();

        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
        focusSlides();
        key(Qt::Key_Right);
        QCOMPARE(app->liveRow(), 2);
    }

    // The room sees the song over its own background, the lobby the loop: also where the Look has no Media layer.
    void announcementMediaHasItsOwnLayer()
    {
        const QString song = lib("Amazing Grace"), ann = lib("Blank Slides"), media = tmp->filePath("root/Media/");
        auto *s = Screens::instance();
        auto *act = Actions::instance();
        app->setCurrentPlaylist({});
        auto picture = [&](const char *name) { QVariantMap m = Actions::newAction("media"); m["file"] = media + name; return m; };
        const int at = cueOf(song, 0), first = cueOf(ann, 0);
        act->addToSlide(song, at, picture("blue.png"));
        act->addToSlide(ann, first, picture("red.png"));
        s->setDestination(ann, true);
        const QString screen = s->firstScreen("audience");
        const auto restore = qScopeGuard([&] {
            for (const char *l : {"media", "announcements"}) s->setLookLayer("live", screen, l, true);
            s->setDestination(ann, false);
            act->setSlideActions(song, at, {});
            act->setSlideActions(ann, first, {});
        });
        QQuickItem *p = item("preview");
        QVERIFY(p);
        auto corner = [&] { const QColor c = grabOf(p).pixelColor(3, 3); return QString(c.red() > 200 && c.blue() < 60 ? "red" : c.blue() > 200 && c.red() < 60 ? "blue" : c.name()); };
        select("Amazing Grace");
        click(tile(0));
        QTRY_COMPARE(corner(), QString("blue"));
        select("Blank Slides");
        click(tile(0));
        QCOMPARE(app->livePath(), song);
        QVERIFY(js("MediaEngine.current.source").toString().endsWith("blue.png"));
        QVERIFY(js("MediaEngine.announcement.source").toString().endsWith("red.png"));
        QTRY_COMPARE(corner(), QString("red"));
        s->setLookLayer("live", screen, "announcements", false);     // the room
        QTRY_COMPARE(corner(), QString("blue"));
        s->setLookLayer("live", screen, "announcements", true);      // the lobby
        s->setLookLayer("live", screen, "media", false);
        QTRY_COMPARE(corner(), QString("red"));
        s->setLookLayer("live", screen, "media", true);
        key(Qt::Key_F3);
        QVERIFY(app->mediaSource().isEmpty());
        QCOMPARE(corner(), QString("red"));
        key(Qt::Key_F7);
        QTRY_COMPARE(corner(), QString("#000000"));
    }

    void announcementsTransport()
    {
        const QString ff = QStandardPaths::findExecutable("ffmpeg"), f = tmp->filePath("lobby.mp4"), ann = lib("Blank Slides");
        if (ff.isEmpty()) QSKIP("ffmpeg is not installed");
        QProcess::execute(ff, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=red:s=320x180:r=25:d=20", "-pix_fmt", "yuv420p", f});
        QVERIFY(QFile::exists(f));
        auto *s = Screens::instance();
        auto *act = Actions::instance();
        QVariantMap video = Actions::newAction("media");
        video["file"] = f;
        const int first = cueOf(ann, 0);
        act->addToSlide(ann, first, video);
        s->setDestination(ann, true);
        const auto restore = qScopeGuard([&] { app->clearAll(); click(item("transport-media")); s->setDestination(ann, false); act->setSlideActions(ann, first, {}); });
        click(item("transport-announcements"));
        QVERIFY(!item("transportRow")->isVisible());        // no video: only previous and next
        QVERIFY(item("nextAnnouncement")->isVisible());
        app->setCurrentPlaylist({});
        select("Blank Slides");
        click(tile(0));
        QTRY_VERIFY(item("transportRow")->isVisible());
        QVERIFY(item("previousAnnouncement")->isVisible() && item("nextAnnouncement")->isVisible());
        auto value = [&] { return item("transportSlider")->property("value").toReal(); };
        QTRY_VERIFY(value() > 200);
        if (win->rendererInterface()->graphicsApi() != QSGRendererInterface::Software)     // which draws no video
            QTRY_VERIFY(grabOf(item("preview")).pixelColor(3, 3).red() > 200);
        QVERIFY(item("transportSlider")->property("to").toReal() > 19000);
        QTest::qWait(50);                                    // the row has its place
        click(item("playPause"));
        QTRY_VERIFY(!js("MediaEngine.announcementPlaying").toBool());
        const qreal at = value();
        QTest::qWait(300);
        QCOMPARE(value(), at);
        click(item("transportSlider"));                      // to the middle
        QTRY_VERIFY2(qAbs(value() - 10000) < 1500, qPrintable(QString::number(value())));
        QCOMPARE(js("MediaEngine.position").toInt(), 0);     // the presentation's transport has nothing
        click(item("playPause"));
        QTRY_VERIFY(js("MediaEngine.announcementPlaying").toBool());
        for (auto &x : *DocStore::instance()->get(ann)->mutable_cues(first)->mutable_actions())
            if (x.has_media()) { mediacue::set(&x, "out", 15.0); MediaEngine::instance()->refreshCue(x); }
        QTRY_COMPARE(item("transportSlider")->property("to").toReal(), 15000.0);   // to the out point, not the end of the file
        QTRY_VERIFY(item("transportLeft")->property("text").toString().startsWith("-0:0"));
        click(item("nextAnnouncement"));
        QTRY_COMPARE(s->announcementCue(), cueOf(ann, 1));
    }

    // A clicker works wherever the keyboard is: on an output window as on the main one.
    void outputWindowsRunTheShow()
    {
        auto *s = Screens::instance();
        app->setCurrentPlaylist({});
        select("It Is Well");
        click(tile(0));
        js("quickSearch.open()");       // a text field that had the keyboard before does not matter
        QTRY_VERIFY(js("typing").toBool());
        const QString screen = s->firstScreen("audience");
        s->toggleWindowedOutput(screen);
        auto closed = qScopeGuard([&] { s->toggleWindowedOutput(screen); win->requestActivate(); });
        const QString title = s->screen(screen)["name"].toString() + QString::fromUtf8(" — Windowed Output");
        QTRY_VERIFY(titled(title));
        QQuickWindow *w = titled(title);
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);
        for (const auto &[k, to] : {std::pair{Qt::Key_Space, 1}, {Qt::Key_PageDown, 2}, {Qt::Key_Right, 3}, {Qt::Key_Left, 2}, {Qt::Key_PageUp, 1}}) {
            QTest::keyClick(w, k);
            QVERIFY2(app->liveRow() == to, qPrintable(QKeySequence(k).toString() + " " + QString::number(app->liveRow())));
        }
        js("quickSearch.close()");
        QTRY_VERIFY(!js("quickSearch.visible").toBool());
        QTest::keyClick(w, Qt::Key_3);     // a slide number, then Enter
        QTest::keyClick(w, Qt::Key_Return);
        QCOMPARE(app->liveRow(), 2);
        const int row = app->liveRow();
        QTest::keyClick(w, Qt::Key_F2);
        QVERIFY(!app->slideLayer());
        // the user's own keys
        const QString macro = Macros::instance()->add("From the output");
        QSignalSpy ran(Macros::instance(), &Macros::triggered);
        KeyMap::instance()->assign("macro", macro, "From the output", "Ctrl+Shift+J");
        QTest::keyClick(w, Qt::Key_J, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(ran.size(), 1);
        KeyMap::instance()->reset("macro", macro);
        Macros::instance()->remove(macro);
        // nothing is edited from there, and only Show mode has these keys
        const int cues = DocStore::instance()->get(lib("It Is Well"))->cues_size();
        QTest::keyClick(w, Qt::Key_Delete);
        QCOMPARE(DocStore::instance()->get(lib("It Is Well"))->cues_size(), cues);
        click(tile(row));
        QCOMPARE(QGuiApplication::focusWindow(), w);
        win->setProperty("mode", "edit");
        QTest::keyClick(w, Qt::Key_Space);
        QTest::keyClick(w, Qt::Key_Right);
        QCOMPARE(app->liveRow(), row);
        win->setProperty("mode", "show");
        closed.dismiss();
        s->toggleWindowedOutput(screen);
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
    }

    // U1: results of Quick Search go into a playlist with the mouse; the search and the main window stay in use
    void searchResultsDragIntoAPlaylist()
    {
        const QString other = app->createPlaylist("Evening"), open = app->createPlaylist("Morning");
        app->setCurrentPlaylist(open);
        app->addToPlaylist(lib("It Is Well"));
        app->addToPlaylist(lib("Amazing Grace"));
        app->setSelectedItem(0);
        QQuickItem *detail = item("detailList");
        QTRY_COMPARE(detail->property("count").toInt(), 2);
        js("App.trigger('" + lib("It Is Well") + "', 0)");
        QCOMPARE(app->liveRow(), 0);
        auto names = [&] { QStringList l; for (const auto &i : app->playlistItems()) l << i.toMap()["name"].toString(); return l; };

        key(Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(js("quickSearch.opened").toBool());
        QTRY_VERIFY(js("typing").toBool());
        for (QChar c : QString("toplady")) QTest::keyClick(win, c.toLatin1());
        QQuickItem *list = item("quickSearchList");
        QTRY_COMPARE(list->property("count").toInt(), 1);
        key(Qt::Key_Space);
        key(Qt::Key_Tab);
        key(Qt::Key_Right);
        QCOMPARE(app->liveRow(), 0);   // typing does not run the show
        const int cues = cuesOnDisk(lib("It Is Well"));
        key(Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(DocStore::instance()->get(lib("It Is Well"))->cues_size(), cues);   // nor edit the slides behind
        QCOMPARE(item("quickSearchField")->property("text").toString(), QString("toplady "));
        QTRY_COMPARE(list->property("count").toInt(), 1);

        auto row = [](QQuickItem *view, int i) { QQuickItem *r = nullptr; QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i)); return r; };
        auto center = [](QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); };
        auto drag = [&](QPoint to) {
            const QPoint from = center(row(list, 0));
            QTest::mousePress(win, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 10; ++i) { QTest::mouseMove(win, from + (to - from) * i / 10); QTest::qWait(10); }   // the drag follows in posted events
            QTest::mouseRelease(win, Qt::LeftButton, {}, to);
        };
        QTRY_VERIFY(row(detail, 1) && row(list, 0));
        const QStringList was = names();
        drag(center(row(detail, 1)));   // a position in the open playlist
        QTRY_COMPARE(names().size(), 3);
        const QStringList want{was[0], DocStore::instance()->name(lib("Rock Of Ages (Toplady)")), was[1]};
        QTRY_COMPARE(names(), want);
        QVERIFY(js("quickSearch.opened").toBool());
        QQuickItem *outline = item("outlineList");
        QVERIFY(QMetaObject::invokeMethod(outline, "positionViewAtEnd"));   // earlier tests leave playlists
        QTRY_VERIFY(labelled("Evening", outline) && outline->contains(outline->mapFromScene(center(labelled("Evening", outline)))));
        drag(center(labelled("Evening", outline)));   // the name of another one
        QTRY_COMPARE(js("App.playlists.find(p => p.uuid === '" + other + "').count").toInt(), 1);
        drag(center(row(list, 0)) + QPoint(0, 60));   // let go over the search
        QCOMPARE(names(), want);

        // right click: Add to Playlist
        QTest::mouseClick(win, Qt::RightButton, {}, center(row(list, 0)));
        const char *menu = R"((function() { for (const o of quickSearch.contentData) if (o && o.hasOwnProperty("path") && o.popup) return o })())";
        QTRY_VERIFY(js(QString(menu) + ".opened").toBool());
        QVERIFY(js(QString(R"((function(m) { const add = m.itemAt(1).subMenu
            for (let i = 0; i < add.count; ++i) if (add.itemAt(i).text === "Evening") { add.itemAt(i).triggered(); return true }
            return false })(%1))").arg(menu)).toBool());
        QCOMPARE(js("App.playlists.find(p => p.uuid === '" + other + "').count").toInt(), 2);
        key(Qt::Key_Escape);   // closes the menu only
        QTRY_VERIFY(!js(QString(menu) + ".visible").toBool());
        QVERIFY(js("quickSearch.opened").toBool());
        QTRY_VERIFY(js("typing").toBool());

        // the main window is in use: a click there takes the keys, Ctrl+F gives them back
        click(tile(0));
        QVERIFY(!js("typing").toBool());
        key(Qt::Key_Right);
        QCOMPARE(app->liveRow(), 1);
        QTest::mouseClick(win, Qt::LeftButton, {}, center(row(list, 0)));
        key(Qt::Key_Space);
        QCOMPARE(app->liveRow(), 1);
        click(tile(1));
        key(Qt::Key_F, Qt::ControlModifier);
        QVERIFY(js("typing").toBool());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!js("quickSearch.visible").toBool());
        app->deletePlaylist(open);
        app->deletePlaylist(other);
        app->setCurrentPlaylist({});
    }

    // F2: the units of a countdown, chosen in the slide editor, the Stage Editor and a message
    void timerFormats()
    {
        const QString timer = js("Timers.add('Service')").toString();   // 5:00, not running
        auto choose = [&](QQuickItem *from, const QString &unit, int style) {   // as a pick from the list does
            QQuickItem *box = item("timerFormat_" + unit, from);
            QVERIFY(box);
            QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, style)));
        };
        auto sample = [&](QQuickItem *from) { auto *i = item("timerFormatSample", from); return i ? i->property("text").toString().section(' ', 0, 0) : QString(); };

        const QString f = lib("Plain Song");
        select("Plain Song");
        win->setProperty("mode", "edit");
        js("editor.cue = 0");
        js("EditorOps.selection = [0]");
        QTRY_VERIFY(js("EditorOps.props.selected").toInt() > 0);
        const int steps = 7;   // edits below, undone at the end
        js("EditorOps.setProp('link', 'timer')");
        js("EditorOps.setProp('link.timer', 'Service')");
        auto link = [](const rv::data::Presentation &p) {
            for (const auto &e : pro::slideOf(p.cues(0))->base_slide().elements())
                for (const auto &d : e.data_links()) if (d.has_timer_text()) return d.timer_text();
            return rv::data::Slide::Element::DataLink::TimerText();
        };
        auto shown = [&] {
            auto s = pro::slideOf(DocStore::instance()->get(f)->cues(0))->base_slide();
            StageLayouts::resolve(&s, false, true);
            return pro::slideText(s);
        };
        QVERIFY(!link(*DocStore::instance()->get(f)).has_timer_format());   // looking at it stores nothing
        QVERIFY2(shown().contains("00:05:00"), qPrintable(shown()));
        QQuickItem *edit = nullptr;
        QTRY_VERIFY((edit = labelled("Linked Text", win->contentItem())));
        edit = edit->parentItem()->parentItem();
        QTRY_COMPARE(sample(edit), QString("01:15:00"));
        choose(edit, "hour", 0);
        choose(edit, "minute", 0);
        choose(edit, "second", 1);
        QTRY_COMPARE(sample(edit), QString("4500"));
        QVERIFY2(shown().contains("300") && !shown().contains(':'), qPrintable(shown()));
        choose(edit, "second", 0);   // refused: nothing would be left
        QCOMPARE(sample(edit), QString("4500"));
        QCOMPARE(item("timerFormat_second", edit)->property("currentIndex").toInt(), 1);
        js("EditorOps.setProp('link.triggers', '10:00 yellow')");
        QVERIFY(DocStore::instance()->save(f));
        rv::data::Presentation disk;
        QVERIFY(pro::loadPresentation(f, disk));
        QCOMPARE(int(link(disk).timer_format().minute()), 0);
        QCOMPARE(int(link(disk).timer_format().second()), 1);
        QCOMPARE(link(disk).color_triggers_size(), 1);
        for (int i = 0; i < steps; ++i) js("EditorOps.undo()");
        js("EditorOps.selection = []");
        win->setProperty("mode", "show");

        js("Screens.openWindow('stageEditor')");
        QTRY_VERIFY(titled("Stage Editor"));
        QQuickWindow *w = titled("Stage Editor");
        const QString l = js("StageLayouts.addLayout('blank', 'Count')").toString();
        js("StageLayouts.addObject('" + l + "', 'timer')");
        js("StageLayouts.addObject('" + l + "', 'videoCountdown')");
        QVERIFY(QQmlProperty::write(w, "sel", l));
        QTRY_COMPARE(sample(w->contentItem()), QString("01:15:00"));
        choose(w->contentItem(), "hour", 3);
        QTRY_COMPARE(sample(w->contentItem()), QString("1:15:00"));
        w->setProperty("elIdx", 1);
        choose(w->contentItem(), "millisecond", 1);
        QTRY_COMPARE(sample(w->contentItem()), QString("1:15:00.0"));
        js("StageLayouts.removeLayout('" + l + "')");
        w->close();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));

        const QString m = js("Messages.add('Start')").toString();
        js("Messages.setText('" + m + "', 'In {Service}')");
        QCOMPARE(js("Messages.preview('" + m + "')").toString(), QString("In 5:00"));
        js("Messages.setTokenValue('" + m + "', 'Service', '5:00')");
        js("Messages.setTokenFormat('" + m + "', 'Service', 'minute', 0)");
        QCOMPARE(js("Messages.preview('" + m + "')").toString(), QString("In 300"));
        js("Messages.setTokenValue('" + m + "', 'Service', '')");   // without the duration the format stays
        QCOMPARE(js("Messages.preview('" + m + "')").toString(), QString("In 300"));
        js("Messages.remove('" + m + "')");
        js("Timers.remove('" + timer + "')");
    }

    void linkedObjectOptions()
    {
        auto choose = [&](QQuickItem *from, const QString &key, int i) {   // as a pick from the list does
            QQuickItem *box = item("linkOption_" + key, from);
            QVERIFY2(box && box->isVisible(), qPrintable(key));
            QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, i)));
        };
        const QString pl = app->createPlaylist("Headers");
        app->setCurrentPlaylist(pl);
        app->addHeader("Welcome", Qt::blue);
        app->addToPlaylist(lib("It Is Well"));
        app->addHeader("Sermon", Qt::red);
        const int n = int(pro::slidesInOrder(*DocStore::instance()->get(lib("It Is Well"))).size());
        app->setSelectedItem(1);
        QTRY_VERIFY(tile(1));
        click(tile(1));
        QCOMPARE(app->liveRow(), 1);

        js("Screens.openWindow('stageEditor')");
        QTRY_VERIFY(titled("Stage Editor"));
        QQuickWindow *w = titled("Stage Editor");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QString l = js("StageLayouts.addLayout('blank', 'Options')").toString();
        for (const char *k : {"slideCount", "videoCountdown", "presentation", "playbackMarker", "playlistHeader", "nextPlaylistHeader"}) js("StageLayouts.addObject('" + l + "', '" + k + "')");
        QVERIFY(QQmlProperty::write(w, "sel", l));
        auto object = [&](int i) { return StageLayouts::instance()->layout(l)->slide().elements(i); };
        auto text = [&](int i) {
            auto slide = StageLayouts::instance()->layout(l)->slide();
            StageLayouts::resolve(&slide);
            return rtf::toPlainText(QByteArray::fromStdString(slide.elements(i).element().text().rtf_data())).trimmed();
        };
        const std::string untouched = StageLayouts::instance()->layout(l)->SerializeAsString();
        QTRY_VERIFY(item("linkOption_count", w->contentItem()));
        QCOMPARE(item("linkOption_count", w->contentItem())->property("displayText").toString(), QString("Current"));
        QCOMPARE(text(0), QString("2"));
        QCOMPARE(StageLayouts::instance()->layout(l)->SerializeAsString(), untouched);   // looking at it stores nothing
        choose(w->contentItem(), "count", 1);
        QCOMPARE(text(0), QString::number(n - 2));
        choose(w->contentItem(), "count", 2);
        QCOMPARE(text(0), QString::number(n));
        choose(w->contentItem(), "count", 0);
        QCOMPARE(text(0), QString("2"));
        QTRY_COMPARE(item("linkOption_count", w->contentItem())->property("displayText").toString(), QString("Current"));
        shot(w, "stage-options");
        w->setProperty("elIdx", 1);
        choose(w->contentItem(), "source", 1);
        QCOMPARE(int(object(1).data_links(0).video_countdown().video_countdown_source()), 1);
        w->setProperty("elIdx", 2);
        QCOMPARE(text(2), QString("It Is Well"));
        choose(w->contentItem(), "source", 1);
        QCOMPARE(text(2), Screens::instance()->announcementPath().isEmpty() ? QString() : DocStore::instance()->name(Screens::instance()->announcementPath()));
        w->setProperty("elIdx", 3);
        QTRY_VERIFY(item("linkOption_markerText", w->contentItem()));
        choose(w->contentItem(), "marker", 4);
        QTRY_VERIFY(item("linkText_markerName", w->contentItem()));
        choose(w->contentItem(), "markerText", 1);
        QVERIFY(object(3).data_links(0).playback_marker_text().has_time());
        js("StageLayouts.setElementProp('" + l + "', 0, 'link.count', 55)");   // not one of the choices
        QCOMPARE(text(0), QString("2"));
        QCOMPARE(text(4), QString("Welcome"));
        QCOMPARE(text(5), QString("Sermon"));
        app->setCurrentPlaylist({});   // the live playlist counts, not the one that is open
        QCOMPARE(text(4), QString("Welcome"));
        QCOMPARE(text(5), QString("Sermon"));
        js("StageLayouts.removeLayout('" + l + "')");
        w->close();
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
        app->clearAll();
        app->setCurrentPlaylist({});
        app->deletePlaylist(pl);

        // the same on a slide
        const QString f = lib("Plain Song");
        select("Plain Song");
        win->setProperty("mode", "edit");
        js("editor.cue = 0");
        js("EditorOps.selection = [0]");
        QTRY_VERIFY(js("EditorOps.props.selected").toInt() > 0);
        js("EditorOps.setProp('link', 'slideCount')");
        QTRY_VERIFY(item("linkOption_count") && item("linkOption_count")->isVisible());
        choose(win->contentItem(), "count", 1);
        bool stored = false;
        for (const auto &e : pro::slideOf(DocStore::instance()->get(f)->cues(0))->base_slide().elements())
            for (const auto &d : e.data_links()) stored = stored || d.slide_count().slidecountsourcetype() == rv::data::Slide::Element::DataLink::SlideCount::SLIDE_COUNT_SOURCE_TYPE_REMAINING;
        QVERIFY(stored);
        js("EditorOps.undo()");
        js("EditorOps.undo()");
        js("EditorOps.selection = []");
        win->setProperty("mode", "show");
    }

    void keysForLooksAndStageLayouts()
    {
        auto *s = Screens::instance();
        auto *keys = KeyMap::instance();
        app->setCurrentPlaylist({});
        select("It Is Well");
        const QString was = s->liveLook(), look = s->addLook("Camera"), layout = js("StageLayouts.addLayout('blank', 'Band / 2')").toString();
        const QString screen = s->addScreen("stage"), id = screen.toUpper() + '.' + layout.toUpper();
        QVERIFY(!screen.isEmpty());
        const QString first = StageLayouts::instance()->layoutFor(screen);
        QVERIFY(first != layout);
        auto row = [&](const QString &kind, const QString &id) { for (const auto &t : keys->targets()) if (t.toMap()["kind"] == kind && t.toMap()["id"] == id) return t.toMap(); return QVariantMap(); };
        QCOMPARE(row("look", look)["name"].toString(), QString::fromUtf8("Look ▸ Camera"));
        QVERIFY(row("stageLayout", id)["name"].toString().endsWith(QString::fromUtf8(" ▸ Band / 2")));

        // recorded in the window
        js("keyMappings.show()");
        auto *w = win->findChild<QQuickWindow *>("keyMappings");
        QVERIFY(w && QTest::qWaitForWindowActive(w));
        auto *l = w->findChild<QQuickItem *>("keyList");
        w->setProperty("filter", QString::fromUtf8("Look ▸ Camera"));
        QTRY_COMPARE(l->property("count").toInt(), 1);
        QTest::mouseDClick(w, Qt::LeftButton, {}, l->mapToScene(QPointF(30, 10)).toPoint());
        QTRY_VERIFY(w->isActive() && w->activeFocusItem() && w->activeFocusItem()->objectName() == "keyRecorder");
        QTest::keyClick(w, Qt::Key_K, Qt::ControlModifier | Qt::AltModifier);
        QTest::keyClick(w, Qt::Key_Return);
        QCOMPARE(keys->sequence("look", look).toString(), QString("Ctrl+Alt+K"));
        keys->assign("stageLayout", id, "Stage ▸ Band / 2", "Ctrl+Alt+J");
        QTest::keyClick(w, Qt::Key_K, Qt::ControlModifier | Qt::AltModifier);   // not from a tool window
        QCOMPARE(s->liveLook(), was);
        w->setProperty("filter", "");
        js("keyMappings.close()");
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
        focusSlides();

        s->renameLook(look, "Cameras");
        key(Qt::Key_K, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(s->liveLook(), look);
        key(Qt::Key_J, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(StageLayouts::instance()->layoutFor(screen), layout);

        // from an output window
        s->makeLookLive(was);
        s->setStageLayout(screen, first);
        const QString audience = s->firstScreen("audience");
        s->toggleWindowedOutput(audience);
        const QString title = s->screen(audience)["name"].toString() + QString::fromUtf8(" — Windowed Output");
        QTRY_VERIFY(titled(title));
        QQuickWindow *out = titled(title);
        out->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), out);
        QTest::keyClick(out, Qt::Key_K, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(s->liveLook(), look);
        QTest::keyClick(out, Qt::Key_J, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(StageLayouts::instance()->layoutFor(screen), layout);
        QSignalSpy quit(qmlEngine(win), &QQmlEngine::quit);
        QTest::keyClick(out, Qt::Key_W, Qt::ControlModifier);   // Close Window neither ends the show nor takes the output away
        QCoreApplication::processEvents();
        QCOMPARE(quit.count(), 0);
        QVERIFY(out->isVisible());
        s->toggleWindowedOutput(audience);
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);

        // gone: shown as missing, and the key does nothing
        s->makeLookLive(was);
        s->removeLook(look);
        js("StageLayouts.removeLayout('" + layout + "')");
        QVERIFY(row("look", look)["missing"].toBool());
        QVERIFY(row("stageLayout", id)["missing"].toBool());
        QCOMPARE(row("stageLayout", id)["name"].toString(), QString::fromUtf8("Stage Layout ▸ Stage ▸ Band / 2"));
        key(Qt::Key_K, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(s->liveLook(), was);
        js("keyMappings.show()");
        QTRY_VERIFY(labelled(QString::fromUtf8("Look ▸ Camera (missing)"), w->contentItem()) || (w->setProperty("filter", "Camera"), false));
        js("keyMappings.filter = ''; keyMappings.close()");
        keys->reset("look", look);
        keys->reset("stageLayout", id);
        QVERIFY(row("look", look).isEmpty());
        s->removeScreen(screen);
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }

    void networkApiAnnouncementsTransport()
    {
        auto *net = NetworkApi::instance();
        auto call = [&](const QByteArray &method, const QByteArray &path, const QByteArray &body = {}, const QByteArray &extra = "X-OpenPresenter-Request: 1\r\n") {
            return net->handle(method + " /v1/transport/" + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\n" + extra, body);
        };
        auto now = [&] { return QJsonDocument::fromJson(call("GET", "announcements/current").body).object(); };
        QCOMPARE(now()["is_playing"].toBool(true), false);
        QCOMPARE(call("GET", "announcements/time").body.toDouble(), 0.0);
        for (const char *layer : {"announcement", "props", "x"}) for (const char *what : {"/current", "/play", "/time"}) QCOMPARE(call("GET", QByteArray(layer) + what).status, 404);
        QCOMPARE(call("GET", "announcements/x").status, 404);
        QCOMPARE(call("GET", "announcements/skip_forward/nan").status, 404);
        QCOMPARE(call("GET", "announcements/play", {}, {}).status, 403);           // as its neighbours: a web page cannot do it
        const auto open = qScopeGuard([&] { net->setPassword({}); });
        net->setPassword("sesame");
        QCOMPARE(call("GET", "announcements/current").status, 401);
        QCOMPARE(call("GET", "announcements/play").status, 401);
        QCOMPARE(call("GET", "announcements/current", {}, "Authorization: Basic " + QByteArray("x:sesame").toBase64() + "\r\n").status, 200);
        net->setPassword({});

        const QString ff = QStandardPaths::findExecutable("ffmpeg"), f = tmp->filePath("lobby-api.mp4"), ann = lib("Blank Slides");
        if (ff.isEmpty()) QSKIP("ffmpeg is not installed");
        QProcess::execute(ff, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=red:s=320x180:r=25:d=20", "-pix_fmt", "yuv420p", f});
        QVERIFY(QFile::exists(f));
        QVariantMap video = Actions::newAction("media");
        video["file"] = f;
        const int first = cueOf(ann, 0);
        Actions::instance()->addToSlide(ann, first, video);
        Screens::instance()->setDestination(ann, true);
        const auto restore = qScopeGuard([&] { app->clearAll(); Screens::instance()->setDestination(ann, false); Actions::instance()->setSlideActions(ann, first, {}); });
        app->trigger(ann, first);
        QTRY_VERIFY(now()["is_playing"].toBool());
        QCOMPARE(now()["name"].toString(), QString("lobby-api"));                  // no path
        QTRY_VERIFY(now()["duration"].toDouble() > 19);
        QCOMPARE(call("GET", "announcements/pause").status, 204);
        QTRY_VERIFY(!now()["is_playing"].toBool());
        QCOMPARE(call("PUT", "announcements/time", "10").status, 204);
        QTRY_VERIFY(qAbs(call("GET", "announcements/time").body.toDouble() - 10) < 1);
        QCOMPARE(call("GET", "announcements/skip_backward/5").status, 204);
        QTRY_VERIFY(qAbs(call("GET", "announcements/time").body.toDouble() - 5) < 1);
        QCOMPARE(call("GET", "presentation/time").body.toDouble(), 0.0);           // the other layer has nothing
        QCOMPARE(call("GET", "announcements/play").status, 204);
        QTRY_VERIFY(now()["is_playing"].toBool());
    }

    void deletingAPlaylistAsks()
    {
        auto has = [&](const QString &u) { for (const auto &p : app->playlists()) if (p.toMap()["uuid"] == u) return true; return false; };
        QObject *dialog = win->findChild<QObject *>("deletePlaylistDialog");
        QVERIFY(dialog);
        auto remove = [&](const QString &u) {   // the Delete of the context menu
            js("(function() { for (const o of library.resources) if (o.popup && o.hasOwnProperty('uuid') && o.hasOwnProperty('folder')) { o.uuid = '" + u + "'; "
               "for (let i = 0; i < o.count; ++i) { const it = o.itemAt(i); if (it && it.text === 'Delete') it.triggered() } } })()");
        };
        const QString empty = app->createPlaylist("Nothing in it");
        remove(empty);
        QVERIFY(!has(empty) && !dialog->property("visible").toBool());

        const QString folder = app->createPlaylist("Year %1", true), pl = app->createPlaylist("Easter <b>%1</b>", false, folder);
        app->addToPlaylist(lib("It Is Well"), -1, pl);
        app->addToPlaylist(lib("Holy Holy Holy"), -1, pl);
        remove(pl);
        QVERIFY(has(pl));
        QTRY_VERIFY(dialog->property("opened").toBool());
        QCOMPARE(dialog->property("text").toString(), QString::fromUtf8("Delete the playlist “Easter <b>%1</b>”? Items: 2."));
        shot(win, "delete-playlist");
        QMetaObject::invokeMethod(dialog, "reject");
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(app->itemsOf(pl).size(), 2);
        remove(folder);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QCOMPARE(dialog->property("text").toString(), QString::fromUtf8("Delete the folder “Year %1”? Playlists: 1, items: 2."));
        QMetaObject::invokeMethod(dialog, "accept");
        QVERIFY(!has(folder) && !has(pl));
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }

    void renamedPresentationStaysInItsPlaylists()
    {
        const QString f = lib("It Is Well"), before = app->currentPlaylist(), g = QFileInfo(f).dir().filePath("It Is Well (new).pro");
        app->clearAll();
        const QString a = app->createPlaylist("Rename A"), folder = app->createPlaylist("Rename folder", true), b = app->createPlaylist("Rename B", false, folder);
        app->addToPlaylist(lib("Holy Holy Holy"), -1, a);
        app->addToPlaylist(f, -1, a);
        app->addToPlaylist(f, -1, b);
        app->setCurrentPlaylist(b);
        app->renamePlaylistItem(0, "Closing song");   // a name of its own stays
        app->setCurrentPlaylist(a);
        app->setPlaylistItemArrangement(1, "-");
        QVERIFY(js("LibraryOps.saveAsPlaylistTemplate('" + a + "')").toBool());
        const QString copy = js("LibraryOps.newPlaylistFromTemplate('Rename A')").toString();   // the name is taken
        QCOMPARE(js("App.playlists.find(p => p.uuid === '" + copy + "').name").toString(), QString("Rename A 2"));
        app->deletePlaylist(copy);
        app->setCurrentPlaylist(a);
        const QVariantMap was = app->itemsOf(a)[1].toMap();

        app->setSelectedItem(1);
        const auto order = pro::slidesInOrder(*DocStore::instance()->get(f), app->itemArrangement(1));
        app->trigger(f, order[1].cueIndex, 1, 1);
        const int slide = app->liveSlide();
        const QString text = app->liveText();
        // the slide layers, by what they have done so far: a new name must not play a transition
        auto fronts = [&] { return js("(function walk(i) { let r = ''; if (i.hasOwnProperty('shaderMode')) r += i.front + (i.progress < 1 ? '~' : '') + ' '; for (const c of i.children) r += walk(c); return r })(win.contentItem)").toString(); };
        QTRY_VERIFY(!fronts().isEmpty() && !fronts().contains('~'));
        const QString front = fronts();

        QVERIFY(app->renamePresentation(f, "It Is Well (new)"));
        QVERIFY(QFile::exists(g) && !QFile::exists(f));
        const QVariantMap now = app->itemsOf(a)[1].toMap();
        QCOMPARE(now["path"].toString(), g);
        QCOMPARE(now["name"].toString(), QString("It Is Well (new)"));
        for (const char *k : {"uuid", "arrangement", "missing"}) QCOMPARE(now[k], was[k]);
        QCOMPARE(app->itemsOf(b)[0].toMap()["path"].toString(), g);
        QCOMPARE(app->itemsOf(b)[0].toMap()["name"].toString(), QString("Closing song"));
        // still on air, the same slide, and the show goes on from it
        QCOMPARE(app->livePath(), g);
        QCOMPARE(Screens::instance()->audiencePath(), g);
        QCOMPARE(app->liveSlide(), slide);
        QCOMPARE(app->liveText(), text);
        QCOMPARE(app->liveItem(), 1);
        QCOMPARE(app->selectedPath(), g);
        QTest::qWait(50);
        QCOMPARE(fronts(), front);
        app->next();
        QCOMPARE(app->liveRow(), 2);
        // on disk, and in the template
        rv::data::PlaylistDocument d;
        QVERIFY(pro::loadPlaylist(tmp->filePath("root/Playlists/Library"), d));
        const std::string all = d.SerializeAsString(), in = QFileInfo(f).dir().dirName().toStdString();
        QVERIFY(all.find(in + "/It Is Well (new).pro") != std::string::npos);
        QVERIFY(all.find(in + "/It Is Well.pro") == std::string::npos);   // the song of the same name in another library stays
        const QString c = js("LibraryOps.newPlaylistFromTemplate('Rename A')").toString();
        QCOMPARE(app->itemsOf(c)[1].toMap()["path"].toString(), g);

        // the same name is not "… 2", and nothing comes back under the old one
        QVERIFY(app->renamePresentation(g, "It Is Well (new)"));
        QVERIFY(QFile::exists(g));
        QVERIFY(app->renamePresentation(g, "It Is Well"));
        QVERIFY(QFile::exists(f) && !QFile::exists(g));
        QCOMPARE(app->itemsOf(a)[1].toMap()["path"].toString(), f);
        app->clearAll();
        for (const QString &p : {a, folder, c}) app->deletePlaylist(p);
        app->setCurrentPlaylist(before);
    }

    void filterHidesPlaylistItems()
    {
        const QString before = app->currentPlaylist(), pl = app->createPlaylist("Filtered");
        app->setCurrentPlaylist(pl);
        for (const char *n : {"Holy Holy Holy", "It Is Well", "Amazing Grace"}) app->addToPlaylist(lib(n));
        js("library.selectPlaylist('" + pl + "')");
        QQuickItem *list = item("detailList"), *field = item("libraryFilter");
        QVERIFY(list && field);
        QTRY_COMPARE(list->property("count").toInt(), 3);
        auto row = [&](int i) { QQuickItem *r = nullptr; QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i)); return r; };
        field->setProperty("text", "WELL");
        QTRY_VERIFY(row(0) && !row(0)->isVisible() && row(1) && row(1)->isVisible() && row(2) && !row(2)->isVisible());
        QTRY_COMPARE(row(1)->y(), 0.0);
        click(row(1));
        QCOMPARE(app->selectedItem(), 1);   // its place in the playlist
        shot(win, "playlist-filter");
        field->setProperty("text", "");
        QTRY_VERIFY(row(0) && row(0)->isVisible() && row(2) && row(2)->isVisible());
        app->deletePlaylist(pl);
        app->setCurrentPlaylist(before);
    }

    void missingMediaIsMarkedAndRelinked()
    {
        const QString f = lib("Holy Holy Holy"), gone = tmp->filePath("gone.png"), found = tmp->filePath("found here.png"), song = tmp->filePath("gone.mp3");
        QImage i(64, 36, QImage::Format_RGB32);
        i.fill(Qt::red);
        QVERIFY(i.save(gone));
        QFile(song).open(QIODevice::WriteOnly);
        select("Holy Holy Holy");
        useMaster(f);
        const int c0 = cueOf(f, 0), c1 = cueOf(f, 1), c2 = cueOf(f, 2);
        const auto restore = qScopeGuard([&] { for (int c : {c0, c1, c2}) Actions::instance()->setSlideActions(f, c, {}); });
        QVariantMap picture = Actions::newAction("media"), audio = Actions::newAction("audio");
        picture["file"] = gone;
        audio["file"] = song;
        Actions::instance()->addToSlide(f, c0, picture);
        Actions::instance()->addToSlide(f, c1, picture);
        Actions::instance()->addToSlide(f, c2, audio);
        auto badge = [&](int row) { auto *b = item("missingBadge", tile(row)); return b && b->isVisible(); };
        QVERIFY(!badge(0) && !badge(2));
        QVERIFY(QFile::rename(gone, found) && QFile::rename(song, song + ".away"));
        DocStore::instance()->touch(f);
        QTRY_VERIFY(badge(0) && badge(1) && badge(2));
        shot(win, "missing-media");
        auto *m = MediaPlaylists::instance();
        QCOMPARE(m->missingMedia(f, c0), (QVariantList{QVariantMap{{"name", "gone.png"}, {"kind", "image"}}}));
        QCOMPARE(m->missingMedia(f, c2)[0].toMap()["kind"].toString(), QString("audio"));
        QVERIFY(!m->relinkMedia(f, c2, found));        // a picture is no audio
        QVERIFY(!m->relinkMedia(f, c0, tmp->filePath("nothing.png")));
        QVERIFY(m->relinkMedia(f, c0, QUrl::fromLocalFile(found).toString()));
        QTRY_VERIFY(!badge(0) && !badge(1) && badge(2));   // every slide that used it
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(f, p));
        QCOMPARE(pro::resolveUrl(pro::mediaActions(p.cues(c1))[0]->media().element().url()), found);
        QVERIFY(!m->relinkMedia(f, c0, found));        // nothing missing any more
    }

    // a shortcut changes the view while the cursor is in a text field of the old one
    void hiddenFieldsLoseTheKeyboard()
    {
        const QString f = lib("Holy Holy Holy");
        select("Holy Holy Holy");
        useMaster(f);
        app->trigger(f, cueOf(f, 0), 0);
        const QString text = app->liveText();
        js("win.setMode('reflow')");
        auto field = [&]() -> QQuickItem * {
            QQuickItem *list = item("reflowList"), *b = nullptr;
            if (list) QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, b), Q_ARG(int, 0));
            return b ? b->property("editor").value<QQuickItem *>() : nullptr;
        };
        QTRY_VERIFY(field() && field()->isVisible());
        QTest::qWait(50);                                    // the view takes the focus when it opens
        field()->forceActiveFocus();
        QVERIFY(win->property("typing").toBool());
        key(Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(win->property("mode").toString(), QString("show"));
        QVERIFY(!win->property("typing").toBool());
        key(Qt::Key_Space);
        QCOMPARE(app->liveRow(), 1);
        QCOMPARE(pro::slideText(DocStore::instance()->slide(f, cueOf(f, 0))->base_slide()), text);

        // slide notes: saved, and for their own slide
        js("grid.selectedRow = 0; editor.cue = grid.currentCue; win.setMode('edit')");
        QTRY_VERIFY(item("editorNotes") && item("editorNotes")->isVisible());
        auto *notes = item("editorNotes");
        notes->forceActiveFocus();
        for (char c : QByteArray("slowly")) QTest::keyClick(win, c);
        key(Qt::Key_S, Qt::ControlModifier);
        QVERIFY(!win->property("typing").toBool());
        QCOMPARE(rtf::toPlainText(QByteArray::fromStdString(DocStore::instance()->slide(f, cueOf(f, 0))->notes().rtf_data())), QString("slowly"));
        QVERIFY(DocStore::instance()->slide(f, cueOf(f, 0))->notes().rtf_data().find("\\fs24") != std::string::npos);   // a size that can be read
        key(Qt::Key_Space);
        QCOMPARE(app->liveRow(), 2);
        key(Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(rtf::toPlainText(QByteArray::fromStdString(DocStore::instance()->slide(f, cueOf(f, 0))->notes().rtf_data())).isEmpty());
        app->clearAll();
    }

    void notesStayWhenAnotherSongIsChosen()
    {
        const QString f = lib("Amazing Grace");
        select("Amazing Grace");
        js("grid.selectedRow = 0; win.setMode('edit')");
        const auto back = qScopeGuard([this] { js("win.setMode('show')"); });
        QTRY_VERIFY(item("editorNotes") && item("editorNotes")->isVisible());
        auto text = [&](int row) { return rtf::toPlainText(QByteArray::fromStdString(DocStore::instance()->slide(f, cueOf(f, row))->notes().rtf_data())); };
        js(QString("editor.cue = %1").arg(cueOf(f, 0)));
        item("editorNotes")->forceActiveFocus();
        for (char c : QByteArray("capo")) QTest::keyClick(win, c);
        js(QString("editor.cue = %1").arg(cueOf(f, 1)));
        QCOMPARE(text(0), QString("capo"));
        QCOMPARE(text(1), QString());
        // a new slide by its shortcut, in the middle of the typing
        js(QString("editor.cue = %1").arg(cueOf(f, 0)));
        item("editorNotes")->forceActiveFocus();
        key(Qt::Key_End, Qt::ControlModifier);
        for (char c : QByteArray(" two")) QTest::keyClick(win, c);
        const int slides = DocStore::instance()->get(f)->cues_size();
        key(Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(DocStore::instance()->get(f)->cues_size(), slides + 1);
        QCOMPARE(text(0), QString("capo two"));
        js("EditorOps.undo('" + f + "')");
        QTRY_COMPARE(DocStore::instance()->get(f)->cues_size(), slides);
        js(QString("editor.cue = %1").arg(cueOf(f, 1)));
        item("editorNotes")->forceActiveFocus();
        for (char c : QByteArray("soft")) QTest::keyClick(win, c);
        select("It Is Well");
        QCOMPARE(text(1), QString("soft"));
        QVERIFY(item("editorNotes")->property("text").toString().isEmpty());
        for (int r : {0, 1}) js(QString("EditorOps.path = '%1'; EditorOps.cue = %2; EditorOps.setProp('slide.notes', '')").arg(f).arg(cueOf(f, r)));
    }

    void playlistItemsKeepTheirSong()
    {
        const QString own = app->currentLibrary(), list = app->currentPlaylist();
        QVERIFY(QDir().mkpath(app->libraryDir("Twin")));
        const QString twin = app->libraryDir("Twin") + "/Amazing Grace.pro";
        QVERIFY(QFile::copy(lib("Amazing Grace"), twin));
        const QString id = app->createPlaylist("Twins");
        app->setProperty("currentPlaylist", id);
        app->addToPlaylist(twin);
        auto first = [&] { return app->playlistItems().value(0).toMap(); };
        QCOMPARE(first()["path"].toString(), twin);
        QVERIFY(js("LibraryOps.renameLibrary('Twin', 'Twin B')").toBool());
        const QString moved = app->libraryDir("Twin B") + "/Amazing Grace.pro";
        QCOMPARE(first()["path"].toString(), moved);
        QVERIFY(QFile::rename(moved, moved + ".away"));      // as after Delete
        QVERIFY(first()["missing"].toBool());
        QVERIFY(QFile::rename(moved + ".away", moved));
        QCOMPARE(first()["path"].toString(), moved);
        // from another computer: by name, first in the library it names
        rv::data::URL url;
        url.set_absolute_string("file:///elsewhere/ProPresenter/Libraries/Twin%20B/Amazing%20Grace.pro");
        QCOMPARE(app->documentOf(url), moved);
        url.set_absolute_string("file:///elsewhere/ProPresenter/Libraries/Gone/Amazing%20Grace.pro");
        QCOMPARE(QFileInfo(app->documentOf(url)).fileName(), QString("Amazing Grace.pro"));
        app->deletePlaylist(id);
        QVERIFY(QDir(app->libraryDir("Twin B")).removeRecursively());
        app->setProperty("currentPlaylist", list);
        app->setProperty("currentLibrary", own);
        emit app->librariesChanged();
    }

    void playlistsCanBeSorted()
    {
        const QString a = app->createPlaylist("S-A"), b = app->createPlaylist("S-B"), folder = app->createPlaylist("S-F", true), in = app->createPlaylist("S-I", false, folder);
        auto order = [&] { QStringList r; for (const auto &p : app->playlists()) if (const QString n = p.toMap()["name"].toString(); n.startsWith("S-")) r << n.mid(2); return r.join(""); };
        auto move = [&](const QString &what, const QString &to, bool after) { return js(QString("LibraryOps.movePlaylist('%1', '', '%2', %3)").arg(what, to, after ? "true" : "false")).toBool(); };
        QCOMPARE(order(), QString("ABFI"));
        QVERIFY(move(b, a, false));
        QCOMPARE(order(), QString("BAFI"));
        QVERIFY(move(b, folder, true));
        QCOMPARE(order(), QString("AFIB"));
        QVERIFY(move(a, in, false));      // into the folder of the other one
        QCOMPARE(order(), QString("FAIB"));
        QVERIFY(!move(folder, in, true)); // not into itself
        QVERIFY(!move(a, a, true));
        QCOMPARE(order(), QString("FAIB"));
        for (const QString &id : {a, b, folder}) app->deletePlaylist(id);
    }

    void aClickElsewhereEndsTheTyping()
    {
        app->setCurrentPlaylist({});
        select("Blank Slides");
        js("grid.viewMode = 'grid'");
        const QString id = Timers::instance()->add("Typed in");
        const auto restore = qScopeGuard([&] { app->clearAll(); js("App.stageMessage = ''"); item("libraryFilter")->setProperty("text", ""); Timers::instance()->remove(id); });
        for (const char *field : {"stageMessage", "libraryFilter"}) {
            if (field == QByteArray("stageMessage")) click(item("showTab_stage"));
            click(tile(0));
            QTRY_COMPARE(app->liveRow(), 0);
            QTRY_VERIFY(item(field) && item(field)->isVisible());
            QTest::qWait(50);
            click(item(field));
            QTRY_VERIFY(item(field)->hasActiveFocus());
            for (char c : QByteArray("bl 1")) QTest::keyClick(win, c);
            click(item(field));                              // in the field itself: goes on
            QVERIFY(item(field)->hasActiveFocus());
            click(tile(1));
            QTRY_COMPARE(app->liveRow(), 1);
            QVERIFY(!item(field)->hasActiveFocus());
            key(Qt::Key_Space);
            QTRY_COMPARE(app->liveRow(), 2);
            key(Qt::Key_Left);
            QTRY_COMPARE(app->liveRow(), 1);
            QCOMPARE(item(field)->property("text").toString(), QString("bl 1"));
        }
        // the name of one look, then a click on another one, then the window is closed
        const QString a = js("Screens.addLook()").toString(), b = js("Screens.addLook()").toString();
        js("Screens.renameLook('" + a + "', 'Look A')"); js("Screens.renameLook('" + b + "', 'Look B')");
        js("Screens.openWindow('looks')");
        QTRY_VERIFY(titled("Looks"));
        QQuickWindow *w = titled("Looks");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        w->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), w);
        auto look = [&](const QString &n) { return item("look-" + n, w->contentItem()); };
        auto name = [&](const QString &u) { for (const auto &l : Screens::instance()->looks()) if (l.toMap()["uuid"] == u) return l.toMap()["name"].toString(); return QString(); };
        auto type = [&](const QByteArray &text) {
            clickOn(w, item("lookName", w->contentItem()));
            QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
            for (char c : text) QTest::keyClick(w, c);
        };
        QTRY_VERIFY(look("Look A"));
        QTest::qWait(50);
        clickOn(w, look("Look A"));
        type("Worship");
        clickOn(w, look("Look B"));
        QCOMPARE(name(a), QString("Worship"));
        QCOMPARE(w->property("sel").toString(), b);          // the click counts too
        type("Camera");
        w->close();
        QCOMPARE(name(b), QString("Camera"));
        js("Screens.removeLook('" + a + "')"); js("Screens.removeLook('" + b + "')");
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
    }

    void songsDropWhereTheMouseIs()
    {
        const QString one = app->createPlaylist("Drop 1"), two = app->createPlaylist("Drop 2");
        const auto restore = qScopeGuard([&] { for (const QString &id : {one, two}) app->deletePlaylist(id); });
        app->setCurrentPlaylist({});
        auto playlist = [&](const QString &id) { return lastPlaylists(id == one ? "Drop 1" : "Drop 2"); };
        auto song = [&] { QQuickItem *r = nullptr; QMetaObject::invokeMethod(item("detailList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, 0)); return r; };
        QTRY_VERIFY(playlist(one) && playlist(two) && song());
        QTest::qWait(100);
        auto center = [](QQuickItem *i) { return i->mapToScene(QPointF(30, i->height() / 2)).toPoint(); };
        auto count = [&](const QString &id) { for (const auto &p : app->playlists()) if (p.toMap()["uuid"] == id) return app->playlistNode(id)->items().items_size(); return -1; };
        int put = 0;
        for (const int steps : {3, 30}) {
            const QPoint from = center(song()), to = center(playlist(one));
            QTest::mousePress(win, Qt::LeftButton, {}, from);
            for (int i = 1; i <= steps; ++i) { QTest::mouseMove(win, from + (to - from) * i / steps); QTest::qWait(5); }
            QTest::mouseRelease(win, Qt::LeftButton, {}, to);
            ++put;
            QTRY_COMPARE(count(one), put);
            QCOMPARE(count(two), 0);
        }
    }

    void namesDoNotHideThings()
    {
        const QString was = app->currentLibrary();
        auto listed = [&] { QStringList l; for (const auto &d : app->documents()) l << d.toMap()["name"].toString(); return l; };
        QCOMPARE(app->createLibrary(".Hidden"), QString("Hidden"));
        QVERIFY(app->libraries().contains("Hidden"));
        QVERIFY(js("LibraryOps.renameLibrary('Hidden', '.Dots 1/2')").toBool());
        QVERIFY(app->libraries().contains("Dots 1-2"));
        QVERIFY(!js("LibraryOps.renameLibrary('Dots 1-2', '" + was + "')").toBool());
        app->setCurrentLibrary("Dots 1-2");
        QString song = app->newPresentation(".Hello");
        QCOMPARE(listed(), QStringList{"Hello"});
        QVERIFY(app->renamePresentation(song, ".Grace"));
        QCOMPARE(listed(), QStringList{"Grace"});
        app->setCurrentLibrary(was);
        QVERIFY(js("LibraryOps.deleteLibrary('Dots 1-2')").toBool());
    }

    void renameBoxes()
    {
        auto type = [](QQuickWindow *w, const QByteArray &text) { QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier); QTest::keyClick(w, Qt::Key_Backspace); for (char c : text) QTest::keyClick(w, c); };
        const QString macro = Macros::instance()->add("First"), prop = Props::instance()->add("Logo");
        const auto restore = qScopeGuard([&] { Macros::instance()->remove(macro); Props::instance()->remove(prop); });
        auto macroName = [&] { for (const auto &m : Macros::instance()->list()) if (m.toMap()["uuid"] == macro) return m.toMap()["name"].toString(); return QString(); };
        auto propName = [&] { for (const auto &m : Props::instance()->list()) if (m.toMap()["uuid"] == prop) return m.toMap()["name"].toString(); return QString(); };
        const std::pair<QString, QString> dialogs[] = {{"macroRename", macro}, {"propRename", prop}};
        for (const auto &[name, target] : dialogs) {
            click(item(name == "macroRename" ? "showTab_macros" : "showTab_props"));
            QTRY_VERIFY(win->findChild<QObject *>(name));
            auto *d = win->findChild<QObject *>(name);
            d->setProperty("target", target);
            QVERIFY(QMetaObject::invokeMethod(d, "open"));
            QTRY_VERIFY(d->property("opened").toBool());
            type(win, "Typed");
            key(Qt::Key_Return);
            QTRY_VERIFY(!d->property("visible").toBool());
            QCOMPARE(name == "macroRename" ? macroName() : propName(), QString("Typed"));
        }
        Macros::instance()->rename(macro, " ");
        QCOMPARE(macroName(), QString("Typed"));
        click(item("showTab_stage"));
        const QString layout = js("StageLayouts.addLayout('blank', 'Boxed')").toString(), screen = js("Screens.firstScreen('audience')").toString();
        const QString screenWas = js("Screens.screen('" + screen + "').name").toString();
        struct Case { const char *open, *title; QString id, get; };
        for (const Case &c : {Case{"stageEditor", "Stage Editor", layout, "StageLayouts.layoutName('" + layout + "')"}, Case{"screens", "Screens", screen, "Screens.screen('" + screen + "').name"}}) {
            js(QString("Screens.openWindow('%1')").arg(c.open));
            QTRY_VERIFY(titled(c.title));
            QQuickWindow *w = titled(c.title);
            QVERIFY(QTest::qWaitForWindowExposed(w));
            w->requestActivate();
            QTRY_COMPARE(QGuiApplication::focusWindow(), w);
            auto *box = item("renameBox", w->contentItem());
            QVERIFY(box);
            auto start = [&] { QVERIFY(QMetaObject::invokeMethod(box, "start", Q_ARG(QVariant, c.id))); QTRY_VERIFY(box->hasActiveFocus()); QTest::qWait(30); };
            const QString was = js(c.get).toString();
            start(); type(w, ""); QTest::keyClick(w, Qt::Key_Return);
            QVERIFY(!box->isVisible());
            QCOMPARE(js(c.get).toString(), was);
            start(); type(w, "Gone"); QTest::keyClick(w, Qt::Key_Escape);
            QVERIFY(!box->isVisible());
            QCOMPARE(js(c.get).toString(), was);
            start(); type(w, "Kept"); QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(w->width() / 2, 60));
            QVERIFY(!box->isVisible());
            QCOMPARE(js(c.get).toString(), QString("Kept"));
            w->close();
        }
        js("StageLayouts.removeLayout('" + layout + "')");
        js("Screens.setScreen('" + screen + "', 'name', '" + screenWas + "')");
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
    }

    void inspectorFieldsLeaveObjectsAlone()
    {
        const QString f = lib("Plain Song");
        select("Plain Song");
        auto *doc = DocStore::instance()->get(f);
        const auto before = *doc;
        auto *ed = EditorOps::instance();
        const auto restore = qScopeGuard([&] { js("win.setMode('show')"); *DocStore::instance()->get(f) = before; DocStore::instance()->touch(f); DocStore::instance()->save(f); });
        auto *s = pro::mutableSlideOf(doc->mutable_cues(cueOf(f, 0)))->mutable_base_slide();
        while (s->elements_size() < 3) { const auto e = s->elements(0); auto *n = s->add_elements(); *n = e; pro::newUuid(n->mutable_element()->mutable_uuid()); }
        DocStore::instance()->touch(f);
        js("win.setMode('edit')");
        QTRY_COMPARE(ed->property("path").toString(), f);
        ed->setProperty("cue", cueOf(f, 0));
        const QList<QRectF> at{{100, 100, 400, 200}, {600, 300, 300, 200}, {1300, 700, 200, 100}};
        for (int i = 0; i < 3; ++i) ed->setGeometry(i, at[i].x(), at[i].y(), at[i].width(), at[i].height());
        auto rects = [&] { QList<QRectF> l; for (const auto &v : ed->property("elements").toList()) { const auto m = v.toMap(); l << QRectF(m["x"].toDouble(), m["y"].toDouble(), m["w"].toDouble(), m["h"].toDouble()); } return l.mid(0, 3); };
        QCOMPARE(rects(), at);
        ed->setProperty("selection", QVariantList{0, 1, 2});
        QTRY_VERIFY(item("inspectorTab1") && item("inspectorTab1")->property("text").toString() == "Shape");   // not the slide's tabs
        QTest::qWait(100);                        // the panel has its place
        click(item("inspectorTab1"));
        shot(win, "inspector-several");
        QTRY_VERIFY(item("num-x") && item("num-x")->isVisible());
        QTest::qWait(50);
        for (const char *k : {"num-x", "num-y", "num-w", "num-h"}) { click(item(k)); QTRY_VERIFY(item(k)->hasActiveFocus()); }
        key(Qt::Key_Tab);
        QCOMPARE(rects(), at);                    // only looked at
        auto type = [&](const char *field, const QByteArray &text) {
            click(item(field));
            key(Qt::Key_A, Qt::ControlModifier);
            for (char c : text) QTest::keyClick(win, c);
            key(Qt::Key_Return);
        };
        type("num-x", "150");                     // together, as they stand
        QTRY_COMPARE(rects()[0].x(), 150.0);
        QCOMPARE(rects()[1].x(), 650.0);
        QCOMPARE(rects()[2].x(), 1350.0);
        ed->setElementFlag(1, "locked", true);
        type("num-w", "250");
        QTRY_COMPARE(rects()[0].width(), 250.0);
        QCOMPARE(rects()[1], QRectF(650, 300, 300, 200));
        QVERIFY(item("num-x")->isEnabled());
        ed->setProperty("selection", QVariantList{1});
        QTRY_VERIFY(!item("num-x")->isEnabled());
        js("EditorOps.setProp('rotation', 45)");
        QCOMPARE(ed->property("elements").toList()[1].toMap()["rotation"].toDouble(), 0.0);
    }

    void smallWindowsReachTheirLastControl()
    {
        js("Screens.openWindow('screens')");
        QTRY_VERIFY(titled("Screens"));
        QQuickWindow *w = titled("Screens");
        w->resize(w->minimumSize());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_COMPARE(w->width(), w->minimumWidth());
        QTest::qWait(50);
        clickOn(w, item("screensDone", w->contentItem()));
        QTRY_VERIFY(!w->isVisible());
        js("settingsWindow.openTab('groups')");
        auto *page = item("settingsPage", js("settingsWindow.contentItem").value<QQuickItem *>());
        QVERIFY(page);
        QTRY_VERIFY(page->property("contentHeight").toReal() > 100);
        for (auto *p : page->parentItem()->childItems()) {
            const auto c = p->property("contentItem").value<QQuickItem *>()->property("contentItem").value<QQuickItem *>()->childItems();
            for (auto *col : c) QVERIFY(p->property("contentHeight").toReal() >= col->y() + col->height() + 8);
        }
        js("settingsWindow.close()");
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
    }

    void quickEditFollowsARenamedSong()
    {
        const QString from = tmp->filePath("root/Libraries/Default/Quick One.pro"), to = tmp->filePath("root/Libraries/Default/Quick Two.pro");
        QVERIFY(QFile::copy(lib("Amazing Grace"), from));
        const auto restore = qScopeGuard([&] { for (const QString &f : {from, to}) if (QFile::exists(f)) js("App.deletePresentation('" + f + "')"); });
        js("App.refreshLibrary()");
        select("Quick One");
        QVERIFY(slideMenu(0, {"Quick Edit…"}));
        auto *w = win->findChild<QQuickWindow *>("quickEdit");
        QVERIFY(w && QTest::qWaitForWindowActive(w));
        QTRY_VERIFY(item("quickEditText", w->contentItem()) && item("quickEditText", w->contentItem())->hasActiveFocus());
        for (char c : QByteArray("Kept")) QTest::keyClick(w, c);
        js("App.renamePresentation('" + from + "', 'Quick Two')");
        QVERIFY(QFile::exists(to));
        QVERIFY(w->title().contains("Quick Two"));
        w->close();
        rv::data::Presentation disk;
        QVERIFY(pro::loadPresentation(to, disk));
        QVERIFY(pro::slideText(pro::slideOf(disk.cues(0))->base_slide()).contains("Kept"));
        win->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), win);
    }

    void slidesShowAnnouncementsAndTheirTransition()
    {
        const QString f = lib("Blank Slides");
        auto *s = Screens::instance();
        app->setCurrentPlaylist({});
        select("Blank Slides");
        s->setDestination(f, true);
        const auto restore = qScopeGuard([&] { app->clearAll(); click(item("transport-media")); s->setDestination(f, false); Transitions::instance()->setSlideTransition(f, cueOf(f, 1), {}); });
        click(tile(1));
        QTRY_VERIFY(tile(1)->property("announced").toBool());
        QVERIFY(!tile(0)->property("announced").toBool() && !tile(1)->property("live").toBool());
        QCOMPARE(tile(1)->property("airColor").value<QColor>(), js("Theme.announce").value<QColor>());
        shot(win, "announced");
        click(item("transport-announcements"));
        click(item("previousAnnouncement"));
        QTRY_VERIFY(tile(0)->property("announced").toBool() && !tile(1)->property("announced").toBool());
        app->clearAll();
        QTRY_VERIFY(!tile(0)->property("announced").toBool());
        auto icons = [&](int row) { QStringList l; for (const auto &a : tile(row)->property("actions").toList()) l << a.toMap()["type"].toString(); return l; };
        QVERIFY(!icons(1).contains("transition"));
        Transitions::instance()->setSlideTransition(f, cueOf(f, 1), Transitions::make("cut", 0));
        QTRY_VERIFY(icons(1).contains("transition"));
        QVERIFY(!icons(0).contains("transition"));
        Transitions::instance()->setSlideTransition(f, cueOf(f, 1), {});
        QTRY_VERIFY(!icons(1).contains("transition"));
    }

    void exportingALibraryAgainReplacesTheFiles()
    {
        QTemporaryDir to;
        const QString f = lib("Amazing Grace"), call = "LibraryOps.exportLibrary('Default', '" + QUrl::fromLocalFile(to.path()).toString() + "')";
        const int n = js(call).toInt();
        QVERIFY(n > 1);
        const auto before = *DocStore::instance()->get(f);
        js("SlideOps.setText('" + f + "', 0, 'words of this week')");
        QCOMPARE(js(call).toInt(), n);
        rv::data::Presentation out;
        QVERIFY(pro::loadPresentation(to.filePath("Default/Amazing Grace.pro"), out));
        QCOMPARE(pro::slideText(pro::slideOf(out.cues(0))->base_slide()), QString("words of this week"));
        *DocStore::instance()->get(f) = before;
        DocStore::instance()->touch(f);
        DocStore::instance()->save(f);
        QCOMPARE(js("LibraryOps.exportLibrary('Default', '" + QUrl::fromLocalFile(tmp->filePath("root/Libraries")).toString() + "')").toInt(), 0);
    }

    void undoStaysInThePresentationInView()
    {
        const QString a = lib("Amazing Grace"), b = lib("It Is Well");
        auto bytes = [](const QString &f) { return QByteArray::fromStdString(DocStore::instance()->get(f)->cues(0).SerializeAsString()); };
        select("Amazing Grace");
        const QByteArray before = bytes(a), other = bytes(b);
        EditorOps::instance()->formatSlides(a, {}, {{"font.size", 50}});
        const QByteArray after = bytes(a);
        QVERIFY(after != before);
        select("It Is Well");
        focusSlides();
        const bool own = EditorOps::instance()->canUndo();   // of earlier tests
        key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(bytes(a), after);
        if (own) key(Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(bytes(b), other);
        select("Amazing Grace");
        QVERIFY(EditorOps::instance()->canUndo());
        key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(bytes(a), before);
        key(Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(bytes(a), after);
        key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(bytes(a), before);
    }

    void foregroundTakesTurnsWithSlides()
    {
        const QString f = lib("Holy Holy Holy"), red = tmp->filePath("root/Media/red.png");
        useMaster(f);
        app->clearAll();
        auto *engine = MediaEngine::instance();
        auto onAir = [&] { return engine->current()["file"].toString(); };
        auto *cue = DocStore::instance()->get(f)->mutable_cues(cueOf(f, 0));
        const std::string before = cue->SerializeAsString();
        for (const bool foreground : {true, false}) {
            *cue->add_actions() = mediacue::make(red, foreground);
            app->trigger(f, cueOf(f, 0), 0);
            QTRY_COMPARE(onAir(), red);
            QCOMPARE(app->liveRow(), 0);                    // it came with the slide: both stay
            QVERIFY(app->liveSlide() >= 0);
            app->next();
            QCOMPARE(app->liveRow(), 1);
            if (foreground) QTRY_VERIFY(onAir().isEmpty());
            else { QTest::qWait(50); QCOMPARE(onAir(), red); }
            // by itself
            Actions::instance()->run(mediacue::make(red, foreground));
            QTRY_COMPARE(onAir(), red);
            QCOMPARE(app->liveSlide() < 0, foreground);
            app->next();
            QVERIFY(app->liveSlide() >= 0);
            if (foreground) QTRY_VERIFY(onAir().isEmpty());
            else QCOMPARE(onAir(), red);
            app->clearAll();
            QVERIFY(cue->ParseFromString(before));
        }
    }

    void textAndNumberBoxesGiveTheKeysBack()
    {
        app->setCurrentPlaylist({});
        select("Blank Slides");
        js("grid.viewMode = 'grid'");
        const QString id = js("Messages.add('Notice')").toString();
        js("Messages.setText('" + id + "', 'Welcome')");
        const double props = js("Props.transitionDuration").toDouble();
        const auto restore = qScopeGuard([&] { app->clearAll(); js("Messages.remove('" + id + "')"); js(QString("Props.transitionDuration = %1").arg(props)); });
        auto stored = [&] { return js("Messages.list.find(m => m.uuid === '" + id + "').text").toString(); };
        // the slide that was clicked goes live, and Space goes on from it
        auto show = [&](QQuickItem *field) {
            QVERIFY(field->hasActiveFocus());
            click(tile(1));
            QTRY_COMPARE(app->liveRow(), 1);
            QVERIFY(!field->hasActiveFocus());
            key(Qt::Key_Space);
            QTRY_COMPARE(app->liveRow(), 2);
        };
        js("Actions.showTab('messages')");
        auto row = [&] { return labelled("Notice", item("showControls")); };
        QTRY_VERIFY(row());
        QVERIFY(settled(row()));
        click(row());
        QTRY_VERIFY(settled(item("messageEdit")));
        if (!item("messageText") || !item("messageText")->isVisible()) click(item("messageEdit"));
        QTRY_VERIFY(item("messageText") && item("messageText")->isVisible());
        QQuickItem *text = item("messageText");
        QTRY_COMPARE(text->property("text").toString(), QString("Welcome"));
        QVERIFY(settled(text));
        click(text);
        key(Qt::Key_End);
        for (char c : QByteArray(" all")) QTest::keyClick(win, c);
        show(text);
        if (QTest::currentTestFailed()) return;
        QCOMPARE(stored(), QString("Welcome all"));
        // another tab
        click(text);
        key(Qt::Key_End);
        QTest::keyClick(win, 'x');
        click(item("showTab_props"));
        QCOMPARE(stored(), QString("Welcome allx"));
        QTRY_VERIFY(item("propsTransition") && item("propsTransition")->isVisible());
        QQuickItem *box = item("propsTransition");
        QVERIFY(settled(box));
        click(box);
        QTRY_VERIFY(box->hasActiveFocus());
        key(Qt::Key_A, Qt::ControlModifier);
        for (char c : QByteArray("2.5")) QTest::keyClick(win, c);
        show(box);
        if (QTest::currentTestFailed()) return;
        QCOMPARE(js("Props.transitionDuration").toDouble(), 2.5);
    }

    void typingSurvivesOtherMessagesAndTimers()
    {
        const QString other = js("Messages.add('Leaving')").toString(), mine = js("Messages.add('Notice')").toString();
        js("Messages.setText('" + mine + "', 'old words')");
        js("Actions.showTab('messages')");
        auto row = [&](const QString &name) { return labelled(name, item("showControls")); };
        QTRY_VERIFY(row("Notice"));
        QVERIFY(settled(row("Notice")));
        click(row("Notice"));
        QTRY_VERIFY(settled(item("messageEdit")));
        if (!item("messageText") || !item("messageText")->isVisible()) click(item("messageEdit"));
        QTRY_VERIFY(item("messageText") && item("messageText")->isVisible());
        QQuickItem *text = item("messageText");
        QTRY_COMPARE(text->property("text").toString(), QString("old words"));
        auto retype = [&](QQuickItem *field, const QByteArray &words) {
            field->forceActiveFocus();
            key(Qt::Key_A, Qt::ControlModifier);
            for (char c : words) QTest::keyClick(win, c);
        };
        retype(text, "new");
        js("Messages.show('" + other + "')");
        QTest::qWait(30);
        js("Messages.hide('" + other + "')");
        QTest::qWait(30);
        QCOMPARE(text->property("text").toString(), QString("new"));
        auto stored = [&](const QString &id) { return js("Messages.list.find(m => m.uuid === '" + id + "').text").toString(); };
        QVERIFY(settled(row("Leaving")));
        click(row("Leaving"));                              // another message: this one is saved, that one is shown
        QCOMPARE(stored(mine), QString("new"));
        QTRY_COMPARE(text->property("text").toString(), stored(other));
        click(item("messageEdit"));
        js("Messages.remove('" + other + "'); Messages.remove('" + mine + "')");

        const QString timer = js("Timers.add()").toString();
        js("Actions.showTab('timers')");
        QTRY_VERIFY(item("timerName"));
        QTest::qWait(50);
        QPointer<QQuickItem> name = item("timerName");
        const QString first = js("Timers.list[0].uuid").toString(), was = js("Timers.list[0].name").toString();
        retype(name, "Doors");
        js("Timers.setOverrun('" + timer + "', true)");
        QTest::qWait(30);
        QVERIFY(name);
        QCOMPARE(name->property("text").toString(), QString("Doors"));
        js("win.leaveField()");
        QCOMPARE(js("Timers.list.find(t => t.uuid === '" + first + "').name").toString(), QString("Doors"));
        js("Timers.rename('" + first + "', '" + was + "')");
        if (!timer.isEmpty()) js("Timers.remove('" + timer + "')");
    }

    void arrangementWithManyGroups()
    {
        const QString f = tmp->filePath("root/Libraries/Default/Many Groups.pro");
        rv::data::Presentation p = imp::fromText("Many Groups", "[Intro]\na\n\n[Verse 1]\nb\n\n[Verse 2]\nc\n\n[Verse 3]\nd\n\n[Pre-Chorus]\ne\n\n[Chorus]\nf\n\n[Bridge]\ng\n\n[Tag]\nh\n\n[Ending]\ni");
        QCOMPARE(p.cue_groups_size(), 9);
        QVERIFY(pro::savePresentation(f, p));
        app->refreshLibrary();
        const QSize size = win->size();
        win->resize(1280, 720);
        select("Many Groups");
        const QString a = js("LibraryOps.newArrangement('" + f + "', 'Order', true)").toString();
        DocStore::instance()->get(f)->mutable_selected_arrangement()->set_string(a.toStdString());
        select("Holy Holy Holy");
        select("Many Groups");
        QTRY_VERIFY(item("arrangementButton"));
        QVERIFY(settled(item("arrangementButton")));
        click(item("arrangementButton"));
        QTRY_VERIFY(item("arrangementSequence") && item("arrangementSequence")->isVisible());
        QQuickItem *palette = item("arrangementPalette");
        QTRY_VERIFY(palette->isVisible() && palette->childItems().size() >= 9);
        QTest::qWait(50);
        shot(win, "arrangement-many");
        QTRY_VERIFY(item("arrangementSequence")->width() >= 200);
        QQuickItem *strip = palette->parentItem()->parentItem();
        for (auto *t : palette->childItems()) {
            const QRectF r = t->mapRectToItem(strip, QRectF(0, 0, t->width(), t->height()));
            QVERIFY(r.right() <= strip->width() && r.bottom() <= strip->height());
        }
        click(item("arrangementButton"));
        win->resize(size);
        select("Holy Holy Holy");
        QVERIFY(QFile::remove(f));
        app->refreshLibrary();
    }

    void quitSavesTheFieldBeingTyped()
    {
        QTemporaryDir dir;
        const QString f = dir.filePath("Notes.pro");
        QVERIFY(QFile::copy(FIXTURES "/pro7/It Is Well.pro", f));
        QFile::setPermissions(f, QFile::ReadOwner | QFile::WriteOwner);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("OPENPRESENTER_ROOT", dir.filePath("root"));
        for (const char *how : {"Qt.quit()", "win.close()"}) {
            QProcess p;
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(binary, {"--open", f, "--mode", "edit", "--eval",
                QString("(function() { const find = i => { if (i.objectName === 'editorNotes') return i; for (const c of i.children) { const r = find(c); if (r) return r } return null }; "
                        "const n = find(win.contentItem); n.forceActiveFocus(); n.selectAll(); n.remove(0, n.length); n.insert(0, '%1'); %1 })()").arg(how)});
            QVERIFY(p.waitForFinished(30000));
            QCOMPARE(p.exitCode(), 0);
            rv::data::Presentation d;
            QVERIFY(pro::loadPresentation(f, d));
            bool found = false;
            for (const auto &c : d.cues()) if (const auto *s = pro::slideOf(c)) found |= rtf::toPlainText(QByteArray::fromStdString(s->notes().rtf_data())) == how;
            QVERIFY2(found, how + p.readAll());
        }
    }

    void realBinaryStartsAndPaints()
    {
        const QString shot = tmp->filePath("shot.png");
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(binary, {"--open", lib("Amazing Grace"), "--trigger", "1", "--size", "1600x960", "--screenshot", shot});
        QVERIFY(p.waitForFinished(30000));
        const QByteArray out = p.readAll();
        QCOMPARE(p.exitCode(), 0);
        QVERIFY2(!out.contains("ReferenceError") && !out.contains("TypeError") && !out.contains("is not a type"), out);
        const QImage i(shot);
        QCOMPARE(i.size(), QSize(1600, 960));
    }
};

int main(int argc, char **argv)
{
    [[maybe_unused]] volatile auto keepTypes = &qml_register_types_OpenPresenter;
    if (argc > 1 && QFileInfo(argv[1]).isExecutable()) { binary = argv[1]; for (int i = 1; i + 1 < argc; ++i) argv[i] = argv[i + 1]; --argc; }
    QTemporaryDir dir;
    tmp = &dir;
    if (!dir.isValid()) return 1;
    qputenv("OPENPRESENTER_ROOT", dir.filePath("root").toUtf8());
    for (const char *v : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"}) qputenv(v, dir.filePath(v).toUtf8());
    if (!qEnvironmentVariableIsSet("QT_AUDIO_BACKEND")) qputenv("QT_AUDIO_BACKEND", "pulseaudio");
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    QStandardPaths::setTestModeEnabled(true); // they ignore XDG_*; on Linux it would replace them by ~/.qttest, shared by every run
#endif
    QGuiApplication app(argc, argv);
    app.setOrganizationName("OpenPresenterE2E");
    app.setApplicationName("OpenPresenter");
    app.setProperty("noDisplayOutputs", true);
    QQuickStyle::setStyle("Basic");
    Prefs::useInterfaceFont();
    TestE2E t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_e2e.moc"
