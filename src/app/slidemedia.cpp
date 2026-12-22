#include "slidemedia.h"
#include "appcontroller.h"
#include "docstore.h"
#include "livevideo.h"
#include "mediaengine.h"
#include "prodoc.h"
#include <QAudioOutput>
#include <QCoreApplication>
#include <QMediaPlayer>
#include <QPainter>
#include <QTimer>
#include <QVideoFrame>
#include <QVideoSink>

using rv::data::Media;
using Transport = Media::TransportProperties;

struct SlideMedia::Clip {
    QMediaPlayer player;
    QAudioOutput out;
    QVideoSink sink;
    QImage image;
    double volume = 1, in = 0, outPoint = 0;
    int plays = 1;          // still to go; -1 = forever
};

SlideMedia *SlideMedia::instance()
{
    static SlideMedia *s = new SlideMedia;
    return s;
}

SlideMedia::SlideMedia(QObject *parent) : QObject(parent)
{
    connect(MediaEngine::instance(), &MediaEngine::stateChanged, this, &SlideMedia::mix);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { m_clips.clear(); });
}

QString SlideMedia::key(const Media &m)
{
    if (m.has_live_video()) {
        const auto &l = m.live_video().live_video();
        const QString id = LiveVideo::instance()->resolve(QString::fromStdString(l.video_device().unique_id()), QString::fromStdString(l.video_device().name()), l.live_video_index());
        return id.isEmpty() ? id : "input:" + id;
    }
    const QString f = pro::resolveUrl(m.url(), DocStore::instance()->mediaDirs());
    return AppController::isVideoFile(f) ? f : QString();
}

QStringList SlideMedia::keys(const rv::data::Slide &s)
{
    QStringList l;
    for (const auto &e : s.elements())
        if (const auto &f = e.element().fill(); f.enable() && f.has_media())
            if (const QString k = key(f.media()); !k.isEmpty() && !l.contains(k)) l << k;
    return l;
}

QImage SlideMedia::still(const Media &m)
{
    if (!m.has_live_video()) return {};
    QString name = tr("No video input");
    const QString k = key(m);
    for (const auto &v : LiveVideo::instance()->inputs()) if ("input:" + v.toMap()["uuid"].toString() == k) name = v.toMap()["name"].toString();
    QImage img(640, 360, QImage::Format_RGB32);
    img.fill(QColor("#26262B"));
    QPainter p(&img);
    p.setPen(QColor("#A0A0A8"));
    QFont f = p.font();
    f.setPixelSize(48);
    p.setFont(f);
    p.drawText(img.rect().adjusted(20, 20, -20, -20), Qt::AlignCenter | Qt::TextWordWrap, name);
    return img;
}

QImage SlideMedia::frame(const Media &m) const
{
    const QString k = key(m);
    if (k.isEmpty() && !m.has_live_video()) return {};   // a picture: loaded by the renderer
    if (const auto c = m_clips.value(k); c && !c->image.isNull()) return c->image;
    static const QImage none = [] { QImage i(1, 1, QImage::Format_ARGB32_Premultiplied); i.fill(Qt::transparent); return i; }();
    return none;
}

void SlideMedia::use(const QObject *view, const rv::data::Slide *slide)
{
    const QStringList now = slide ? keys(*slide) : QStringList();
    if (now == m_users.value(view)) return;
    if (now.isEmpty()) m_users.remove(view); else m_users[view] = now;
    // ponytail: the same file on two slides in a row goes on playing instead of starting again
    if (slide)
        for (const auto &e : slide->elements())
            if (const auto &f = e.element().fill(); f.enable() && f.has_media())
                if (const QString k = key(f.media()); !k.isEmpty() && !m_clips.contains(k)) open(k, f.media());
    QStringList used, inputs;
    for (const auto &l : std::as_const(m_users)) used += l;
    m_clips.removeIf([&](const auto &it) { return !used.contains(it.key()); });
    for (const QString &k : m_clips.keys()) if (k.startsWith("input:")) inputs << k.mid(6);
    LiveVideo::instance()->setSlideInputs(inputs);
}

void SlideMedia::open(const QString &k, const Media &m)
{
    auto clip = std::make_shared<Clip>();
    Clip *c = clip.get();
    m_clips.insert(k, clip);
    // context = the sink: frames still queued when a clip is dropped die with it (they used to touch a freed Clip)
    connect(&c->sink, &QVideoSink::videoFrameChanged, &c->sink, [this, c, k](const QVideoFrame &f) {
        if (!f.isValid()) return;   // the last picture stays when the video ends
        c->image = f.toImage();
        emit frameReady(k);
    });
    if (k.startsWith("input:")) { LiveVideo::instance()->attach(&c->sink, k.mid(6)); return; }
    const auto &t = m.video().transport();
    c->in = std::max(0.0, t.in_point());
    c->outPoint = std::max(0.0, t.out_point());
    // ponytail: "loop for a time" loops for good; fades, soft loop and end behaviours are for the Media layer
    c->plays = t.playback_behavior() == Transport::PLAYBACK_BEHAVIOR_STOP ? 1 : t.playback_behavior() == Transport::PLAYBACK_BEHAVIOR_LOOP_FOR_COUNT ? int(std::clamp(t.times_to_loop(), 1u, 100000u)) : -1;
    c->volume = m.video().has_audio() ? std::clamp(m.video().audio().volume(), 0.0, 1.0) : 1;
    c->player.setVideoSink(&c->sink);
    c->player.setAudioOutput(&c->out);
    mix();
    c->player.setPlaybackRate(std::clamp(t.play_rate() > 0 ? t.play_rate() : 1.0, 0.1, 8.0));
    auto again = [c] {
        if (c->plays > 0) --c->plays;
        if (c->plays == 0) { c->player.pause(); return; }
        c->player.setPosition(qint64(c->in * 1000));
        c->player.play();
    };
    connect(&c->player, &QMediaPlayer::mediaStatusChanged, this, [c, again](QMediaPlayer::MediaStatus s) {
        if (s == QMediaPlayer::LoadedMedia) { if (c->in > 0) c->player.setPosition(qint64(c->in * 1000)); c->player.play(); }
        else if (s == QMediaPlayer::EndOfMedia && c->plays) QTimer::singleShot(0, &c->player, again);   // not from inside the player's own signal
    });
    connect(&c->player, &QMediaPlayer::positionChanged, this, [c, again](qint64 ms) { if (c->outPoint > c->in && ms >= c->outPoint * 1000 && c->player.isPlaying()) again(); });
    c->player.setSource(QUrl::fromLocalFile(k));
}

void SlideMedia::mix()
{
    const auto *me = MediaEngine::instance();
    for (const auto &c : std::as_const(m_clips)) {
        if (c->out.device() != me->audioDevice()) c->out.setDevice(me->audioDevice());
        c->out.setVolume(float(me->volume() * c->volume));
    }
}
