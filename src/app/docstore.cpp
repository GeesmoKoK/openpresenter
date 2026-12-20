#include "docstore.h"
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
    if (!pro::loadPresentation(path, *p)) return nullptr;
    m_docs.insert(path, p);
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
    emit documentChanged(path);
}

bool DocStore::save(const QString &path)
{
    auto *p = get(path);
    if (!p) return false;
    p->mutable_last_modified_date()->set_seconds(QDateTime::currentSecsSinceEpoch());
    if (!pro::savePresentation(path, *p)) return false;
    m_dirty.remove(path);
    return true;
}

void DocStore::reload(const QString &path)
{
    m_docs.remove(path);
    m_dirty.remove(path);
    m_rev[path]++;
    emit documentChanged(path);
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
    QImageReader r(file);
    r.setAutoTransform(true);
    QImage img = r.read();
    if (img.isNull()) return img;
    m_images.insert(file, new QImage(img), int(img.sizeInBytes() / 1024) + 1);
    return img;
}

render::Context DocStore::renderContext()
{
    render::Context c;
    c.mediaDirs = m_mediaDirs;
    c.loadImage = [this](const QString &f) { return image(f); };
    return c;
}
