#include "waveform.h"
#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QCache>
#include <QDateTime>
#include <QEventLoop>
#include <QFileInfo>
#include <QPainter>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <memory>

namespace {
// The length is not known beforehand: when the list is full, its peaks are joined two by two.
struct Peaks {
    static constexpr int Max = 2000;
    QList<float> list;
    qint64 step = 1, filled = 0;   // frames per peak, frames in the last one
    void add(float v)
    {
        if (filled) list.last() = std::max(list.last(), v);
        else {
            if (list.size() == Max) {
                for (int i = 0; i < Max / 2; ++i) list[i] = std::max(list[2 * i], list[2 * i + 1]);
                list.resize(Max / 2);
                step *= 2;
            }
            list << v;
        }
        if (++filled == step) filled = 0;
    }
};

// Runs in the reading thread, whose quit() ends it. Empty if the file cannot be read to its end.
QList<float> decode(const QString &file)
{
    Peaks peaks;
    bool ok = false;
    QEventLoop loop;
    QAudioDecoder d;
    QObject::connect(&d, &QAudioDecoder::bufferReady, &d, [&] {
        const QAudioBuffer b = d.read();
        const QAudioFormat f = b.format();
        const char *s = b.constData<char>();
        for (qsizetype i = 0; i < b.frameCount(); ++i) {
            float v = 0;
            for (int c = 0; c < f.channelCount(); ++c, s += f.bytesPerSample()) v = std::max(v, std::abs(f.normalizedSampleValue(s)));
            peaks.add(std::min(v, 1.f));
        }
    });
    QObject::connect(&d, &QAudioDecoder::finished, &loop, [&] { ok = true; loop.quit(); });
    QObject::connect(&d, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), &loop, [&] { ok = false; loop.exit(1); });
    d.setSource(QUrl::fromLocalFile(file));
    QTimer::singleShot(0, &d, [&] { d.start(); });   // an error inside start() finds the loop running
    if (loop.exec() != 0) ok = false;
    return ok ? peaks.list : QList<float>();
}

QString version(const QString &file)
{
    const QFileInfo i(file);
    return i.isFile() ? file + '|' + QString::number(i.size()) + '|' + QString::number(i.lastModified().toMSecsSinceEpoch()) : QString();
}

QCache<QString, QList<float>> &known() { static QCache<QString, QList<float>> c(8); return c; }
}

WaveformView::WaveformView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    connect(this, &WaveformView::colorChanged, this, [this] { update(); });
}

WaveformView::~WaveformView()
{
    stop();
    for (QThread *t : findChildren<QThread *>()) t->wait();
}

void WaveformView::stop()
{
    ++m_job;
    for (QThread *t : findChildren<QThread *>()) t->quit();
}

void WaveformView::setFile(const QString &file)
{
    if (file == m_file) return;
    m_file = file;
    emit fileChanged();
    show({});
    read();
}

void WaveformView::show(const QList<float> &peaks)
{
    if (peaks == m_peaks) return;
    m_peaks = peaks;
    emit peaksChanged();
    update();
}

void WaveformView::read()
{
    stop();
    const QString key = version(m_file);
    if (key.isEmpty()) return;
    if (const auto *p = known().object(key)) { show(*p); return; }
    auto result = std::make_shared<QList<float>>();
    QThread *t = QThread::create([file = m_file, result] { *result = decode(file); });
    t->setParent(this);
    connect(t, &QThread::finished, this, [this, t, result, key, job = m_job] {
        t->deleteLater();
        if (job != m_job) return;
        if (version(m_file) != key) QTimer::singleShot(1000, this, [this, job] { if (job == m_job) read(); });   // written meanwhile
        else if (!result->isEmpty()) { known().insert(key, new QList<float>(*result)); show(*result); }
    });
    t->start(QThread::LowPriority);
}

void WaveformView::paint(QPainter *p)
{
    const qsizetype n = m_peaks.size();
    const int w = qCeil(width());
    for (int x = 0; n && x < w; ++x) {
        const qsizetype from = x * n / w, to = std::max(from + 1, (x + 1) * n / w);
        const qreal h = std::max(1., *std::max_element(m_peaks.begin() + from, m_peaks.begin() + to) * height());
        p->fillRect(QRectF(x, (height() - h) / 2, 1, h), m_color);
    }
}
