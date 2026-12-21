#include <QtTest>
#include <QImage>
#include <QTemporaryDir>
#include <climits>
#include "appcontroller.h"
#include "bible.h"
#include "importers.h"
#include "rtf.h"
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
    void initTestCase()
    {
        // never touch the user's library or settings
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("AmbonTest");
        static QTemporaryDir root;
        qputenv("AMBON_ROOT", root.path().toUtf8());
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
        QVERIFY(put(key) && put(photo) && put(good) && QFile::link(key, link));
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

    void pro6ImportsEveryFixture()
    {
        const QDir d(FIXTURES "/pro6");
        const QStringList files = d.entryList({"*.pro6"});
        QVERIFY(files.size() >= 4);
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
        QVERIFY(!bible::parse("Nothing 3:16").valid());
        QVERIFY(!bible::parse("John 3:18-16").valid());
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

    void failedTrashKeepsTheFile()
    {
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
