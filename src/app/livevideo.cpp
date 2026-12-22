#include "livevideo.h"
#include "notifications.h"
#include "actions.h"
#include "appcontroller.h"
#include "docstore.h"
#include "prodoc.h"
#include "screens.h"
#include "transitions.h"
#include <QCamera>
#include <QCameraDevice>
#include <QGuiApplication>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QPainter>
#include <QPermission>
#include <QTimer>
#include <QVideoFrame>

using rv::data::Action;
using rv::data::VideoInput;
using Device = rv::data::Media::VideoDevice;

static const QString kTest = "openpresenter:test";

struct LiveVideo::Source {
    QVideoSink sink;
    QMediaCaptureSession session;
    std::unique_ptr<QCamera> camera;
    QTimer timer;          // test signal
    int frame = 0;
};

LiveVideo *LiveVideo::instance()
{
    static LiveVideo *s = new LiveVideo;
    return s;
}

LiveVideo::~LiveVideo() = default;

LiveVideo::LiveVideo(QObject *parent) : QObject(parent)
{
    connect(Screens::instance(), &Screens::changed, this, &LiveVideo::changed);
    connect(AppController::instance(), &AppController::clearRequested, this, [this](const QString &l) { if (l == "livevideo" || l == "all") clear(); });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { m_sources.clear(); });
    QTimer::singleShot(0, this, [this] {
        connect(Actions::instance(), &Actions::externalAction, this, [this](const QString &t, const QVariantMap &m) {
            if (t == "videoInput") show(resolve(m["inputDevice"].toString(), m["inputName"].toString(), m["inputIndex"].toInt()));
        });
    });
}

static const VideoInput *findInput(const QString &uuid)
{
    for (const auto &v : Screens::instance()->workspace().videoinputs()) if (pro::uuid(v.uuid()) == uuid.toUpper()) return &v;
    return nullptr;
}

static bool supported(const Device &d)
{
    return d.type() == Device::TYPE_GENERIC || d.type() == Device::TYPE_AV || d.type() == Device::TYPE_DIRECTSHOW;
}

QVariantList LiveVideo::inputs() const
{
    QVariantList l;
    for (const auto &v : Screens::instance()->workspace().videoinputs()) {
        const QString id = pro::uuid(v.uuid());
        const auto &d = v.video_input_device();
        l << QVariantMap{{"uuid", id}, {"name", QString::fromStdString(v.user_description().empty() ? d.name() : v.user_description())},
                         {"device", QString::fromStdString(d.unique_id())}, {"deviceName", QString::fromStdString(d.name())}, {"supported", supported(d)},
                         {"running", m_sources.contains(id)}, {"error", m_errors.value(id)}, {"color", pro::color(v.display_color())}};
    }
    return l;
}

QVariantList LiveVideo::devices() const
{
    QVariantList l;
    for (const auto &c : QMediaDevices::videoInputs()) l << QVariantMap{{"id", QString::fromUtf8(c.id())}, {"name", c.description()}, {"enabled", true}};
    l << QVariantMap{{"id", kTest}, {"name", tr("Test Signal (no camera)")}, {"enabled", true}};
    const QString sdk = tr("needs the vendor's proprietary SDK, which is not part of this build");
    l << QVariantMap{{"id", ""}, {"name", "NDI"}, {"enabled", false}, {"reason", sdk}}
      << QVariantMap{{"id", ""}, {"name", tr("SDI (Blackmagic, AJA, Bluefish)")}, {"enabled", false}, {"reason", sdk}}
      << QVariantMap{{"id", ""}, {"name", "Syphon"}, {"enabled", false}, {"reason", tr("exists on macOS only and needs its framework")}}
      << QVariantMap{{"id", ""}, {"name", tr("AirPlay receiver")}, {"enabled", false}, {"reason", tr("no receiver is included")}};
    return l;
}

QString LiveVideo::addInput(const QString &name, const QString &device, const QString &deviceName)
{
    QString id;
    Screens::instance()->editWorkspace([&](rv::data::ProPresenterWorkspace &ws) {
        auto *v = ws.add_videoinputs();
        pro::newUuid(v->mutable_uuid());
        id = pro::uuid(v->uuid());
        v->set_user_description((name.isEmpty() ? deviceName : name).toStdString());
        v->mutable_video_input_device()->set_type(Device::TYPE_GENERIC);
        v->mutable_video_input_device()->set_name(deviceName.toStdString());
        v->mutable_video_input_device()->set_unique_id(device.toStdString());
        pro::setColor(v->mutable_display_color(), QColor("#3D8EF7"));
    });
    return id;
}

