#include "themes.h"
#include "appcontroller.h"
#include "docstore.h"
#include "messages.h"
#include "screens.h"
#include "themedoc.h"
#include <QDir>
#include <QDirIterator>
#include <QRegularExpression>
#include <QSettings>

static QString root() { return QDir(AppController::instance()->proRoot()).filePath("Themes"); }

Themes *Themes::instance()
{
    static Themes *t = new Themes;
    return t;
}

Themes::Themes(QObject *parent) : QObject(parent)
{
    connect(DocStore::instance(), &DocStore::documentChanged, this, [this](const QString &p) { if (theme::isTheme(p)) emit changed(); });
    connect(AppController::instance(), &AppController::librariesChanged, this, &Themes::changed);
}

QString Themes::nameOf(const QString &path)
{
    const QFileInfo f(path);
    return f.fileName() == "Theme" ? f.dir().dirName() : f.completeBaseName();
}

QVariantList Themes::themes() const
{
    QVariantList out;
    QStringList files;
    QDirIterator it(root(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (!it.filePath().contains("/Assets/") && !it.fileName().startsWith('.')) files << it.filePath();
    }
    std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) { return nameOf(a).compare(nameOf(b), Qt::CaseInsensitive) < 0; });
    for (const QString &f : files) {
        const auto *p = DocStore::instance()->get(f);
        if (!p || !p->cues_size()) continue;
        QStringList names;
        for (const auto &c : p->cues()) names << (c.actions_size() ? QString::fromStdString(c.actions(0).label().text()) : QString());
        out << QVariantMap{{"name", nameOf(f)}, {"path", f}, {"slides", names}};
    }
    return out;
}

static QString freeFolder(const QString &name)
{
    QString safe = name.trimmed();
    safe.replace(QRegularExpression("[/\\\\:*?\"<>|]"), "-");
    if (safe.isEmpty() || safe.startsWith('.')) safe = QObject::tr("Theme %1").arg(safe.mid(1)).trimmed();
    QString d = QDir(root()).filePath(safe);
    for (int i = 2; QFileInfo::exists(d); ++i) d = QDir(root()).filePath(QString("%1 %2").arg(safe).arg(i));
    return d;
}

// A new theme starts with the layouts almost everybody needs.
static rv::data::Presentation starter()
{
    auto p = pro::newPresentation({});
    pro::newUuid(p.add_cue_groups()->mutable_group()->mutable_uuid());
    const QString group = pro::uuid(p.cue_groups(0).group().uuid());
    auto slide = [&](const char *name) {
        auto *cue = p.mutable_cues(pro::addTextSlide(p, {}, group));
        cue->mutable_actions(0)->mutable_label()->set_text(name);
        auto *s = pro::mutableSlideOf(cue)->mutable_base_slide();
        s->clear_elements();
        return s;
    };
    auto box = [](rv::data::Slide *s, const char *name, QRectF r, int pt, const char *align, rv::data::Graphics::Text::VerticalAlignment v) {
        auto e = pro::defaultTextElement(QString::fromUtf8(name));
        e.set_name(name);
        e.mutable_bounds()->mutable_origin()->set_x(r.x()); e.mutable_bounds()->mutable_origin()->set_y(r.y());
        e.mutable_bounds()->mutable_size()->set_width(r.width()); e.mutable_bounds()->mutable_size()->set_height(r.height());
        QByteArray d = QByteArray::fromStdString(e.text().rtf_data());
        d.replace("\\fs120", "\\fs" + QByteArray::number(pt * 2)).replace("\\qc", align);
        e.mutable_text()->set_rtf_data(d.toStdString());
        e.mutable_text()->set_vertical_alignment(v);
        *s->add_elements()->mutable_element() = e;
        return s->mutable_elements(s->elements_size() - 1)->mutable_element();
    };
    using T = rv::data::Graphics::Text;
    box(slide("Lyrics"), "Text", {96, 54, 1728, 972}, 84, "\\qc", T::VERTICAL_ALIGNMENT_MIDDLE);
    auto *t = slide("Title and Text");
    box(t, "Title", {96, 70, 1728, 150}, 84, "\\ql", T::VERTICAL_ALIGNMENT_BOTTOM);
    box(t, "Text", {96, 270, 1728, 740}, 60, "\\ql", T::VERTICAL_ALIGNMENT_TOP);
    auto *b = box(slide("Lower Third"), "Text", {0, 830, 1920, 180}, 56, "\\qc", T::VERTICAL_ALIGNMENT_MIDDLE);
    b->mutable_fill()->set_enable(true);
    pro::setColor(b->mutable_fill()->mutable_color(), QColor(0, 0, 0, 170));
    return p;
}

