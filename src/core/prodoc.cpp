#include "prodoc.h"
#include "rtf.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <QDateTime>

namespace pro {

template <class Msg> static bool loadMsg(const QString &path, Msg &out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray data = f.readAll();
    return out.ParseFromArray(data.constData(), int(data.size()));
}

template <class Msg> static bool saveMsg(const QString &path, const Msg &doc)
{
    std::string bytes;
    if (!doc.SerializeToString(&bytes)) return false;
    QSaveFile f(path); // atomic: never leaves a half-written document behind
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(bytes.data(), qint64(bytes.size()));
    return f.commit();
}

bool parsePresentation(const QByteArray &data, rv::data::Presentation &out)
{
    if (!out.ParseFromArray(data.constData(), int(data.size()))) return false;
    adoptNewLists(out);
    return true;
}

// Version 22 also has "v2" order lists and a flat list of group and slide nodes. Everything here works on the first
// lists, which every version reads, so the new ones are moved there: two copies would disagree after an edit.
void adoptNewLists(rv::data::Presentation &p)
{
    for (auto &a : *p.mutable_arrangements())
        if (a.group_identifiers_v2_size()) { a.mutable_group_identifiers()->Swap(a.mutable_group_identifiers_v2()); a.clear_group_identifiers_v2(); }
    for (auto &g : *p.mutable_cue_groups())
        if (g.cue_identifiers_v2_size()) { g.mutable_cue_identifiers()->Swap(g.mutable_cue_identifiers_v2()); g.clear_cue_identifiers_v2(); }
    if (!p.cue_groups_size())
        for (const auto &n : p.cue_group_placements()) {
            if (n.has_group()) {
                auto *g = p.add_cue_groups()->mutable_group();
                *g->mutable_uuid() = n.uuid();
                g->set_name(n.group().name());
                if (n.group().has_color()) *g->mutable_color() = n.group().color();
                if (n.group().has_hot_key()) *g->mutable_hotkey() = n.group().hot_key();
                if (n.group().has_application_group_identifier()) *g->mutable_application_group_identifier() = n.group().application_group_identifier();
            } else if (p.cue_groups_size()) *p.mutable_cue_groups(p.cue_groups_size() - 1)->add_cue_identifiers() = n.uuid();
        }
    p.clear_cue_group_placements();
}

bool loadPresentation(const QString &path, rv::data::Presentation &out)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) && parsePresentation(f.readAll(), out);
}
bool trash(const QString &path)
{
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));   // Qt makes the trash in it, but not the folder itself
    return QFile::moveToTrash(path) && !QFileInfo::exists(path);
}

bool savePresentation(const QString &path, const rv::data::Presentation &doc) { return saveMsg(path, doc); }
bool loadPlaylist(const QString &path, rv::data::PlaylistDocument &out) { return loadMsg(path, out); }
bool savePlaylist(const QString &path, const rv::data::PlaylistDocument &doc) { return saveMsg(path, doc); }

QString uuid(const rv::data::UUID &u) { return QString::fromStdString(u.string()).toUpper(); }
void newUuid(rv::data::UUID *u) { u->set_string(QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper().toStdString()); }

QColor color(const rv::data::Color &c, bool ignoreAlpha)
{
    return QColor::fromRgbF(c.red(), c.green(), c.blue(), ignoreAlpha ? 1.f : c.alpha());
}

void setColor(rv::data::Color *c, const QColor &q)
{
    c->set_red(q.redF()); c->set_green(q.greenF()); c->set_blue(q.blueF()); c->set_alpha(q.alphaF());
}

const rv::data::PresentationSlide *slideOf(const rv::data::Cue &cue)
{
    for (const auto &a : cue.actions())
        if (a.has_slide() && a.slide().has_presentation()) return &a.slide().presentation();
    return nullptr;
}

rv::data::PresentationSlide *mutableSlideOf(rv::data::Cue *cue)
{
    for (auto &a : *cue->mutable_actions())
        if (a.has_slide() && a.slide().has_presentation()) return a.mutable_slide()->mutable_presentation();
    return nullptr;
}

QVector<const rv::data::Action *> mediaActions(const rv::data::Cue &cue)
{
    QVector<const rv::data::Action *> out;
    for (const auto &a : cue.actions())
        if (a.has_media()) out << &a;
    return out;
}

