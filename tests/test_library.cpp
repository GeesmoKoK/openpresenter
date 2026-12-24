#include <QBuffer>
#include <QtTest>
#include <QFontDatabase>
#include <QDirIterator>
#include <QImage>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextCursor>
#include <QTemporaryDir>
#include <climits>
#include "appcontroller.h"
#include "bible.h"
#include "transitions.h"
#include <QSettings>
#include "importers.h"
#include "slideops.h"
#include "settings.h"
#include "notifications.h"
#include "platform.h"
#include "docstore.h"
#include "editorops.h"
#include "reflow.h"
#include "renderer.h"
#include "rtf.h"
#include "search.h"
#include "zip.h"

static QString firstText(const rv::data::Cue &c)
{
    auto *s = pro::slideOf(c);
    return s ? pro::slideText(s->base_slide()) : QString();
}

static QByteArray readAll(const QString &p)
{
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

class TestLibrary : public QObject {
    Q_OBJECT
private slots:
    // first of all: nothing is live yet
    void itemNamesStartWithTheSelection()
    {
        QTemporaryDir tmp;
        auto *app = AppController::instance();
        app->setProRoot(tmp.path());
        QVERIFY(app->livePath().isEmpty());
        QVERIFY(app->itemName(0).isEmpty());
        app->setCurrentPlaylist(app->createPlaylist("Sunday"));
        app->addHeader("Welcome", Qt::red);
        app->addHeader("Sermon", Qt::red);
        app->setSelectedItem(0);
        QCOMPARE(app->itemName(0), QString("Welcome"));
        QCOMPARE(app->itemName(1), QString("Sermon"));
        app->setCurrentPlaylist({});
    }

    void initTestCase()
    {
        // never touch the user's library or settings
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("OpenPresenterTest");
        static QTemporaryDir root;
        qputenv("OPENPRESENTER_ROOT", root.path().toUtf8());
    }

    void zipRefusesOverlapsAndTotalOverflow()
    {
        const QList<zip::Entry> in{{"a", QByteArray(5000, 'x')}, {"b", QByteArray(5000, 'y')}};
        const QByteArray z = zip::write(in, true);
        bool ok = true;
        zip::read(z, &ok, 7000); // each entry fits, the sum does not
        QVERIFY(!ok);
        QCOMPARE(zip::read(z, &ok, 12000).size(), 2);
        QVERIFY(ok);
        zip::read(zip::write(in, false), &ok, 1); // stored entries do not count
        QVERIFY(ok);
        for (bool deflate : {false, true}) {
            QByteArray evil = zip::write(in, deflate);
            const int cd = int(evil.lastIndexOf(QByteArray("PK\x01\x02", 4)));
            qToLittleEndian<quint32>(0, evil.data() + cd + 42); // both entries share the first local header
            ok = true;
            QVERIFY(zip::read(evil, &ok).isEmpty());
            QVERIFY(!ok);
        }
    }

    void exportLeavesForeignFilesOut()
    {
        QTemporaryDir media, other;
        auto put = [](const QString &p) { QFile f(p); return f.open(QIODevice::WriteOnly) && f.write("SECRET") == 6; };
        const QString key = other.filePath("id_rsa"), photo = other.filePath("photo.png"), good = media.filePath("bg.png"), link = media.filePath("link.png");
        QVERIFY(put(key) && put(photo) && put(good) && symlink(key, link));
        auto p = imp::fromText("B", "hello");
        for (const QString &f : {key, photo, good, link}) {
            auto *a = p.mutable_cues(0)->add_actions();
            a->set_type(rv::data::Action::ACTION_TYPE_MEDIA);
            pro::setFileUrl(a->mutable_media()->mutable_element()->mutable_url(), f);
        }
        auto names = [](const QByteArray &z) { QStringList n; for (const auto &e : zip::read(z)) n << e.name; return n; };
        imp::ExportReport rep;
        QCOMPARE(names(imp::exportBundle(p, "B", {}, {{media.path()}}, &rep)), QStringList({"bg.png", "B.pro"}));
        QCOMPARE(rep.outside, QStringList{QFileInfo(photo).canonicalFilePath()});
        QCOMPARE(rep.rejected, QStringList({key, link}));
        QCOMPARE(names(imp::exportBundle(p, "B", {}, {{media.path()}, true})), QStringList({"photo.png", "bg.png", "B.pro"}));

        // same rules for playlists: the media of the documents and the documents themselves
        const QString doc = media.filePath("B.pro");
        QVERIFY(pro::savePresentation(doc, p));
        rv::data::Playlist pl;
        for (const QString &f : {doc, key}) pro::setFileUrl(pl.mutable_items()->add_items()->mutable_presentation()->mutable_document_path(), f);
        rep = {};
        const QStringList n = names(imp::exportPlaylist(pl, {}, {}, {{media.path()}}, &rep));
        QCOMPARE(n.size(), 3);
        QVERIFY(n.contains("data") && n.contains("B.pro") && n.last().endsWith("bg.png"));
        QVERIFY(rep.rejected.contains(key));
    }

    void zipRoundTripAndCorrupt()
    {
        QList<zip::Entry> in{{"a.txt", QByteArray(5000, 'x')}, {"dir/b.bin", "hello"}};
        for (bool deflate : {false, true}) {
            bool ok = false;
            auto out = zip::read(zip::write(in, deflate), &ok);
            QVERIFY(ok);
            QCOMPARE(out.size(), 2);
            QCOMPARE(out[0].data, in[0].data);
            QCOMPARE(out[1].name, QString("dir/b.bin"));
        }
        QByteArray good = zip::write(in, true);
        for (QByteArray bad : {QByteArray(), QByteArray("PK\x03\x04garbage"), good.left(good.size() / 2), good.left(40)}) {
            bool ok = true;
            zip::read(bad, &ok);
            QVERIFY(!ok);
        }
        // central directory pointing outside the archive / huge sizes must fail, not crash
        QByteArray evil = good;
        int cd = int(evil.lastIndexOf(QByteArray("PK\x01\x02", 4)));
        qToLittleEndian<quint32>(0xFFFFFFF0u, evil.data() + cd + 20);
        bool ok = true;
        zip::read(evil, &ok);
        QVERIFY(!ok);
    }

    // Optional: OPENPRESENTER_SAMPLES=<folder> reads every document below it (files of others that we cannot publish).
    void realSamples()
    {
        const QString root = qEnvironmentVariable("OPENPRESENTER_SAMPLES");
        if (root.isEmpty()) QSKIP("OPENPRESENTER_SAMPLES is not set");
        QMap<QString, int> versions;
        int files = 0;
        QStringList bad;
        auto look = [&](const rv::data::Presentation &p, const QString &name) {
            const auto &v = p.application_info().application_version();
            ++versions[QString("%1.%2").arg(v.major_version()).arg(v.minor_version())];
            const auto refs = pro::slidesInOrder(p);
            if (p.cues_size() && refs.isEmpty() && !p.has_selected_arrangement()) bad << name + ": no slides";
            for (const auto &r : refs)
                if (const auto *s = pro::slideOf(p.cues(r.cueIndex)); s && render::slideImage(s->base_slide(), {320, 180}).isNull()) bad << name + ": blank picture";
        };
        QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next(), ext = it.fileInfo().suffix().toLower();
            const QString name = QDir(root).relativeFilePath(f);
            QTemporaryDir tmp;
            rv::data::Presentation p;
            if (ext == "pro") {
                if (!pro::loadPresentation(f, p)) { bad << name + ": not read"; continue; }
                rv::data::Presentation raw, again;
                raw.ParseFromString(readAll(f).toStdString());
                again.ParseFromString(p.SerializeAsString());
                if (raw.SerializeAsString() != again.SerializeAsString()) bad << name + ": changed by a round trip";
                look(p, name);
            } else if (ext == "probundle") {
                if (!imp::importBundle(readAll(f), tmp.filePath("media"), p)) { bad << name + ": not read"; continue; }
                look(p, name);
            } else if (ext == "proplaylist") {
                QList<rv::data::Playlist> out;
                QStringList written;
                if (!imp::importPlaylist(readAll(f), tmp.filePath("lib"), tmp.filePath("media"), out, &written)) { bad << name + ": not read"; continue; }
                for (const QString &w : written) if (pro::loadPresentation(w, p)) look(p, name);
            } else continue;
            ++files;
        }
        qInfo() << files << "files" << versions;
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join("\n")));
    }

    void pro5TextStandsInAttributes()
    {
        const QByteArray text = QByteArray("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil Arial;}\\f0\\fs96 Amazing grace}").toBase64();
        const QByteArray doc = "<RVPresentationDocument height=\"768\" width=\"1024\"><groups><RVSlideGrouping name=\"Verse 1\" uuid=\"A\"><slides><RVDisplaySlide UUID=\"B\"><displayElements>"
            "<RVTextElement UUID=\"C\" RTFData=\"" + text + "\"><_-RVRect3D-_position x=\"10\" y=\"20\" z=\"0\" width=\"300\" height=\"200\"/></RVTextElement>"
            "</displayElements></RVDisplaySlide></slides></RVSlideGrouping></groups></RVPresentationDocument>";
        rv::data::Presentation p;
        QVERIFY(imp::fromPro6(doc, "Old", p));
        QCOMPARE(p.cues_size(), 1);
        const auto &e = pro::slideOf(p.cues(0))->base_slide().elements(0).element();
        QCOMPARE(rtf::toPlainText(QByteArray::fromStdString(e.text().rtf_data())).trimmed(), QString("Amazing grace"));
        QCOMPARE(e.bounds().size().width(), 300.0);
        rv::data::Presentation cut;
        QVERIFY(imp::fromPro6(doc.left(doc.indexOf("</displayElements>")), "Cut", cut));
        QTRY_VERIFY(std::ranges::any_of(Notifications::instance()->items(), [](const QVariant &v) { return v.toMap()["text"].toString().startsWith("Cut is cut short"); }));
        // a line of chords is no heading
        p = imp::fromSongText("Song", "[Verse 1]\n[G] [C] [D]\nwords", {});
        QCOMPARE(p.cue_groups_size(), 1);
        QCOMPARE(p.cue_groups(0).group().name(), std::string("Verse 1"));
    }

    void pro6ImportsEveryFixture()
    {
        const QDir d(FIXTURES "/pro6");
        const QStringList files = d.entryList({"*.pro6"});
        QVERIFY(files.size() >= 3);
        for (const QString &f : files) {
            rv::data::Presentation p;
            QVERIFY2(imp::fromPro6(readAll(d.filePath(f)), QFileInfo(f).completeBaseName(), p), qPrintable(f));
            rv::data::Presentation back;
            QVERIFY(back.ParseFromString(p.SerializeAsString()));
            for (const auto &g : p.cue_groups())
                for (const auto &id : g.cue_identifiers())
                    QVERIFY(std::any_of(p.cues().begin(), p.cues().end(), [&](const rv::data::Cue &c) { return pro::uuid(c.uuid()) == pro::uuid(id); }));
        }
        rv::data::Presentation p;
        QVERIFY(imp::fromPro6(readAll(d.filePath("v6 - Amazing Grace.pro6")), "Amazing Grace", p));
        QCOMPARE(p.cue_groups_size(), 5);
        QCOMPARE(p.cues_size(), 9);
        QCOMPARE(p.arrangements_size(), 1);
        QCOMPARE(QString::fromStdString(p.arrangements(0).name()), QString("Worship"));
        QCOMPARE(p.arrangements(0).group_identifiers_size(), 6);
        QCOMPARE(QString::fromStdString(p.ccli().artist_credits()), QString("John Newton"));
        QString all;
        for (const auto &c : p.cues()) all += firstText(c) + "\n";
        QVERIFY2(all.contains("Amazing grace how sweet the sound", Qt::CaseInsensitive), qPrintable(all));
        QVERIFY(pro::color(p.cue_groups(1).group().color()) == QColor(0, 0, 255));
        // pictures on slides and hot keys
        int pictures = 0, keys = 0;
        for (const QString &f : d.entryList({"*.pro6"})) {
            rv::data::Presentation q;
            QVERIFY(imp::fromPro6(readAll(d.filePath(f)), "q", q));
            for (const auto &c : q.cues()) {
                keys += c.hot_key().code() == rv::data::KEY_CODE_ANSI_G;
                for (const auto &e : pro::slideOf(c)->base_slide().elements())
                    if (e.element().fill().has_media()) { ++pictures; QVERIFY(e.element().bounds().size().width() > 0 && !e.element().has_text()); }
            }
        }
        QVERIFY(pictures >= 3);
        QCOMPARE(keys, 1);

        rv::data::Presentation empty;
        QVERIFY(imp::fromPro6(readAll(d.filePath("v6 - Empty.pro6")), "Empty", empty));
        QCOMPARE(empty.cues_size(), 0);
    }

    void textImportSplitsOnBlankLines()
    {
        auto p = imp::fromText("Song", "[Verse 1]\nLine one\nLine two\n\nLine three\n\n\n[Chorus]\nSing\n");
        QCOMPARE(p.cues_size(), 3);
        QCOMPARE(p.cue_groups_size(), 2);
        QCOMPARE(firstText(p.cues(0)), QString("Line one\nLine two"));
        QCOMPARE(QString::fromStdString(p.cue_groups(1).group().name()), QString("Chorus"));
        QCOMPARE(p.cue_groups(0).cue_identifiers_size(), 2);
        auto plain = imp::fromText("Plain", "a\n\nb\n\nc");
        QCOMPARE(plain.cues_size(), 3);
        QCOMPARE(plain.cue_groups_size(), 0);
    }

    void songTextFiles()
    {
        const QStringList mine{"Verse 1", "Chorus", "Blessing"};
        auto names = [](const rv::data::Presentation &p) { QStringList n; for (const auto &g : p.cue_groups()) n << QString::fromStdString(g.group().name()); return n; };
        // names of groups on lines of their own; a longer line is text
        auto p = imp::fromSongText("Song", "Verse 1\r\nAmazing grace\r\nhow sweet\r\n\r\nChorus:\r\nChorus of angels\r\n\r\nverse 2\r\nTwas grace\r\n\r\nBlessing\r\nAmen", mine);
        QCOMPARE(names(p), QStringList({"Verse 1", "Chorus", "verse 2", "Blessing"}));
        QCOMPARE(p.cues_size(), 4);
        QCOMPARE(firstText(p.cues(0)), QString("Amazing grace\nhow sweet"));
        QCOMPARE(firstText(p.cues(1)), QString("Chorus of angels"));
        QCOMPARE(p.arrangements_size(), 0);
        // a file with [ ] says itself what a group is
        p = imp::fromSongText("Song", "[A]\nChorus\n\nx", mine);
        QCOMPARE(names(p), QStringList("A"));
        QCOMPARE(firstText(p.cues(0)), QString("Chorus"));
        // the chorus again, with its words and without; other words are another group
        p = imp::fromSongText("Song", "Verse 1\na\n\nChorus\nc\n\nd\n\nVerse 2\nb\n\nChorus\nc\n\nd\n\nBridge\ne\n\nChorus\n\nChorus\nlast", mine);
        QCOMPARE(names(p), QStringList({"Verse 1", "Chorus", "Verse 2", "Bridge", "Chorus 2"}));
        QCOMPARE(p.cues_size(), 6);
        QCOMPARE(p.arrangements_size(), 1);
        QStringList shown;
        for (const auto &r : pro::slidesInOrder(p)) shown << firstText(p.cues(r.cueIndex));
        QCOMPARE(shown, QStringList({"a", "c", "d", "b", "c", "d", "e", "c", "d", "last"}));
        // words before the first group: nothing is left out
        p = imp::fromSongText("Song", "title\n\nChorus\nc\n\nVerse 1\na\n\nChorus\nc", mine);
        QCOMPARE(p.cues_size(), 4);
        QCOMPARE(p.arrangements_size(), 0);
        auto order = [](const rv::data::Presentation &p) { QStringList l; for (const auto &r : pro::slidesInOrder(p)) l << r.groupName + ":" + firstText(p.cues(r.cueIndex)); return l; };
        QCOMPARE(order(p), QStringList({":title", "Chorus:c", "Verse 1:a", "Chorus 2:c"}));   // and stay where they are
        p = imp::fromSongText("Song", "[A]\na\n\n[]\nloose\n\nmore\n\n[B]\nb\n\n[]\nend", mine);
        QCOMPARE(order(p), QStringList({"A:a", ":loose", ":more", "B:b", ":end"}));
        QCOMPARE(order(imp::fromSongText("Song", imp::reflowText(p), mine)), order(p));     // out as text and in again
        QCOMPARE(imp::fromSongText("Song", "", mine).cues_size(), 0);

        // SongSelect: the title and the credits are not lyrics
        for (const QString &credits : {"CCLI Song # 4768151\nAnn Bee | Cee Dee\n", "Ann Bee | Cee Dee\nCCLI Song # 4768151\n"}) {
            p = imp::fromSongText("Song", QString("Amazing Test\n\nVerse 1\na\nb\n\nChorus\nc\n\n") + credits
                                              + QChar(0xA9) + " 2006 Some Music (Admin. by Other)\nFor use solely with the SongSelect Terms of Use.  All rights reserved. www.ccli.com\nCCLI License # 99", mine);
            QCOMPARE(p.cues_size(), 2);
            QCOMPARE(p.ccli().song_number(), 4768151u);
            QCOMPARE(p.ccli().song_title(), std::string("Amazing Test"));
            QCOMPARE(p.ccli().author(), std::string("Ann Bee, Cee Dee"));
            QCOMPARE(p.ccli().copyright_year(), 2006u);
            QCOMPARE(p.ccli().publisher(), std::string("Some Music (Admin. by Other)"));
        }
    }

    void missingFontsAreReplaced()
    {
        const QStringList here = QFontDatabase::families();
        const QString other = here.contains("Liberation Serif") ? "Liberation Serif" : "Times New Roman";
        if (!here.contains(other) || !(here.contains("Arial") || here.contains("Liberation Sans"))) QSKIP("the fonts of this test are not here");
        QTemporaryDir dir;
        auto *store = DocStore::instance();
        rv::data::Presentation p = pro::newPresentation("Song");
        p.clear_cues(); p.clear_cue_groups();
        for (const char *t : {"one", "two", "three"}) pro::addTextSlide(p, t);
        auto text = [](rv::data::Presentation &p, int i) { return pro::mutableSlideOf(p.mutable_cues(i))->mutable_base_slide()->mutable_elements(0)->mutable_element()->mutable_text(); };
        const std::string rtf = "{\\rtf1\\ansi{\\fonttbl\\f0\\fnil NoSuchFont-Bold;\\f1\\fnil OtherLostFont;}{\\colortbl;\\red255\\green0\\blue0;}\\pard\\qr\\f0\\fs120\\cf1 Big\\f1\\fs60\\i  small}";
        text(p, 0)->set_rtf_data(rtf);
        text(p, 0)->mutable_attributes()->mutable_font()->set_family("No Such Font");
        text(p, 0)->mutable_attributes()->mutable_font()->set_size(60);
        text(p, 1)->set_rtf_data("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil NoSuchFont;}\\f0\\fs120 }");   // an empty box
        pro::mutableSlideOf(p.mutable_cues(2))->mutable_notes()->set_rtf_data(rtf);
        const std::string untouched = text(p, 2)->rtf_data();
        const QString in = dir.filePath("In.pro"), old = dir.filePath("Old.pro");
        QVERIFY(pro::savePresentation(in, p) && pro::savePresentation(old, p));
        const QByteArray before = readAll(old);
        LibraryOps ops;
        QCOMPARE(ops.missingFonts({in}), QStringList({"No Such Font", "Other Lost Font"}));
        store->get(in)->set_name("Edited, not saved");
        ops.replaceFonts({in}, {{"No Such Font", other}});
        QCOMPARE(ops.missingFonts({in}), QStringList({"Other Lost Font"}));
        rv::data::Presentation q;
        QVERIFY(pro::loadPresentation(in, q));
        QCOMPARE(q.name(), std::string("Edited, not saved"));
        QTextDocument d;
        for (const std::string &s : {text(q, 0)->rtf_data(), pro::mutableSlideOf(q.mutable_cues(2))->notes().rtf_data()}) {
            rtf::toDocument(QByteArray::fromStdString(s), &d);
            QCOMPARE(d.toPlainText(), QString("Big small"));
            QCOMPARE(d.begin().blockFormat().alignment() & Qt::AlignHorizontal_Mask, Qt::AlignRight);
            QTextCursor c(&d);
            c.setPosition(2);
            const QTextCharFormat big = c.charFormat();
            c.movePosition(QTextCursor::End);
            const QTextCharFormat small = c.charFormat();
            QCOMPARE(big.fontFamilies().toStringList(), QStringList{other});
            QCOMPARE(big.fontPointSize(), 60.0);
            QVERIFY(big.fontWeight() >= QFont::Bold && !big.fontItalic());   // only the name of the lost font said so
            QCOMPARE(big.foreground().color(), QColor(Qt::red));
            QCOMPARE(small.fontFamilies().toStringList(), QStringList{"Other Lost Font"});
            QCOMPARE(small.fontPointSize(), 30.0);
            QVERIFY(small.fontWeight() < QFont::Bold && small.fontItalic());
        }
        QCOMPARE(text(q, 0)->attributes().font().family(), other.toStdString());
        QCOMPARE(text(q, 0)->attributes().font().size(), 60.0);
        QVERIFY(QByteArray::fromStdString(text(q, 1)->rtf_data()).contains(other.toLatin1()));
        QCOMPARE(text(q, 2)->rtf_data(), untouched);
        QCOMPARE(readAll(old), before);
    }

    void searchForgivesAccentsAndApostrophes()
    {
        QTemporaryDir dir;
        QVERIFY(pro::savePresentation(dir.filePath("Canci\u00F3n.pro"), imp::fromSongText("x", QStringLiteral("first\nSe\u00F1or, you don\u2019t let go"), {})));
        for (const char *q : {"don't let", "don\u2019t LET", "senor", "Se\u00F1or", "cancion"})
            QCOMPARE(QuickSearch::searchDirs({dir.path()}, QString::fromUtf8(q), 9).size(), 1);
        QCOMPARE(QuickSearch::searchDirs({dir.path()}, "senor", 9)[0].toMap()["snippet"].toString(), QStringLiteral("Se\u00F1or, you don\u2019t let go"));

        const QString words = QString::fromUtf8("Se\u00f1or, salv\u00f3 \u2014 \u201cs\u00ed\u201d \u20ac");
        QCOMPARE(imp::decodeText(words.toUtf8()), words);
        QCOMPARE(imp::decodeText("\xEF\xBB\xBF" + words.toUtf8()), words);
        QCOMPARE(imp::decodeText("Se\xF1or, salv\xF3 \x97 \x93s\xED\x94 \x80"), words);
        for (const auto e : {QStringConverter::Utf16LE, QStringConverter::Utf16BE}) {
            QStringEncoder to(e, QStringConverter::Flag::WriteBom);
            const QByteArray bytes = to(words);
            QCOMPARE(imp::decodeText(bytes), words);
        }
    }

    void pptxTextImport()
    {
        auto slide = [](const QString &a, const QString &b) {
            return QString("<p:sld xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\">"
                           "<p:cSld><p:spTree><p:sp><p:txBody><a:p><a:r><a:t>%1</a:t></a:r></a:p></p:txBody></p:sp>"
                           "<p:sp><p:txBody><a:p><a:r><a:t>%2</a:t></a:r><a:br/><a:r><a:t>more</a:t></a:r></a:p></p:txBody></p:sp></p:spTree></p:cSld></p:sld>")
                .arg(a, b).toUtf8();
        };
        QByteArray pptx = zip::write({{"[Content_Types].xml", "<Types/>"}, {"ppt/slides/slide10.xml", slide("Ten", "x")}, {"ppt/slides/slide2.xml", slide("Title", "Body")}}, true);
        rv::data::Presentation p;
        QVERIFY(imp::fromPptx(pptx, "Deck", p));
        QCOMPARE(p.cues_size(), 2);
        QCOMPARE(firstText(p.cues(0)), QString("Title\nBody\nmore"));
        QVERIFY(firstText(p.cues(1)).startsWith("Ten"));
    }

    // every run and paragraph keeps its own look
    void pptxRunsKeepTheirLook()
    {
        const QString slide = "<p:sld xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\"><p:cSld><p:spTree>"
            "<p:sp><p:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"6096000\" cy=\"3429000\"/></a:xfrm></p:spPr><p:txBody><a:bodyPr>%1</a:bodyPr>"
            "<a:p/>"
            "<a:p><a:pPr algn=\"ctr\"><a:lnSpc><a:spcPct val=\"200000\"/></a:lnSpc><a:spcBef><a:spcPct val=\"50000\"/></a:spcBef></a:pPr><a:r><a:rPr sz=\"6000\" b=\"1\"><a:solidFill><a:srgbClr val=\"FF0000\"/></a:solidFill></a:rPr><a:t>Heading</a:t></a:r></a:p>"
            "<a:p><a:pPr algn=\"l\"/><a:r><a:rPr sz=\"2000\"/><a:t>Small </a:t></a:r><a:r><a:rPr sz=\"2000\" i=\"1\"><a:highlight><a:srgbClr val=\"00FF00\"/></a:highlight></a:rPr><a:t>slanted</a:t></a:r></a:p>"
            "<a:p><a:r><a:t>Plain</a:t></a:r></a:p></p:txBody></p:sp></p:spTree></p:cSld></p:sld>";
        auto read = [&](const QString &fit, QTextDocument &doc) {
            rv::data::Presentation p;
            if (!imp::fromPptx(zip::write({{"[Content_Types].xml", "<Types/>"}, {"ppt/slides/slide1.xml", slide.arg(fit).toUtf8()}}, true), "Deck", p)) return false;
            rtf::setSlideMetrics(&doc);
            rtf::toDocument(QByteArray::fromStdString(pro::slideOf(p.cues(0))->base_slide().elements(0).element().text().rtf_data()), &doc);
            return true;
        };
        auto at = [](QTextDocument &doc, const QString &word) { return doc.find(word).charFormat(); };
        QTextDocument doc;
        QVERIFY(read({}, doc));
        QCOMPARE(doc.toPlainText(), QString("Heading\nSmall slanted\nPlain"));
        QCOMPARE(at(doc, "Heading").fontPointSize(), 120.0);
        QCOMPARE(at(doc, "Small").fontPointSize(), 40.0);
        QCOMPARE(at(doc, "slanted").fontPointSize(), 40.0);
        QCOMPARE(at(doc, "Plain").fontPointSize(), 36.0);              // PowerPoint's 18
        QVERIFY(at(doc, "Heading").fontWeight() >= QFont::Bold && at(doc, "Small").fontWeight() < QFont::Bold);
        QVERIFY(at(doc, "slanted").fontItalic() && !at(doc, "Small").fontItalic());
        QCOMPARE(at(doc, "Heading").foreground().color(), QColor(Qt::red));
        QCOMPARE(at(doc, "Small").foreground().color(), QColor(Qt::white));
        QCOMPARE(at(doc, "slanted").foreground().color(), QColor(Qt::white));   // the marker is not its colour
        QCOMPARE(doc.begin().blockFormat().lineHeight(), 200.0);
        QVERIFY(doc.begin().blockFormat().alignment() & Qt::AlignHCenter);
        QVERIFY(doc.begin().next().blockFormat().lineHeightType() != QTextBlockFormat::ProportionalHeight || doc.begin().next().blockFormat().lineHeight() == 100);
        QVERIFY(!(doc.begin().next().blockFormat().alignment() & Qt::AlignHCenter));
        // text that PowerPoint made smaller to fit
        QTextDocument fit;
        QVERIFY(read("<a:normAutofit fontScale=\"50000\" lnSpcReduction=\"20000\"/>", fit));
        QCOMPARE(at(fit, "Heading").fontPointSize(), 60.0);
        QCOMPARE(at(fit, "Small").fontPointSize(), 20.0);
        QVERIFY(std::abs(fit.begin().blockFormat().lineHeight() - 180) < 1);
    }

    // what a placeholder does not say comes from its layout, its master and the master's styles
    void pptxPlaceholdersFollowTheirMaster()
    {
        const QString ns = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\"";
        auto rels = [](std::initializer_list<std::pair<const char *, const char *>> l) {
            QByteArray o = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
            int i = 0;
            for (auto [type, to] : l) o += "<Relationship Id=\"r" + QByteArray::number(++i) + "\" Type=\"http://x/" + type + "\" Target=\"" + to + "\"/>";
            return o + "</Relationships>";
        };
        auto box = [](const QString &ph, const QString &body, const QString &xf = "<a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"6096000\" cy=\"3429000\"/></a:xfrm>") {
            return "<p:sp><p:nvSpPr><p:nvPr><p:ph " + ph + "/></p:nvPr></p:nvSpPr><p:spPr>" + xf + "</p:spPr><p:txBody>" + body + "</p:txBody></p:sp>"; };
        auto para = [](const QString &t, const QString &pr = {}) { return "<a:p>" + pr + "<a:r><a:rPr lang=\"es\"/><a:t>" + t + "</a:t></a:r></a:p>"; };
        const QString slide = "<p:sld " + ns + "><p:cSld><p:bg><p:bgPr><a:solidFill><a:schemeClr val=\"dk2\"/></a:solidFill></p:bgPr></p:bg><p:spTree>"
            + box("type=\"ctrTitle\"", "<a:bodyPr/>" + para("Heading"), "") + box("idx=\"1\"", "<a:bodyPr/>" + para("One") + para("Under", "<a:pPr lvl=\"1\"/>") + para("Two")
            + para("First", "<a:pPr><a:buAutoNum type=\"arabicPeriod\"/></a:pPr>") + para("Second", "<a:pPr><a:buAutoNum type=\"arabicPeriod\"/></a:pPr>") + para("Bare", "<a:pPr><a:buNone/></a:pPr>"), "") + "</p:spTree></p:cSld></p:sld>";
        const QString layout = "<p:sldLayout " + ns + "><p:cSld><p:spTree>" + box("type=\"ctrTitle\"", "<a:bodyPr anchor=\"b\"/><a:lstStyle><a:lvl1pPr algn=\"l\"><a:defRPr sz=\"8000\"/></a:lvl1pPr></a:lstStyle>")
            + box("idx=\"1\"", "<a:bodyPr/><a:lstStyle/>") + "</p:spTree></p:cSld></p:sldLayout>";
        const QString master = "<p:sldMaster " + ns + "><p:cSld><p:spTree>" + box("type=\"title\"", "<a:bodyPr anchor=\"ctr\"/>") + box("type=\"body\" idx=\"7\"", "<a:bodyPr/>") + "</p:spTree></p:cSld><p:txStyles>"
            "<p:titleStyle><a:lvl1pPr algn=\"r\"><a:defRPr sz=\"6600\" b=\"1\"><a:solidFill><a:srgbClr val=\"FFFF00\"/></a:solidFill></a:defRPr></a:lvl1pPr></p:titleStyle>"
            "<p:bodyStyle><a:lvl1pPr marL=\"228600\" indent=\"-228600\"><a:buChar char=\"\u2022\"/><a:defRPr sz=\"4000\"/></a:lvl1pPr><a:lvl2pPr marL=\"685800\" indent=\"-228600\"><a:buChar char=\"\u2013\"/><a:defRPr sz=\"2000\"/></a:lvl2pPr></p:bodyStyle></p:txStyles></p:sldMaster>";
        const QString theme = "<a:theme " + ns + "><a:themeElements><a:clrScheme><a:dk2><a:srgbClr val=\"1F3A7A\"/></a:dk2></a:clrScheme></a:themeElements></a:theme>";
        rv::data::Presentation p;
        const QByteArray deck = zip::write({{"ppt/slides/slide1.xml", slide.toUtf8()}, {"ppt/slides/_rels/slide1.xml.rels", rels({{"slideLayout", "../slideLayouts/slideLayout1.xml"}})},
            {"ppt/slideLayouts/slideLayout1.xml", layout.toUtf8()}, {"ppt/slideLayouts/_rels/slideLayout1.xml.rels", rels({{"slideMaster", "../slideMasters/slideMaster1.xml"}})},
            {"ppt/slideMasters/slideMaster1.xml", master.toUtf8()}, {"ppt/slideMasters/_rels/slideMaster1.xml.rels", rels({{"theme", "../theme/theme1.xml"}})}, {"ppt/theme/theme1.xml", theme.toUtf8()}}, true);
        QVERIFY(imp::fromPptx(deck, "Deck", p));
        const auto &s = pro::slideOf(p.cues(0))->base_slide();
        QCOMPARE(pro::color(s.background_color()), QColor("#1F3A7A"));
        rv::data::Presentation bare;
        QVERIFY(imp::fromPptx(deck, "Deck", bare, {}, false));
        QVERIFY(!pro::slideOf(bare.cues(0))->base_slide().draws_background_color());
        QCOMPARE(s.elements_size(), 2);
        QTextDocument title, body;
        for (auto [i, d] : {std::pair{0, &title}, {1, &body}}) { rtf::setSlideMetrics(d); rtf::toDocument(QByteArray::fromStdString(s.elements(i).element().text().rtf_data()), d); }
        const QTextCharFormat h = title.find("Heading").charFormat();
        QCOMPARE(h.fontPointSize(), 160.0);                       // the layout's
        QVERIFY(h.fontWeight() >= QFont::Bold);                   // the master's
        QCOMPARE(h.foreground().color(), QColor(Qt::yellow));
        QVERIFY(!(title.begin().blockFormat().alignment() & (Qt::AlignHCenter | Qt::AlignRight)));
        QCOMPARE(s.elements(0).element().text().vertical_alignment(), rv::data::Graphics::Text::VERTICAL_ALIGNMENT_BOTTOM);
        QCOMPARE(s.elements(1).element().text().vertical_alignment(), rv::data::Graphics::Text::VERTICAL_ALIGNMENT_TOP);
        QCOMPARE(body.find("One").charFormat().fontPointSize(), 80.0);
        QCOMPARE(body.find("Under").charFormat().fontPointSize(), 40.0);
        QStringList marks;
        for (QTextBlock b = body.begin(); b.isValid(); b = b.next()) marks << b.blockFormat().stringProperty(rtf::ListMark);
        QCOMPARE(marks, QStringList({"\u2022", "\u2013", "\u2022", "1.", "2.", ""}));
        QCOMPARE(body.begin().blockFormat().leftMargin(), 0.0);
        QCOMPARE(body.begin().next().blockFormat().leftMargin(), 72.0);   // half an inch
    }

    void pptxTableIsText()
    {
        const QString cell = "<a:tc><a:txBody><a:p><a:r><a:t>%1</a:t></a:r></a:p></a:txBody><a:tcPr><a:solidFill><a:srgbClr val=\"FF0000\"/></a:solidFill></a:tcPr></a:tc>";
        auto row = [&](const QString &a, const QString &b) { return "<a:tr h=\"1\">" + cell.arg(a) + cell.arg(b) + "</a:tr>"; };
        const QString slide = "<p:sld xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\" xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\"><p:cSld><p:spTree>"
            "<p:sp><p:txBody><a:p><a:r><a:t>Times</a:t></a:r></a:p></p:txBody></p:sp><p:graphicFrame><p:xfrm><a:off x=\"635000\" y=\"1270000\"/><a:ext cx=\"6350000\" cy=\"1270000\"/></p:xfrm>"
            "<a:graphic><a:graphicData><a:tbl>" + row("Sunday", "10:00") + row("Friday", "19:00") + "</a:tbl></a:graphicData></a:graphic></p:graphicFrame></p:spTree></p:cSld></p:sld>";
        rv::data::Presentation p;
        QVERIFY(imp::fromPptx(zip::write({{"[Content_Types].xml", "<Types/>"}, {"ppt/slides/slide1.xml", slide.toUtf8()}}, true), "Deck", p));
        const QString text = pro::slideText(pro::slideOf(p.cues(0))->base_slide());
        QVERIFY2(text.contains("Sunday   10:00\nFriday   19:00") && text.contains("Times"), qPrintable(text));
        for (const auto &e : pro::slideOf(p.cues(0))->base_slide().elements()) QVERIFY(!e.element().fill().enable());
    }

    void groupKeepsTheOrder()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("Groups.pro");
        rv::data::Presentation made;
        auto group = [&](const char *name, const QStringList &texts) {
            auto *g = made.add_cue_groups()->mutable_group();
            pro::newUuid(g->mutable_uuid());
            g->set_name(name);
            const QString id = pro::uuid(g->uuid());
            for (const QString &t : texts) pro::addTextSlide(made, t, id);
            return id;
        };
        const QString v = group("Verse 1", {"a", "b", "c"}), c = group("Chorus", {"d", "e"});
        auto *arr = made.add_arrangements();
        pro::newUuid(arr->mutable_uuid());
        for (const QString &id : {v, c, v}) arr->add_group_identifiers()->set_string(id.toStdString());
        const QString live = pro::uuid(arr->uuid());
        pro::addTextSlide(made, "loose");
        for (auto &g : *made.mutable_cue_groups())   // the last one is in no group
            for (int i = g.cue_identifiers_size() - 1; i >= 0; --i)
                if (pro::uuid(g.cue_identifiers(i)) == pro::uuid(made.cues(5).uuid())) g.mutable_cue_identifiers()->DeleteSubrange(i, 1);
        QVERIFY(pro::savePresentation(path, made));
        auto *doc = DocStore::instance()->get(path);
        SlideOps ops;
        auto order = [&](const QString &a) { QString r; for (const auto &s : pro::slidesInOrder(*doc, a)) r += QString::number(s.cueIndex); return r; };
        auto names = [&] { QStringList r; for (const auto &s : pro::slidesInOrder(*doc, "-")) r << s.groupName; return r.join(','); };
        const QString all = order("-"), arranged = order(live);
        QCOMPARE(all, QString("012345"));
        QCOMPARE(arranged, QString("01234012"));
        auto same = [&] { return order("-") == all && order(live) == arranged; };
        const QVariantMap bridge{{"name", "Bridge"}, {"color", QColor("#112233")}, {"uuid", "ABC"}};
        ops.assignGroup(path, 1, bridge);
        QVERIFY(same()); QCOMPARE(names(), QString("Verse 1,Bridge,Bridge,Chorus,Chorus,"));
        ops.assignGroup(path, 2, {{"name", "chorus"}});   // a name the file has already
        QVERIFY(same()); QCOMPARE(names(), QString("Verse 1,Bridge,Chorus,Chorus,Chorus,"));
        ops.assignGroup(path, 3, bridge);                 // the first of its group: all of it
        QVERIFY(same()); QCOMPARE(names(), QString("Verse 1,Bridge,Chorus,Bridge,Bridge,"));
        ops.assignGroup(path, 5, bridge);
        QVERIFY(same()); QCOMPARE(names(), QString("Verse 1,Bridge,Chorus,Bridge,Bridge,Bridge"));
        ops.assignGroup(path, 2, bridge);
        QVERIFY(same()); QCOMPARE(names(), QString("Verse 1,Bridge,Bridge,Bridge,Bridge,Bridge"));
        QVERIFY(doc->cue_groups_size() > 2);   // the arrangement plays the parts on their own: they stay apart
        QSet<QString> ids;
        for (const auto &g : doc->cue_groups()) ids << pro::uuid(g.group().uuid());
        QCOMPARE(ids.size(), doc->cue_groups_size());
        const QString first = pro::uuid(doc->cue_groups(0).group().uuid());
        const int groups = doc->cue_groups_size();
        ops.deleteSlide(path, 0);   // the only slide of Verse 1
        QCOMPARE(doc->cue_groups_size(), groups - 1);
        QVERIFY(doc->arrangements(0).group_identifiers_size() > 0);
        for (const auto &g : doc->arrangements(0).group_identifiers()) QVERIFY(pro::uuid(g) != first);
        QCOMPARE(pro::color(doc->cue_groups(0).group().color(), true).name(), QString("#112233"));
    }

    void failedSavesAreTold()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("Song.pro");
        QVERIFY(pro::savePresentation(path, imp::fromText("Song", "one")));
        auto *store = DocStore::instance();
        QVERIFY(store->get(path));
        auto told = [&] { int n = 0; for (const auto &v : Notifications::instance()->items()) n += v.toMap()["text"].toString().contains("Song.pro"); return n; };
        QVERIFY(QDir(dir.path()).rename("Song.pro", "away") && QDir(dir.path()).mkdir("Song.pro"));   // nothing can be written there, on any system
        for (int i = 0; i < 2; ++i) { store->touch(path); QVERIFY(!store->save(path)); }
        QTRY_COMPARE(told(), 1);
        QVERIFY(store->isDirty(path));
        QVERIFY(QDir(dir.path()).rmdir("Song.pro"));
        QTRY_VERIFY_WITH_TIMEOUT(!store->isDirty(path), 12000);   // tried again by itself
        QVERIFY(QFileInfo(path).isFile());
    }

    void pptxPicturesAndPlaces()
    {
        QTemporaryDir tmp;
        QBuffer png; png.open(QIODevice::WriteOnly);
        QImage red(4, 4, QImage::Format_RGB32); red.fill(Qt::red); red.save(&png, "PNG");
        const QByteArray ns = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"";
        const QByteArray relHead = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
        auto rel = [](const char *id, const char *type, const char *target) { return QByteArray("<Relationship Id=\"") + id + "\" Type=\"http://x/" + type + "\" Target=\"" + target + "\"/>"; };
        const QByteArray deck = zip::write({
            // 960x540 pt, so one point is two units; the second slide file is shown first
            {"ppt/presentation.xml", "<p:presentation " + ns + "><p:sldIdLst><p:sldId id=\"1\" r:id=\"b\"/><p:sldId id=\"2\" r:id=\"a\"/></p:sldIdLst><p:sldSz cx=\"12192000\" cy=\"6858000\"/></p:presentation>"},
            {"ppt/_rels/presentation.xml.rels", relHead + rel("a", "slide", "slides/slide1.xml") + rel("b", "slide", "slides/slide2.xml") + "</Relationships>"},
            {"ppt/slides/slide1.xml", "<p:sld " + ns + "><p:cSld><p:spTree><p:sp><p:txBody><a:p><a:r><a:t>Last</a:t></a:r></a:p></p:txBody></p:sp></p:spTree></p:cSld></p:sld>"},
            {"ppt/slides/slide2.xml", "<p:sld " + ns + "><p:cSld><p:bg><p:bgPr><a:solidFill><a:srgbClr val=\"102030\"/></a:solidFill></p:bgPr></p:bg><p:spTree>"
                "<p:sp><p:nvSpPr><p:nvPr><p:ph type=\"title\"/></p:nvPr></p:nvSpPr><p:txBody><a:p><a:r><a:rPr sz=\"4000\"><a:solidFill><a:srgbClr val=\"00FF00\"/></a:solidFill></a:rPr><a:t>Title</a:t></a:r></a:p></p:txBody></p:sp>"
                "<p:grpSp><p:grpSpPr><a:xfrm><a:off x=\"1270000\" y=\"0\"/><a:ext cx=\"1270000\" cy=\"1270000\"/><a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"2540000\" cy=\"2540000\"/></a:xfrm></p:grpSpPr>"
                "<p:pic><p:blipFill><a:blip r:embed=\"i\"/></p:blipFill><p:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"2540000\" cy=\"2540000\"/></a:xfrm></p:spPr></p:pic></p:grpSp></p:spTree></p:cSld></p:sld>"},
            {"ppt/slides/_rels/slide2.xml.rels", relHead + rel("i", "image", "../media/image1.png") + rel("l", "slideLayout", "../slideLayouts/slideLayout1.xml") + "</Relationships>"},
            {"ppt/slideLayouts/slideLayout1.xml", "<p:sldLayout " + ns + "><p:cSld><p:spTree><p:sp><p:nvSpPr><p:nvPr><p:ph type=\"title\"/></p:nvPr></p:nvSpPr><p:spPr><a:xfrm><a:off x=\"635000\" y=\"1270000\"/><a:ext cx=\"6350000\" cy=\"1270000\"/></a:xfrm></p:spPr></p:sp></p:spTree></p:cSld></p:sldLayout>"},
            {"ppt/media/image1.png", png.data()}}, true);
        rv::data::Presentation p;
        QVERIFY(imp::fromPptx(deck, "Deck", p, tmp.path()));
        QCOMPARE(p.cues_size(), 2);
        QCOMPARE(firstText(p.cues(0)), QString("Title"));
        QCOMPARE(firstText(p.cues(1)), QString("Last"));
        const auto &s = pro::slideOf(p.cues(0))->base_slide();
        QCOMPARE(s.elements_size(), 2);
        QCOMPARE(pro::color(s.background_color()), QColor("#102030"));
        const auto &pic = s.elements(1).element();     // the order of the file
        QVERIFY(QFileInfo::exists(pro::resolveUrl(pic.fill().media().url(), {})));
        QCOMPARE(pic.bounds().origin().x(), 200.0);    // group moved by 100 pt and halved
        QCOMPARE(pic.bounds().size().width(), 200.0);
        const auto &title = s.elements(0).element();
        QCOMPARE(title.bounds().origin().x(), 100.0);  // from the layout
        QCOMPARE(title.bounds().size().width(), 1000.0);
        QVERIFY(QByteArray::fromStdString(title.text().rtf_data()).contains("\\fs160"));
    }

    void pptxNotesShapesAndTransitions()
    {
        using Shape = rv::data::Graphics::Path::Shape;
        const QByteArray ns = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\" "
                              "xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\" xmlns:p14=\"http://schemas.microsoft.com/office/powerpoint/2010/main\"";
        auto rels = [](const QList<QPair<QByteArray, QByteArray>> &l) {
            QByteArray r = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
            for (const auto &[type, target] : l) r += "<Relationship Id=\"r" + type + "\" Type=\"http://x/" + type + "\" Target=\"" + target + "\"/>";
            return r + "</Relationships>";
        };
        auto shape = [](const QByteArray &geometry, const QByteArray &paint, const QByteArray &after = {}, const QByteArray &xfrm = {}) {
            return "<p:sp><p:spPr><a:xfrm" + xfrm + "><a:off x=\"635000\" y=\"0\"/><a:ext cx=\"1270000\" cy=\"1270000\"/></a:xfrm><a:prstGeom prst=\"" + geometry + "\"><a:avLst/></a:prstGeom>"
                   + paint + "</p:spPr>" + after + "</p:sp>";
        };
        auto fill = [](const QByteArray &c) { return "<a:solidFill>" + c + "</a:solidFill>"; };
        auto text = [](const QByteArray &t) { return "<p:txBody><a:p><a:r><a:t>" + t + "</a:t></a:r></a:p></p:txBody>"; };
        const QByteArray red = "<a:srgbClr val=\"FF0000\"/>";
        const QByteArray one = "<p:sld " + ns + "><p:cSld><p:spTree>"
            + shape("rect", fill(red) + "<a:effectLst><a:outerShdw><a:srgbClr val=\"0000FF\"/></a:outerShdw></a:effectLst>", {}, " rot=\"5400000\"")
            + shape("rect", "<a:noFill/>", text("On red"))
            + shape("roundRect", fill("<a:schemeClr val=\"accent1\"><a:alpha val=\"60000\"/></a:schemeClr>"))
            + shape("ellipse", "<a:noFill/><a:ln w=\"25400\">" + fill(red) + "</a:ln>")
            + shape("star5", {}, "<p:style><a:lnRef idx=\"0\"><a:schemeClr val=\"tx1\"/></a:lnRef><a:fillRef idx=\"1\"><a:schemeClr val=\"tx1\"/></a:fillRef></p:style>")
            + shape("rect", "<a:noFill/>")                 // nothing to see
            + shape("cloud", fill(red))                    // no shape of ours comes near
            + shape("rect", fill("<a:srgbClr val=\"FFFFFF\"/>"), text("On white"))
            + "</p:spTree></p:cSld><mc:AlternateContent><mc:Choice Requires=\"p14\"><p:transition spd=\"slow\" p14:dur=\"1250\"><p14:vortex dir=\"r\"/></p:transition></mc:Choice>"
              "<mc:Fallback><p:transition spd=\"slow\"><p:push dir=\"u\"/></p:transition></mc:Fallback></mc:AlternateContent></p:sld>";
        auto plain = [&](const QByteArray &transition) { return "<p:sld " + ns + "><p:cSld><p:spTree/></p:cSld>" + transition + "</p:sld>"; };
        const QByteArray deck = zip::write({
            {"ppt/slides/slide1.xml", one},
            {"ppt/slides/_rels/slide1.xml.rels", rels({{"slideLayout", "../slideLayouts/slideLayout1.xml"}, {"notesSlide", "../notesSlides/notesSlide1.xml"}})},
            {"ppt/slides/slide2.xml", plain("<p:transition spd=\"med\"><p:fade/></p:transition>")},
            {"ppt/slides/_rels/slide2.xml.rels", rels({{"notesSlide", "../../../../../../etc/passwd"}})},
            {"ppt/slides/slide3.xml", plain("<p:transition><p:newsflash/></p:transition>")},
            {"ppt/slides/slide4.xml", plain("<p:transition><p:cut/></p:transition>")},
            {"ppt/slides/slide5.xml", plain("<p:transition><p:wipe/></p:transition>")},
            {"ppt/slideLayouts/slideLayout1.xml", "<p:sldLayout " + ns + "/>"},
            {"ppt/slideLayouts/_rels/slideLayout1.xml.rels", rels({{"slideMaster", "../slideMasters/slideMaster1.xml"}})},
            {"ppt/slideMasters/slideMaster1.xml", "<p:sldMaster " + ns + "><p:clrMap bg1=\"lt1\" tx1=\"dk1\"/></p:sldMaster>"},
            {"ppt/slideMasters/_rels/slideMaster1.xml.rels", rels({{"slideLayout", "../slideLayouts/slideLayout1.xml"}, {"theme", "../theme/theme1.xml"}})},
            {"ppt/theme/theme1.xml", "<a:theme " + ns + "><a:themeElements><a:clrScheme name=\"x\"><a:dk1><a:sysClr val=\"windowText\" lastClr=\"010203\"/></a:dk1>"
                                     "<a:accent1><a:srgbClr val=\"4472C4\"/></a:accent1></a:clrScheme></a:themeElements></a:theme>"},
            {"ppt/notesSlides/notesSlide1.xml", "<p:notes " + ns + "><p:cSld><p:spTree>"
                "<p:sp><p:nvSpPr><p:nvPr><p:ph type=\"body\" idx=\"1\"/></p:nvPr></p:nvSpPr><p:txBody><a:p><a:r><a:t>Read John 3</a:t></a:r></a:p><a:p><a:r><a:t>Then pray</a:t></a:r></a:p></p:txBody></p:sp>"
                "<p:sp><p:nvSpPr><p:nvPr><p:ph type=\"sldNum\" idx=\"5\"/></p:nvPr></p:nvSpPr>" + text("77") + "</p:sp></p:spTree></p:cSld></p:notes>"}}, true);
        rv::data::Presentation p;
        QVERIFY(imp::fromPptx(deck, "Deck", p));
        QCOMPARE(p.cues_size(), 5);
        const auto *slide = pro::slideOf(p.cues(0));
        QCOMPARE(rtf::toPlainText(QByteArray::fromStdString(slide->notes().rtf_data())), QString("Read John 3\nThen pray"));
        QVERIFY(pro::slideOf(p.cues(1))->notes().rtf_data().empty());

        const auto &l = slide->base_slide().elements();
        QCOMPARE(l.size(), 6);
        const auto &bar = l[0].element();
        QVERIFY(!bar.has_text() && bar.fill().enable());
        QCOMPARE(pro::color(bar.fill().color()), QColor(255, 0, 0));
        QCOMPARE(bar.bounds().origin().x(), 100.0);
        QCOMPARE(bar.bounds().size().width(), 200.0);
        QCOMPARE(bar.rotation(), 90.0);
        QCOMPARE(pro::slideText(slide->base_slide()).section('\n', 0, 0), QString("On red"));
        QVERIFY(l[1].element().has_text() && !l[1].element().fill().enable());
        QCOMPARE(l[2].element().path().shape().type(), Shape::TYPE_ROUNDED_RECTANGLE);
        QVERIFY(std::abs(l[2].element().path().shape().rounded_rectangle().roundness() - 0.333) < 0.01);
        QCOMPARE(pro::color(l[2].element().fill().color(), true), QColor("#4472C4"));
        QVERIFY(std::abs(l[2].element().fill().color().alpha() - 0.6) < 0.01);
        QCOMPARE(l[3].element().path().shape().type(), Shape::TYPE_ELLIPSE);
        QVERIFY(!l[3].element().fill().enable() && l[3].element().stroke().enable());
        QCOMPARE(l[3].element().stroke().width(), 4.0);
        QCOMPARE(l[4].element().path().shape().type(), Shape::TYPE_STAR);
        QCOMPARE(pro::color(l[4].element().fill().color()), QColor(1, 2, 3));
        QVERIFY(!l[4].element().stroke().enable());
        QVERIFY(l[5].element().fill().enable() && l[5].element().has_text());
        QTextDocument doc;
        rtf::toDocument(QByteArray::fromStdString(l[5].element().text().rtf_data()), &doc);
        QTextCursor c(&doc);
        c.movePosition(QTextCursor::NextCharacter);
        QVERIFY(c.charFormat().foreground().color().lightness() < 40);   // not white on white

        auto transition = [&](int cue) { return Transitions::toMap(pro::slideOf(p.cues(cue))->transition()); };
        QCOMPARE(transition(0)["type"].toString(), QString("push"));   // the fallback of the one we do not have
        QCOMPARE(transition(0)["direction"].toString(), QString("up"));
        QCOMPARE(transition(0)["duration"].toDouble(), 1.0);
        QCOMPARE(transition(1)["type"].toString(), QString("dissolve"));
        QCOMPARE(transition(1)["duration"].toDouble(), 0.75);
        QVERIFY(!pro::slideOf(p.cues(2))->has_transition());           // follows the global one
        QCOMPARE(transition(3)["type"].toString(), QString("cut"));
        QCOMPARE(transition(4)["type"].toString() + transition(4)["direction"].toString(), QString("wipeleft"));
    }

    void pptxLinesFreeformsAndPresets()
    {
        using GE = rv::data::Graphics::Element;
        const QByteArray ns = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\"";
        // in pixels of our slide
        auto shape = [](const QByteArray &tag, const QByteArray &geometry, QRect r, const QByteArray &paint, const QByteArray &xfrm = {}, const QByteArray &after = {}) {
            auto n = [](int v) { return QByteArray::number(v * 6350); };
            return "<p:" + tag + "><p:spPr><a:xfrm" + xfrm + "><a:off x=\"" + n(r.x()) + "\" y=\"" + n(r.y()) + "\"/><a:ext cx=\"" + n(r.width()) + "\" cy=\"" + n(r.height()) + "\"/></a:xfrm>"
                   + geometry + paint + "</p:spPr>" + after + "</p:" + tag + ">";
        };
        auto preset = [](const QByteArray &g, const QByteArray &values = {}) { return "<a:prstGeom prst=\"" + g + "\"><a:avLst>" + values + "</a:avLst></a:prstGeom>"; };
        auto custom = [](const QByteArray &paths) { return "<a:custGeom><a:avLst/><a:gdLst><a:gd name=\"x\" fmla=\"val 5\"/></a:gdLst><a:pathLst>" + paths + "</a:pathLst></a:custGeom>"; };
        auto pt = [](const char *x, const char *y) { return QByteArray("<a:pt x=\"") + x + "\" y=\"" + y + "\"/>"; };
        auto step = [](const QByteArray &n, const QByteArray &pts) { return "<a:" + n + ">" + pts + "</a:" + n + ">"; };
        const QByteArray red = "<a:solidFill><a:srgbClr val=\"FF0000\"/></a:solidFill>", line = "<a:ln w=\"50800\"><a:solidFill><a:schemeClr val=\"accent1\"/></a:solidFill></a:ln>";
        const QByteArray ring = "<a:path w=\"100\" h=\"200\">" + step("moveTo", pt("0", "0")) + step("lnTo", pt("100", "0")) + step("lnTo", pt("100", "200")) + step("lnTo", pt("0", "200")) + "<a:close/>"
            + step("moveTo", pt("25", "50")) + step("lnTo", pt("75", "50")) + step("lnTo", pt("75", "150")) + step("lnTo", pt("25", "150")) + "<a:close/></a:path>";
        const QByteArray wave = "<a:path w=\"100\" h=\"100\">" + step("moveTo", pt("0", "50")) + step("cubicBezTo", pt("20", "0") + pt("30", "0") + pt("50", "50")) + step("quadBezTo", pt("75", "110") + pt("100", "50")) + "</a:path>";
        const QByteArray bad = "<a:path w=\"0\" h=\"nan\">" + step("moveTo", pt("nan", "inf")) + step("lnTo", pt("1e300", "-1e300")) + "<a:close/></a:path><a:path w=\"10\" h=\"10\">" + step("moveTo", pt("x", "0")) + step("lnTo", pt("5", "5")) + "</a:path>";
        const QList<QByteArray> shapes{
            shape("cxnSp", preset("straightConnector1"), {100, 100, 200, 100}, line, " flipV=\"1\""),
            shape("cxnSp", preset("line"), {400, 150, 300, 0}, {}, {}, "<p:style><a:lnRef idx=\"1\"><a:schemeClr val=\"accent1\"/></a:lnRef><a:fillRef idx=\"0\"><a:schemeClr val=\"accent1\"/></a:fillRef></p:style>"),
            shape("cxnSp", preset("bentConnector3"), {800, 100, 200, 100}, line),
            shape("sp", custom(ring), {1100, 50, 200, 200}, red),
            shape("sp", custom(wave), {1400, 50, 200, 200}, line),
            shape("sp", custom(ring), {1650, 50, 200, 200}, red + line),
            shape("sp", preset("rightArrow"), {100, 350, 400, 200}, red),
            shape("sp", preset("upArrow"), {600, 350, 100, 200}, red),
            shape("sp", preset("hexagon"), {800, 350, 200, 200}, red),
            shape("sp", preset("chevron", "<a:gd name=\"adj\" fmla=\"val 25000\"/>"), {1100, 350, 200, 200}, red),
            shape("sp", preset("parallelogram"), {1400, 350, 400, 200}, red),
            shape("sp", preset("trapezoid"), {100, 700, 200, 200}, red),
            shape("sp", preset("pentagon"), {400, 700, 200, 200}, red),
            shape("sp", preset("homePlate"), {700, 700, 300, 200}, red),
            shape("sp", preset("leftArrow", "<a:gd name=\"adj1\" fmla=\"val nan\"/><a:gd name=\"adj2\" fmla=\"val 9e99\"/>"), {1100, 700, 200, 200}, red),
            shape("sp", preset("downArrow"), {1400, 700, 100, 200}, red),
            shape("sp", custom(bad), {1650, 700, 200, 200}, red)};
        const QByteArray theme = "<a:theme " + ns + "><a:themeElements><a:clrScheme><a:accent1><a:srgbClr val=\"4472C4\"/></a:accent1></a:clrScheme></a:themeElements></a:theme>";
        auto rel = [](const QByteArray &type, const QByteArray &to) { return "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"r1\" Type=\"http://x/" + type + "\" Target=\"" + to + "\"/></Relationships>"; };
        rv::data::Presentation p;
        QVERIFY(imp::fromPptx(zip::write({{"ppt/slides/slide1.xml", "<p:sld " + ns + "><p:cSld><p:spTree>" + shapes.join() + "</p:spTree></p:cSld></p:sld>"},
            {"ppt/slides/_rels/slide1.xml.rels", rel("slideLayout", "../slideLayouts/slideLayout1.xml")}, {"ppt/slideLayouts/slideLayout1.xml", "<p:sldLayout " + ns + "/>"},
            {"ppt/slideLayouts/_rels/slideLayout1.xml.rels", rel("slideMaster", "../slideMasters/slideMaster1.xml")}, {"ppt/slideMasters/slideMaster1.xml", "<p:sldMaster " + ns + "/>"},
            {"ppt/slideMasters/_rels/slideMaster1.xml.rels", rel("theme", "../theme/theme1.xml")}, {"ppt/theme/theme1.xml", theme}}, true), "Deck", p));
        const auto &slide = pro::slideOf(p.cues(0))->base_slide();
        const QImage img = render::slideImage(slide, {1920, 1080});
        if (const QString to = qEnvironmentVariable("SAVE_SLIDE"); !to.isEmpty()) img.save(to);

        QVERIFY(slide.elements_size() >= 18);
        const auto &first = slide.elements(0).element(), &level = slide.elements(1).element();
        QVERIFY(!first.fill().enable() && first.stroke().enable() && !first.has_text());
        QCOMPARE(first.stroke().width(), 8.0);
        QCOMPARE(pro::color(first.stroke().color()), QColor("#4472C4"));
        QCOMPARE(first.flipmode(), GE::FLIP_MODE_VERTICAL);
        QCOMPARE(level.stroke().width(), 2.0);
        for (const auto &e : slide.elements())
            for (const auto &pt : e.element().path().points()) QVERIFY(std::abs(pt.point().x()) <= 100 && std::abs(pt.point().y()) <= 100);
        const QColor blue("#4472C4"), none(Qt::black), full(Qt::red);
        const std::pair<QPoint, QColor> seen[] = {
            {{200, 150}, blue}, {{110, 195}, blue}, {{110, 105}, none}, {{550, 150}, blue}, {{550, 154}, none},
            {{900, 150}, blue}, {{850, 100}, blue}, {{850, 150}, none},
            {{1120, 150}, full}, {{1200, 150}, none},                          // a ring keeps its hole
            {{1450, 75}, blue}, {{1500, 150}, blue}, {{1450, 150}, none},      // a wave, not filled
            {{1665, 150}, full}, {{1750, 150}, none}, {{1700, 150}, blue}, {{1675, 75}, full},   // no line between the pieces
            {{150, 450}, full}, {{150, 380}, none}, {{390, 450}, full}, {{490, 450}, full}, {{410, 370}, full},
            {{650, 360}, full}, {{605, 360}, none}, {{650, 540}, full}, {{610, 540}, none},
            {{805, 355}, none}, {{900, 355}, full}, {{805, 450}, full},
            {{1120, 450}, none}, {{1160, 450}, full}, {{1295, 450}, full},
            {{1405, 355}, none}, {{1405, 545}, full}, {{1795, 355}, full}, {{1795, 545}, none},
            {{105, 705}, none}, {{200, 705}, full}, {{105, 895}, full},
            {{500, 710}, full}, {{405, 705}, none}, {{430, 895}, none}, {{500, 895}, full},
            {{705, 705}, full}, {{995, 705}, none}, {{990, 800}, full},
            {{1450, 890}, full}, {{1405, 890}, none}};
        for (const auto &[at, colour] : seen) {
            const QColor c = img.pixelColor(at);
            QVERIFY2(std::abs(c.red() - colour.red()) + std::abs(c.green() - colour.green()) + std::abs(c.blue() - colour.blue()) < 40, qPrintable(QString("%1,%2 is %3").arg(at.x()).arg(at.y()).arg(c.name())));
        }
    }

    // as python-propresenter writes them (see docs/GAPS.md); no real one was at hand
    static QByteArray pro6Playlist(const QByteArray &nodes)
    {
        return "<?xml version=\"1.0\" encoding=\"utf-8\"?><RVPlaylistDocument versionNumber=\"600\" os=\"1\" buildNumber=\"6016\">"
               "<RVPlaylistNode displayName=\"root\" UUID=\"00000000-0000-4000-8000-000000000001\" smartDirectoryURL=\"\" type=\"0\" rvXMLIvarName=\"rootNode\">"
               "<array rvXMLIvarName=\"children\">" + nodes + "</array><array rvXMLIvarName=\"events\"><RVDocumentCue displayName=\"No\" filePath=\"No.pro6\"/></array></RVPlaylistNode>"
               "<array rvXMLIvarName=\"deletions\"/></RVPlaylistDocument>";
    }
    static QByteArray pro6Node(int type, const QByteArray &name, const QByteArray &children)
    {
        return "<RVPlaylistNode displayName=\"" + name + "\" UUID=\"\" type=\"" + QByteArray::number(type) + "\"><array rvXMLIvarName=\"children\">" + children + "</array><array rvXMLIvarName=\"events\"/></RVPlaylistNode>";
    }
    static QByteArray pro6Song(const QByteArray &path, const QByteArray &arrangement = {})
    {
        return "<RVDocumentCue UUID=\"\" displayName=\"" + path.mid(path.lastIndexOf("%2F") + 3) + "\" filePath=\"" + path + "\" selectedArrangementID=\"" + arrangement + "\"/>";
    }
    static bool put(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
    }

    void pro6FolderWithPlaylists()
    {
        QTemporaryDir tmp;
        const QString from = tmp.filePath("Repo"), lib = tmp.filePath("root/Libraries/Default"), media = tmp.filePath("root/Media/Imported");
        const std::atomic_bool never = false;
        QVERIFY(QFile::exists(FIXTURES "/pro6/v6 - Amazing Grace.pro6"));
        const QByteArray grace = readAll(FIXTURES "/pro6/v6 - Amazing Grace.pro6");
        const QByteArray picture = "<RVPresentationDocument width=\"1920\" height=\"1080\"><array><RVSlideGrouping name=\"A\" uuid=\"\"><array><RVDisplaySlide UUID=\"\"><array>"
                                   "<RVImageElement UUID=\"\" source=\"C%3A%5CUsers%5Cme%5CPictures%5Csky.png\"/></array></RVDisplaySlide></array></RVSlideGrouping></array></RVPresentationDocument>";
        // two songs with the same name in two libraries: the path in the playlist tells which
        QVERIFY(put(from + "/__Documents/Default/Amazing Grace.pro6", grace) && put(from + "/__Documents/Other/Amazing Grace.pro6", picture));
        QVERIFY(put(from + "/__Documents/Default/Broken.pro6", "<html/>") && put(from + "/__Media/sky.png", "PNG") && put(from + "/__Media/unused.png", "PNG"));
        QVERIFY(put(lib + "/Amazing Grace.pro", "mine"));
        const QByteArray arrangement = "a9e45f4a-0953-47fe-b985-30d2a6cbdc0f";
        QVERIFY(put(from + "/__Playlist_Data/Default.pro6pl", pro6Playlist(
            pro6Node(2, "2026", pro6Node(3, "Sunday",
                "<RVHeaderCue UUID=\"\" displayName=\"Welcome\" color=\"1 0 0 1\"/>"
                + pro6Song("%2FUsers%2Fme%2FDocuments%2FOther%2FAmazing%20Grace.pro6")
                + pro6Song("C%3A%5CSongs%5CDefault%5CAmazing%20Grace.pro6", arrangement)
                + pro6Song("%2FUsers%2Fme%2FGone.pro6")
                + "<RVMediaCue UUID=\"\" displayName=\"Sky\"><RVImageElement rvXMLIvarName=\"element\" source=\"%2FVolumes%2Fx%2Fsky.png\"/></RVMediaCue>"
                  "<RVMediaCue UUID=\"\" displayName=\"Key\"><RVImageElement rvXMLIvarName=\"element\" source=\"%2Fetc%2Fpasswd\"/></RVMediaCue>")
                + pro6Node(2, "Empty", {})) + pro6Node(3, "Loose", {}))));
        const auto r = imp::importPro6(from, lib, media, never);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.written.size(), 2);
        QCOMPARE(readAll(lib + "/Amazing Grace.pro"), QByteArray("mine"));
        QCOMPARE(r.media, 1);
        QVERIFY(QFileInfo::exists(media + "/sky.png") && !QFileInfo::exists(media + "/unused.png"));
        QVERIFY(r.skipped.filter("Broken.pro6").size() == 1 && r.skipped.filter("Gone.pro6").size() == 1);

        const auto &root = r.playlists.root_node().playlists();
        QCOMPARE(root.playlists_size(), 2);
        const auto &year = root.playlists(0);
        QCOMPARE(QString::fromStdString(year.name()), QString("2026"));
        QCOMPARE(year.type(), rv::data::Playlist::TYPE_GROUP);
        QCOMPARE(year.playlists().playlists_size(), 2);
        QCOMPARE(year.playlists().playlists(1).type(), rv::data::Playlist::TYPE_GROUP);   // an empty folder stays one
        QCOMPARE(root.playlists(1).type(), rv::data::Playlist::TYPE_PLAYLIST);
        const auto &sunday = year.playlists().playlists(0);
        QCOMPARE(sunday.type(), rv::data::Playlist::TYPE_PLAYLIST);
        QStringList names;
        for (const auto &it : sunday.items().items()) names << QString::fromStdString(it.name());
        QCOMPARE(names.size(), 5);
        QCOMPARE(names.first() + names.last(), QString("WelcomeSky"));
        QCOMPARE(names[3], QString("Gone"));
        QCOMPARE(pro::color(sunday.items().items(0).header().color()), QColor(255, 0, 0));
        auto cues = [&](int i) { rv::data::Presentation p; return pro::loadPresentation(pro::resolveUrl(sunday.items().items(i).presentation().document_path()), p) ? p.cues_size() : -1; };
        QCOMPARE(cues(1), 1);   // of Other
        QCOMPARE(cues(2), 9);   // of Default
        QCOMPARE(pro::uuid(sunday.items().items(2).presentation().arrangement()), QString(arrangement).toUpper());
        QCOMPARE(QString::fromStdString(sunday.items().items(2).presentation().arrangement_name()), QString("Worship"));
        QCOMPARE(QFileInfo(pro::resolveUrl(sunday.items().items(4).cue().actions(0).media().element().url())).canonicalFilePath(), QFileInfo(media + "/sky.png").canonicalFilePath());

        // cancelled: no playlists; nothing there: an error
        const std::atomic_bool stop = true;
        const auto c = imp::importPro6(from, lib, media, stop);
        QVERIFY(c.cancelled && c.written.isEmpty() && !c.playlists.root_node().playlists().playlists_size());
        QVERIFY(!imp::importPro6(media, lib, media, never).error.isEmpty());
        QVERIFY(!imp::importPro6(from + "/none.pro6pl", lib, media, never).error.isEmpty());

        // hostile nesting is cut, not followed
        QByteArray deep;
        for (int i = 0; i < 20000; ++i) deep += "<RVPlaylistNode type=\"0\"><array rvXMLIvarName=\"children\">";
        for (int i = 0; i < 20000; ++i) deep += "</array></RVPlaylistNode>";
        QVERIFY(put(tmp.filePath("deep.pro6pl"), pro6Playlist(deep)));
        const auto d = imp::importPro6(tmp.filePath("deep.pro6pl"), lib, media, never);
        rv::data::PlaylistDocument back;
        QVERIFY(back.ParseFromString(d.playlists.SerializeAsString()));
    }

    void pro6PlaylistFiles()
    {
        auto *app = AppController::instance();
        QTemporaryDir tmp;
        const QByteArray grace = readAll(FIXTURES "/pro6/v6 - Amazing Grace.pro6");
        LibraryOps ops;
        const int had = int(app->playlists().size());
        // an archive: folder/data.pro6pl, documents, media
        const QByteArray list = pro6Playlist(pro6Node(3, "Easter", pro6Song("~/Documents/ProPresenter6/Easter Song.pro6") + pro6Song("%2FUsers%2Fme%2FSecond.pro6")));
        QVERIFY(put(tmp.filePath("Easter.pro6plx"), zip::write({{"Easter/Second.pro6", grace}, {"Easter/data.pro6pl", list}, {"Easter/Easter Song.pro6", grace},
                                                                {"../../escaped.pro6", grace}}, true)));
        const QStringList made = ops.importFiles(QVariantList{QVariant(tmp.filePath("Easter.pro6plx"))});
        QCOMPARE(made.size(), 2);
        QVERIFY(!QFileInfo::exists(tmp.filePath("../escaped.pro6")));
        QCOMPARE(app->playlists().size(), had + 1);
        const QVariantMap easter = app->playlists().last().toMap();
        QCOMPARE(easter["name"].toString(), QString("Easter"));
        const QVariantList items = app->itemsOf(easter["uuid"].toString());
        QCOMPARE(items.size(), 2);
        QCOMPARE(QFileInfo(items[0].toMap()["path"].toString()).fileName(), QString("Easter Song.pro"));
        QCOMPARE(QFileInfo(items[1].toMap()["path"].toString()).fileName(), QString("Second.pro"));

        // a playlist alone: what the library has is linked, what is next to the file comes along, nothing else is read
        QVERIFY(put(tmp.filePath("lone/Next.pro6pl"), pro6Playlist(pro6Node(3, "Next", pro6Song("%2Fx%2FSecond.pro6") + pro6Song("%2Fx%2FBeside.pro6")
                                                                    + pro6Song(QUrl::toPercentEncoding(tmp.filePath("far/Far.pro6")))))));
        QVERIFY(put(tmp.filePath("lone/Beside.pro6"), grace) && put(tmp.filePath("lone/Not Named.pro6"), grace) && put(tmp.filePath("lone/Second.pro6"), grace) && put(tmp.filePath("far/Far.pro6"), grace));
        // nothing in it, or not text: said to have failed, no song made
        QSignalSpy bad(&ops, &LibraryOps::importFailed);
        QVERIFY(put(tmp.filePath("empty.txt"), " \n") && put(tmp.filePath("binary.txt"), QByteArray("\x01\x02\x00\x03 abc", 8)) && put(tmp.filePath("Short.txt"), "One line"));
        QCOMPARE(ops.importFiles({tmp.filePath("empty.txt"), tmp.filePath("binary.txt"), tmp.filePath("Short.txt")}).size(), 1);
        QCOMPARE(bad.value(0).value(0).toStringList(), QStringList({"empty.txt", "binary.txt"}));
        const QStringList more = ops.importFiles(QVariantList{QVariant(tmp.filePath("lone/Next.pro6pl"))});
        QCOMPARE(more.size(), 1);
        const QVariantList next = app->itemsOf(app->playlists().last().toMap()["uuid"].toString());
        QCOMPARE(next.size(), 3);
        QCOMPARE(next[0].toMap()["path"].toString(), items[1].toMap()["path"].toString());
        QCOMPARE(next[1].toMap()["path"].toString(), more.first());
        QVERIFY(next[2].toMap()["missing"].toBool());

        // folders inside each other, with and without the array between them: what is saved can be read again
        for (const bool array : {true, false}) {
            QByteArray deep;
            for (int i = 0; i < 300; ++i) deep = array ? pro6Node(2, "f", deep) : "<RVPlaylistNode displayName=\"f\" type=\"2\">" + deep + "</RVPlaylistNode>";
            QVERIFY(put(tmp.filePath("deep.pro6pl"), pro6Playlist(deep)));
            const auto r = imp::importPro6(tmp.filePath("deep.pro6pl"), app->libraryDir(), tmp.filePath("m"), std::atomic_bool(false));
            rv::data::PlaylistDocument again;
            QVERIFY2(r.error.isEmpty() && again.ParseFromString(r.playlists.SerializeAsString()), qPrintable(r.error));
            int folders = 0;
            for (const auto *p = &again.root_node(); p->playlists().playlists_size(); p = &p->playlists().playlists(0)) ++folders;
            QVERIFY2(folders >= 20 && folders <= 34, qPrintable(QString::number(folders)));
        }

        QSignalSpy failed(&ops, &LibraryOps::importFailed);
        QVERIFY(put(tmp.filePath("bad.pro6plx"), "PK nonsense") && put(tmp.filePath("bad.pro6pl"), "<!DOCTYPE a [<!ENTITY e SYSTEM \"file:///etc/passwd\">]><a>&e;</a>"));
        QVERIFY(ops.importFiles({tmp.filePath("bad.pro6plx"), tmp.filePath("bad.pro6pl")}).isEmpty());
        QCOMPARE(failed.value(0).value(0).toStringList().size(), 2);
    }

    void bundleRoundTrip()
    {
        QTemporaryDir tmp;
        const QString img = tmp.filePath("bg.png");
        QImage(8, 8, QImage::Format_RGB32).save(img);
        auto p = imp::fromText("B", "hello");
        auto *a = p.mutable_cues(0)->add_actions();
        a->set_type(rv::data::Action::ACTION_TYPE_MEDIA);
        pro::setFileUrl(a->mutable_media()->mutable_element()->mutable_url(), img);
        a->mutable_media()->mutable_image();

        const QByteArray bundle = imp::exportBundle(p, "B", {}, {{tmp.path()}});
        bool ok = false;
        auto entries = zip::read(bundle, &ok);
        QVERIFY(ok);
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries[0].name, QString("bg.png"));
        QCOMPARE(entries[1].name, QString("B.pro"));
        rv::data::Presentation inner;
        QVERIFY(inner.ParseFromString(entries[1].data.toStdString()));
        const auto &u = inner.cues(0).actions(1).media().element().url();
        QCOMPARE(u.local().root(), rv::data::URL::LocalRelativePath::ROOT_CURRENT_RESOURCE);
        QCOMPARE(QString::fromStdString(u.absolute_string()), QString("bg.png"));

        rv::data::Presentation back;
        QString name;
        QVERIFY(imp::importBundle(bundle, tmp.filePath("media"), back, &name));
        QCOMPARE(name, QString("B"));
        const QString resolved = pro::resolveUrl(back.cues(0).actions(1).media().element().url());
        QCOMPARE(resolved, tmp.filePath("media/bg.png"));
        QVERIFY(!imp::importBundle(QByteArray(), tmp.path(), back));
    }

    void playlistRoundTrip()
    {
        QTemporaryDir tmp;
        QDir().mkpath(tmp.filePath("lib"));
        const QString doc = tmp.filePath("lib/Amazing Grace.pro");
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", doc));
        rv::data::Playlist pl;
        pro::newUuid(pl.mutable_uuid());
        pl.set_name("Sunday");
        pl.set_type(rv::data::Playlist::TYPE_PLAYLIST);
        auto *h = pl.mutable_items()->add_items();
        pro::newUuid(h->mutable_uuid());
        h->set_name("Welcome");
        h->mutable_header();
        auto *it = pl.mutable_items()->add_items();
        pro::newUuid(it->mutable_uuid());
        it->set_name("Amazing Grace");
        pro::setFileUrl(it->mutable_presentation()->mutable_document_path(), doc);

        const QByteArray z = imp::exportPlaylist(pl, {tmp.filePath("lib")}, {}, {{tmp.path()}});
        bool ok = false;
        auto entries = zip::read(z, &ok);
        QVERIFY(ok);
        QCOMPARE(entries[0].name, QString("data"));
        rv::data::Playlist root;
        QVERIFY(root.ParseFromString(entries[0].data.toStdString()));
        QCOMPARE(QString::fromStdString(root.name()), QString("PLAYLIST"));
        QCOMPARE(root.playlists().playlists(0).items().items_size(), 2);
        QVERIFY(std::any_of(entries.begin(), entries.end(), [](const zip::Entry &e) { return e.name == "Amazing Grace.pro"; }));

        QList<rv::data::Playlist> out;
        QStringList written;
        QDir().mkpath(tmp.filePath("lib2"));
        QVERIFY(imp::importPlaylist(z, tmp.filePath("lib2"), tmp.filePath("media"), out, &written));
        QCOMPARE(out.size(), 1);
        QCOMPARE(QString::fromStdString(out[0].name()), QString("Sunday"));
        QCOMPARE(written.size(), 1);
        QCOMPARE(pro::resolveUrl(out[0].items().items(1).presentation().document_path()), written[0]);
    }

    void playlistWithTheSameNamesAndTwice()
    {
        auto *app = AppController::instance();
        QTemporaryDir tmp;
        const QString one = tmp.filePath("a/Same Name.pro"), two = tmp.filePath("b/Same Name.pro");
        QDir(tmp.path()).mkpath("b");
#ifdef Q_OS_UNIX   // a folder that is reached through a link, as the temporary ones of macOS
        QDir(tmp.path()).mkpath("real");
        QVERIFY(QFile::link(tmp.filePath("real"), tmp.filePath("a")));
#else
        QDir(tmp.path()).mkpath("a");
#endif
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", one) && QFile::copy(FIXTURES "/pro7/It Is Well.pro", two));
        QVERIFY(put(tmp.filePath("a/welcome.png"), "first") && put(tmp.filePath("b/welcome.png"), "second"));
        rv::data::Playlist pl;
        pro::newUuid(pl.mutable_uuid());
        pl.set_name("Twice");
        pl.set_type(rv::data::Playlist::TYPE_PLAYLIST);
        auto add = [&] { auto *it = pl.mutable_items()->add_items(); pro::newUuid(it->mutable_uuid()); return it; };
        for (const QString &f : {one, two}) pro::setFileUrl(add()->mutable_presentation()->mutable_document_path(), f);
        for (const char *f : {"a/welcome.png", "b/welcome.png"}) pro::setFileUrl(add()->mutable_cue()->add_actions()->mutable_media()->mutable_element()->mutable_url(), tmp.filePath(f));
        auto pack = [&] { return put(tmp.filePath("Twice.proplaylist"), imp::exportPlaylist(pl, {}, {}, {{tmp.path()}})); };
        auto itemsNow = [&] { return app->itemsOf(app->playlists().last().toMap()["uuid"].toString()); };
        QVERIFY(pack());

        LibraryOps ops;
        const int had = int(app->playlists().size());
        const QVariantList file{QVariant(tmp.filePath("Twice.proplaylist"))};
        QCOMPARE(ops.importFiles(file).size(), 2);
        const QVariantList first = itemsNow();
        QCOMPARE(first.size(), 4);
        rv::data::Presentation a, b, x;
        QVERIFY(pro::loadPresentation(one, a) && pro::loadPresentation(first[0].toMap()["path"].toString(), x));
        QCOMPARE(pro::uuid(x.uuid()), pro::uuid(a.uuid()));
        QVERIFY(pro::loadPresentation(two, b) && pro::loadPresentation(first[1].toMap()["path"].toString(), x));
        QCOMPARE(pro::uuid(x.uuid()), pro::uuid(b.uuid()));
        auto pictures = [&] {
            QList<QByteArray> out;
            const auto &all = app->playlistDocument().root_node().playlists().playlists();
            for (const auto &it : all.Get(all.size() - 1).items().items()) if (it.has_cue()) out << readAll(pro::resolveUrl(it.cue().actions(0).media().element().url()));
            return out;
        };
        QCOMPARE(pictures(), QList<QByteArray>({"first", "second"}));

        // again, with one more item and a changed picture: a playlist of its own, the songs are not copied, the old picture stays
        add()->mutable_header();
        QVERIFY(put(tmp.filePath("a/welcome.png"), "newer"));
        QVERIFY(pack());
        QVERIFY(ops.importFiles(file).isEmpty());
        QCOMPARE(app->playlists().size(), had + 2);
        const QString old = app->playlists()[had].toMap()["uuid"].toString(), now = app->playlists()[had + 1].toMap()["uuid"].toString();
        QVERIFY(old != now);
        QCOMPARE(app->itemsOf(old).size(), 4);
        QCOMPARE(app->itemsOf(now).size(), 5);
        for (int i : {0, 1}) QCOMPARE(app->itemsOf(now)[i].toMap()["path"], first[i].toMap()["path"]);
        QCOMPARE(pictures(), QList<QByteArray>({"newer", "second"}));
        app->deletePlaylist(now);
        QCOMPARE(app->itemsOf(old).size(), 4);
        QCOMPARE(pictures(), QList<QByteArray>({"first", "second"}));

        // a changed song does not replace the one in the library
        QVERIFY(QFile::remove(two) && QFile::copy(FIXTURES "/pro7/v7 - Feature Test.pro", two));
        QVERIFY(pack());
        const QStringList changed = ops.importFiles(file);
        QCOMPARE(changed.size(), 1);
        QVERIFY(changed[0] != first[1].toMap()["path"].toString());
        QVERIFY(pro::loadPresentation(first[1].toMap()["path"].toString(), x));
        QCOMPARE(pro::uuid(x.uuid()), pro::uuid(b.uuid()));
    }

    void reflowKeepsEmptySlides()
    {
        rv::data::Presentation p = imp::fromText("x", "[A]\none\n\n---\n\ntwo\n\n[B]\n---\n\nthree");
        QCOMPARE(p.cues_size(), 5);
        QCOMPARE(p.cue_groups(0).cue_identifiers_size(), 3);
        QCOMPARE(p.cue_groups(1).cue_identifiers_size(), 2);
        const QString text = imp::reflowText(p);
        QCOMPARE(text, QString("[A]\none\n\n---\n\ntwo\n\n[B]\n---\n\nthree"));
        const std::string id = p.cues(2).uuid().string();
        imp::applyReflow(p, QString(text).replace("two", "2"));
        QCOMPARE(p.cues_size(), 5);
        QCOMPARE(p.cues(2).uuid().string(), id);
    }

    void reflowApply()
    {
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(FIXTURES "/pro7/Amazing Grace.pro", p));
        const int cues = p.cues_size();
        const QString text = imp::reflowText(p);
        QVERIFY(text.startsWith("["));
        rv::data::Presentation same = p;
        imp::applyReflow(same, text);
        QCOMPARE(same.cues_size(), cues);
        QCOMPARE(imp::reflowText(same), text);

        // first slide's formatting is preserved when its text changes
        const auto order = pro::slidesInOrder(p, "-");
        const QByteArray rtf0 = QByteArray::fromStdString(pro::slideOf(p.cues(order[0].cueIndex))->base_slide().elements(0).element().text().rtf_data());
        QString edited = text;
        edited.append("\n\n[New Tag]\nBrand new line\n\nSecond new");
        imp::applyReflow(p, edited);
        QCOMPARE(p.cues_size(), cues + 2);
        QVERIFY(std::any_of(p.cue_groups().begin(), p.cue_groups().end(), [](const auto &g) { return g.group().name() == "New Tag" && g.cue_identifiers_size() == 2; }));
        QVERIFY(imp::reflowText(p).contains("[New Tag]\nBrand new line\n\nSecond new"));
        const QByteArray rtfNew = QByteArray::fromStdString(pro::slideOf(p.cues(p.cues_size() - 1))->base_slide().elements(0).element().text().rtf_data());
        QCOMPARE(rtf0.mid(rtf0.indexOf("fonttbl"), 60), rtfNew.mid(rtfNew.indexOf("fonttbl"), 60));

        imp::applyReflow(p, "[Only]\nOne slide");
        QCOMPARE(p.cues_size(), 1);
        QCOMPARE(p.cue_groups_size(), 1);
        QCOMPARE(firstText(p.cues(0)), QString("One slide"));
    }

    // Reflow blocks: split and merge change only the slides concerned and keep formats, chords, actions, notes and ids
    void reflowSplitAndMerge()
    {
        auto text = [](const rv::data::Cue &c) -> const rv::data::Graphics::Text & {
            for (const auto &e : pro::slideOf(c)->base_slide().elements()) if (e.element().has_text()) return e.element().text();
            return rv::data::Graphics::Text::default_instance();
        };
        auto plain = [&](const rv::data::Cue &c) { return rtf::toPlainText(QByteArray::fromStdString(text(c).rtf_data())); };
        rv::data::Presentation p = imp::fromText("x", "[A]\none two\nthree\n\nother\n\n[B]\nlast");
        auto *t = pro::mutableSlideOf(p.mutable_cues(0))->mutable_base_slide()->mutable_elements(0)->mutable_element()->mutable_text();
        {   // "two" red and bold, a chord on "one" and one on "three", a blank line at the end
            QTextDocument d;
            rtf::load(*t, &d);
            QTextCursor c(&d);
            auto on = [&](int a, int z, auto fn) { QTextCharFormat f; fn(f); c.setPosition(a); c.setPosition(z, QTextCursor::KeepAnchor); c.mergeCharFormat(f); };
            on(4, 7, [](QTextCharFormat &f) { f.setForeground(QColor(Qt::red)); f.setFontWeight(QFont::Bold); });
            on(0, 3, [](QTextCharFormat &f) { f.setProperty(rtf::Chord, "G"); f.setProperty(rtf::ChordId, 1); });
            on(8, 13, [](QTextCharFormat &f) { f.setProperty(rtf::Chord, "G"); f.setProperty(rtf::ChordId, 2); });
            rtf::store(&d, t);
        }
        auto *s = pro::mutableSlideOf(p.mutable_cues(0));
        *s->mutable_base_slide()->add_elements()->mutable_element() = pro::defaultTextElement("second box");
        *s->mutable_base_slide()->add_element_build_order() = s->base_slide().elements(1).element().uuid();
        s->mutable_transition()->set_duration(3);
        s->mutable_notes()->set_rtf_data("{\\rtf1 note}");
        auto *clear = p.mutable_cues(0)->add_actions();
        pro::newUuid(clear->mutable_uuid());
        clear->set_type(rv::data::Action::ACTION_TYPE_CLEAR);
        const rv::data::Presentation original = p;

        const int n = reflow::split(p, 0, 7);   // the line break at the cursor becomes the slide break
        QCOMPARE(p.cues_size(), 4);
        QCOMPARE(plain(p.cues(0)), QString("one two"));
        QCOMPARE(plain(p.cues(n)), QString("three"));
        QCOMPARE(p.cues(0).uuid().string(), original.cues(0).uuid().string());
        QCOMPARE(p.cues(0).actions_size(), 2);
        QCOMPARE(p.cues(n).actions_size(), 1);
        QVERIFY(text(p.cues(0)).rtf_data().find("\\red255\\green0\\blue0") != std::string::npos);
        QCOMPARE(text(p.cues(n)).attributes().custom_attributes_size(), 1);
        QCOMPARE(text(p.cues(n)).attributes().custom_attributes(0).chord(), std::string("G"));
        QCOMPARE(text(p.cues(n)).attributes().custom_attributes(0).range().start(), 0);
        const auto &ns = *pro::slideOf(p.cues(n));
        QCOMPARE(ns.transition().duration(), 3.0);
        QVERIFY(!ns.has_notes());
        QCOMPARE(ns.base_slide().elements_size(), 2);
        QVERIFY(ns.base_slide().elements(1).element().uuid().string() != s->base_slide().elements(1).element().uuid().string());
        QCOMPARE(ns.base_slide().element_build_order(0).string(), ns.base_slide().elements(1).element().uuid().string());
        const auto order = pro::slidesInOrder(p, "-");
        QCOMPARE(order[1].cueIndex, n);
        QCOMPARE(order[1].groupName, QString("A"));
        for (int i : {1, 2}) QCOMPARE(p.cues(i).SerializeAsString(), original.cues(i).SerializeAsString());

        QCOMPARE(reflow::merge(p, 0, n), 8);   // and back
        QCOMPARE(p.cues_size(), 3);
        QCOMPARE(plain(p.cues(0)), QString("one two\nthree"));
        QCOMPARE(text(p.cues(0)).attributes().custom_attributes_size(), 2);
        QCOMPARE(text(p.cues(0)).attributes().SerializeAsString(), text(original.cues(0)).attributes().SerializeAsString());
        QCOMPARE(text(p.cues(0)).rtf_data(), text(original.cues(0)).rtf_data());

        // two equal chords stay two when only the join separates them
        rv::data::Presentation q = p;
        reflow::merge(q, 0, reflow::split(q, 0, 7));
        QCOMPARE(text(q.cues(0)).attributes().custom_attributes_size(), 2);

        // splitting at an end leaves an empty slide that still knows its style
        const std::string whole = text(p.cues(0)).rtf_data();
        const int e = reflow::split(p, 0, 13);
        QCOMPARE(plain(p.cues(e)), QString());
        QCOMPARE(text(p.cues(0)).rtf_data(), whole);
        auto *et = pro::mutableSlideOf(p.mutable_cues(e))->mutable_base_slide()->mutable_elements(0)->mutable_element()->mutable_text();
        QVERIFY(et->rtf_data().find("\\fs120") != std::string::npos);
        rtf::setPlainText(et, "typed");
        QVERIFY(et->rtf_data().find("\\fs120") != std::string::npos);
        QVERIFY(et->rtf_data().find("\\qc") != std::string::npos);

        // the last slide of a group joins the group before: its group goes, also from the arrangements
        auto *arr = p.add_arrangements();
        pro::newUuid(arr->mutable_uuid());
        for (const auto &g : p.cue_groups()) *arr->add_group_identifiers() = g.group().uuid();
        pro::mutableSlideOf(p.mutable_cues(2))->mutable_notes()->set_rtf_data("{\\rtf1 later}");
        *p.mutable_cues(2)->add_actions() = *clear;
        QVERIFY(reflow::merge(p, 1, 2) >= 0);
        QCOMPARE(plain(p.cues(1)), QString("other\nlast"));
        QCOMPARE(p.cue_groups_size(), 1);
        QCOMPARE(p.arrangements(0).group_identifiers_size(), 1);
        QCOMPARE(p.cues(1).actions_size(), 2);
        QCOMPARE(rtf::toPlainText(QByteArray::fromStdString(pro::slideOf(p.cues(1))->notes().rtf_data())), QString("later"));

        // slides without groups: the new one follows directly
        rv::data::Presentation u = imp::fromText("u", "a b\n\nc");
        QCOMPARE(u.cue_groups_size(), 0);
        QCOMPARE(reflow::split(u, 0, 2), 1);
        QCOMPARE(plain(u.cues(1)), QString("b"));
        QCOMPARE(plain(u.cues(2)), QString("c"));
    }

    void reflowModelEditsAndUndo()
    {
        QTemporaryDir dir;
        const QString f = dir.filePath("It Is Well.pro");
        QVERIFY(QFile::copy(FIXTURES "/pro7/It Is Well.pro", f));
        auto *p = DocStore::instance()->get(f);
        QVERIFY(p);
        auto cues = [&] { QStringList out; for (const auto &c : p->cues()) out << QString::fromLatin1(QByteArray::fromStdString(c.SerializeAsString()).toHex()); return out; };
        const QStringList before = cues();
        ReflowModel m;
        m.setPath(f);
        QCOMPARE(m.count(), before.size());
        QSignalSpy resets(&m, &QAbstractItemModel::modelReset);
        auto textAt = [&](int r) { return m.data(m.index(r), ReflowModel::TextRole).toString(); };
        const QString first = textAt(1), second = textAt(2);
        QVERIFY(first.size() > 3);

        m.setText(1, first + "\n\nafter a blank line");
        QCOMPARE(textAt(1), first + "\n\nafter a blank line");
        QCOMPARE(m.count(), before.size());
        QStringList now = cues();
        for (int i = 0; i < before.size(); ++i) if (i != m.cueAt(1)) QCOMPARE(now[i], before[i]);
        EditorOps::instance()->undo();
        QCOMPARE(cues(), before);
        QCOMPARE(textAt(1), first);

        const QString id = m.uuidAt(1), next = m.uuidAt(2);
        QVERIFY(m.split(1, 3));
        QCOMPARE(m.count(), before.size() + 1);
        QCOMPARE(m.uuidAt(1), id);
        QCOMPARE(m.uuidAt(3), next);
        QVERIFY(first.startsWith(textAt(1)) && first.endsWith(textAt(2)));
        const int joined = m.merge(3);
        QCOMPARE(joined, int(textAt(2).size()) - int(second.size()));
        QCOMPARE(m.count(), before.size());
        QVERIFY(textAt(2).endsWith(second));
        QCOMPARE(m.merge(0), -1);
        EditorOps::instance()->undo();
        EditorOps::instance()->undo();
        QCOMPARE(cues(), before);
        EditorOps::instance()->redo();
        QCOMPARE(m.count(), before.size() + 1);
        EditorOps::instance()->undo();
        QCOMPARE(cues(), before);
        QCOMPARE(resets.size(), 0);

        // autosaved, and typing over a cleared slide keeps its style
        m.setText(1, "");
        m.setText(1, "typed again");
        const std::string rtfNow = [&] { for (const auto &e : pro::slideOf(p->cues(m.cueAt(1)))->base_slide().elements()) if (e.element().has_text()) return e.element().text().rtf_data(); return std::string(); }();
        QTextDocument d;
        rtf::toDocument(QByteArray::fromStdString(rtfNow), &d);
        rv::data::Presentation disk;
        QVERIFY(pro::loadPresentation(FIXTURES "/pro7/It Is Well.pro", disk));
        QTextDocument o;
        for (const auto &e : pro::slideOf(disk.cues(m.cueAt(1)))->base_slide().elements()) if (e.element().has_text()) { rtf::toDocument(QByteArray::fromStdString(e.element().text().rtf_data()), &o); break; }
        QTextCursor a(&d), b(&o);
        a.movePosition(QTextCursor::End); b.movePosition(QTextCursor::Right);
        QCOMPARE(a.charFormat().fontPointSize(), b.charFormat().fontPointSize());
        QCOMPARE(a.charFormat().foreground().color(), b.charFormat().foreground().color());
        QCOMPARE(a.charFormat().fontFamilies().toStringList(), b.charFormat().fontFamilies().toStringList());
        QCOMPARE(a.blockFormat().alignment(), b.blockFormat().alignment());
        QTRY_VERIFY(([&] { rv::data::Presentation q; return pro::loadPresentation(f, q) && firstText(q.cues(m.cueAt(1))).contains("typed again"); }()));
    }

    void bibleReferences()
    {
        auto r = bible::parse("John 3:16-18");
        QCOMPARE(r.book, 42); QCOMPARE(r.chapter, 3); QCOMPARE(r.verse, 16); QCOMPARE(r.endVerse, 18);
        r = bible::parse("Jn 3:16-4:2");
        QCOMPARE(r.endChapter, 4); QCOMPARE(r.endVerse, 2);
        r = bible::parse("Matt 1 2 3");
        QCOMPARE(bible::format(r), QString("Matthew 1:2-3"));
        QCOMPARE(bible::format(bible::parse("1 Cor 13:4-7")), QString("1 Corinthians 13:4-7"));
        QCOMPARE(bible::format(bible::parse("1co 13.4")), QString("1 Corinthians 13:4"));
        QCOMPARE(bible::format(bible::parse("Juan 3:16")), QString("John 3:16"));
        QCOMPARE(bible::format(bible::parse("Salmos 23")), QString("Psalms 23"));
        QCOMPARE(bible::format(bible::parse("1 Juan 4:8")), QString("1 John 4:8"));
        QCOMPARE(bible::format(bible::parse("Apocalipsis 21:4"), true), QString("Apocalipsis 21:4"));
        QCOMPARE(bible::format(bible::parse("Génesis 1:1")), QString("Genesis 1:1"));
        QCOMPARE(bible::format(bible::parse("rev 22")), QString("Revelation 22"));
        for (const auto &[typed, want] : {std::pair{"Jude 5", "Jude 1:5"}, {"Jude 3-4", "Jude 1:3-4"}, {"Jude 1-4", "Jude 1:1-4"}, {"Jude 1:5", "Jude 1:5"}, {"Jude 1", "Jude 1"}, {"3 Jn 4", "3 John 1:4"},
                 {"Hechos de los Apóstoles 2", "Acts 2"}, {"Cantar de los Cantares 2", "Song of Solomon 2"}, {"San Juan 3:16", "John 3:16"}, {"S. Juan 3:16", "John 3:16"}, {"1a Corintios 13", "1 Corinthians 13"},
                 {"2ª Corintios 5:17", "2 Corinthians 5:17"}, {"I Corintios 13", "1 Corinthians 13"}, {"III Juan 4", "3 John 1:4"}, {"1 S. 3:4", "1 Samuel 3:4"}, {"Is 53", "Isaiah 53"}, {"Santiago 1:5", "James 1:5"}})
            QCOMPARE(bible::format(bible::parse(QString::fromUtf8(typed))), QString(want));
        QVERIFY(!bible::parse("Nothing 3:16").valid());
        QVERIFY(!bible::parse("John 3:18-16").valid());
    }

    void bibleUsfmRedLettersAndSeveralTranslations()
    {
        const QByteArray usfm = "\\id JHN - World\n\\h John\n\\toc1 John\n\\mt1 John\n\\c 3\n\\s1 A heading\n\\p\n"
            "\\v 16 \\wj For \\w God|strong=\"G2316\"\\w* so\\f + \\ft a note\\f* loved\\wj* the world.\n\\q1 Second line\n\\s2 Other heading\n\\p\n\\v 17-18 Two \\add in\\add* one\n"
            "\\id 1JN\n\\c 1\n\\p \\v 1 From the beginning\n";
        bible::Translation t;
        QVERIFY(bible::loadData(usfm, t));
        const auto vs = bible::passage(t, bible::parse("John 3:16-17"));
        QCOMPARE(vs.size(), 2);
        QCOMPARE(vs[0].text, QString("For God so loved the world. Second line"));
        QCOMPARE(vs[1].text, QString("Two in one"));
        QCOMPARE(bible::passage(t, bible::parse("1 John 1:1")).value(0).text, QString("From the beginning"));
        QVERIFY(vs[0].marked.startsWith(bible::RedOn));

        bible::Translation z;
        QVERIFY(bible::loadData("<XMLBIBLE biblename=\"Z\"><BIBLEBOOK bnumber=\"43\"><CHAPTER cnumber=\"3\"><VERS vnumber=\"16\">Jesus said <STYLE css=\"color:#ff0000\">come</STYLE><NOTE>x</NOTE> now</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>", z));
        QCOMPARE(bible::passage(z, bible::parse("John 3:16")).value(0).text, QString("Jesus said come now"));
        bible::Translation osis;
        QVERIFY(bible::loadData("<osis><osisText osisIDWork=\"O\"><verse osisID=\"John.3.16\">A <q who=\"Jesus\">b</q> c</verse></osisText></osis>", osis));
        bible::Translation headed;
        QVERIFY(bible::loadData("<osis><osisText osisIDWork=\"O\"><verse sID=\"John.3.16\" osisID=\"John.3.16\"/><title>Heading</title>For God<verse eID=\"John.3.16\"/></osisText></osis>", headed));
        QCOMPARE(bible::passage(headed, bible::parse("John 3:16")).value(0).marked, QString("For God"));
        QCOMPARE(bible::passage(osis, bible::parse("John 3:16")).value(0).marked, QString("A ") + bible::RedOn + "b" + bible::RedOff + " c");

        bible::Options o;
        o.versesPerSlide = 5;
        auto p = bible::build({&t, &z}, bible::parse("John 3:16-17"), o);
        QCOMPARE(p.cues_size(), 2); // one verse per slide with two translations
        const auto &s = pro::slideOf(p.cues(0))->base_slide();
        QCOMPARE(s.elements_size(), 3);
        QCOMPARE(rtf::toPlainText(QByteArray::fromStdString(s.elements(1).element().text().rtf_data())), QString("16 Jesus said come now"));
        QTextDocument doc;
        rtf::toDocument(QByteArray::fromStdString(s.elements(1).element().text().rtf_data()), &doc);
        QTextCursor c(&doc);
        c.setPosition(16);
        QCOMPARE(c.charFormat().foreground().color(), QColor("#E5383B"));
        c.setPosition(5);
        QVERIFY(c.charFormat().foreground().color() != QColor("#E5383B"));

        // theme: boxes in order, the reference in its own box
        rv::data::Slide theme;
        for (const char *n : {"Verse box", "My Reference", "Second"}) { auto e = pro::defaultTextElement("sample"); e.set_name(n); *theme.add_elements()->mutable_element() = e; }
        p = bible::build({&t, &z}, bible::parse("John 3:16"), o, &theme);
        const auto &th = pro::slideOf(p.cues(0))->base_slide();
        auto textOf = [&](int i) { return rtf::toPlainText(QByteArray::fromStdString(th.elements(i).element().text().rtf_data())); };
        QVERIFY(textOf(0).startsWith("16 For God"));
        QVERIFY(textOf(1).startsWith("John 3:16"));
        QVERIFY(textOf(2).startsWith("16 Jesus said"));
    }

    void bibleSurvivesHostileReferences()
    {
        bible::Translation t;
        QVERIFY(bible::load(FIXTURES "/bible/kjv-sample.xml", t));
        const int bad[] = {INT_MIN, -1, 0, 1, 3, 4, 17, INT_MAX};
        for (int book : {INT_MIN, -1, 0, 42, 65, 66, INT_MAX})
            for (int c : bad) for (int v : bad) for (int ec : bad) for (int ev : bad) {
                const bible::Ref r{book, c, v, ec, ev};
                for (const auto &x : bible::passage(t, r)) QVERIFY(x.chapter >= 1 && x.verse >= 1);
                bible::shift(t, r, 1);
                bible::shift(t, r, -1);
            }
        QCOMPARE(bible::build(t, bible::Ref{INT_MAX, 1, 1, 1, 1}, {}).cues_size(), 0);
        QCOMPARE(bible::passage(t, bible::Ref{42, 3, 17, INT_MAX, INT_MAX}).size(), 4); // end clamped

        // through a document, the way Next Verse reads it
        QTemporaryDir tmp;
        QDir().mkpath(tmp.filePath("Bibles"));
        QVERIFY(QFile::copy(FIXTURES "/bible/kjv-sample.xml", tmp.filePath("Bibles/kjv.xml")));
        AppController::instance()->setProRoot(tmp.path());
        Bibles b;
        QCOMPARE(b.translations().size(), 1);
        struct { quint32 book; int start, end; } cases[] = {{4000000000u, 1, 1}, {43, -5, -1}, {43, INT_MAX, INT_MAX}, {43, 3, INT_MIN}};
        int i = 0;
        for (const auto &c : cases) {
            auto p = pro::newPresentation("evil");
            auto *br = p.mutable_bible_reference();
            br->set_book_index(c.book);
            br->mutable_chapter_range()->set_start(c.start);
            br->mutable_chapter_range()->set_end(c.end);
            br->mutable_verse_range()->set_start(-7);
            const QString f = tmp.filePath(QString("evil%1.pro").arg(i++));
            QVERIFY(pro::savePresentation(f, p));
            QVERIFY(!b.step(f, 1));
            QVERIFY(!b.step(f, -1));
        }
    }

    void bibleHasItsOwnTransition()
    {
        QTemporaryDir tmp;
        QDir().mkpath(tmp.filePath("Bibles"));
        QVERIFY(QFile::copy(FIXTURES "/bible/kjv-sample.xml", tmp.filePath("Bibles/kjv.xml")));
        AppController::instance()->setProRoot(tmp.path());
        auto *t = Transitions::instance();
        const QVariantMap global = t->slide();
        QSettings().remove("bible/transition");
        t->setGlobal("slide", Transitions::make("push", 0.7, "left"));
        Bibles b;
        QCOMPARE(b.transition()["type"].toString(), QString("push"));          // what its slides did so far
        QVERIFY(b.show("John 3:16"));
        const QString path = b.previewPath();
        t->setGlobal("slide", Transitions::make("cut", 0));
        QCOMPARE(t->forSlide(path, 0)["type"].toString(), QString("push"));
        b.setTransition(Transitions::make("iris", 1.5));                      // on the slides that are loaded too
        QCOMPARE(t->forSlide(path, 0)["type"].toString(), QString("iris"));
        rv::data::Presentation saved;
        QVERIFY(pro::loadPresentation(path, saved));
        QCOMPARE(Transitions::toMap(saved.transition())["duration"].toDouble(), 1.5);
        QCOMPARE(t->slide()["type"].toString(), QString("cut"));
        QCOMPARE(Bibles().transition()["type"].toString(), QString("iris"));   // kept
        b.setTransition({});
        QCOMPARE(b.transition()["type"].toString(), QString("dissolve"));
        t->setGlobal("slide", global);
    }

    // USFM has no name for the translation, and names can begin alike
    void bibleTranslationsAreToldApart()
    {
        QTemporaryDir tmp;
        QDir().mkpath(tmp.filePath("Bibles"));
        for (const char *n : {"Kings A", "Kings B", "Third"}) {
            QFile f(tmp.filePath(QString("Bibles/%1.usfm").arg(n)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray("\\id JHN\n\\c 1\n\\p\n\\v 1 Text of ") + n + "\n");
        }
        AppController::instance()->setProRoot(tmp.path());
        QSettings().remove("bible/options");
        Bibles b;
        QStringList abbr;
        for (const auto &t : b.translations()) abbr << t.toMap()["abbreviation"].toString();
        QCOMPARE(abbr, (QStringList{"KINGS ", "KINGS 2", "THIRD"}));
        b.setCurrent(0);
        QVERIFY(b.show("John 1:1", {{"secondary", QStringList{"THIRD"}}}));
        QString text;
        for (const auto &e : pro::slideOf(DocStore::instance()->get(b.previewPath())->cues(0))->base_slide().elements())
            text += rtf::toPlainText(QByteArray::fromStdString(e.element().text().rtf_data())) + '\n';
        QVERIFY2(text.contains("Text of Kings A") && text.contains("Text of Third") && !text.contains("Kings B"), qPrintable(text));
    }

    // a lookup is only a preview: the passage on air stays, until a slide of the new one is clicked
    void bibleLookupLeavesTheLivePassage()
    {
        QTemporaryDir tmp;
        QDir().mkpath(tmp.filePath("Bibles"));
        QVERIFY(QFile::copy(FIXTURES "/bible/kjv-sample.xml", tmp.filePath("Bibles/kjv.xml")));
        QVERIFY(QFile::copy(FIXTURES "/bible/kjv-sample.json", tmp.filePath("Bibles/other.json")));
        auto *app = AppController::instance();
        app->setProRoot(tmp.path());
        QSettings().remove("bible/options");
        Bibles b;
        QCOMPARE(b.translations().size(), 2);
        b.setCurrent(b.translations()[0].toMap()["abbreviation"].toString() == "KJV" ? 0 : 1);
        auto starts = [&](const char *t) { return app->liveText().startsWith(t); };
        QVERIFY(b.show("John 3:16-18", {{"versesPerSlide", 1}}));
        const QString first = b.previewPath();
        app->trigger(first, 1);
        QVERIFY(starts("17 "));
        QVERIFY(b.show("John 3:16"));
        QVERIFY(b.previewPath() != first);
        QVERIFY(starts("17 "));
        QVERIFY(app->nextText().startsWith("18 "));                 // Next stays in the live passage
        for (const char *r : {"John 4:1", "John 3:18", "John 4:2"}) QVERIFY(b.show(r));
        QVERIFY(b.step({}, -1));                                    // Previous Verse of what is looked up
        QCOMPARE(b.reference(), QString("John 4:1"));
        QVERIFY(starts("17 "));
        app->next();
        QVERIFY(starts("18 "));
        QCOMPARE(QDir(tmp.filePath("Bibles")).entryList({"*.pro"}, QDir::Files | QDir::Hidden).size(), 2);   // no pile of them
        const QString saved = b.saveAsPresentation();
        QCOMPARE(QFileInfo(saved).completeBaseName().left(4), QString("John"));
        rv::data::Presentation p;
        QVERIFY(pro::loadPresentation(saved, p));
        QCOMPARE(p.bible_reference().chapter_range().start(), 4);

        // the live passage itself: verse steps, options and translation change it in place
        app->trigger(b.previewPath(), 0);
        QVERIFY(starts("1 "));
        QVERIFY(b.step({}, 1));
        QVERIFY(starts("2 "));
        QVERIFY(b.show("John 3:16-18"));
        app->trigger(b.previewPath(), 1);
        QVERIFY(b.show(b.reference(), {{"versesPerSlide", 2}}));    // the slide with the live verse, not the second slide
        QVERIFY(starts("16 ") && app->liveText().contains("17 "));
        QCOMPARE(app->liveCue(), 0);
        QVERIFY(b.show(b.reference(), {{"versesPerSlide", 1}, {"verseNumbers", false}}));
        QVERIFY(starts("For God so loved"));
        b.setCurrent(1 - b.current());
        QVERIFY(starts("For God so loved"));                        // the other one lacks the passage: nothing changes
        QVERIFY(b.show("Psalm 23:1"));
        QVERIFY(starts("For God so loved"));
        app->clearAll();
        QSettings().remove("bible/options");
        QSettings().remove("bible/current");
    }

    void syncKeepsTheLastEdit()
    {
        QTemporaryDir tmp;
        auto put = [&](const QString &where, const char *text, int minutesAgo) {
            QDir(tmp.path()).mkpath(where);
            QFile f(tmp.filePath(where + "/song.txt"));
            if (f.open(QIODevice::WriteOnly)) f.write(text);
            f.flush();
            f.setFileTime(QDateTime::currentDateTime().addSecs(-60 * minutesAgo), QFileDevice::FileModificationTime);
        };
        put("b", "old", 60);                          // edited there first,
        put("a", "new", 30);                          // here later; there it is synced last
        for (const char *who : {"b", "a"}) {
            Prefs::syncDirs(tmp.filePath(who), tmp.filePath("shared"), true);
            Prefs::syncDirs(tmp.filePath("shared"), tmp.filePath(who), true);
        }
        QFile f(tmp.filePath("a/song.txt"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("new"));
    }

    void savingKeepsWhatAnotherProgramWrote()
    {
        QTemporaryDir tmp;
        const QString f = tmp.filePath("Song.pro");
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", f));
        auto *store = DocStore::instance();
        QVERIFY(store->get(f));
        QVERIFY(store->save(f));
        QVERIFY(store->save(f));                      // our own saves are no change of others
        QCOMPARE(QDir(tmp.path()).entryList(QDir::Files).size(), 1);
        QFile::remove(f);
        QVERIFY(QFile::copy(FIXTURES "/pro7/It Is Well.pro", f));
        const QByteArray theirs = readAll(f);
        { QFile o(f); QVERIFY(o.open(QIODevice::ReadWrite)); o.setFileTime(QDateTime::currentDateTime().addSecs(-3600), QFileDevice::FileModificationTime); }
        QVERIFY(store->save(f));
        const QStringList files = QDir(tmp.path()).entryList(QDir::Files);
        QCOMPARE(files.size(), 2);
        const QString kept = files[0] == "Song.pro" ? files[1] : files[0];
        QCOMPARE(readAll(tmp.filePath(kept)), theirs);
        QVERIFY(store->save(f));
        QCOMPARE(QDir(tmp.path()).entryList(QDir::Files).size(), 2);
#ifndef Q_OS_WIN
        QFile::remove(f);                             // a link to something else is not copied into the library
        QTemporaryDir outside;
        const QString other = outside.filePath("other.pro");
        QVERIFY(QFile::copy(FIXTURES "/pro7/It Is Well.pro", other));
        QVERIFY(QFile::link(other, f));
        store->save(f);
        QCOMPARE(QDir(tmp.path()).entryList({"Song (*"}, QDir::Files).size(), 1);
#endif
        store->forget(f);
    }

    void failedSaveIsTriedAgain()
    {
        auto *n = Notifications::instance();
        bool room = false;
        int tries = 0;
        auto write = [&] { ++tries; return room; };
        QVERIFY(!n->saved("/x/Props", false, write));
        n->saveAgain();
        room = true;
        n->saveAgain();
        n->saveAgain();
        QCOMPARE(tries, 2);
    }

    void failedTrashKeepsTheFile()
    {
#ifdef Q_OS_WIN
        QSKIP("a read-only folder does not stop deletions on Windows");
#endif
        QTemporaryDir tmp;
        const QString dir = tmp.filePath("ro"), f = dir + "/song.pro";
        QDir().mkpath(dir);
        QVERIFY(QFile::copy(FIXTURES "/pro7/Amazing Grace.pro", f));
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::ExeOwner);
        const bool ok = AppController::instance()->deletePresentation(f);
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(!ok);
        QVERIFY(QFileInfo::exists(f));
    }

    void bibleFormatsAndSlides()
    {
        bible::Translation z, o, j;
        QVERIFY(bible::load(FIXTURES "/bible/kjv-sample.xml", z));
        QVERIFY(bible::load(FIXTURES "/bible/kjv-sample.osis.xml", o));
        QVERIFY(bible::load(FIXTURES "/bible/kjv-sample.json", j));
        QCOMPARE(z.abbreviation, QString("KJV"));
        QCOMPARE(o.abbreviation, QString("KJV"));
        auto v = bible::passage(o, bible::parse("John 3:16-17"));
        QCOMPARE(v.size(), 2);
        QVERIFY(!v[1].text.contains("footnote"));
        QVERIFY(v[1].text.endsWith("might be saved."));
        QCOMPARE(bible::passage(j, bible::parse("Ps 23")).size(), 2);

        auto r = bible::parse("John 3:17-18");
        auto n = bible::shift(z, r, 1);
        QCOMPARE(bible::format(n), QString("John 4:1-2"));
        QCOMPARE(bible::format(bible::shift(z, n, -1)), QString("John 3:17-18"));
        QCOMPARE(bible::format(bible::shift(z, bible::parse("John 4:2"), 1)), QString("John 4:2")); // end of book data

        bible::Options opt;
        opt.versesPerSlide = 2;
        opt.reference = "last";
        auto p = bible::build(z, bible::parse("John 3:16-4:2"), opt);
        QCOMPARE(p.cues_size(), 3);
        QCOMPARE(p.bible_reference().book_index(), 43u);
        QCOMPARE(p.bible_reference().chapter_range().end(), 4);
        QCOMPARE(QString::fromStdString(p.bible_reference().translation_display_abbreviation()), QString("KJV"));
        QCOMPARE(pro::slideOf(p.cues(0))->base_slide().elements_size(), 1);
        QCOMPARE(pro::slideOf(p.cues(2))->base_slide().elements_size(), 2);
        QVERIFY(firstText(p.cues(0)).startsWith("16 For God so loved"));
    }
};

QTEST_MAIN(TestLibrary)
#include "test_library.moc"