void LiveVideo::setInput(const QString &uuid, const QString &key, const QVariant &value)
{
    if (!findInput(uuid)) return;
    if (key == "device") { // the running camera is another one now
        if (m_live == uuid.toUpper()) clear();
        m_previews.removeAll(uuid.toUpper());
        m_sources.remove(uuid.toUpper());
    }
    Screens::instance()->editWorkspace([&](rv::data::ProPresenterWorkspace &ws) {
        for (auto &v : *ws.mutable_videoinputs()) {
            if (pro::uuid(v.uuid()) != uuid.toUpper()) continue;
            if (key == "name") v.set_user_description(value.toString().toStdString());
            else if (key == "device") { v.mutable_video_input_device()->set_unique_id(value.toString().toStdString()); v.mutable_video_input_device()->set_type(Device::TYPE_GENERIC); }
            else if (key == "deviceName") v.mutable_video_input_device()->set_name(value.toString().toStdString());
            else if (key == "color") pro::setColor(v.mutable_display_color(), value.value<QColor>());
        }
    });
    if (key == "device" && m_slideInputs.contains(uuid.toUpper())) start(uuid.toUpper());
}

void LiveVideo::removeInput(const QString &uuid)
{
    const QString id = uuid.toUpper();
    if (m_live == id) clear();
    m_previews.removeAll(id);
    m_sources.remove(id);
    Screens::instance()->editWorkspace([&](rv::data::ProPresenterWorkspace &ws) {
        auto *l = ws.mutable_videoinputs();
        for (int i = l->size() - 1; i >= 0; --i) if (pro::uuid(l->Get(i).uuid()) == id) l->DeleteSubrange(i, 1);
    });
}

bool LiveVideo::start(const QString &id)
{
    if (m_sources.contains(id)) return true;
    const auto *in = findInput(id);
    if (!in) return false;
    m_errors.remove(id);
    auto fail = [&](const QString &why) { m_errors[id] = why; Notifications::instance()->post("video", tr("Video input %1: %2").arg(QString::fromStdString(in->user_description().empty() ? in->video_input_device().name() : in->user_description()), why)); emit changed(); return false; };
    const auto &d = in->video_input_device();
    if (!supported(d)) return fail(tr("This kind of input is not supported here"));
    auto src = std::make_shared<Source>();
    connect(&src->sink, &QVideoSink::videoFrameChanged, this, [this, id](const QVideoFrame &f) {
        for (const auto &s : std::as_const(m_sinks)) if (s.first && s.second == id) s.first->setVideoFrame(f);
    });
    if (const QString uid = QString::fromStdString(d.unique_id()); uid == kTest || uid == "ambon:test") {   // pre-rename id in saved workspaces
        Source *s = src.get();
        connect(&s->timer, &QTimer::timeout, this, [s, name = QString::fromStdString(in->user_description())] {
            static const QColor bars[] = {Qt::white, Qt::yellow, Qt::cyan, Qt::green, Qt::magenta, Qt::red, Qt::blue};
            QImage img(1280, 720, QImage::Format_RGBX8888);
            QPainter p(&img);
            for (int i = 0; i < 7; ++i) p.fillRect(QRect(i * 183, 0, 183, 560), bars[i].darker(130));
            p.fillRect(0, 560, 1280, 160, QColor("#202024"));
            const int n = s->frame++;
            p.fillRect(QRect((n * 8) % 1280, 560, 80, 20), QColor("#F5A623"));
            p.setPen(Qt::white);
            QFont f = p.font(); f.setPixelSize(56); p.setFont(f);
            p.drawText(QRect(0, 590, 1280, 120), Qt::AlignCenter, name + QStringLiteral("   %1:%2").arg(n / 25, 3, 10, QChar('0')).arg(n % 25, 2, 10, QChar('0')));
            p.end();
            s->sink.setVideoFrame(QVideoFrame(img));
        });
        s->timer.start(40);
    } else {
        QCameraDevice dev;
        for (const auto &c : QMediaDevices::videoInputs()) if (c.id() == QByteArray::fromStdString(d.unique_id())) dev = c;
        if (dev.isNull()) // another computer's id: the same model by name
            for (const auto &c : QMediaDevices::videoInputs()) if (c.description().toStdString() == d.name()) dev = c;
        if (dev.isNull()) return fail(tr("Device not connected"));
#if QT_CONFIG(permissions)
        if (const auto st = qApp->checkPermission(QCameraPermission{}); st != Qt::PermissionStatus::Granted) {
            if (st == Qt::PermissionStatus::Denied) return fail(tr("Camera access is denied in the system settings"));
            qApp->requestPermission(QCameraPermission{}, this, [this, id](const QPermission &p) {
                if (p.status() == Qt::PermissionStatus::Granted && wanted(id)) start(id);
            });
            return true; // starts once the user has answered
        }
#endif
        src->camera = std::make_unique<QCamera>(dev);
        connect(src->camera.get(), &QCamera::errorOccurred, this, [this, id](QCamera::Error, const QString &text) { m_errors[id] = text; Notifications::instance()->post("video", tr("Video input error: %1").arg(text)); emit changed(); });
        src->session.setCamera(src->camera.get());
        src->session.setVideoSink(&src->sink);
        src->camera->start();
    }
    m_sources.insert(id, src);
    emit changed();
    return true;
}

