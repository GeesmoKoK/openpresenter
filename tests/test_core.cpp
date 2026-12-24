#include <QtTest>
#include <QFontDatabase>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextCursor>
#include "prodoc.h"
#include "renderer.h"
#include "rtf.h"
#include "chords.h"
#include "themedoc.h"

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
        QVERIFY(pro::loadPresentation(path("v7 - Come Thou Fount.pro"), p));
        auto order = pro::slidesInOrder(p);
        QVERIFY(!order.isEmpty());
        QString all;
        for (const auto &r : order) all += pro::slideText(pro::slideOf(p.cues(r.cueIndex))->base_slide()) + "\n";
        QVERIFY2(all.contains("Thou Fount of every blessing"), qPrintable(all.left(300)));
        QVERIFY(!order.first().groupName.isEmpty());
    }

    // As version 22 may write them: the order only in the new lists, plus fields that no schema knows yet.
    void readsVersion22Lists()
    {
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(path("Amazing Grace.pro"), p));
        QStringList want;
        for (const auto &r : pro::slidesInOrder(p)) want << r.groupName + ":" + pro::slideText(pro::slideOf(p.cues(r.cueIndex))->base_slide());

        rv::data::Presentation v2 = p, nodes = p;
        for (auto &g : *v2.mutable_cue_groups()) g.mutable_cue_identifiers_v2()->Swap(g.mutable_cue_identifiers());
        auto *arr = v2.add_arrangements();
        arr->mutable_uuid()->set_string("A1");
        *arr->add_group_identifiers_v2() = v2.cue_groups(1).group().uuid();
        for (const auto &g : p.cue_groups()) {
            auto *n = nodes.add_cue_group_placements();
            *n->mutable_uuid() = g.group().uuid();
            n->mutable_group()->set_name(g.group().name());
            for (const auto &c : g.cue_identifiers()) { auto *k = nodes.add_cue_group_placements(); *k->mutable_uuid() = c; k->mutable_cue(); }
        }
        nodes.clear_cue_groups();
        for (rv::data::Presentation *doc : {&v2, &nodes}) {
            doc->mutable_application_info()->mutable_application_version()->set_major_version(22);
            QByteArray bytes = QByteArray::fromStdString(doc->SerializeAsString());
            bytes += QByteArray("\xc2\xbb\x01\x03new", 7);   // field 3000: "new"
            rv::data::Presentation back;
            QVERIFY(pro::parsePresentation(bytes, back));
            QStringList got;
            for (const auto &r : pro::slidesInOrder(back)) got << r.groupName + ":" + pro::slideText(pro::slideOf(back.cues(r.cueIndex))->base_slide());
            QCOMPARE(got, want);
            QVERIFY(back.SerializeAsString().find("new") != std::string::npos);   // kept when saving
            QCOMPARE(back.application_info().application_version().major_version(), 22u);
        }
        rv::data::Presentation back = v2;
        pro::adoptNewLists(back);
        QCOMPARE(pro::slidesInOrder(back, "A1").size(), p.cue_groups(1).cue_identifiers_size());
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
        QVERIFY(pro::loadPresentation(path("v7 - Come Thou Fount.pro"), p));
        const auto &el = slideWith(p, "Thou Fount of every blessing").elements(0).element();
        QByteArray r = rtf::replaceText(QByteArray::fromStdString(el.text().rtf_data()), "Hola\nmundo");
        QCOMPARE(rtf::toPlainText(r), QString("Hola\nmundo"));
        QVERIFY(r.contains("\\fs120"));
    }

    void anOutlineStaysOnItsWord()
    {
        QTextDocument d, back;
        QTextCursor c(&d);
        QTextCharFormat plain, lined;
        plain.setFontPointSize(60);
        lined = plain;
        lined.setTextOutline(QPen(Qt::red, 3));
        c.insertText("one ", plain); c.insertText("two", lined); c.insertText(" three", plain);
        c.insertBlock(); c.insertText("four", plain);
        rtf::toDocument(rtf::fromDocument(&d), &back);
        QString outlined;
        for (auto b = back.begin(); b.isValid(); b = b.next())
            for (auto it = b.begin(); !it.atEnd(); ++it) if (it.fragment().charFormat().textOutline().style() != Qt::NoPen) outlined += it.fragment().text();
        QCOMPARE(outlined, QString("two"));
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
        QVERIFY(pro::loadPresentation(path("v7 - Come Thou Fount.pro"), p));
        const auto &slide = slideWith(p, "Thou Fount of every blessing");
        QImage img = render::slideImage(slide, {480, 270});
        int lit = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) lit += qGray(img.pixel(x, y)) > 128;
        img.save(QDir::temp().filePath("openpresenter_render_test.png"));
        QVERIFY2(lit > 300, qPrintable(QString::number(lit)));
    }

    void paragraphMetricsInSlideUnits() // tolerances: Qt rounds line heights to pixels
    {
        auto height = [](const QByteArray &para, const char *text = "a\\\nb\\\nc") {
            rv::data::Graphics::Text t;
            t.set_rtf_data(("{\\rtf1{\\fonttbl\\f0 Arial;}\\pard" + para + "\\f0\\fs100 " + text + "}").toStdString());
            QTextDocument d;
            render::layoutText(t, &d, 1000);
            return d.size().height();
        };
        const double plain = height("");
        QCOMPARE(height("\\sl20\\slmult0"), plain);          // "normal" of the Windows app
        QVERIFY(std::abs(height("\\sl480\\slmult1") - 2 * plain) < 6);
        QVERIFY(std::abs(height("\\sl-800") - 120) < 4);         // exactly 40 per line
        QVERIFY(std::abs(height("\\slleading200") - plain - 30) < 4);
        QVERIFY(std::abs(height("\\sb200\\sa400") - plain - 60) < 4); // spaces add up between paragraphs only
    }

    void textAttributesSurviveEditing()
    {
        rv::data::Graphics::Text t;
        t.set_rtf_data("{\\rtf1{\\fonttbl\\f0 Arial;}{\\colortbl;\\red255\\green0\\blue0;}\\pard\\tx2000\\slminimum800\\f0\\fs100 one {\\ulthdash\\ulc1 two}{\\super 3}{\\scaps x}{\\strike\\strikestyle9 y}}");
        auto *a = t.mutable_attributes();
        auto chord = [&](int s, int e, const char *c) { auto *x = a->add_custom_attributes(); x->mutable_range()->set_start(s); x->mutable_range()->set_end(e); x->set_chord(c); };
        chord(0, 4, "G"); chord(4, 6, "G"); chord(4000, 2000000000, "Z"); chord(-5, -1, "Y"); // out of range: ignored
        QTextDocument d;
        rtf::load(t, &d);
        rtf::store(&d, &t);
        const std::string once = t.SerializeAsString();
        rtf::load(t, &d);
        rtf::store(&d, &t);
        QCOMPARE(t.SerializeAsString(), once);
        QTextCursor c(&d);
        c.setPosition(5);
        QCOMPARE(c.charFormat().intProperty(rtf::UnderlineLook), 2 | 2 << 4);
        QCOMPARE(c.charFormat().underlineColor(), QColor(Qt::red));
        QCOMPARE(d.begin().blockFormat().doubleProperty(rtf::LineMin), 40.0);
        QCOMPARE(d.begin().blockFormat().tabPositions().size(), 1);
        rtf::setPlainText(&t, "one more two3xy");               // text typed before the second chord moves it
        QVector<std::pair<int, int>> g;
        for (const auto &x : a->custom_attributes()) if (x.chord() == "G") g.push_back({x.range().start(), x.range().end()});
        QCOMPARE(g.size(), 2);
        QCOMPARE(g[1].first, 9);
        QVERIFY(QByteArray::fromStdString(t.rtf_data()).contains("ulthdash"));
    }

    void themeRestylesButKeepsWords()
    {
        auto text = [](const char *name, const QString &t, int size) {
            auto e = pro::defaultTextElement(t);
            e.set_name(name);
            e.mutable_text()->set_rtf_data(QByteArray::fromStdString(e.text().rtf_data()).replace("fs120", "fs" + QByteArray::number(size)).toStdString());
            return e;
        };
        rv::data::Slide t, s;
        auto shape = pro::defaultTextElement({}); shape.clear_text(); shape.set_name("Band");
        *t.add_elements()->mutable_element() = shape;
        *t.add_elements()->mutable_element() = text("Title", "sample", 200);
        *t.add_elements()->mutable_element() = text("Body", "sample", 100);
        t.mutable_elements(2)->mutable_element()->mutable_bounds()->mutable_origin()->set_y(777);
        t.mutable_size()->set_width(1280); t.mutable_size()->set_height(720);
        *s.add_elements()->mutable_element() = text("Body", "plain words {\\b bold} end", 60);
        s.mutable_elements(0)->mutable_element()->mutable_text()->set_rtf_data("{\\rtf1{\\fonttbl\\f0 Arial;}\\pard\\f0\\fs60 plain words {\\b bold} end}");
        const auto id = pro::uuid(s.elements(0).element().uuid());
        theme::apply(t, &s);
        QCOMPARE(s.elements_size(), 3);
        QCOMPARE(pro::uuid(s.elements(2).element().uuid()), id);              // matched by name although it is the second box
        QCOMPARE(s.elements(2).element().bounds().origin().y(), 777.0);
        QCOMPARE(s.size().width(), 1280.0);
        QCOMPARE(pro::slideText(s).trimmed(), QString("plain words bold end"));
        QTextDocument d;
        rtf::load(s.elements(2).element().text(), &d);
        QTextCursor c(&d);
        c.setPosition(3);
        QCOMPARE(c.charFormat().fontPointSize(), 50.0);
        QVERIFY(c.charFormat().fontWeight() < QFont::Bold);
        c.setPosition(14);
        QCOMPARE(c.charFormat().fontPointSize(), 50.0);
        QVERIFY(c.charFormat().fontWeight() >= QFont::Bold);                  // the special run stays
        auto own = shape; pro::newUuid(own.mutable_uuid()); own.set_name("Mine");
        *s.add_elements()->mutable_element() = own;
        theme::apply(t, &s);                                                  // no second band, own shape stays
        QCOMPARE(s.elements_size(), 4);
        rv::data::Slide bare;
        *bare.add_elements()->mutable_element() = text("X", "", 80);
        theme::apply(bare, &s);
        QCOMPARE(s.elements_size(), 2);
        QCOMPARE(pro::slideText(s).trimmed(), QString("plain words bold end"));

        // pictures and shapes of ProPresenter have an empty text and stay, also with a second theme
        rv::data::Presentation feature;
        QVERIFY(pro::loadPresentation(FIXTURES "/pro7/v7 - Feature Test.pro", feature));
        auto &pictures = *pro::mutableSlideOf(feature.mutable_cues(1))->mutable_base_slide();
        auto &shapes = *pro::mutableSlideOf(feature.mutable_cues(3))->mutable_base_slide();
        auto names = [](const rv::data::Slide &x) { QStringList n; for (const auto &e : x.elements()) n << QString::fromStdString(e.element().name()); return n; };
        for (int i = 0; i < 2; ++i) {
            theme::apply(t, &pictures);
            theme::apply(t, &shapes);
            const QStringList a = names(pictures), b = names(shapes);
            QVERIFY2(a.contains("Divider Line") && a.contains("Background Image") && a.count("Band") == 1, qPrintable(a.join(", ")));
            QVERIFY2(b.contains("web content") && b.contains("image") && b.contains("shape") && b.contains("a box") && b.count("Band") == 1, qPrintable(b.join(", ")));
        }
        // the words go to the theme's text, not to a filled shape before it
        rv::data::Slide filled = t, sung;
        *filled.mutable_elements(0)->mutable_element()->mutable_text() = text("Band", "", 60).text();
        filled.mutable_elements(0)->mutable_element()->mutable_fill()->set_enable(true);
        *sung.add_elements()->mutable_element() = text("Verse", "sing", 60);
        theme::apply(filled, &sung);
        QCOMPARE(names(sung), QStringList({"Band", "Title", "Body"}));
        QCOMPARE(rtf::toPlainText(QByteArray::fromStdString(sung.elements(1).element().text().rtf_data())), QString("sing"));

        // theme file <-> presentation
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("Themes/A");
        const QString f = dir.filePath("Themes/A/Theme");
        QVERIFY(theme::isTheme(f));
        auto p = pro::newPresentation("A");
        *pro::mutableSlideOf(p.mutable_cues(pro::addTextSlide(p, {})))->mutable_base_slide() = t;
        p.mutable_cues(0)->mutable_actions(0)->mutable_label()->set_text("Lyrics");
        QVERIFY(theme::save(f, p));
        rv::data::Presentation back;
        QVERIFY(theme::load(f, back));
        QCOMPARE(back.cues_size(), 1);
        QCOMPARE(back.cues(0).actions(0).label().text(), std::string("Lyrics"));
        QCOMPARE(pro::slideOf(back.cues(0))->base_slide().SerializeAsString(), t.SerializeAsString());
    }

    void chordNames()
    {
        using chords::display;
        for (const auto &[from, to] : {std::pair{"C6/9", "D6/9"}, {"(D)", "(E)"}, {"(G/B)", "(A/C#)"}, {"(Em7)", "(F#m7)"}, {"C6/9/E", "D6/9/F#"}, {"D7sus4/A", "E7sus4/B"}, {"N.C.", "N.C."}})
            QCOMPARE(display(from, 0, "G", "A"), QString(to));
        QCOMPARE(display("F#m7/C#", 0, "", ""), QString("F#m7/C#"));
        QCOMPARE(display("G/B", 0, "G", "Bb"), QString("Bb/D"));
        QCOMPARE(display("F#m", 0, "A", "Bb"), QString("Gm"));
        QCOMPARE(display("C", 0, "C", "F#"), QString("F#"));
        QCOMPARE(display("F", 0, "C", "F#"), QString("B"));
        QCOMPARE(display("Bm", 0, "Am", "Em"), QString("F#m"));
        QCOMPARE(display("Em7", 1, "G", "C"), QString("6m7"));
        QCOMPARE(display("D/F#", 1, "G", ""), QString("5/7"));
        QCOMPARE(display("F", 1, "G", ""), QString("b7"));
        QCOMPARE(display("Em7", 2, "G", ""), QString("vi7"));
        QCOMPARE(display("Cmaj7", 2, "G", ""), QString("IVmaj7"));
        QCOMPARE(display("Bbm", 3, "", ""), QString("Sibm"));
        QCOMPARE(display("N.C.", 1, "G", ""), QString("N.C."));
        rv::data::Presentation::Music m;
        QVERIFY(chords::setKey(&m, true, "F#m"));
        QCOMPARE(m.user().music_key(), rv::data::MusicKeyScale::MUSIC_KEY_F_SHARP);
        QCOMPARE(chords::keyName(m, true), QString("F#m"));
        QVERIFY(!chords::setKey(&m, true, "H"));
    }

    void buildsPlayInStoredOrder()
    {
        using B = rv::data::Slide::Element::Build;
        rv::data::Slide s;
        for (int i = 0; i < 3; ++i) { *s.add_elements()->mutable_element() = pro::defaultTextElement("a\nb\nc"); }
        auto build = [](B *b, const char *id, B::Start start, double delay) {
            b->mutable_uuid()->set_string(id); b->set_start(start); b->set_delaytime(delay); b->mutable_transition()->set_duration(1);
        };
        build(s.mutable_elements(0)->mutable_build_in(), "A", B::START_ON_CLICK, 0);
        build(s.mutable_elements(0)->mutable_build_out(), "AO", B::START_WITH_SLIDE, 2);
        build(s.mutable_elements(1)->mutable_build_in(), "B", B::START_AFTER_PREVIOUS, 0.5);
        s.mutable_elements(2)->set_reveal_type(rv::data::Slide::Element::TEXT_REVEAL_TYPE_BULLET);
        s.mutable_elements(2)->set_reveal_from_index(1);
        for (const char *id : {"A", "B", "nope", "B"}) s.add_element_build_order()->set_string(id);
        const auto steps = render::buildSteps(s);
        QCOMPARE(steps.size(), 4);                       // slide, A+B, bullet 2, bullet 3
        QCOMPARE(steps[0].size(), 1);
        QVERIFY(steps[0][0].out && steps[0][0].start == 2);
        QCOMPARE(steps[1].size(), 2);
        QCOMPARE(steps[1][1].element, 1);
        QCOMPARE(steps[1][1].start, 1.5);                // after A's second, plus its delay
        QCOMPARE(steps[2][0].reveal, 1);
        QCOMPARE(steps[3][0].reveal, 2);
        // hidden element paints nothing; a half revealed text paints less than the whole one
        auto lit = [&](const QHash<int, render::ElementAnim> &anim) {
            render::Context ctx; ctx.anim = &anim;
            const QImage img = render::slideImage(s, {480, 270}, ctx);
            int n = 0;
            for (int y = 0; y < 270; ++y) for (int x = 0; x < 480; ++x) n += qGray(img.pixel(x, y)) > 40;
            return n;
        };
        s.mutable_elements()->DeleteSubrange(0, 2);
        render::ElementAnim none, half;
        none.shown = 0;
        half.revealType = 1; half.reveal = {1, 0, 0};
        QCOMPARE(lit({{0, none}}), 0);
        QVERIFY(lit({{0, half}}) > 0 && lit({{0, half}}) < lit({}) / 2);
    }

    // a text that comes letter by letter, word by word or line by line
    void textComesInPieces()
    {
        QString font;
        for (const char *f : {"Arial", "Liberation Sans"}) if (QFontDatabase::families().contains(f)) font = f;
        if (font.isEmpty()) QSKIP("no font here whose letters are known");
        rv::data::Presentation p = pro::newPresentation("Pieces");
        p.clear_cues(); p.clear_cue_groups();
        pro::addTextSlide(p, "Holy holy holy\nLord God");
        rv::data::Slide s = pro::slideOf(p.cues(0))->base_slide();
        auto *text = s.mutable_elements(0)->mutable_element()->mutable_text();
        QTextDocument doc;
        rtf::load(*text, &doc);
        QTextCursor whose(&doc);
        whose.select(QTextCursor::Document);
        QTextCharFormat known;
        known.setFontFamilies({font});
        whose.mergeCharFormat(known);
        rtf::store(&doc, text);
        const QSize size(960, 540);
        auto at = [&](const char *text, int by, double shown, const char *dir = "up", bool out = false) {
            render::ElementAnim a;
            a.text = text; a.textBy = by; a.shown = shown; a.textDirection = dir; a.out = out;
            const QHash<int, render::ElementAnim> anim{{0, a}};
            render::Context ctx; ctx.anim = &anim;
            return render::slideImage(s, size, ctx);
        };
        auto lit = [](const QImage &i, const QRect &r) { int n = 0; for (int y = r.top(); y <= r.bottom(); ++y) for (int x = r.left(); x <= r.right(); ++x) n += qGray(i.pixel(x, y)) > 60; return n; };
        const QImage whole = render::slideImage(s, size);
        const QRect all = whole.rect(), left(0, 0, 480, 270), right(480, 0, 480, 270), second(0, 270, 960, 270);
        QVERIFY(lit(whole, left) > 500 && lit(whole, right) > 500 && lit(whole, second) > 500);
        if (const QString dir = qEnvironmentVariable("OPENPRESENTER_E2E_SHOTS"); !dir.isEmpty())
            for (const char *t : {"fade", "slide", "grow", "bounce", "type"}) at(t, 1, 0.5).save(dir + "/text-" + t + ".png");
        for (int by : {1, 2, 4}) {
            // every piece in its place: the text as it is without an animation, without seams
            const QImage end = at("type", by, 0.99);
            int off = 0;
            for (int y = 0; y < 540; ++y) for (int x = 0; x < 960; ++x) off += std::abs(qGray(end.pixel(x, y)) - qGray(whole.pixel(x, y))) > 60;
            QVERIFY2(off < 200, qPrintable(QString("by %1: %2").arg(by).arg(off)));
            QCOMPARE(lit(at("fade", by, 0.001), all), 0);
        }
        for (const char *t : {"fade", "slide", "grow", "bounce", "type"}) {   // reading order: the start first, the second line last
            const QImage half = at(t, 2, 0.5);
            QVERIFY2(lit(half, left) > 500 && lit(half, second) < lit(whole, second) / 2, t);
        }
        const QImage leaves = at("type", 4, 0.5, "up", true);     // on its way out the first line goes first
        QVERIFY(lit(leaves, left) + lit(leaves, right) == 0 && lit(leaves, second) > 500);
        QVERIFY(at("slide", 4, 0.1, "left") != at("slide", 4, 0.1, "right"));
        // a soft shadow is blurred once, not for every frame
        rv::data::Slide soft = s;
        auto *shadow = soft.mutable_elements(0)->mutable_element()->mutable_text()->mutable_shadow();
        shadow->set_enable(true); shadow->set_radius(10); shadow->set_offset(6); shadow->set_opacity(1);
        auto frame = [&](double shown) {
            render::ElementAnim a; a.text = "fade"; a.textBy = 1; a.shown = shown;
            const QHash<int, render::ElementAnim> anim{{0, a}};
            render::Context ctx; ctx.anim = &anim;
            QElapsedTimer t; t.start();
            render::slideImage(soft, {1920, 1080}, ctx);
            return t.nsecsElapsed() / 1e6;
        };
        const double first = frame(0.2);
        double later = 1e9;
        for (int i = 0; i < 5; ++i) later = std::min(later, frame(0.3 + i * 0.1));
        QVERIFY2(later < first / 2, qPrintable(QString("%1 ms, then %2 ms").arg(first).arg(later)));
    }

    // where the slide on air is after an edit of the play order: * is its row, | the gap that it left
    void followsAPlaceInTheOrder()
    {
        const struct { const char *before, *id, *after; } cases[] = {
            {"abC*de", "C", "bC*de"}, {"abC*de", "C", "aabC*de"}, {"abC*de", "C", "abC*Cde"}, {"abC*de", "C", "deC*ab"},
            {"abC*de", "C", "ab|de"}, {"ab|de", "C", "abC*de"}, {"ab|de", "C", "b|de"}, {"ab|de", "C", "abx|de"}, {"abC*", "C", "ab|"}, {"C*ab", "C", "|ab"},
            {"abC*de", "C", "ab|e"}, {"abC*", "C", "xy|z"},
            {"aCbC*d", "C", "abC*d"}, {"aCbC*d", "C", "CaCbC*d"}, {"aC*bCd", "C", "a|bCd"}, {"a|bCd", "C", "aC*bCd"}, {"aCbC*", "C", "aCbC*C"}, {"aCbC*", "C", "C*aCb"}, {"", "C", "C*a"},
        };
        for (const auto &c : cases) {
            auto parse = [](const char *t, pro::Place *at) {
                QStringList l;
                for (const char *p = t; *p; ++p) {
                    if (*p == '*') *at = {int(l.size()) - 1, true};
                    else if (*p == '|') *at = {int(l.size()), false};
                    else l << QString(QChar(*p));
                }
                return l;
            };
            pro::Place at, want;
            const QStringList before = parse(c.before, &at), after = parse(c.after, &want);
            const pro::Place got = pro::follow(before, at, c.id, after);
            QVERIFY2(got.row == want.row && got.there == want.there, qPrintable(QString("%1 -> %2: %3 %4").arg(c.before, c.after).arg(got.row).arg(got.there)));
        }
        QStringList longer;
        for (int i = 0; i < 5000; ++i) longer << QString::number(i);
        QStringList turned(longer.crbegin(), longer.crend());
        QCOMPARE(pro::follow(longer, {10, true}, "10", turned).row, 4989);   // too many rows to compare: still found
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