QString Themes::add(const QString &name, const QString &copyOf)
{
    const auto *src = copyOf.isEmpty() ? nullptr : DocStore::instance()->get(copyOf);
    const QString dir = freeFolder(name.isEmpty() ? (src ? tr("%1 copy").arg(nameOf(copyOf)) : tr("New Theme")) : name), path = dir + "/Theme";
    if (!QDir().mkpath(dir) || !theme::save(path, src ? *src : starter())) return {};
    emit changed();
    return path;
}

static const rv::data::Slide *slideAt(const QString &path, int i)
{
    const auto *s = DocStore::instance()->slide(path, i);
    return s ? &s->base_slide() : nullptr;
}

QString Themes::rename(const QString &path, const QString &name)
{
    if (!theme::isTheme(path) || name.trimmed().isEmpty() || name == nameOf(path)) return path;
    const bool folder = QFileInfo(path).fileName() == "Theme";
    if (DocStore::instance()->isDirty(path)) DocStore::instance()->save(path);
    const QString to = folder ? freeFolder(name) : freeFolder(name + (QFileInfo(path).suffix().isEmpty() ? QString() : "." + QFileInfo(path).suffix()));
    const auto follow = Screens::instance()->themeUsers(path);
    const QString was = nameOf(path), own = defaultTheme(), inBible = followed("bible/theme", QSettings().value("bible/options").toMap()["theme"].toString());
    if (!QFile::rename(folder ? QFileInfo(path).path() : path, to)) return path;
    DocStore::instance()->forget(path);
    const QString now = folder ? to + "/Theme" : to;
    if (own.startsWith(path + '#')) { QSettings().setValue("theme/default", now + own.mid(path.size())); defaultTheme(); }
    follow(now);
    Messages::instance()->themeRenamed(was, nameOf(now));
    QVariantMap bible = QSettings().value("bible/options").toMap();
    if (inBible.startsWith(path + '#')) { bible["theme"] = now + inBible.mid(path.size()); QSettings().setValue("bible/options", bible); followed("bible/theme", bible["theme"].toString()); }
    emit changed();
    return now;
}

bool Themes::remove(const QString &path)
{
    if (!theme::isTheme(path) || !pro::trash(QFileInfo(path).fileName() == "Theme" ? QFileInfo(path).path() : path)) return false;
    DocStore::instance()->forget(path);
    emit changed();
    return true;
}

void Themes::apply(const QString &path, int cue, const QString &themePath, int index, bool media)
{
    auto *p = DocStore::instance()->get(path);
    const auto *t = slideAt(themePath, index);
    if (!p || !t || path == themePath) return;
    const auto &from = DocStore::instance()->get(themePath)->cues(index);
    for (int i = 0; i < p->cues_size(); ++i) {
        auto *c = p->mutable_cues(i);
        auto *s = pro::mutableSlideOf(c);
        if (!s || (cue >= 0 && i != cue)) continue;
        theme::apply(*t, s->mutable_base_slide());
        if (!media || pro::mediaActions(from).isEmpty()) continue;
        for (int a = c->actions_size() - 1; a >= 0; --a) if (c->actions(a).has_media()) c->mutable_actions()->DeleteSubrange(a, 1);
        for (const auto *a : pro::mediaActions(from)) { auto *n = c->add_actions(); *n = *a; pro::newUuid(n->mutable_uuid()); }
    }
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
}

QString Themes::defaultTheme() const { return followed("theme/default", QSettings().value("theme/default").toString()); }

QString Themes::followed(const QString &setting, const QString &ref)
{
    const QString file = ref.section('#', 0, -2), key = setting + "Slide";
    const auto *doc = file.isEmpty() ? nullptr : DocStore::instance()->get(file);
    if (!doc) return ref;
    auto id = [&](int i) { const auto *s = slideAt(file, i); return s ? pro::uuid(s->uuid()) : QString(); };
    const QStringList known = QSettings().value(key).toStringList();   // {ref, slide}
    if (known.value(0) != ref || known.value(1).isEmpty()) { QSettings().setValue(key, QStringList{ref, id(ref.section('#', -1).toInt())}); return ref; }
    for (int i = 0; i < doc->cues_size(); ++i) if (id(i) == known[1]) return file + "#" + QString::number(i);
    return {};
}

void Themes::setDefaultTheme(const QString &t, int slide)
{
    QSettings().setValue("theme/default", t.isEmpty() ? QString() : QString("%1#%2").arg(t).arg(slide));
    defaultTheme();   // notes which slide it is
    emit changed();
}

void Themes::styleNew(rv::data::Slide *s) const
{
    const QString d = defaultTheme();
    const int at = d.lastIndexOf('#');
    if (at > 0) if (const auto *t = slideAt(d.left(at), d.mid(at + 1).toInt())) theme::apply(*t, s);
}
