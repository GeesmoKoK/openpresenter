// Print (as a PDF) and Clean Up Media of LibraryOps (SPEC §2.2, §5 Media).
#include "appcontroller.h"
#include "chords.h"
#include "docstore.h"
#include "importers.h"
#include "mediacue.h"
#include "mediathumbs.h"
#include "prodoc.h"
#include "renderer.h"
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocale>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <cmath>

// The picture of the slide's media (of a video, its poster) as SlideThumb.qml shows it. False: the slide has none.
static bool paintMedia(QPainter *p, const QRectF &r, const rv::data::Cue &cue, bool *foreground)
{
    for (const auto *a : pro::mediaActions(cue)) {
        if (a->media().has_audio() || a->media().has_live_video()) continue;
        const QVariantMap m = mediacue::toMap(*a);
        QString file = m["file"].toString();
        if (file.isEmpty()) return false;
        if (AppController::isVideoFile(file)) file = MediaThumbs::instance()->thumb(file).toLocalFile();
        *foreground = m["foreground"].toBool();
        p->fillRect(r, Qt::black);
        const QImage img = file.isEmpty() ? QImage() : DocStore::instance()->image(file);
        if (img.isNull()) return true;
        const QString scaling = m["scaling"].toString();
        const QSizeF z = scaling == "stretch" ? r.size() : QSizeF(img.size()).scaled(r.size(), scaling == "fill" ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
        QRectF to(QPointF(), z);
        to.moveCenter(r.center());
        const bool large = img.width() > z.width();
        p->drawImage(to, large ? img.scaled(z.toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : img);
        return true;
    }
    return false;
}

// ponytail: a PDF handed to the system's viewer, which has the printer dialog. Qt PrintSupport would pull in Qt Widgets.
bool LibraryOps::writePdf(const QString &path, const QString &dest, int perPage)
{
    const auto *doc = DocStore::instance()->get(path);
    const auto rows = doc ? pro::slidesInOrder(*doc, AppController::instance()->arrangementOf(path)) : QVector<pro::SlideRef>();
    if (rows.isEmpty()) return false;
    QSaveFile file(AppController::toLocalFile(dest));
    if (!file.open(QIODevice::WriteOnly)) return false;
    perPage = std::clamp(perPage, 1, 30);
    QPdfWriter pdf(&file);
    pdf.setResolution(300);
    pdf.setTitle(DocStore::instance()->name(path));
    pdf.setPageSize(QPageSize(QLocale::system().measurementSystem() == QLocale::ImperialUSSystem ? QPageSize::Letter : QPageSize::A4));
    pdf.setPageOrientation(perPage == 1 ? QPageLayout::Landscape : QPageLayout::Portrait);
    pdf.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
    QPainter p;
    if (!p.begin(&pdf)) return false;
    const double W = pdf.width(), H = pdf.height(), head = 0.03 * H, gap = 0.02 * W;
    // the column count that gives the largest slides
    int cols = 1;
    double best = 0;
    for (int c = 1; c <= perPage; ++c) {
        const int r = (perPage + c - 1) / c;
        const double w = std::min((W - gap * (c - 1)) / c, ((H - head) / r - gap - head) * 16 / 9);
        if (w > best) { best = w; cols = c; }
    }
    const double w = best, h = w * 9 / 16, cell = h + head + gap;
    const render::Context ctx = DocStore::instance()->renderContext(path);
    QFont font("sans-serif");
    font.setPixelSize(int(head * 0.55));
    for (int i = 0; i < rows.size(); ++i) {
        const int k = i % perPage;
        if (i && !k) pdf.newPage();
        p.setFont(font);
        p.setPen(Qt::black);
        if (!k) p.drawText(QRectF(0, 0, W, head), Qt::AlignLeft | Qt::AlignTop, DocStore::instance()->name(path));
        const QRectF r((k % cols) * (w + gap), head + (k / cols) * cell, w, h);
        const auto *s = pro::slideOf(doc->cues(rows[i].cueIndex));
        const QRectF at = s ? render::slideRect(s->base_slide(), r) : r;
        p.save();
        p.setClipRect(at);
        bool foreground = false;
        const bool media = paintMedia(&p, at, doc->cues(rows[i].cueIndex), &foreground);
        if (!foreground && !render::paintBackground(&p, at, doc->background()) && !media) p.fillRect(at, Qt::black);
        render::Context own = ctx;
        own.drawSlideBackground = !foreground;
        if (s) render::paintSlide(&p, at, s->base_slide(), own);
        p.restore();
        p.setFont(font);
        p.setPen(Qt::black);
        const QString name = rows[i].label.isEmpty() ? rows[i].groupName : rows[i].label;
        p.drawText(QRectF(r.x(), r.bottom(), w, head), Qt::AlignLeft | Qt::AlignVCenter, QString::number(i + 1) + (name.isEmpty() ? QString() : "  " + name));
    }
    return p.end() && file.commit();
}

bool LibraryOps::print(const QString &path, int perPage)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString pdf = QDir(dir).filePath("print.pdf");
    return QDir().mkpath(dir) && writePdf(path, pdf, perPage) && QDesktopServices::openUrl(QUrl::fromLocalFile(pdf));
}

QVariantList LibraryOps::runningOrder(const QString &uuid)
{
    QVariantList out;
    for (const QVariant &v : AppController::instance()->itemsOf(uuid)) {
        const QVariantMap m = v.toMap();
        const QString kind = m["kind"].toString();
        QStringList detail;
        if (const auto *doc = kind == "presentation" ? DocStore::instance()->get(m["path"].toString()) : nullptr) {
            QString key = chords::keyName(doc->music(), true);
            if (key.isEmpty()) key = chords::keyName(doc->music(), false);
            if (!key.isEmpty()) detail << tr("Key %1").arg(key);
            const QString own = m["arrangement"].toString();
            QStringList groups;   // "Chorus" twice in a row: "Chorus x2"
            int times = 1;
            for (const QVariant &g : arrangementGroups(m["path"].toString(), own.isEmpty() ? pro::uuid(doc->selected_arrangement()) : own)) {
                const QString name = g.toMap()["name"].toString();
                if (name.isEmpty()) continue;
                if (!groups.isEmpty() && groups.last().section(QChar(0), 0, 0) == name) groups.last() = name + QChar(0) + QString::number(++times);
                else { groups << name; times = 1; }
            }
            for (QString &g : groups) g.replace(QChar(0), " \u00d7");
            if (!groups.isEmpty()) detail << groups.join(", ");
        }
        if (m["missing"].toBool()) detail << tr("Missing");
        out << QVariantMap{{"kind", kind}, {"name", m["name"]}, {"detail", detail.join("  |  ")}};
    }
    return out;
}

bool LibraryOps::writeRunningOrder(const QString &uuid, const QString &dest)
{
    const auto *playlist = uuid.isEmpty() ? nullptr : AppController::instance()->playlistNode(uuid);
    const QVariantList rows = runningOrder(uuid);
    if (!playlist || rows.isEmpty()) return false;
    QSaveFile file(AppController::toLocalFile(dest));
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QString title = QString::fromStdString(playlist->name());
    QPdfWriter pdf(&file);
    pdf.setResolution(300);
    pdf.setTitle(title);
    pdf.setPageSize(QPageSize(QLocale::system().measurementSystem() == QLocale::ImperialUSSystem ? QPageSize::Letter : QPageSize::A4));
    pdf.setPageMargins(QMarginsF(18, 16, 18, 16), QPageLayout::Millimeter);
    QPainter p;
    if (!p.begin(&pdf)) return false;
    const double W = pdf.width(), H = pdf.height(), left = 150;   // 300 dots an inch
    double y = 0;
    auto text = [&](double x, const QString &t, int size, bool bold, const QColor &c, bool draw) {   // returns the height it takes
        QFont f("sans-serif");
        f.setPixelSize(size);
        f.setBold(bold);
        p.setFont(f);
        p.setPen(c);
        QRectF used = p.boundingRect(QRectF(x, y, W - x, H * 50), Qt::AlignLeft | Qt::TextWordWrap, t);
        if (draw) p.drawText(QRectF(x, y, W - x, used.height()), Qt::AlignLeft | Qt::TextWordWrap, t);
        return used.height();
    };
    y += text(0, title, 84, true, Qt::black, true) + 50;
    int number = 0;
    for (const QVariant &v : rows) {
        const QVariantMap m = v.toMap();
        const bool header = m["kind"] == "header";
        const QString name = m["name"].toString(), detail = m["detail"].toString();
        const double need = text(header ? 0 : left, name, header ? 46 : 54, true, Qt::black, false) + (detail.isEmpty() ? 0 : text(left, detail, 42, false, Qt::black, false)) + (header ? 200 : 40);   // a header is not left alone at the end of a page
        if (y > 0 && y + need > H) { pdf.newPage(); y = 0; }
        if (header) {
            y += 40;
            y += text(0, name, 46, true, QColor(90, 90, 90), true) + 10;
            p.fillRect(QRectF(0, y, W, 3), QColor(90, 90, 90));
            y += 26;
            continue;
        }
        text(0, QString::number(++number), 54, false, QColor(90, 90, 90), true);
        y += text(left, name, 54, true, Qt::black, true);
        if (!detail.isEmpty()) y += text(left, detail, 42, false, QColor(60, 60, 60), true);
        y += 34;
    }
    return p.end() && file.commit();
}

bool LibraryOps::printRunningOrder(const QString &uuid)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString pdf = QDir(dir).filePath("running-order.pdf");
    return QDir().mkpath(dir) && writeRunningOrder(uuid, pdf) && QDesktopServices::openUrl(QUrl::fromLocalFile(pdf));
}

