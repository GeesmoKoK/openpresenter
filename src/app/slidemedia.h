#pragma once
#include <QHash>
#include <QImage>
#include <QObject>
#include <QStringList>
#include <memory>
#include "graphicsData.pb.h"
#include "slide.pb.h"

// Moving pictures inside slide objects: videos and video inputs used as a fill. They run only while a live
// SlideView (preview, outputs) shows their slide; each file or input is decoded once for all views.
class SlideMedia : public QObject {
    Q_OBJECT
public:
    static SlideMedia *instance();
    // file path of a video fill, "input:<uuid>" of a video input, "" for anything else
    static QString key(const rv::data::Media &m);
    static QStringList keys(const rv::data::Slide &s);
    static QImage still(const rv::data::Media &m);       // thumbnails and editor: a card with the input's name, no camera
    void use(const QObject *view, const rv::data::Slide *slide);   // slide on air in `view`; null = none
    bool uses(const QObject *view, const QString &key) const { return m_users.value(view).contains(key); }
    QImage frame(const rv::data::Media &m) const;        // now on air; transparent until the first picture
signals:
    void frameReady(const QString &key);
private:
    explicit SlideMedia(QObject *parent = nullptr);
    struct Clip;
    void open(const QString &key, const rv::data::Media &m);
    void mix();
    QHash<const QObject *, QStringList> m_users;
    QHash<QString, std::shared_ptr<Clip>> m_clips;
};
