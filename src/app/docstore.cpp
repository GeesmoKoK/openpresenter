#include "docstore.h"
#include "ctlconfig.h"
#include "chords.h"
#include "appcontroller.h"
#include "mediathumbs.h"
#include "slidemedia.h"
#include "themedoc.h"
#include "notifications.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>

DocStore::DocStore(QObject *parent) : QObject(parent)
{
    auto again = [this] { for (const QString &p : QSet<QString>(m_unsaved)) if (!m_docs.contains(p) || save(p)) m_unsaved.remove(p); if (m_unsaved.isEmpty()) m_retry.stop(); };
    connect(&m_retry, &QTimer::timeout, this, again);
    connect(qApp, &QCoreApplication::aboutToQuit, this, again);
}

DocStore *DocStore::instance()
{
    static DocStore *s = new DocStore;
    return s;
}

rv::data::Presentation *DocStore::get(const QString &path)
{
    if (path.isEmpty()) return nullptr;
    if (auto it = m_docs.find(path); it != m_docs.end()) return it->get();
    if (ctl::isScratch(path)) return nullptr;   // ours are only in memory; a file with that name in the shared folder is somebody else's
    auto p = std::make_shared<rv::data::Presentation>();
    if (!(theme::isTheme(path) ? theme::load(path, *p) : pro::loadPresentation(path, *p))) {
        if (!theme::isTheme(path) && QFileInfo::exists(path)) Notifications::instance()->post("media", QObject::tr("%1 is damaged and cannot be opened.").arg(QDir::toNativeSeparators(path)));
        return nullptr;
    }
    m_docs.insert(path, p);
    m_time[path] = QFileInfo(path).lastModified();
    return p.get();
}

void DocStore::adopt(const QString &path, const rv::data::Presentation &p)
{
    m_docs.insert(path, std::make_shared<rv::data::Presentation>(p));
    m_dirty.insert(path);
    m_rev[path]++;
    changed(path);
}

void DocStore::touch(const QString &path)
{
    m_dirty.insert(path);
    m_rev[path]++;
    if (m_held) m_heldTouch.insert(path);
    else changed(path);
}

void DocStore::release()
{
    m_held = false;
    const auto touched = std::exchange(m_heldTouch, {}), saved = std::exchange(m_heldSave, {});
    for (const QString &p : touched) changed(p);
    for (const QString &p : saved) save(p);
}

bool DocStore::save(const QString &path)
{
    if (ctl::isScratch(path)) return true;   // kept in memory only
    if (m_held) { m_heldSave.insert(path); return true; }
    auto *p = get(path);
    if (!p) return false;
    // changed by another program or by sync since it was read, where nobody watches: its version is kept beside this one.
    // Not through a link: what it points to may be no song, and the library may be shared
    if (const QFileInfo f(path); !theme::isTheme(path) && m_time.value(path).isValid() && f.isFile() && !f.isSymLink() && f.lastModified() != m_time[path]) {
        const QString copy = f.dir().filePath(QStringLiteral("%1 (%2).%3").arg(f.completeBaseName(), f.lastModified().toString("yyyy-MM-dd HH.mm.ss"), f.suffix()));
        if (QFileInfo::exists(copy) || QFile::copy(path, copy))
            Notifications::instance()->post("save", tr("%1 was changed by another program while it was open here. That version was kept as %2.").arg(f.fileName(), QFileInfo(copy).fileName()));
    }
    p->mutable_last_modified_date()->set_seconds(QDateTime::currentSecsSinceEpoch());
    if (!Notifications::instance()->saved(path, theme::isTheme(path) ? theme::save(path, *p) : pro::savePresentation(path, *p))) {
        m_unsaved.insert(path);   // the disk may have room again later
        if (!m_retry.isActive()) m_retry.start(10000);
        return false;
    }
    m_unsaved.remove(path);
    m_dirty.remove(path);
    m_time[path] = QFileInfo(path).lastModified();
    return true;
}

void DocStore::reload(const QString &path)
{
    m_docs.remove(path);
    m_dirty.remove(path);
    m_rev[path]++;
    changed(path);
}

QStringList DocStore::reloadChanged()
{
    QStringList out;
    const auto paths = m_docs.keys();
    for (const QString &p : paths)
        if (const QFileInfo f(p); !m_dirty.contains(p) && m_time.contains(p) && f.exists() && f.lastModified() != m_time[p]) { reload(p); out << p; }
    return out;
}

void DocStore::forget(const QString &path)
{
    m_docs.remove(path);
    m_dirty.remove(path);
}

void DocStore::renamed(const QString &from, const QString &to)
{
    if (from != to) {
        if (auto it = m_docs.find(from); it != m_docs.end()) { const auto doc = *it; m_docs.erase(it); m_docs.insert(to, doc); }
        for (QSet<QString> *s : {&m_dirty, &m_heldTouch, &m_heldSave, &m_unsaved}) if (s->remove(from)) s->insert(to);
        m_time[to] = m_time.take(from);
        for (const auto &w : std::as_const(m_pins)) if (const PinRef pin = w.lock(); pin && pin->path == from) pin->path = to;
        emit documentRenamed(from, to);
    }
    m_rev[to] = std::max(m_rev[to], m_rev[from]) + 1;
    changed(to);
}

QString DocStore::name(const QString &path)
{
    auto *p = get(path);
    if (p && !p->name().empty()) return QString::fromStdString(p->name());
    return QFileInfo(path).completeBaseName();
}