static SlideRef refFor(const rv::data::Presentation &p, int cueIndex, const rv::data::Group *g)
{
    SlideRef r;
    r.cueIndex = cueIndex;
    if (g) { r.groupName = QString::fromStdString(g->name());
        const auto &c = g->color(); // unset or fully zero colour = no colour, not black
        if (c.alpha() > 0 || c.red() > 0 || c.green() > 0 || c.blue() > 0) r.groupColor = color(c, true);
    }
    const auto &cue = p.cues(cueIndex);
    for (const auto &a : cue.actions())
        if (a.has_slide()) {
            r.label = QString::fromStdString(a.label().text());
            if (a.label().has_color()) r.labelColor = color(a.label().color());
        }
    if (cue.has_hot_key() && cue.hot_key().code() != rv::data::KEY_CODE_UNKNOWN)
        r.hotKey = QString::fromStdString(rv::data::KeyCode_Name(cue.hot_key().code())).remove("KEY_CODE_").remove("ANSI_");
    return r;
}

QVector<SlideRef> slidesInOrder(const rv::data::Presentation &p, const QString &arrangementUuid)
{
    QHash<QString, int> cueByUuid;
    for (int i = 0; i < p.cues_size(); ++i) cueByUuid.insert(uuid(p.cues(i).uuid()), i);
    QHash<QString, int> groupByUuid;
    for (int i = 0; i < p.cue_groups_size(); ++i) groupByUuid.insert(uuid(p.cue_groups(i).group().uuid()), i);

    QVector<SlideRef> out;
    auto appendGroup = [&](int gi) {
        const auto &cg = p.cue_groups(gi);
        for (const auto &cid : cg.cue_identifiers())
            if (auto it = cueByUuid.find(uuid(cid)); it != cueByUuid.end()) out << refFor(p, *it, &cg.group());
    };

    QString arr = arrangementUuid.isEmpty() ? uuid(p.selected_arrangement()) : arrangementUuid.toUpper();
    for (const auto &a : p.arrangements())
        if (uuid(a.uuid()) == arr) {
            for (const auto &gid : a.group_identifiers())
                if (auto it = groupByUuid.find(uuid(gid)); it != groupByUuid.end()) appendGroup(*it);
            return out;
        }

    if (p.cue_groups_size()) {
        QSet<int> seen;
        for (int gi = 0; gi < p.cue_groups_size(); ++gi) appendGroup(gi);
        for (const auto &r : out) seen.insert(r.cueIndex);
        for (int i = 0; i < p.cues_size(); ++i)
            if (!seen.contains(i)) out << refFor(p, i, nullptr);
        return out;
    }
    for (int i = 0; i < p.cues_size(); ++i) out << refFor(p, i, nullptr);
    return out;
}

QStringList idsInOrder(const rv::data::Presentation &p, const QString &arrangementUuid)
{
    QStringList out;
    for (const auto &r : slidesInOrder(p, arrangementUuid)) out << uuid(p.cues(r.cueIndex).uuid());
    return out;
}

Place follow(const QStringList &before, Place at, const QString &id, const QStringList &after)
{
    if (before == after) return at;
    const int n = int(before.size()), m = int(after.size());
    QVector<int> to(n, -1);                       // row before -> row after
    int a = 0, z = 0;
    while (a < n && a < m && before[a] == after[a]) { to[a] = a; ++a; }
    while (z < n - a && z < m - a && before[n - 1 - z] == after[m - 1 - z]) { to[n - 1 - z] = m - 1 - z; ++z; }
    // the longest common part of what is between them
    // ponytail: quadratic; an edit that changes more than 2000 x 2000 rows only follows its two ends
    const int w = n - z - a, h = m - z - a;
    if (w > 0 && h > 0 && qint64(w) * h <= 4000000) {
        QVector<int> len((w + 1) * (h + 1), 0);
        auto l = [&](int i, int j) -> int & { return len[i * (h + 1) + j]; };
        for (int i = w - 1; i >= 0; --i)
            for (int j = h - 1; j >= 0; --j) l(i, j) = before[a + i] == after[a + j] ? l(i + 1, j + 1) + 1 : std::max(l(i + 1, j), l(i, j + 1));
        for (int i = 0, j = 0; i < w && j < h;) {
            if (before[a + i] == after[a + j]) { to[a + i] = a + j; ++i; ++j; }
            else if (l(i + 1, j) >= l(i, j + 1)) ++i;
            else ++j;
        }
    }
    if (at.there && at.row >= 0 && at.row < n && to[at.row] >= 0) return {to[at.row], true};
    // taken out: the gap is before the slide that followed it
    int gap = at.row;
    if (at.row >= 0) {
        gap = -1;
        for (int i = at.row + at.there; i < n && gap < 0; ++i) gap = to[i];
        for (int i = std::min(at.row, n) - 1; i >= 0 && gap < 0; --i) if (to[i] >= 0) gap = to[i] + 1;
        if (gap < 0) gap = std::min(at.row, m);
    }
    // or it was moved, or came back (undo): the nearest one that was not there before
    int best = -1;
    for (int j = 0; j < m; ++j)
        if (!id.isEmpty() && after[j] == id && !to.contains(j) && (best < 0 || std::abs(j - gap) < std::abs(best - gap))) best = j;
    return best >= 0 ? Place{best, true} : Place{gap, false};
}

