#include <QtTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextCursor>
#include "prodoc.h"
#include "renderer.h"
#include "rtf.h"

static const rv::data::Slide &slideWith(const rv::data::Presentation &p, const QString &needle)
{
    for (const auto &c : p.cues())
        if (auto *s = pro::slideOf(c); s && pro::slideText(s->base_slide()).contains(needle)) return s->base_slide();
    qFatal("slide not found");
}

class TestCore : public QObject {
    Q_OBJECT
    QStringList pro7() { return QDir(FIXTURES "/pro7").entryList({"*.pro"}, QDir::Files); }
    QString path(const QString &n) { return QString(FIXTURES "/pro7/") + n; }

private slots:
    void loadsEveryFixture()
    {
        QVERIFY(pro7().size() >= 10);
        for (const QString &n : pro7()) {
            rv::data::Presentation p;
            QVERIFY2(pro::loadPresentation(path(n), p), qPrintable(n));
            auto order = pro::slidesInOrder(p);
            QVERIFY2(order.size() == p.cues_size() || p.arrangements_size() > 0, qPrintable(n));
        }
    }

    void roundTripIsByteIdentical()
    {
        for (const QString &n : pro7()) {
            QFile f(path(n));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QByteArray in = f.readAll();
            rv::data::Presentation p;
            QVERIFY(p.ParseFromArray(in.constData(), int(in.size())));
            std::string out;
            p.SerializeToString(&out);
            QCOMPARE(QByteArray::fromStdString(out), in);
        }
    }

    void readsLyricsAndGroups()
    {
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(path("v7 - At the Cross.pro"), p));
        auto order = pro::slidesInOrder(p);
        QVERIFY(!order.isEmpty());
        QString all;
        for (const auto &r : order) all += pro::slideText(pro::slideOf(p.cues(r.cueIndex))->base_slide()) + "\n";
        QVERIFY2(all.contains("I know a place"), qPrintable(all.left(300)));
        QVERIFY(!order.first().groupName.isEmpty());
    }

    void rtfStyleAndUnicode()
    {
        QByteArray src = "{\\rtf1\\ansi{\\fonttbl\\f0\\fswiss Helvetica;\\f1\\fnil Arial-BoldMT;}{\\colortbl;\\red255\\green0\\blue0;}"
                         "\\pard\\qc\\f1\\fs120 \\cf1 Se\\'f1or \\u8212\\'3f\\\nl\\'ednea}";
        QTextDocument d;
        rtf::toDocument(src, &d);
        QCOMPARE(d.toPlainText(), QString::fromUtf8("Señor —\nlínea"));
        QTextCursor c(&d);
        c.movePosition(QTextCursor::NextCharacter);
        QCOMPARE(c.charFormat().fontPointSize(), 60.0);
        QCOMPARE(c.charFormat().foreground().color(), QColor(255, 0, 0));
        QVERIFY(c.charFormat().fontWeight() >= QFont::Bold);
        QVERIFY(c.blockFormat().alignment() & Qt::AlignHCenter);

        QByteArray back = rtf::fromDocument(&d);
        QVERIFY(back.contains("Arial-BoldMT"));
        QTextDocument d2;
        rtf::toDocument(back, &d2);
        QCOMPARE(d2.toPlainText(), d.toPlainText());
        QTextCursor c2(&d2);
        c2.movePosition(QTextCursor::NextCharacter);
        QCOMPARE(c2.charFormat().fontPointSize(), 60.0);
        QCOMPARE(c2.charFormat().foreground().color(), QColor(255, 0, 0));
    }

    void replaceTextKeepsStyle()
    {
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(path("v7 - At the Cross.pro"), p));
        const auto &el = slideWith(p, "I know a place").elements(0).element();
        QByteArray r = rtf::replaceText(QByteArray::fromStdString(el.text().rtf_data()), "Hola\nmundo");
        QCOMPARE(rtf::toPlainText(r), QString("Hola\nmundo"));
        QVERIFY(r.contains("\\fs120"));
    }

    void strokeWidthIsTwentyTimesPercent()
    {
        auto outline = [](const char *head) {
            QTextDocument d;
            rtf::toDocument(QByteArray("{\\rtf1\\ansi") + head + "{\\fonttbl\\f0 Helvetica;}{\\colortbl;\\red255\\green255\\blue255;}\\f0\\fs200\\cf1\\strokewidth100\\strokec0 x}", &d);
            return d.begin().begin().fragment().charFormat();
        };
        const QTextCharFormat win = outline(""), mac = outline("\\cocoartf2865");
        QCOMPARE(win.textOutline().widthF(), 0.05 * win.fontPointSize());
        QCOMPARE(win.foreground().color(), QColor(Qt::white));       // ProPresenter for Windows: fill + stroke
        QCOMPARE(mac.foreground().color().alpha(), 0);               // Cocoa: positive = hollow
    }

    void expandedColourTableAlpha()
    {
        QTextDocument d;
        rtf::toDocument("{\\rtf1\\ansi{\\fonttbl\\f0 Helvetica;}{\\colortbl;\\red255\\green0\\blue0;\\red255\\green255\\blue255;}"
                        "{\\*\\expandedcolortbl;\\csgenericrgb\\c100000\\c0\\c0\\c100000;\\csgenericrgb\\c100000\\c100000\\c100000\\c0;}\\f0\\fs40\\cf1\\cb2 x}", &d);
        for (const QByteArray &again : {QByteArray(), rtf::fromDocument(&d)}) { // as read, then through our own writer
            if (!again.isEmpty()) rtf::toDocument(again, &d);
            const auto f = d.begin().begin().fragment().charFormat();
            QCOMPARE(f.foreground().color(), QColor(255, 0, 0));
            QVERIFY(f.background().style() == Qt::NoBrush || f.background().color().alpha() == 0);
        }
        QTextDocument h;
        QTextCharFormat half; half.setForeground(QColor(0, 0, 255, 128));
        QTextCursor(&h).insertText("x", half);
        QTextDocument h2;
        rtf::toDocument(rtf::fromDocument(&h), &h2);
        QCOMPARE(h2.begin().begin().fragment().charFormat().foreground().color().rgba(), QColor(0, 0, 255, 128).rgba());
    }

    void unsetGroupColourIsNotBlack()
    {
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(path("Amazing Grace.pro"), p));
        const auto refs = pro::slidesInOrder(p);
        QVERIFY(!refs.isEmpty());
        QVERIFY(!refs.first().groupColor.isValid());
    }

    void rendersText()
    {
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(path("v7 - At the Cross.pro"), p));
        const auto &slide = slideWith(p, "I know a place");
        QImage img = render::slideImage(slide, {480, 270});
        int lit = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) lit += qGray(img.pixel(x, y)) > 128;
        img.save(QDir::temp().filePath("ambon_render_test.png"));
        QVERIFY2(lit > 300, qPrintable(QString::number(lit)));
    }

    void createSaveReload()
    {
        auto p = pro::newPresentation("Nueva");
        pro::addTextSlide(p, "Primera");
        pro::addTextSlide(p, "Segunda línea");
        QTemporaryDir dir;
        QString f = dir.filePath("Nueva.pro");
        QVERIFY(pro::savePresentation(f, p));
        rv::data::Presentation q;
        QVERIFY(pro::loadPresentation(f, q));
        QCOMPARE(q.cues_size(), 2);
        QCOMPARE(pro::slideText(pro::slideOf(q.cues(1))->base_slide()), QString::fromUtf8("Segunda línea"));
    }
};

QTEST_MAIN(TestCore)
#include "test_core.moc"
