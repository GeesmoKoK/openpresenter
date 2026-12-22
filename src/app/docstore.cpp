#include "docstore.h"
#include "chords.h"
#include "appcontroller.h"
#include "mediathumbs.h"
#include "slidemedia.h"
#include "themedoc.h"
#include <QFileInfo>
#include <QImageReader>

DocStore *DocStore::instance()
{
    static DocStore *s = new DocStore;
    return s;
}

rv::data::Presentation *DocStore::get(const QString &path)
{
    if (path.isEmpty()) return nullptr;
    if (auto it = m_docs.find(path); it != m_docs.end()) return it->get();
    auto p = std::make_shared<rv::data::Presentation>();
    if (!(theme::isTheme(path) ? theme::load(path, *p) : pro::loadPresentation(path, *p))) return nullptr;
    m_docs.insert(path, p);
    m_time[path] = QFileInfo(path).lastModified();
    return p.get();
}

void DocStore::adopt(const QString &path, const rv::data::Presentation &p)
{
    m_docs.insert(path, std::make_shared<rv::data::Presentation>(p));
    m_dirty.insert(path);
    m_rev[path]++;
    emit documentChanged(path);
}

void DocStore::touch(const QString &path)
{
    m_dirty.insert(path);
    m_rev[path]++;
    if (m_held) m_heldTouch.insert(path);
    else emit documentChanged(path);
}

void DocStore::release()
{
    m_held = false;
    const auto touched = std::exchange(m_heldTouch, {}), saved = std::exchange(m_heldSave, {});
    for (const QString &p : touched) emit documentChanged(p);
    for (const QString &p : saved) save(p);
}

bool DocStore::save(const QString &path)
{
    if (m_held) { m_heldSave.insert(path); return true; }
    auto *p = get(path);
    if (!p) return false;
    p->mutable_last_modified_date()->set_seconds(QDateTime::currentSecsSinceEpoch());
    if (!(theme::isTheme(path) ? theme::save(path, *p) : pro::savePresentation(path, *p))) return false;
    m_dirty.remove(path);
    m_time[path] = QFileInfo(path).lastModified();
    return true;
}

void DocStore::reload(const QString &path)
{
    m_docs.remove(path);
    m_dirty.remove(path);
    m_rev[path]++;
    emit documentChanged(path);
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

QString DocStore::name(const QString &path)
{
    auto *p = get(path);
    if (p && !p->name().empty()) return QString::fromStdString(p->name());
    return QFileInfo(path).completeBaseName();
}

const rv::data::PresentationSlide *DocStore::slide(const QString &path, int cue)
{
    auto *p = get(path);
    if (!p || cue < 0 || cue >= p->cues_size()) return nullptr;
    return pro::slideOf(p->cues(cue));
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