static QString rootDir(rv::data::URL::LocalRelativePath::Root r)
{
    using R = rv::data::URL::LocalRelativePath;
    auto sp = [](QStandardPaths::StandardLocation l) { return QStandardPaths::writableLocation(l); };
    switch (r) {
    case R::ROOT_BOOT_VOLUME: return QDir::rootPath();
    case R::ROOT_USER_HOME: return QDir::homePath();
    case R::ROOT_USER_DOCUMENTS: return sp(QStandardPaths::DocumentsLocation);
    case R::ROOT_USER_DOWNLOADS: return sp(QStandardPaths::DownloadLocation);
    case R::ROOT_USER_MUSIC: return sp(QStandardPaths::MusicLocation);
    case R::ROOT_USER_PICTURES: return sp(QStandardPaths::PicturesLocation);
    case R::ROOT_USER_VIDEOS: return sp(QStandardPaths::MoviesLocation);
    case R::ROOT_USER_DESKTOP: return sp(QStandardPaths::DesktopLocation);
    case R::ROOT_USER_APP_SUPPORT: return sp(QStandardPaths::GenericDataLocation);
    default: return {};
    }
}

static QStringList placesOf(const rv::data::URL &url)
{
    QStringList candidates;
    if (url.has_local() && !url.local().path().empty()) {
        QString base = rootDir(url.local().root());
        if (!base.isEmpty()) candidates << QDir(base).filePath(QString::fromStdString(url.local().path()));
    }
    QString abs = QString::fromStdString(url.absolute_string());
    if (!abs.isEmpty()) {
        QUrl u(abs);
        if (u.isLocalFile() && u.host().isEmpty()) candidates << u.toLocalFile();
        else if (u.scheme().isEmpty()) candidates << abs;
    }
    if (!url.relative_path().empty()) candidates << QString::fromStdString(url.relative_path());
    // Never touch network locations named by a document (UNC/SMB would leak credentials on Windows).
    auto remote = [](const QString &c) {
        const QString n = QDir::fromNativeSeparators(QString(c).replace('\\', '/'));
        return n.startsWith("//") || n.contains("://");
    };
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(), remote), candidates.end());
    return candidates;
}

QString storedPath(const rv::data::URL &url) { return QDir::cleanPath(placesOf(url).value(0).replace('\\', '/')); }

