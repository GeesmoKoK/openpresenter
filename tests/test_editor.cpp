#include <QtTest>
#include <QQmlEngine>
#include <QQuickItem>
#include <QPainter>
#include <QQuickTextDocument>
#include <QQuickView>
#include <QTextDocument>
#include <QTextCursor>
#include "docstore.h"
#include "editorops.h"
#include "rtf.h"

// Presentation Editor operations on a copy of a real fixture.
class TestEditor : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString file;
    EditorOps *ops = EditorOps::instance();
    rv::data::Slide &slide() { return *pro::mutableSlideOf(DocStore::instance()->get(file)->mutable_cues(ops->cue()))->mutable_base_slide(); }
    std::string bytes() { return DocStore::instance()->get(file)->SerializeAsString(); }

private slots:
    void initTestCase()
    {
        file = dir.filePath("Amazing Grace.pro");
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", file));
        ops->setPath(file);
        auto *p = DocStore::instance()->get(file);
        QVERIFY(p);
        for (int c = 0; c < p->cues_size(); ++c)
            if (auto *s = pro::slideOf(p->cues(c)); s && !pro::slideText(s->base_slide()).isEmpty()) { ops->setCue(c); break; }
        QVERIFY(ops->cue() >= 0);
        int text = -1;
        for (int i = 0; i < slide().elements_size(); ++i) if (slide().elements(i).element().has_text()) { text = i; break; }
        QVERIFY(text >= 0);
        ops->setSelection({text});
    }

    void pastedStyleKeepsItsLooks()
    {
        const std::string before = bytes();
        ops->setProp("tstroke.enable", true);
        ops->setProp("tstroke.color", QColor(255, 0, 0));
        ops->setProp("underline", true);
        ops->setProp("ul.style", 2);
        const QVariantMap look = ops->textStyle();
        while (bytes() != before && ops->canUndo()) ops->undo();
        QVERIFY(ops->props().value("tstroke.color").value<QColor>() != QColor(255, 0, 0));
        ops->setProp("textStyle", look);
        QCOMPARE(ops->props().value("tstroke.color").value<QColor>(), QColor(255, 0, 0));
        QCOMPARE(ops->props().value("ul.style"), look.value("ul.style"));
        ops->undo();
        QVERIFY(bytes() == before);
    }

    void textFormatKeepsFontAndUndoIsExact()
    {
        const std::string before = bytes();
        const int i = ops->selection().first().toInt();
        const QString text = rtf::toPlainText(QByteArray::fromStdString(slide().elements(i).element().text().rtf_data()));
        ops->setProp("font.size", 99);
        QCOMPARE(ops->props().value("font.size").toDouble(), 99.0);
        const QByteArray rtfData = QByteArray::fromStdString(slide().elements(i).element().text().rtf_data());
        QVERIFY(rtfData.contains("\\fs198"));
        QCOMPARE(rtf::toPlainText(rtfData), text);
        ops->beginGesture();
        ops->setProp("color", QColor(255, 0, 0));
        QCOMPARE(ops->props().value("color").value<QColor>(), QColor(255, 0, 0));
        ops->undo();
        ops->undo();
        QVERIFY(bytes() == before);
        ops->redo();
        QCOMPARE(ops->props().value("font.size").toDouble(), 99.0);
        ops->undo();
        QVERIFY(bytes() == before);
    }

    void lockedObjectsStay()   // Select All + Delete, and distributing
    {
        const int n = slide().elements_size();
        for (int i = 0; i < 4; ++i) { ops->insert("shape", 6); ops->nudge(100 * i * i, 0); }
        auto x = [&](int i) { return slide().elements(n + i).element().bounds().origin().x(); };
        const double x0 = x(0), x1 = x(1), x3 = x(3);
        ops->setElementFlag(n + 1, "locked", true);
        ops->setSelection({n, n + 1, n + 2, n + 3});
        ops->align("distH");
        QCOMPARE(x(1), x1);
        QCOMPARE(x(2), (x0 + x3) / 2);
        ops->removeSelected();
        QCOMPARE(slide().elements_size(), n + 1);
        QVERIFY(slide().elements(n).element().locked());
        ops->setElementFlag(n, "locked", false);
        ops->setSelection({n});
        ops->removeSelected();
        QCOMPARE(slide().elements_size(), n);
    }

    void slideSizeTakesTheObjectsAlong()
    {
        const QRectF was(slide().elements(0).element().bounds().origin().x(), slide().elements(0).element().bounds().origin().y(),
                         slide().elements(0).element().bounds().size().width(), slide().elements(0).element().bounds().size().height());
        ops->setSelection({0});
        const double pt = ops->props().value("font.size").toDouble();
        QVERIFY(pt > 20);
        ops->setProp("pres.size", QSizeF(960, 1080));
        const auto &b = slide().elements(0).element().bounds();
        QCOMPARE(b.origin().x(), was.x() / 2);
        QCOMPARE(b.size().width(), was.width() / 2);
        QCOMPARE(b.size().height(), was.height());
        QVERIFY(std::abs(ops->props().value("font.size").toDouble() - pt / 2) <= 0.5);
        ops->undo();
        QCOMPARE(slide().elements(0).element().bounds().size().width(), was.width());
        // and a slide of another shape is not stretched
        rv::data::Slide s;
        s.mutable_size()->set_width(1024); s.mutable_size()->set_height(768);
        QCOMPARE(render::slideRect(s, QRectF(0, 0, 1600, 900)), QRectF(200, 0, 1200, 900));
        QCOMPARE(render::slideRect(slide(), QRectF(0, 0, 1599, 900)), QRectF(0, 0, 1599, 900));
    }

    void insertArrangeDeleteAndPaste()
    {
        const int n = slide().elements_size();
        ops->insert("shape", 6);
        QCOMPARE(slide().elements_size(), n + 1);
        QCOMPARE(int(slide().elements(n).element().path().shape().type()), 6);
        QCOMPARE(ops->selection(), QVariantList{n});
        ops->arrange("back");
        QCOMPARE(ops->selection(), QVariantList{0});
        QCOMPARE(int(slide().elements(0).element().path().shape().type()), 6);
        ops->copySelected();
        ops->paste();
        QCOMPARE(slide().elements_size(), n + 2);
        QVERIFY(pro::uuid(slide().elements(n + 1).element().uuid()) != pro::uuid(slide().elements(0).element().uuid()));
        QCOMPARE(slide().elements(n + 1).element().bounds().origin().x(), slide().elements(0).element().bounds().origin().x() + 20);
        ops->removeSelected();
        ops->setSelection({0});
        ops->nudge(5, -5);
        ops->removeSelected();
        QCOMPARE(slide().elements_size(), n);
    }

    void buildsTrackBuildOrder()
    {
        ops->setSelection({0});
        const int before = slide().element_build_order_size();
        ops->setProp("buildIn.enable", true);
        QCOMPARE(slide().element_build_order_size(), before + 1);
        QVERIFY(slide().elements(0).has_build_in());
        ops->setProp("buildIn.duration", 2.5);
        ops->setProp("buildIn.effect", "push");
        ops->setProp("buildIn.direction", "right");
        QCOMPARE(ops->props().value("buildIn.effect").toString(), QString("push"));
        QCOMPARE(ops->props().value("buildIn.direction").toString(), QString("right"));
        QCOMPARE(ops->props().value("buildIn.duration").toDouble(), 2.5);
        // the text by itself, beside the effect of its box
        QCOMPARE(ops->props().value("buildIn.text").toString(), QString());
        ops->setProp("buildIn.text", "slide");
        ops->setProp("buildIn.textBy", 1);
        ops->setProp("buildIn.textDirection", "left");
        ops->setProp("buildIn.effect", "wipe");
        ops->setProp("buildIn.duration", 3);
        QCOMPARE(ops->props().value("buildIn.text").toString(), QString("slide"));
        QCOMPARE(ops->props().value("buildIn.textBy").toInt(), 1);
        QCOMPARE(ops->props().value("buildIn.textDirection").toString(), QString("left"));
        QCOMPARE(ops->props().value("buildIn.effect").toString(), QString("wipe"));
        ops->setProp("buildIn.text", "");
        QCOMPARE(ops->props().value("buildIn.text").toString(), QString());
        ops->setProp("buildIn.enable", false);
        QCOMPARE(slide().element_build_order_size(), before);
    }

    void unboldingPostScriptBoldFont()
    {
        QTextDocument d;
        rtf::toDocument("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil Arial-BoldMT;}\\f0\\fs40 Hi}", &d);
        EditorOps::applyTextFormat(&d, 0, 0, "bold", false);
        const QByteArray out = rtf::fromDocument(&d);
        QVERIFY(!out.contains("Arial-BoldMT"));
        rtf::toDocument(out, &d);
        QTextCursor c(&d);
        c.movePosition(QTextCursor::End);
        QVERIFY(c.charFormat().fontWeight() < QFont::Bold);
    }

    void paragraphAndSpacingSurviveRtf()
    {
        QTextDocument d;
        rtf::toDocument("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil ArialMT;}\\f0\\fs40 Hello}", &d);
        for (auto [k, v] : {std::pair{"kerning", 2.5}, {"headIndent", 12.0}, {"firstIndent", -6.0}, {"lineMult", 1.5}})
            EditorOps::applyTextFormat(&d, 0, 0, k, v);
        EditorOps::applyTextFormat(&d, 0, 0, "highlight", QColor(Qt::yellow));
        QTextDocument r;
        rtf::toDocument(rtf::fromDocument(&d), &r);
        QTextCursor c(&r);
        c.movePosition(QTextCursor::End);
        QCOMPARE(c.charFormat().fontLetterSpacing(), 2.5);
        QCOMPARE(c.charFormat().background().color(), QColor(Qt::yellow));
        QCOMPARE(c.blockFormat().leftMargin(), 12.0);
        QCOMPARE(c.blockFormat().textIndent(), -6.0);
        QCOMPARE(c.blockFormat().lineHeight(), 150.0);
        QVERIFY(rtf::fromDocument(&r).contains("ArialMT"));
    }

    // Insert an image; scaling, flip and crop reach the renderer.
    void mediaObject()
    {
        QImage img(200, 100, QImage::Format_RGB32);
        img.fill(Qt::red);
        for (int y = 0; y < 100; ++y) for (int x = 100; x < 200; ++x) img.setPixelColor(x, y, Qt::blue);
        const QString png = dir.filePath("two halves.png");
        QVERIFY(img.save(png));
        const int i = ops->insert("media", QUrl::fromLocalFile(png).toString());
        QVERIFY(slide().elements(i).element().fill().media().has_image());
        QCOMPARE(ops->props().value("media.file").toString(), png);
        ops->setGeometry(i, 0, 0, 400, 400);
        auto px = [&](int x, int y) {
            rv::data::Slide only;
            *only.add_elements() = slide().elements(i);
            return render::slideImage(only, {1920, 1080}).pixelColor(x, y);
        };
        QCOMPARE(px(50, 200), QColor(Qt::red));
        QCOMPARE(px(50, 20), QColor(Qt::black)); // Fit leaves bars
        ops->setProp("media.align", 2);
        QCOMPARE(px(50, 20), QColor(Qt::red));   // top centre
        ops->setProp("media.scale", 2);
        QCOMPARE(px(350, 390), QColor(Qt::blue));
        ops->setProp("media.flipH", true);
        QCOMPARE(px(350, 390), QColor(Qt::red));
        ops->setProp("media.crop", true);
        ops->setProp("media.cropL", 100);
        QCOMPARE(px(350, 390), QColor(Qt::blue));
        ops->removeSelected();
    }

    void gradientStops()
    {
        const int i = ops->insert("shape", {});
        ops->setGeometry(i, 0, 0, 1000, 100);
        ops->setProp("fill.enable", true);
        ops->setProp("fill.type", "gradient");
        ops->setProp("grad.angle", 0);
        ops->setProp("grad.add", true);
        QCOMPARE(ops->props().value("grad.count").toInt(), 3);
        QCOMPARE(ops->props().value("grad.p1").toDouble(), 0.5);
        ops->setProp("grad.s0", QColor(Qt::red));
        ops->setProp("grad.s1", QColor(Qt::green));
        ops->setProp("grad.s2", QColor(Qt::blue));
        rv::data::Slide only;
        *only.add_elements() = slide().elements(i);
        const QColor mid = render::slideImage(only, {1920, 1080}).pixelColor(500, 50);
        QVERIFY2(mid.green() > 200 && mid.red() < 40 && mid.blue() < 40, qPrintable(mid.name()));
        ops->setProp("grad.remove", 1);
        QCOMPARE(ops->props().value("grad.count").toInt(), 2);
        ops->setProp("grad.remove", 0);   // the end stops stay
        QCOMPARE(ops->props().value("grad.count").toInt(), 2);
        ops->removeSelected();
    }

    void gradientBackground()
    {
        const std::string before = bytes();
        ops->setProp("pres.bg.color", QColor(Qt::red));
        ops->setProp("pres.bg.type", 1);
        ops->setProp("pres.bg.angle", 0);
        ops->setProp("pres.bg.c1", QColor(Qt::blue));
        const auto &b = DocStore::instance()->get(file)->background();
        QVERIFY(b.is_enabled() && b.has_gradient());
        QImage img(100, 10, QImage::Format_RGB32);
        QPainter p(&img);
        QVERIFY(render::paintBackground(&p, img.rect(), b));
        p.end();
        QVERIFY(img.pixelColor(2, 5).red() > 200 && img.pixelColor(97, 5).blue() > 200);
        QCOMPARE(ops->props().value("pres.bg.type").toInt(), 1);
        for (int i = 0; i < 4; ++i) ops->undo();
        QVERIFY(bytes() == before);
    }

    // Our snapshots hold the whole document: a change by other code is a step of its own, and a file read again ends the history
    void changesElsewhereAreSteps()
    {
        ops->setSelection({0});
        ops->setProp("rotation", 10);
        QVERIFY(ops->canUndo());
        QTest::qWait(600); // autosave touches the document but keeps the history
        QVERIFY(!DocStore::instance()->isDirty(file));
        QVERIFY(ops->canUndo());
        ops->undo();
        QTest::qWait(600);
        ops->beginSlideOp();
        DocStore::instance()->touch(file);
        ops->endSlideOp();
        QVERIFY(ops->canUndo());
        auto *p = DocStore::instance()->get(file);
        const int slides = p->cues_size(), before = p->arrangements_size();
        ops->beginSlideOp();
        p->mutable_cues()->RemoveLast();
        DocStore::instance()->touch(file);
        ops->endSlideOp();
        p->add_arrangements()->set_name("Sunday");
        DocStore::instance()->touch(file);
        DocStore::instance()->touch(file);   // nothing changed: no step
        ops->undo();
        QCOMPARE(p->arrangements_size(), before);
        QCOMPARE(p->cues_size(), slides - 1);
        ops->undo();
        QCOMPARE(p->cues_size(), slides);
        ops->redo();
        ops->redo();
        QCOMPARE(p->arrangements_size(), before + 1);
        ops->undo();
        ops->undo();
        QVERIFY(DocStore::instance()->save(file));
        DocStore::instance()->reload(file);
        QVERIFY(!ops->canUndo());
        rv::data::Presentation saved;
        QVERIFY(pro::loadPresentation(file, saved));
        QCOMPARE(saved.cues_size(), DocStore::instance()->get(file)->cues_size());
    }

    // Real mouse/keyboard events on EditorCanvas.qml: move, resize, rotate, marquee, on-canvas text.
    void canvasInteraction()
    {
        const QString qml = QML_DIR;
        qmlRegisterSingletonInstance("OpenPresenter", 1, 0, "EditorOps", ops);
        qmlRegisterType<EditorSlideView>("OpenPresenter", 1, 0, "EditorSlideView");
        qmlRegisterSingletonType(QUrl::fromLocalFile(qml + "/Theme.qml"), "OpenPresenter", 1, 0, "Theme");
        QQuickView v;
        v.engine()->setImportPathList({QLibraryInfo::path(QLibraryInfo::QmlImportsPath)}); // not the app module next to the binary
        v.setResizeMode(QQuickView::SizeRootObjectToView);
        v.setSource(QUrl::fromLocalFile(qml + "/EditorCanvas.qml"));
        QVERIFY2(v.status() == QQuickView::Ready, qPrintable(v.errors().isEmpty() ? QString() : v.errors().first().toString()));
        v.resize(1200, 760);
        v.show();
        QVERIFY(QTest::qWaitForWindowExposed(&v));
        auto *canvas = v.rootObject();
        auto *page = canvas->findChild<QQuickItem *>("editCanvas");
        QVERIFY(page);
        QTRY_VERIFY(canvas->property("zoom").toDouble() > 0.5);
        const double z = canvas->property("zoom").toDouble();
        auto at = [&](double x, double y) { return page->mapToScene(QPointF(x * z, y * z)).toPoint(); };
        auto drag = [&](QPoint a, QPoint b, Qt::KeyboardModifiers m) {
            QTest::mousePress(&v, Qt::LeftButton, m, a);
            for (int i = 1; i <= 5; ++i) { QTest::mouseMove(&v, a + (b - a) * i / 5); QTest::qWait(5); }
            QTest::mouseRelease(&v, Qt::LeftButton, m, b);
            QTest::qWait(20);
        };
        auto geo = [&](int i) { const auto &b = slide().elements(i).element().bounds(); return QRectF(b.origin().x(), b.origin().y(), b.size().width(), b.size().height()); };
        const int text = 0;
        const QRectF full = geo(text);

        // the painted canvas shows the slide's text
        const QImage shot = v.grabWindow();
        int bright = 0;
        for (int y = 0; y < shot.height(); y += 2) for (int x = shot.width() / 4; x < shot.width() * 3 / 4; x += 2) bright += qGray(shot.pixel(x, y)) > 240;
        QVERIFY2(bright > 100, qPrintable(QString::number(bright)));

        ops->setSelection({});
        ops->beginGesture();
        ops->insert("shape", 1);
        const int i = slide().elements_size() - 1;
        ops->setGeometry(i, 300, 300, 200, 100);
        QTest::qWait(20);
        // move: 100,60 slide units, away from every snap line
        drag(at(400, 350), at(533, 413), Qt::NoModifier);
        QVERIFY2(std::abs(geo(i).x() - 433) < 4 && std::abs(geo(i).y() - 363) < 4, qPrintable(QString("%1,%2").arg(geo(i).x()).arg(geo(i).y())));
        QCOMPARE(geo(i).size(), QSizeF(200, 100));
        QCOMPARE(ops->selection(), QVariantList{i});
        // one drag = one undo step
        ops->undo();
        QCOMPARE(geo(i).topLeft(), QPointF(300, 300));
        ops->redo();
        // snapping: drop near the slide's left edge
        ops->setGeometry(i, 200, 300, 200, 100);
        QTest::qWait(20);
        drag(at(300, 350), at(104, 350), Qt::NoModifier);
        QVERIFY2(std::abs(geo(i).x() - 0) < 0.01 || std::abs(geo(i).x() - full.x()) < 0.01, qPrintable(QString::number(geo(i).x())));
        // bottom-right handle
        ops->setGeometry(i, 300, 300, 200, 100);
        QTest::qWait(20);
        drag(at(500, 400), at(600, 480), Qt::NoModifier);
        QVERIFY2(std::abs(geo(i).width() - 300) < 4 && std::abs(geo(i).height() - 180) < 4, qPrintable(QString("%1x%2").arg(geo(i).width()).arg(geo(i).height())));
        QCOMPARE(geo(i).topLeft(), QPointF(300, 300));
        // rotation handle to the right of the centre = 90 degrees
        const QPoint knob = at(450, 300) - QPoint(0, 26);
        drag(knob, at(900, 390), Qt::NoModifier);
        QVERIFY2(std::abs(slide().elements(i).element().rotation() - 90) < 1, qPrintable(QString::number(slide().elements(i).element().rotation())));
        // click on empty area deselects
        QTest::mouseClick(&v, Qt::LeftButton, Qt::NoModifier, at(20, 20));
        QTRY_VERIFY(ops->selection().isEmpty());

        // double-click a text box, type, Escape commits; styles are kept
        QTest::qWait(600);
        QTest::mouseDClick(&v, Qt::LeftButton, Qt::NoModifier, at(1500, 540));
        QTRY_COMPARE(ops->editingIndex(), text);
        const double size = ops->props().value("font.size").toDouble();
        for (QChar ch : QString("Hello canvas")) QTest::keyClick(&v, ch.toLatin1());
        ops->setProp("italic", true);
        QTest::keyClick(&v, Qt::Key_Escape);
        QTRY_COMPARE(ops->editingIndex(), -1);
        const QByteArray out = QByteArray::fromStdString(slide().elements(text).element().text().rtf_data());
        QCOMPARE(rtf::toPlainText(out), QString("Hello canvas"));
        QCOMPARE(ops->props().value("font.size").toDouble(), size);
        QVERIFY(ops->props().value("italic").toBool());
        ops->undo();
        QVERIFY(rtf::toPlainText(QByteArray::fromStdString(slide().elements(text).element().text().rtf_data())) != "Hello canvas");

        // opening and closing the text editor without typing leaves the document untouched
        const std::string untouched = slide().SerializeAsString(); // (autosave stamps the document date)
        QTest::qWait(600);
        QTest::mouseDClick(&v, Qt::LeftButton, Qt::NoModifier, at(1500, 540));
        QTRY_COMPARE(ops->editingIndex(), text);
        QTest::keyClick(&v, Qt::Key_Escape);
        QTRY_COMPARE(ops->editingIndex(), -1);
        QVERIFY(slide().SerializeAsString() == untouched);
    }
};

QTEST_MAIN(TestEditor)
#include "test_editor.moc"
