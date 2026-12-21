#include <QtTest>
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
};

QTEST_MAIN(TestEditor)
#include "test_editor.moc"
