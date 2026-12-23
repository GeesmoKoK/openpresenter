#pragma once
#include <QColor>
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include "slide.pb.h"
#include "timers.pb.h"
#include "collectionElementType.pb.h"

// Pure timer math (unit tested).
namespace timermath {
// "5:00" -> 300, "1:2:3" -> 3723, "90" -> 90. hoursFirst: "7:30" -> 7h30m (countdown to time).
double parseDuration(const QString &s, bool hoursFirst = false);
QString clock(QString format, const QDateTime &now);    // "h:mm a", also with a date: "dddd h:mm"
QString formatHms(double seconds);                       // 00:05:00
// Seconds of the time of day for a CountdownToTime (handles AM / PM / 24h).
double targetOfDay(const rv::data::Timer::Configuration::TimerTypeCountdownToTime &c);
// Current value in seconds: countdown remaining, countdown-to-time remaining, elapsed.
double value(const rv::data::Timer::Configuration &c, double runSeconds, double nowSecOfDay);
bool isCountdown(const rv::data::Timer::Configuration &c);
bool reachedEnd(const rv::data::Timer::Configuration &c, double value);
rv::data::Timer::Format defaultFormat();                  // 5:00: messages, video and audio countdowns
rv::data::Timer::Format fullFormat();                     // 00:05:00: timers on slides and stage layouts
bool drawsTime(const rv::data::Timer::Format &f);         // false: every unit is hidden
// For TimerFormat.qml: {hour, minute, second, millisecond: Style, sample: text}
QVariantMap formatMap(const rv::data::Timer::Format &f);
// unit: a key of formatMap. False: nothing changed (unknown, or it would hide the last unit).
bool setFormatUnit(rv::data::Timer::Format *f, const QString &unit, int style);
// Colour Triggers of timer text: a countdown keeps the colour of the last time it passed on its way down, an elapsed timer on its way up.
// Text form for editors: "1:00 yellow, 0:10 #ff0000".
using Triggers = google::protobuf::RepeatedPtrField<rv::data::Slide::Element::DataLink::ColorTrigger>;
QColor triggerColor(const Triggers &t, double seconds, bool countdown);   // invalid: none passed yet
QString triggersText(const Triggers &t);
QString parseTriggers(const QString &text, Triggers *out);   // "1:00 yellow, 0:10 red"; a part that cannot be read is returned, and out stays as it was
QString format(double seconds, const rv::data::Timer::Format &f, bool countdown = true);
QString clock(const QDateTime &t, const rv::data::Clock::Format &f);
}

// Timers & clocks (SPEC §4.9). Document: <proRoot>/Configuration/Timers (rv.data.TimersDocument).
class Timers : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList list READ list NOTIFY timersChanged)
    Q_PROPERTY(int tick READ tick NOTIFY tickChanged)
    Q_PROPERTY(QString clockText READ clockText NOTIFY tickChanged)
    Q_PROPERTY(QString clockFormat READ clockFormat WRITE setClockFormat NOTIFY timersChanged) // Qt date/time pattern, stored in Clock.format
public:
    static Timers *instance();
    static Timers *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    rv::data::TimersDocument &document() { return m_doc; }   // raw access for imports, followed by commitDocument()
    void commitDocument() { changed(); }

    QVariantList list() const;
    int tick() const { return m_tick; }
    QString clockText() const;
    QString clockFormat() const;
    void setClockFormat(const QString &f);

    Q_INVOKABLE QString add(const QString &name = {});
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE void move(int from, int to);
    Q_INVOKABLE void rename(const QString &uuid, const QString &name);
    Q_INVOKABLE void setType(const QString &uuid, const QString &type); // countdown | countdownToTime | elapsed
    Q_INVOKABLE void setDuration(const QString &uuid, const QString &text);
    Q_INVOKABLE void setTimeOfDay(const QString &uuid, const QString &text, int period);
    Q_INVOKABLE void setElapsed(const QString &uuid, const QString &start, const QString &end, bool hasEnd);
    Q_INVOKABLE void setOverrun(const QString &uuid, bool on);

    Q_INVOKABLE void start(const QString &uuid);
    Q_INVOKABLE void stop(const QString &uuid);
    Q_INVOKABLE void reset(const QString &uuid);
    Q_INVOKABLE void resetAndStart(const QString &uuid) { reset(uuid); start(uuid); }
    Q_INVOKABLE void stopAndReset(const QString &uuid) { stop(uuid); reset(uuid); }
    Q_INVOKABLE void toggle(const QString &uuid) { isRunning(uuid) ? stop(uuid) : start(uuid); }
    Q_INVOKABLE void increment(const QString &uuid, double seconds);
    Q_INVOKABLE bool isRunning(const QString &uuid) const { return m_run.value(uuid.toUpper()).running; }
    Q_INVOKABLE double seconds(const QString &uuid) const;
    Q_INVOKABLE QString text(const QString &uuid) const;   // panel readout 00:05:00
    Q_INVOKABLE QString uuidByName(const QString &name) const;
    Q_INVOKABLE bool isExpired(const QString &uuid) const;

    QString text(const QString &uuid, const rv::data::Timer::Format &f) const;
    const rv::data::Timer *find(const QString &uuid) const;
    QString resolve(const rv::data::CollectionElementType &id) const; // uuid, else by name
    void setConfiguration(const QString &uuid, const rv::data::Timer::Configuration &c);
    const rv::data::TimersDocument &document() const { return m_doc; }

signals:
    void timersChanged();
    void tickChanged();
    void expired(const QString &uuid);

private:
    explicit Timers(QObject *parent = nullptr);
    rv::data::Timer *mfind(const QString &uuid);
    void changed();
    double runSeconds(const QString &uuid) const;
    struct Run { bool running = false; double accum = 0; qint64 startMs = 0; bool fired = false; };
    rv::data::TimersDocument m_doc;
    QHash<QString, Run> m_run;
    QTimer m_ticker;
    int m_tick = 0;
};
