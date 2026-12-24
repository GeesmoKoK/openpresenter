#pragma once
#include <QColor>
#include <QList>
#include <QQuickPaintedItem>

// Waveform of an audio file, read in a thread of its own. Paints nothing until it is ready, or if the file cannot be read.
class WaveformView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString file READ file WRITE setFile NOTIFY fileChanged)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY colorChanged)
    Q_PROPERTY(QList<float> peaks READ peaks NOTIFY peaksChanged)   // 0..1, evenly spread over the file
public:
    explicit WaveformView(QQuickItem *parent = nullptr);
    ~WaveformView() override;
    QString file() const { return m_file; }
    void setFile(const QString &file);
    QList<float> peaks() const { return m_peaks; }
    void paint(QPainter *p) override;
signals:
    void fileChanged();
    void colorChanged();
    void peaksChanged();
private:
    void read();
    void stop();
    void show(const QList<float> &peaks);
    QString m_file;
    QColor m_color;
    QList<float> m_peaks;
    int m_job = 0;   // what an earlier reading brings is dropped
};