QString resolveUrl(const rv::data::URL &url, const QStringList &mediaDirs)
{
    const QStringList candidates = placesOf(url);
    for (const QString &c : candidates)
        if (QFileInfo::exists(c)) return c;
    // Search by exact file name in the media folders (documents from another computer).
    QString name = candidates.isEmpty() ? QString() : QFileInfo(QString(candidates.first()).replace('\\', '/')).fileName();
    if (name.isEmpty()) return {};
    for (const QString &d : mediaDirs) {
        QDirIterator it(d, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            if (it.next(), it.fileName() == name) return it.filePath();
    }
    return {};
}

void setFileUrl(rv::data::URL *url, const QString &localPath)
{
    url->Clear();
    url->set_absolute_string(QUrl::fromLocalFile(localPath).toString().toStdString());
#if defined(Q_OS_MACOS)
    url->set_platform(rv::data::URL::PLATFORM_MACOS);
#elif defined(Q_OS_WIN)
    url->set_platform(rv::data::URL::PLATFORM_WIN32);
#endif
    QString home = QDir::homePath();
    if (localPath.startsWith(home + '/')) {
        url->mutable_local()->set_root(rv::data::URL::LocalRelativePath::ROOT_USER_HOME);
        url->mutable_local()->set_path(localPath.mid(home.size() + 1).toStdString());
    } else {
        url->mutable_local()->set_root(rv::data::URL::LocalRelativePath::ROOT_BOOT_VOLUME);
        url->mutable_local()->set_path(localPath.mid(1).toStdString());
    }
}

QString slideText(const rv::data::Slide &s)
{
    QStringList parts;
    for (const auto &e : s.elements())
        if (e.element().has_text() && !e.element().text().rtf_data().empty())
            parts << rtf::toPlainText(QByteArray::fromStdString(e.element().text().rtf_data()));
    return parts.join('\n');
}

static void stamp(rv::data::ApplicationInfo *info)
{
#if defined(Q_OS_MACOS)
    info->set_platform(rv::data::ApplicationInfo::PLATFORM_MACOS);
#else
    info->set_platform(rv::data::ApplicationInfo::PLATFORM_WINDOWS);
#endif
    info->set_application(rv::data::ApplicationInfo::APPLICATION_PROPRESENTER);
    auto *v = info->mutable_application_version();
    v->set_major_version(7);
    v->set_minor_version(16);
}

rv::data::Presentation newPresentation(const QString &name)
{
    rv::data::Presentation p;
    stamp(p.mutable_application_info());
    newUuid(p.mutable_uuid());
    p.set_name(name.toStdString());
    p.mutable_last_modified_date()->set_seconds(QDateTime::currentSecsSinceEpoch());
    p.mutable_background()->set_is_enabled(false);
    setColor(p.mutable_background()->mutable_color(), Qt::black);
    return p;
}

rv::data::Graphics::Element defaultTextElement(const QString &text, double w, double h)
{
    rv::data::Graphics::Element e;
    newUuid(e.mutable_uuid());
    e.set_name("Text");
    auto *b = e.mutable_bounds();
    b->mutable_origin()->set_x(w * 0.05);
    b->mutable_origin()->set_y(h * 0.05);
    b->mutable_size()->set_width(w * 0.9);
    b->mutable_size()->set_height(h * 0.9);
    e.set_opacity(1);
    auto *path = e.mutable_path();
    path->set_closed(true);
    for (auto [x, y] : {std::pair{0., 0.}, {1., 0.}, {1., 1.}, {0., 1.}}) {
        auto *pt = path->add_points();
        pt->mutable_point()->set_x(x); pt->mutable_point()->set_y(y);
        *pt->mutable_q0() = pt->point(); *pt->mutable_q1() = pt->point();
    }
    path->mutable_shape()->set_type(rv::data::Graphics::Path::Shape::TYPE_RECTANGLE);
    e.mutable_fill()->set_enable(false);
    setColor(e.mutable_fill()->mutable_color(), QColor(255, 255, 255));
    e.mutable_stroke()->set_width(3);
    setColor(e.mutable_stroke()->mutable_color(), Qt::white);
    auto *t = e.mutable_text();
    t->set_vertical_alignment(rv::data::Graphics::Text::VERTICAL_ALIGNMENT_MIDDLE);
    t->set_scale_behavior(rv::data::Graphics::Text::SCALE_BEHAVIOR_SCALE_FONT_DOWN);
    QString esc = text;
    esc.replace('\\', "\\\\").replace('{', "\\{").replace('}', "\\}");
    QString body;
    for (QChar c : esc) body += c.unicode() < 0x80 ? QString(c) : QStringLiteral("\\uc0\\u%1 ").arg(short(c.unicode()));
    body.replace('\n', "\\\n");
    QString r = "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2865\n\\cocoatextscaling0\\cocoaplatform0{\\fonttbl\\f0\\fswiss\\fcharset0 ArialMT;}\n"
                "{\\colortbl;\\red255\\green255\\blue255;}\n{\\*\\expandedcolortbl;;}\n"
                "\\pard\\pardirnatural\\qc\\partightenfactor0\n\n\\f0\\fs120 \\cf1 " + body + "}";
    t->set_rtf_data(r.toStdString());
    return e;
}

int addTextSlide(rv::data::Presentation &p, const QString &text, const QString &groupUuid)
{
    auto *cue = p.add_cues();
    newUuid(cue->mutable_uuid());
    cue->set_isenabled(true);
    auto *a = cue->add_actions();
    newUuid(a->mutable_uuid());
    a->set_isenabled(true);
    a->set_type(rv::data::Action::ACTION_TYPE_PRESENTATION_SLIDE);
    auto *slide = a->mutable_slide()->mutable_presentation()->mutable_base_slide();
    newUuid(slide->mutable_uuid());
    slide->mutable_size()->set_width(1920);
    slide->mutable_size()->set_height(1080);
    *slide->add_elements()->mutable_element() = defaultTextElement(text);
    for (auto &cg : *p.mutable_cue_groups())
        if (uuid(cg.group().uuid()) == groupUuid.toUpper()) *cg.add_cue_identifiers() = cue->uuid();
    return p.cues_size() - 1;
}

} // namespace pro
