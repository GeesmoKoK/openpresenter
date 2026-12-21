#include "capture.h"
#include "actions.h"
#include "prodoc.h"
#include "screens.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMediaFormat>
#include <QQuickItemGrabResult>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QVideoFrame>

using Stream = rv::data::Recording::Stream;

static constexpr int kMaxSide = 7680;

Capture *Capture::instance()
{
    static Capture *s = new Capture;
    return s;
}

Capture::Capture(QObject *parent) : QObject(parent)
{
    m_session.setRecorder(&m_recorder);
    m_tick.setTimerType(Qt::PreciseTimer);
    connect(&m_tick, &QTimer::timeout, this, &Capture::tick);
    connect(&m_recorder, &QMediaRecorder::errorOccurred, this, [this](QMediaRecorder::Error e, const QString &text) { if (e != QMediaRecorder::NoError) fail(text); });
    connect(Screens::instance(), &Screens::changed, this, &Capture::changed);
    connect(Actions::instance(), &Actions::externalAction, this, [this](const QString &t, const QVariantMap &m) {
        if (t == "capture") m["start"].toBool() ? void(start()) : stop();
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { // the file is only playable once it is finished
        if (!m_active) return;
        stop();
        QElapsedTimer t;    // a nested QEventLoop returns at once after quit()
        t.start();
        while (m_recorder.recorderState() != QMediaRecorder::StoppedState && t.elapsed() < 5000) { QCoreApplication::processEvents(); QThread::msleep(5); }
    });
}

// ---------------------------------------------------------------- settings

const Stream &Capture::stream() const
{
    static const Stream none;
    const auto &d = Screens::instance()->workspace().record_settings();
    return d.active_preset().streams_size() ? d.active_preset().streams(0) : d.streams_size() ? d.streams(0) : none;
}

void Capture::edit(const std::function<void(Stream &)> &f)
{
    Screens::instance()->editWorkspace([&](rv::data::ProPresenterWorkspace &ws) {
        auto *p = ws.mutable_record_settings()->mutable_active_preset();
        if (!p->has_id()) pro::newUuid(p->mutable_id());
        if (!p->streams_size()) { auto *s = p->add_streams(); *s = stream(); if (!s->has_id()) pro::newUuid(s->mutable_id()); }
        f(*p->mutable_streams(0));
    });
}

static Stream::DiskDestination *disk(Stream &s)
{
    for (auto &d : *s.mutable_destinations()) if (d.has_disk()) return d.mutable_disk();
    return s.add_destinations()->mutable_disk();
}

double Capture::fps(int r)
{
    static const double v[] = {30, 24, 25, 30000 / 1001.0, 30, 50, 60000 / 1001.0, 60};
    return r >= 0 && r < 8 ? v[r] : 30;
}

QVariantMap Capture::settings() const
{
    const Stream &s = stream();
    Stream::DiskDestination d;
    for (const auto &x : s.destinations()) if (x.has_disk()) { d = x.disk(); break; }
    QString folder = d.has_location() ? pro::resolveUrl(d.location()) : QString();
    if (!QFileInfo(folder).isDir()) folder = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    auto *scr = Screens::instance();
    QString screen = pro::uuid(s.output_screen().screen_id());
    if (scr->screen(screen).isEmpty()) screen = scr->firstScreen("audience");
    const auto &e = s.encoder();
    auto side = [](uint32_t v, int def) { return v >= 16 && v <= kMaxSide ? int(v) & ~1 : def; }; // encoders want even sizes
    return {{"screen", screen}, {"folder", folder}, {"container", d.container() == Stream::CONTAINER_MOV ? 1 : 2}, {"codec", int(e.codec())},
            {"width", side(e.video_width(), 1920)}, {"height", side(e.video_height(), 1080)},
            {"fps", e.framerate() > 0 && e.framerate() < 8 ? int(e.framerate()) : int(Stream::FRAME_RATE_30)},
            {"bitrate", e.video_bitrate() > 0 ? int(std::min(e.video_bitrate(), 200000u)) : 10000}};
}

void Capture::set(const QString &key, const QVariant &v)
{
    if (m_active) return;
    edit([&](Stream &s) {
        auto *e = s.mutable_encoder();
        if (key == "screen") { s.mutable_output_screen()->mutable_screen_id()->set_string(v.toString().toStdString()); s.mutable_output_screen()->set_screen_name(Screens::instance()->screen(v.toString())["name"].toString().toStdString()); }
        else if (key == "folder") { const QUrl u(v.toString()); pro::setFileUrl(disk(s)->mutable_location(), u.isLocalFile() ? u.toLocalFile() : v.toString()); }
        else if (key == "container") disk(s)->set_container(v.toInt() == 1 ? Stream::CONTAINER_MOV : Stream::CONTAINER_MP4);
        else if (key == "codec" && Stream::Codec_IsValid(v.toInt())) e->set_codec(Stream::Codec(v.toInt()));
        else if (key == "width") e->set_video_width(std::clamp(v.toInt(), 16, kMaxSide));
        else if (key == "height") e->set_video_height(std::clamp(v.toInt(), 16, kMaxSide));
        else if (key == "fps" && Stream::FrameRate_IsValid(v.toInt())) e->set_framerate(Stream::FrameRate(v.toInt()));
        else if (key == "bitrate") e->set_video_bitrate(std::clamp(v.toInt(), 100, 200000));
    });
}

QVariantList Capture::presets() const
{
    QVariantList l;
    for (const auto &p : Screens::instance()->workspace().record_settings().presets()) l << QVariantMap{{"uuid", pro::uuid(p.id())}, {"name", QString::fromStdString(p.name())}};
    return l;
}

void Capture::savePreset(const QString &name)
{
    if (name.trimmed().isEmpty()) return;
    edit([](Stream &) {});
    Screens::instance()->editWorkspace([&](rv::data::ProPresenterWorkspace &ws) {
        auto *d = ws.mutable_record_settings();
        d->mutable_active_preset()->set_name(name.trimmed().toStdString());
        rv::data::Recording::Preset *to = nullptr;
        for (auto &p : *d->mutable_presets()) if (p.name() == d->active_preset().name()) to = &p; // same name: replaced
        const auto id = to ? to->id() : rv::data::UUID();
        if (!to) to = d->add_presets();
        *to = d->active_preset();
        if (id.string().empty()) pro::newUuid(to->mutable_id()); else *to->mutable_id() = id;
    });
}

void Capture::loadPreset(const QString &uuid)
{
    if (m_active) return;
    Screens::instance()->editWorkspace([&](rv::data::ProPresenterWorkspace &ws) {
        for (const auto &p : ws.record_settings().presets()) if (pro::uuid(p.id()) == uuid.toUpper()) { const auto copy = p; *ws.mutable_record_settings()->mutable_active_preset() = copy; break; }
    });
}

void Capture::deletePreset(const QString &uuid)
{
    Screens::instance()->editWorkspace([&](rv::data::ProPresenterWorkspace &ws) {
        auto *l = ws.mutable_record_settings()->mutable_presets();
        for (int i = l->size() - 1; i >= 0; --i) if (pro::uuid(l->Get(i).id()) == uuid.toUpper()) l->DeleteSubrange(i, 1);
    });
}

QVariantList Capture::codecs() const
{
    static const auto can = QMediaFormat(QMediaFormat::MPEG4).supportedVideoCodecs(QMediaFormat::Encode); // asks the encoders: once
    const QString none = tr("no encoder for it on this computer"), out = tr("the media backend does not write this format");
    auto e = [](int id, const QString &name, bool ok, const QString &why) { return QVariantMap{{"id", id}, {"name", name}, {"enabled", ok}, {"reason", ok ? QString() : why}}; };
    const bool h264 = can.contains(QMediaFormat::VideoCodec::H264), h265 = can.contains(QMediaFormat::VideoCodec::H265);
    return {e(Stream::CODEC_AUTOMATIC, tr("Automatic"), true, {}), e(Stream::CODEC_H264, "H.264", h264, none), e(Stream::CODEC_H265, "H.265", h265, none),
            e(Stream::CODEC_PRORES_422, "ProRes", false, out), e(Stream::CODEC_HAP, "HAP", false, out), e(Stream::CODEC_NOTCH, "Notch", false, out)};
}

// ---------------------------------------------------------------- recording

QString Capture::elapsedText() const { return QTime(0, 0).addSecs(elapsed() % 86400).toString("HH:mm:ss"); }

void Capture::setStatus(const QString &s)
{
    if (m_status == s) return;
    m_status = s;
    emit stateChanged();
}

bool Capture::start()
{
    if (m_active) return true;
    if (m_recorder.recorderState() != QMediaRecorder::StoppedState) { fail(tr("The previous capture is still being written")); return false; }
    const QVariantMap s = settings();
    const QFileInfo dir(s["folder"].toString());
    if (!dir.isDir() || !dir.isWritable()) { fail(tr("Cannot write to %1").arg(dir.filePath())); return false; }
    const int codec = s["codec"].toInt();
    const auto id = codec == Stream::CODEC_H265 || codec == Stream::CODEC_H265_SOFTWARE ? QMediaFormat::VideoCodec::H265
                  : codec == Stream::CODEC_H264 || codec == Stream::CODEC_H264_SOFTWARE ? QMediaFormat::VideoCodec::H264 : QMediaFormat::VideoCodec::Unspecified;
    if (codec != Stream::CODEC_AUTOMATIC && id == QMediaFormat::VideoCodec::Unspecified) { fail(tr("This codec is not available here")); return false; }
    QMediaFormat f(s["container"].toInt() == 1 ? QMediaFormat::QuickTime : QMediaFormat::MPEG4);
    f.setVideoCodec(id != QMediaFormat::VideoCodec::Unspecified || !f.supportedVideoCodecs(QMediaFormat::Encode).contains(QMediaFormat::VideoCodec::H264) ? id : QMediaFormat::VideoCodec::H264);
    f.resolveForEncoding(QMediaFormat::RequiresVideo);

    m_size = QSize(s["width"].toInt(), s["height"].toInt());
    m_fps = fps(s["fps"].toInt());
    m_input = std::make_unique<QVideoFrameInput>();
    m_session.setVideoFrameInput(m_input.get());
    m_recorder.setMediaFormat(f);
    m_recorder.setVideoResolution(m_size);
    m_recorder.setVideoFrameRate(m_fps);
    m_recorder.setEncodingMode(QMediaRecorder::AverageBitRateEncoding);
    m_recorder.setVideoBitRate(s["bitrate"].toInt() * 1000);
    QString name = Screens::instance()->screen(s["screen"].toString())["name"].toString();
    name.replace(QRegularExpression(R"([^\w\- ])", QRegularExpression::UseUnicodePropertiesOption), "_");
    const QString base = QDir(dir.filePath()).filePath(name.left(80) + QDateTime::currentDateTime().toString(" yyyy-MM-dd HH-mm-ss")), ext = s["container"].toInt() == 1 ? ".mov" : ".mp4";
    m_file = base + ext;
    for (int i = 2; QFile::exists(m_file); ++i) m_file = base + QString(" (%1)").arg(i) + ext;
    m_recorder.setOutputLocation(QUrl::fromLocalFile(m_file));
    m_error.clear();
    m_lastSlot = -1;
    m_waiting = m_dropped = 0;
    m_active = true;
    m_status = "ok";
    m_clock.start();
    m_recorder.record();
    if (!m_active) return false; // failed at once
    m_tick.start(std::max(1, int(1000 / m_fps / 2)));  // twice as often as frames are due: slots are picked by the clock
    emit stateChanged();
    return true;
}

void Capture::stop()
{
    if (!m_active) return;
    m_tick.stop();
    m_active = false;
    m_recorder.stop();
    m_status = "off";
    emit stateChanged();
    emit elapsedChanged();
}

void Capture::fail(const QString &why)
{
    m_error = why;
    m_tick.stop();
    if (std::exchange(m_active, false)) m_recorder.stop();
    m_status = "error";
    emit stateChanged();
}

void Capture::tick()
{
    if (elapsed() != m_lastSecond) {
        m_lastSecond = elapsed();
        setStatus(m_dropped > m_fps / 10 ? "dropping" : "ok"); // more than a tenth of the last second
        m_dropped = 0;
        emit elapsedChanged();
    }
    const qint64 slot = qint64(m_clock.elapsed() * m_fps / 1000);
    if (slot <= m_lastSlot || !m_source) return;
    if (m_waiting >= 2) return;  // rendering is behind; counted when the next frame gets through
    if (m_lastSlot >= 0) m_dropped += int(slot - m_lastSlot - 1);
    m_lastSlot = slot;
    const auto grab = m_source->grabToImage(m_size);
    if (!grab) { ++m_dropped; return; } // window not shown
    ++m_waiting;
    connect(grab.data(), &QQuickItemGrabResult::ready, this, [this, grab, slot] { --m_waiting; if (m_active) send(grab->image(), slot); }, Qt::SingleShotConnection);
}

void Capture::send(const QImage &img, qint64 slot)
{
    if (img.isNull()) { ++m_dropped; return; }
    QVideoFrame f(img.convertToFormat(QImage::Format_RGBX8888));
    f.setStartTime(qint64(slot * 1e6 / m_fps));
    f.setEndTime(qint64((slot + 1) * 1e6 / m_fps));
    if (!m_input->sendVideoFrame(f)) ++m_dropped; // the encoder's queue is full
}