// ---------------------------------------------------------------- Clean Up Media

static bool isLink(const QString &f) { return QFileInfo(f).isSymLink(); }

// Names of all media files mentioned in any document of the workspace, lower case. A document is searched as bytes, so a
// file is only called unused if its name appears nowhere, whatever the kind of document. False: a file could not be read.
static bool usedMediaNames(const QString &root, QSet<QString> *out)
{
    static const QRegularExpression name("[^/\\\\\\x00-\\x1f]{1,300}?\\.(?:png|jpe?g|gif|bmp|tiff?|webp|hei[cf]|tga|svg|mp4|mov|m4v|avi|mkv|webm|mpe?g|wmv|mts|m2ts|mp3|wav|aac|m4a|flac|ogg|aiff?|wma|opus)",
                                         QRegularExpression::CaseInsensitiveOption);
    const QString media = QDir(root).filePath("Media") + "/";
    for (QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();) {
        const QString f = it.next();
        if (f.startsWith(media)) continue;
        QFile in(f);
        if (!in.open(QIODevice::ReadOnly)) return false;
        const QByteArray data = in.readAll();
        if (data.size() != in.size()) return false;
        const QString text = QString::fromLatin1(data);   // one character per byte
        for (auto m = name.globalMatch(text); m.hasNext();) {
            const QByteArray raw = m.next().captured().toLatin1();
            // a bare file name may be preceded by the printable length byte(s) of its protobuf field
            for (int skip = 0; skip < 4 && skip < raw.size(); ++skip)
                out->insert(QString::fromUtf8(QByteArray::fromPercentEncoding(raw.mid(skip))).normalized(QString::NormalizationForm_C).toLower());
        }
    }
    return true;
}

QVariantMap LibraryOps::unusedMedia()
{
    const QString root = AppController::instance()->proRoot();
    QSet<QString> used;
    if (!usedMediaNames(root, &used)) return {{"ok", false}, {"files", QVariantList()}};
    QVariantList files;
    for (QDirIterator it(QDir(root).filePath("Media"), QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QString f = it.next();
        if (!AppController::isMediaFile(f) || isLink(f) || used.contains(QFileInfo(f).fileName().normalized(QString::NormalizationForm_C).toLower())) continue;
        files << QVariantMap{{"path", f}, {"name", QDir(QDir(root).filePath("Media")).relativeFilePath(f)}, {"size", QLocale().formattedDataSize(QFileInfo(f).size())}};
    }
    return {{"ok", true}, {"files", files}};
}

QStringList LibraryOps::trashMedia(const QStringList &paths)
{
    QSet<QString> unused;   // checked again: something may have started to use a file since the list was shown
    for (const auto &v : unusedMedia()["files"].toList()) unused.insert(v.toMap()["path"].toString());
    QStringList kept;
    for (const QString &p : paths) if (!unused.contains(p) || !pro::trash(p)) kept << p;
    return kept;
}
