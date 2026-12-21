#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QVector>
#include "prodoc.h"

// Bible mode (SPEC §3.4): open-format translations (Zefania XML, OSIS XML, simple JSON),
// reference parsing in English and Spanish, slide generation with BibleReference metadata.
namespace bible {

struct Book { const char *osis, *en, *es, *aliases; }; // aliases: space separated, lowercase, unaccented
const Book &book(int index); // 0..65
constexpr int BookCount = 66;
int bookIndex(const QString &name); // -1 if unknown

struct Ref {
    int book = -1;
    int chapter = 0, verse = 0;       // verse 0 = whole chapter
    int endChapter = 0, endVerse = 0; // endVerse 0 = to the end of endChapter
    bool valid() const { return book >= 0 && book < BookCount && chapter >= 1 && verse >= 0 && endVerse >= 0 && endChapter >= chapter; }
};
// "John 3:16-18", "Jn 3:16-4:2", "Matt 1 2 3" (= 1:2-3), "1 Cor 13", "Juan 3:16", "Salmos 23"
Ref parse(const QString &text);

struct Translation {
    QString name, abbreviation, file;
    QVector<QVector<QStringList>> books = QVector<QVector<QStringList>>(BookCount); // [book][chapter-1][verse-1]
};
bool load(const QString &file, Translation &out);
bool loadData(const QByteArray &data, Translation &out);

struct Verse { int book, chapter, verse; QString text; };
// The one gate between references (typed or read from a file) and Translation indices: an invalid
// Ref if the start does not exist in t, otherwise r with its end clamped to what t contains.
Ref checked(const Translation &t, Ref r);
QVector<Verse> passage(const Translation &t, const Ref &r);
QString format(const Ref &r, bool spanish = false); // canonical "John 3:16-18"
// The passage of the same length right after (delta > 0) or before (delta < 0), crossing chapters.
Ref shift(const Translation &t, const Ref &r, int delta);

struct Options {
    int versesPerSlide = 1;
    bool verseNumbers = true;
    QString reference = "each"; // each | last | none | verse
    bool translation = true;
};
rv::data::Presentation build(const Translation &t, const Ref &r, const Options &o);
}

class Bibles : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList translations READ translations NOTIFY translationsChanged)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY translationsChanged)
    Q_PROPERTY(QStringList books READ books CONSTANT)
    Q_PROPERTY(QString previewPath READ previewPath NOTIFY previewChanged)
    Q_PROPERTY(QString reference READ reference NOTIFY previewChanged)
public:
    explicit Bibles(QObject *parent = nullptr);
    QVariantList translations() const;
    int current() const { return m_current; }
    void setCurrent(int i);
    QStringList books() const;
    QString previewPath() const { return m_preview; }
    QString reference() const { return m_reference; }

    Q_INVOKABLE bool importFile(const QString &fileOrUrl);
    Q_INVOKABLE bool removeTranslation(int index);
    Q_INVOKABLE int chapterCount(int book) const;
    Q_INVOKABLE QString normalize(const QString &ref) const; // "" if invalid
    // generates the preview presentation; options: versesPerSlide, verseNumbers, reference, translation
    Q_INVOKABLE bool show(const QString &ref, const QVariantMap &options = {});
    Q_INVOKABLE QVariantList search(const QString &words, int limit = 200) const;
    Q_INVOKABLE QString saveAsPresentation();
    Q_INVOKABLE bool saveToPlaylist();
    Q_INVOKABLE bool copyToPresentation(const QString &path, int afterCue = -1);
    // Previous/Next Verse on a saved Bible presentation (or the preview when path is empty)
    Q_INVOKABLE bool step(const QString &path, int delta);
    Q_INVOKABLE bool isBible(const QString &path) const;

signals:
    void translationsChanged();
    void previewChanged();

private:
    QString dir() const;
    void scan();
    bible::Options options(const QVariantMap &m) const;
    QVector<bible::Translation> m_list;
    int m_current = 0;
    QString m_preview, m_reference;
    bible::Ref m_ref;
};