const rv::data::PresentationSlide *DocStore::slide(const QString &path, int cue)
{
    const auto *c = this->cue(path, cue);
    return c ? pro::slideOf(*c) : nullptr;
}

static int indexOf(const rv::data::Presentation *p, const Pin &pin)
{
    auto is = [&](int i) { return p && i >= 0 && i < p->cues_size() && p->cues(i).uuid().string() == pin.uuid; };
    if (is(pin.index)) return pin.index;
    for (int i = 0; p && !pin.uuid.empty() && i < p->cues_size(); ++i) if (is(i)) return i;
    return -1;
}

const rv::data::Cue *DocStore::cue(const QString &path, int cue)
{
    if (cue < Pin::First) {
        auto *p = get(path);
        return p && cue >= 0 && cue < p->cues_size() ? &p->cues(cue) : nullptr;
    }
    for (const auto &w : std::as_const(m_pins))
        if (const PinRef pin = w.lock(); pin && pin->id == cue) {
            const auto *p = get(pin->path);
            const int i = indexOf(p, *pin);
            return i < 0 ? &pin->copy : &p->cues(i);
        }
    return nullptr;
}

PinRef DocStore::pin(const QString &path, int cue)
{
    const auto *c = cue < Pin::First ? this->cue(path, cue) : nullptr;
    if (!c) return nullptr;
    m_pins.removeIf([](const std::weak_ptr<Pin> &w) { return w.expired(); });
    PinRef pin;
    for (const auto &w : std::as_const(m_pins))
        if (const PinRef x = w.lock(); x->path == path && indexOf(get(path), *x) == cue) pin = x;
    if (!pin) {
        pin = std::make_shared<Pin>(Pin{m_nextPin++, path, c->uuid().string(), cue, *c});
        m_pins << pin;
    }
    pin->index = cue;
    m_recent.removeAll(pin);
    m_recent << pin;
    if (m_recent.size() > 8) m_recent.removeFirst();
    return pin;
}

void DocStore::followPins(const QString &path)
{
    for (const auto &w : std::as_const(m_pins)) {
        const PinRef pin = w.lock();
        const auto *p = pin && pin->path == path ? get(path) : nullptr;
        if (!p) continue;
        pin->index = indexOf(p, *pin);
        if (pin->index >= 0) pin->copy = p->cues(pin->index);
    }
}

void OnAir::show(const QString &p, int cue, int row, const QString &a)
{
    auto *store = DocStore::instance();
    path = p;
    arrangement = a;
    slide = store->pin(path, cue);
    m_cue = cue;
    const auto *doc = store->get(path);
    m_order = doc ? pro::idsInOrder(*doc, arrangement) : QStringList();
    m_id = slide ? pro::uuid(slide->copy.uuid()) : QString();
    const QVector<int> cues = order();
    row = cues.value(row, -1) == cue ? row : int(cues.indexOf(cue));
    m_place = {row, row >= 0};
}

bool OnAir::follow()
{
    auto *store = DocStore::instance();
    const auto *doc = store->get(path);
    if (!doc) return false;   // the file is gone, or being replaced
    store->followPins(path);
    const QStringList now = pro::idsInOrder(*doc, arrangement);
    const pro::Place place = pro::follow(m_order, m_place, m_id, now);
    const int cue = slide ? slide->index : -1;
    const bool moved = cue != m_cue || place.row != m_place.row || place.there != m_place.there;
    m_order = now;
    m_place = place;
    m_cue = cue;
    return moved;
}

QVector<int> OnAir::order() const
{
    QVector<int> out;
    if (const auto *doc = DocStore::instance()->get(path))
        for (const auto &r : pro::slidesInOrder(*doc, arrangement)) out << r.cueIndex;
    return out;
}

int OnAir::step(int dir) const
{
    const auto *doc = DocStore::instance()->get(path);
    const QVector<int> rows = order();
    if (!doc) return -1;
    for (int i = m_place.there ? m_place.row + dir : dir > 0 ? std::max(0, m_place.row) : m_place.row - 1; i >= 0 && i < rows.size(); i += dir)
        if (const auto &c = doc->cues(rows[i]); c.isenabled() || !c.actions_size()) return i;
    return -1;
}

QImage DocStore::image(const QString &file)
{
    if (QImage *img = m_images.object(file)) return *img;
    if (AppController::isVideoFile(file)) { const QString poster = MediaThumbs::instance()->thumb(file).toLocalFile(); return poster.isEmpty() ? QImage() : image(poster); }
    QImageReader r(file);
    r.setAutoTransform(true);
    QImage img = r.read();
    if (img.isNull()) return img;
    m_images.insert(file, new QImage(img), int(img.sizeInBytes() / 1024) + 1);
    return img;
}

render::Context DocStore::renderContext(const QString &path)
{
    render::Context c;
    if (const auto *p = get(path); p && p->has_music()) { c.key = chords::keyName(p->music(), false); c.userKey = chords::keyName(p->music(), true); }
    c.mediaDirs = m_mediaDirs;
    c.loadImage = [this](const QString &f) { return image(f); };
    c.mediaImage = &SlideMedia::still;
    return c;
}

QStringList DocStore::cueIds(const QString &path)
{
    QStringList l;
    if (const auto *doc = get(path)) for (const auto &c : doc->cues()) l << pro::uuid(c.uuid());
    return l;
}
