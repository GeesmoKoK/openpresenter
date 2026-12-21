#pragma once
#include <QAudioBufferInput>
#include <QAudioBufferOutput>
#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QMediaCaptureSession>
#include <QMediaRecorder>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTimer>
#include <QVariantList>
#include <QVideoFrameInput>
#include <functional>
#include <memory>
#include <vector>
#include "recording.pb.h"

// Capture (SPEC §4.20): records one of the app's own screens to a file. Settings and presets are the workspace's
// rv.data.Recording.SettingsDocument. The picture comes from CaptureSource.qml, an extra copy of the screen drawn only
// while capturing; it never records the desktop, a camera or a microphone.
// Sound: what the Media and Audio layers play, at the level it is heard (48 kHz stereo).
// ponytail: videos inside slide objects are recorded without their sound.
class Capture : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY changed)   // {screen, folder, container (1 mov 2 mp4), codec (Stream.Codec), width, height, fps (Stream.FrameRate), bitrate (kbit/s)}
    Q_PROPERTY(QVariantList presets READ presets NOTIFY changed)    // [{uuid, name}]
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)      // off | ok | dropping | error
    Q_PROPERTY(QColor statusColor READ statusColor NOTIFY stateChanged)   // green ok, yellow dropping, red error, grey off
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QString file READ file NOTIFY stateChanged)          // being written, or the last one
    Q_PROPERTY(int elapsed READ elapsed NOTIFY elapsedChanged)      // seconds
public:
    static Capture *instance();
    static Capture *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QVariantMap settings() const;
    QVariantList presets() const;
    bool active() const { return m_active; }
    QString status() const { return m_status; }
    QColor statusColor() const { return m_status == "ok" ? QColor("#34C759") : m_status == "dropping" ? QColor("#FFCC00") : m_status == "error" ? QColor("#FF3B30") : QColor("#8E8E93"); }
    QString error() const { return m_error; }
    QString file() const { return m_file; }
    int elapsed() const { return m_active ? int(m_clock.elapsed() / 1000) : 0; }
    QString elapsedText() const;                                       // HH:MM:SS

    Q_INVOKABLE QVariantList codecs() const;                           // [{id, name, enabled, reason}] on this computer
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void savePreset(const QString &name);
    Q_INVOKABLE void loadPreset(const QString &uuid);
    Q_INVOKABLE void deletePreset(const QString &uuid);

    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setSource(QQuickItem *item) { m_source = item; }

    // Takes up to `samples` interleaved values from each queue, scales them by its gain and adds them up, clipped. For the tests too.
    static QList<float> mixDown(QList<QList<float>> &queues, const QList<float> &gains, qsizetype samples);
    static double fps(int frameRate);                                  // Stream.FrameRate -> frames per second

signals:
    void changed();
    void stateChanged();
    void elapsedChanged();

private:
    explicit Capture(QObject *parent = nullptr);
    const rv::data::Recording::Stream &stream() const;
    void edit(const std::function<void(rv::data::Recording::Stream &)> &f);
    void tick();
    void send(const QImage &img, qint64 slot);
    void fail(const QString &why);
    void listen(bool on);
    void sendSound();
    void setStatus(const QString &s);

    QMediaCaptureSession m_session;
    std::unique_ptr<QVideoFrameInput> m_input;
    std::unique_ptr<QAudioBufferInput> m_soundInput;
    std::vector<std::unique_ptr<QAudioBufferOutput>> m_taps;
    QList<QList<float>> m_queues;      // decoded sound waiting to be mixed, one per player
    QByteArray m_chunk;                // mixed, not accepted by the encoder yet
    qint64 m_soundFrames = 0;
    QMediaRecorder m_recorder;
    QPointer<QQuickItem> m_source;
    QTimer m_tick;
    QElapsedTimer m_clock;
    QSize m_size;
    double m_fps = 30;
    qint64 m_lastSlot = -1;
    int m_waiting = 0, m_dropped = 0, m_lastSecond = -1;
    bool m_active = false;
    QString m_status = "off", m_error, m_file;
};
