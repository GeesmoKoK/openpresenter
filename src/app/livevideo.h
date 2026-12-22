#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QVariantList>
#include <QVideoSink>
#include <memory>

// Video inputs (SPEC §4.15) and the Video Input layer. Inputs are rv.data.VideoInput entries of the workspace.
// A camera only runs while the operator put it on air or previews it; nothing starts by itself. Devices are listed
// on request (devices()), not at launch. "openpresenter:test" is a built-in moving test signal: no hardware involved.
class LiveVideo : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList inputs READ inputs NOTIFY changed)     // [{uuid, name, device, deviceName, supported, running, error, color}]
    Q_PROPERTY(QString live READ live NOTIFY liveChanged)          // uuid of the input on the Video Input layer
public:
    static LiveVideo *instance();
    static LiveVideo *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QVariantList inputs() const;
    QString live() const { return m_live; }

    // [{id, name, enabled, reason}]: cameras found now, the test signal, and what this build cannot do (with the reason)
    Q_INVOKABLE QVariantList devices() const;
    Q_INVOKABLE QString addInput(const QString &name, const QString &device, const QString &deviceName);
    Q_INVOKABLE void setInput(const QString &uuid, const QString &key, const QVariant &value);   // name | device | deviceName | color
    Q_INVOKABLE void removeInput(const QString &uuid);

    Q_INVOKABLE void show(const QString &uuid);        // on air
    Q_INVOKABLE void clear();                          // Clear Live Video
    Q_INVOKABLE void preview(const QString &uuid, bool on);
    Q_INVOKABLE void addToSlide(const QString &path, int cue, const QString &uuid);
    Q_INVOKABLE void attach(QVideoSink *sink, const QString &uuid);   // empty uuid = detach

    void setSlideInputs(const QStringList &uuids);     // inputs shown inside slides that are on air (SlideMedia)

    // Input meant by an action of a document: same device, else same name, else its index.
    QString resolve(const QString &device, const QString &name, int index) const;

signals:
    void changed();
    void liveChanged();

private:
    explicit LiveVideo(QObject *parent = nullptr);
    ~LiveVideo() override;
    struct Source;
    bool start(const QString &uuid);
    void stopUnused();
    QHash<QString, std::shared_ptr<Source>> m_sources;     // running inputs
    QHash<QString, QString> m_errors;
    QList<QPair<QPointer<QVideoSink>, QString>> m_sinks;
    QString m_live, m_outgoing;
    QStringList m_previews, m_slideInputs;
    bool wanted(const QString &id) const { return id == m_live || id == m_outgoing || m_previews.contains(id) || m_slideInputs.contains(id); }
};
