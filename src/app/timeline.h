#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include "presentation.pb.h"

// Presentation timeline (SPEC §3.1.5), stored in rv.data.Presentation.timeline. One can run for the presentation layer
// and one for announcements at the same time. A timeline cue is a slide of the document or an action of any kind.
class Timeline : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int tick READ tick NOTIFY tickChanged)   // bindings on state() / position() read this
public:
    static Timeline *instance();
    static Timeline *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    int tick() const { return m_tick; }
    // {position, playing, recording, duration, loop, timecode, offset, audio (file name of the timeline's own track)}
    Q_INVOKABLE QVariantMap state(const QString &path) const;
    // sorted by time: [{index, time, name, track (0 slides 1 media 2 audio 3 actions), cue, color}]
    Q_INVOKABLE QVariantList cues(const QString &path) const;

    Q_INVOKABLE void toggle(const QString &path);        // play / pause
    Q_INVOKABLE void stop(const QString &path);
    Q_INVOKABLE void seek(const QString &path, double seconds);
    Q_INVOKABLE void setRecording(const QString &path, bool on);

    // duration | loop | timecode | offset | audio (file, "" = none)
    Q_INVOKABLE void set(const QString &path, const QString &key, const QVariant &value);
    Q_INVOKABLE void addSlide(const QString &path, int cue, double time);
    Q_INVOKABLE void addMedia(const QString &path, int binIndex, double time);
    Q_INVOKABLE void addAction(const QString &path, const QVariantMap &action, double time);
    Q_INVOKABLE void move(const QString &path, int index, double time);
    Q_INVOKABLE void remove(const QString &path, int index);
    Q_INVOKABLE void clear(const QString &path);

    static const google::protobuf::RepeatedPtrField<rv::data::Presentation::Timeline::Cue> &cuesOf(const rv::data::Presentation::Timeline &t);
    // Indexes to fire when the playhead goes from `from` (included) to `to` (excluded), in time order. For the tests too.
    static QList<int> due(const rv::data::Presentation::Timeline &t, double from, double to);

signals:
    void tickChanged();

private:
    explicit Timeline(QObject *parent = nullptr);
    struct Run { QString path; double pos = 0; bool playing = false, recording = false, audio = false, audioEnded = false; QString source; std::pair<QString, QString> item; };   // item: AppController::itemFor when it started
    Run &run(const QString &path);                // the runner of the document's layer, switched to this document
    const Run *running(const QString &path) const;
    static bool sounds(const Run &r);             // its audio is still the one that plays
    void advance();
    void fire(Run &r, double from, double to);
    void record(const rv::data::Action &a);
    static double mark(Run &r) { const double at = r.pos; r.pos += 1e-6; return at; }   // the time of what is recorded now; the playhead is past it, or it would run again
    void insert(const QString &path, rv::data::Presentation::Timeline::Cue c);
    void edit(const QString &path, const std::function<void(rv::data::Presentation::Timeline &)> &f);
    void changed() { ++m_tick; emit tickChanged(); }
    Run m_run[2];                                 // presentation, announcements
    QTimer m_timer;
    QElapsedTimer m_clock;
    bool m_firing = false;                        // what the timeline triggers itself is not recorded
    int m_tick = 0;
};