void LiveVideo::stopUnused()
{
    bool any = false;
    for (const QString &id : m_sources.keys())
        if (!wanted(id)) { m_sources.remove(id); any = true; }
    if (any) emit changed();
}

void LiveVideo::show(const QString &uuid)
{
    const QString id = uuid.toUpper();
    if (id == m_live || !start(id)) return;
    m_outgoing = m_live;
    m_live = id;
    emit liveChanged();
    // the previous camera runs until the transition is over
    QTimer::singleShot(int(Transitions::instance()->media().value("duration").toDouble() * 1000) + 100, this, [this] { m_outgoing.clear(); stopUnused(); });
}

void LiveVideo::clear()
{
    if (m_live.isEmpty()) return;
    m_outgoing = m_live;
    m_live.clear();
    emit liveChanged();
    QTimer::singleShot(int(Transitions::instance()->media().value("duration").toDouble() * 1000) + 100, this, [this] { m_outgoing.clear(); stopUnused(); });
}

void LiveVideo::preview(const QString &uuid, bool on)
{
    m_previews.removeAll(uuid.toUpper());
    if (on && start(uuid.toUpper())) m_previews << uuid.toUpper();
    stopUnused();
}

void LiveVideo::setSlideInputs(const QStringList &uuids)
{
    m_slideInputs = uuids;
    for (const QString &id : uuids) start(id);
    stopUnused();
}

void LiveVideo::attach(QVideoSink *sink, const QString &uuid)
{
    m_sinks.removeIf([&](const auto &s) { return !s.first || s.first == sink; });
    if (!sink) return;
    if (uuid.isEmpty()) { sink->setVideoFrame({}); return; }
    m_sinks.append({sink, uuid.toUpper()});
    if (const auto s = m_sources.value(uuid.toUpper()); s && s->sink.videoFrame().isValid()) sink->setVideoFrame(s->sink.videoFrame());
}

QString LiveVideo::resolve(const QString &device, const QString &name, int index) const
{
    const QVariantList l = inputs();
    for (const auto &v : l) if (!device.isEmpty() && v.toMap()["device"] == device) return v.toMap()["uuid"].toString();
    for (const auto &v : l) if (!name.isEmpty() && (v.toMap()["name"] == name || v.toMap()["deviceName"] == name)) return v.toMap()["uuid"].toString();
    return index >= 0 && index < l.size() ? l[index].toMap()["uuid"].toString() : QString();
}

void LiveVideo::addToSlide(const QString &path, int cue, const QString &uuid)
{
    auto *doc = DocStore::instance()->get(path);
    const auto *in = findInput(uuid);
    if (!doc || !in || cue < 0 || cue >= doc->cues_size()) return;
    auto *acts = doc->mutable_cues(cue)->mutable_actions();
    for (int i = acts->size() - 1; i >= 0; --i) if (acts->Get(i).has_media() && acts->Get(i).media().has_live_video()) acts->DeleteSubrange(i, 1);
    auto *a = acts->Add();
    pro::newUuid(a->mutable_uuid());
    a->set_isenabled(true);
    a->set_type(Action::ACTION_TYPE_MEDIA);
    a->set_name(in->user_description());
    auto *m = a->mutable_media();
    m->mutable_live_video();
    m->set_layer_type(Action::LAYER_TYPE_INPUT);
    pro::newUuid(m->mutable_element()->mutable_uuid());
    auto *lv = m->mutable_element()->mutable_live_video()->mutable_live_video();
    *lv->mutable_video_device() = in->video_input_device();
    const auto &all = Screens::instance()->workspace().videoinputs();
    for (int i = 0; i < all.size(); ++i) if (pro::uuid(all[i].uuid()) == uuid.toUpper()) lv->set_live_video_index(i);
    DocStore::instance()->touch(path);
    DocStore::instance()->save(path);
}
