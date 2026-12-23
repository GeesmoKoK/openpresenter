#include "timers.h"
#include "ctlconfig.h"
#include "prodoc.h"
#include <QLocale>
#include <QRegularExpression>
#include <cmath>

using TCfg = rv::data::Timer::Configuration;
using TFmt = rv::data::Timer::Format;

namespace timermath {

double parseDuration(const QString &s, bool hoursFirst)
{
    const QStringList parts = s.trimmed().split(QRegularExpression("[:.]"), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return 0;
    double v[3] = {0, 0, 0}; // h m s
    if (hoursFirst) for (int i = 0; i < std::min<int>(3, parts.size()); ++i) v[i] = parts[i].toDouble();
    else for (int i = 0; i < std::min<int>(3, parts.size()); ++i) v[2 - i] = parts[parts.size() - 1 - i].toDouble();
    return v[0] * 3600 + v[1] * 60 + v[2];
}

QString formatHms(double seconds)
{
    qint64 s = qint64(std::llround(std::abs(seconds)));
    return QString("%1%2:%3:%4").arg(seconds < 0 ? "-" : "").arg(s / 3600, 2, 10, QChar('0')).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

double targetOfDay(const TCfg::TimerTypeCountdownToTime &c)
{
    double t = std::fmod(c.time_of_day(), 86400);
    if (c.period() == TCfg::TimerTypeCountdownToTime::TIME_PERIOD_PM && t < 12 * 3600) t += 12 * 3600;
    if (c.period() == TCfg::TimerTypeCountdownToTime::TIME_PERIOD_AM && t >= 12 * 3600) t -= 12 * 3600;
    return t;
}

bool isCountdown(const TCfg &c) { return !c.has_elapsed_time(); }

double value(const TCfg &c, double run, double now)
{
    double v;
    if (c.has_countdown_to_time()) {
        v = targetOfDay(c.countdown_to_time()) - now;
        if (v < -6 * 3600) v += 86400;   // ponytail: long past means tomorrow's (midnight, seen from the evening); a setting if someone needs another limit
    }
    else if (c.has_elapsed_time()) {
        v = c.elapsed_time().start_time() + run;
        if (c.elapsed_time().has_end_time() && !c.allows_overrun()) v = std::min(v, c.elapsed_time().end_time());
        return v;
    } else v = c.countdown().duration() - run;
    return c.allows_overrun() ? v : std::max(0.0, v);
}

bool reachedEnd(const TCfg &c, double v)
{
    if (c.has_elapsed_time()) return c.elapsed_time().has_end_time() && v >= c.elapsed_time().end_time();
    return v <= 0;
}

TFmt defaultFormat()
{
    TFmt f;
    f.set_hour(TFmt::STYLE_REMOVE_SHORT);
    f.set_minute(TFmt::STYLE_SHORT);
    f.set_second(TFmt::STYLE_LONG);
    f.set_millisecond(TFmt::STYLE_NONE);
    return f;
}

TFmt fullFormat()
{
    TFmt f;
    f.set_hour(TFmt::STYLE_LONG);
    f.set_minute(TFmt::STYLE_LONG);
    f.set_second(TFmt::STYLE_LONG);
    return f;
}

bool drawsTime(const TFmt &f) { return f.is_wall_clock_time() || f.hour() || f.minute() || f.second() || f.millisecond(); }

QVariantMap formatMap(const TFmt &f)
{
    return {{"hour", int(f.hour())}, {"minute", int(f.minute())}, {"second", int(f.second())}, {"millisecond", int(f.millisecond())},
            {"sample", format(4500, f) + QStringLiteral("  ·  ") + format(300, f)}};
}

bool setFormatUnit(TFmt *f, const QString &unit, int style)
{
    if (!TFmt::Style_IsValid(style)) return false;
    TFmt n = *f;
    const auto st = TFmt::Style(style);
    if (unit == "hour") n.set_hour(st);
    else if (unit == "minute") n.set_minute(st);
    else if (unit == "second") n.set_second(st);
    else if (unit == "millisecond") n.set_millisecond(st);
    else return false;
    n.set_is_wall_clock_time(false);   // that one has no units
    if (!drawsTime(n)) return false;
    *f = n;
    return true;
}

QColor triggerColor(const Triggers &t, double seconds, bool countdown)
{
    const rv::data::Slide::Element::DataLink::ColorTrigger *best = nullptr;
    for (const auto &c : t) {
        if (countdown ? c.time() < seconds : c.time() > seconds) continue;
        if (!best || (countdown ? c.time() < best->time() : c.time() > best->time())) best = &c;
    }
    return best ? pro::color(best->color(), true) : QColor();
}

QString triggersText(const Triggers &t)
{
    QStringList out;
    for (const auto &c : t) out << formatHms(c.time()) + " " + pro::color(c.color(), true).name();
    return out.join(", ");
}

QString parseTriggers(const QString &text, Triggers *out)
{
    static const QRegularExpression between("[,;]"), time("^[\\d:.]+$");
    Triggers all;
    for (const QString &part : text.split(between, Qt::SkipEmptyParts)) {
        const QString p = part.simplified();
        if (p.isEmpty()) continue;
        const QColor c = QColor::fromString(p.section(' ', 1));
        if (!c.isValid() || !time.match(p.section(' ', 0, 0)).hasMatch()) return p;
        auto *t = all.Add();
        t->set_time(parseDuration(p.section(' ', 0, 0)));
        pro::setColor(t->mutable_color(), c);
    }
    *out = all;
    return {};
}

QString clock(QString format, const QDateTime &now)
{
    static const QRegularExpression half("a(?!p)"), date("dd|M");   // "h:mm a", and "ap" as it is
    format.replace(half, "AP");
    return format.contains(date) ? QLocale().toString(now, format) : now.toString(format);
}

QString format(double seconds, const TFmt &f, bool countdown)
{
    if (f.is_wall_clock_time()) {
        QTime t = QTime(0, 0).addMSecs(qint64(std::fmod(std::fmod(seconds, 86400) + 86400, 86400) * 1000));
        return QLocale::c().toString(t, f.is_24_hour_time() ? "H:mm:ss" : "h:mm:ss AP");
    }
    const bool neg = seconds < 0;
    double a = std::abs(seconds);
    bool showMs = f.millisecond() != TFmt::STYLE_NONE && !(f.show_milliseconds_under_minute_only() && a >= 60);
    qint64 ms = showMs ? qint64(std::floor(a * 1000 + 1e-6)) : qint64(countdown && !neg ? std::ceil(a - 1e-6) : std::floor(a + 1e-6)) * 1000;
    struct U { TFmt::Style st; qint64 div; int width; };
    const U units[3] = {{f.hour(), 3600000, 2}, {f.minute(), 60000, 2}, {f.second(), 1000, 2}};
    QStringList out;
    qint64 rest = ms;
    int last = -1;
    for (int i = 2; i >= 0; --i) if (units[i].st != TFmt::STYLE_NONE) { last = i; break; }
    for (int i = 0; i < 3; ++i) {
        const U &u = units[i];
        if (u.st == TFmt::STYLE_NONE) continue; // hidden: folds into the next visible unit
        qint64 n = rest / u.div;
        rest -= n * u.div;
        bool removable = u.st == TFmt::STYLE_REMOVE_SHORT || u.st == TFmt::STYLE_REMOVE_LONG;
        if (removable && n == 0 && out.isEmpty() && i != last) continue;
        bool longStyle = u.st == TFmt::STYLE_LONG || u.st == TFmt::STYLE_REMOVE_LONG;
        out << QString::number(n).rightJustified(longStyle || !out.isEmpty() ? u.width : 1, '0');
    }
    QString s = out.join(':');
    if (showMs) {
        const bool longMs = f.millisecond() == TFmt::STYLE_LONG || f.millisecond() == TFmt::STYLE_REMOVE_LONG;
        const bool removable = f.millisecond() == TFmt::STYLE_REMOVE_SHORT || f.millisecond() == TFmt::STYLE_REMOVE_LONG;
        const qint64 frac = rest / (longMs ? 10 : 100);   // hidden seconds are still in it
        if (s.isEmpty()) s = QString::number(frac);
        else if (frac || !removable) s += '.' + QString::number(frac).rightJustified(longMs ? 2 : 1, '0');
    }
    return (neg && ms > 0 ? "-" : "") + s;
}

QString clock(const QDateTime &t, const rv::data::Clock::Format &f)
{
    using S = rv::data::Clock::Format;
    auto fmtOf = [](S::DateFormatterStyle st) {
        switch (st) {
        case S::DATE_FORMATTER_STYLE_SHORT: return QLocale::ShortFormat;
        case S::DATE_FORMATTER_STYLE_LONG: case S::DATE_FORMATTER_STYLE_FULL: return QLocale::LongFormat;
        default: return QLocale::NarrowFormat;
        }
    };
    QStringList parts;
    QLocale loc;
    if (f.date_type() != S::DATE_FORMATTER_STYLE_NONE) parts << loc.toString(t.date(), fmtOf(f.date_type()));
    QString tf = f.military_time_enabled() ? "H:mm" : "h:mm AP";
    if (f.time_format() == S::DATE_FORMATTER_STYLE_MEDIUM || f.time_format() == S::DATE_FORMATTER_STYLE_LONG || f.time_format() == S::DATE_FORMATTER_STYLE_FULL)
        tf = f.military_time_enabled() ? "H:mm:ss" : "h:mm:ss AP";
    if (f.time_format() != S::DATE_FORMATTER_STYLE_NONE || parts.isEmpty()) parts << QLocale::c().toString(t.time(), tf);
    return parts.join(' ');
}

} // namespace timermath

// ---------------------------------------------------------------- Timers

Timers *Timers::instance()
{
    static Timers *s = new Timers;
    return s;
}

Timers::Timers(QObject *parent) : QObject(parent)
{
    if (!ctl::load("Timers", m_doc)) {
        m_doc.Clear();
        m_doc.mutable_clock()->set_format("h:mm AP");
    }
    m_ticker.setInterval(100);
    connect(&m_ticker, &QTimer::timeout, this, [this] {
        ++m_tick;
        for (const auto &t : m_doc.timers()) {
            QString id = pro::uuid(t.uuid());
            Run &r = m_run[id];
            if (!r.running) continue;
            const bool ended = timermath::reachedEnd(t.configuration(), seconds(id));
            if (r.fired && !ended && t.configuration().has_countdown_to_time()) r.fired = false;   // the next day
            if (ended && !r.fired) {
                r.fired = true;
                if (!t.configuration().allows_overrun()) { r.accum = runSeconds(id); r.running = false; emit timersChanged(); }
                emit expired(id);
            }
        }
        emit tickChanged();
    });
    m_ticker.start();
}

void Timers::changed()
{
    ctl::save("Timers", m_doc);
    emit timersChanged();
}

rv::data::Timer *Timers::mfind(const QString &uuid)
{
    for (auto &t : *m_doc.mutable_timers()) if (pro::uuid(t.uuid()) == uuid.toUpper()) return &t;
    return nullptr;
}

const rv::data::Timer *Timers::find(const QString &uuid) const { return const_cast<Timers *>(this)->mfind(uuid); }

QString Timers::resolve(const rv::data::CollectionElementType &id) const
{
    if (find(pro::uuid(id.parameter_uuid()))) return pro::uuid(id.parameter_uuid());
    return uuidByName(QString::fromStdString(id.parameter_name()));
}

QString Timers::uuidByName(const QString &name) const
{
    for (const auto &t : m_doc.timers()) if (QString::fromStdString(t.name()).compare(name, Qt::CaseInsensitive) == 0) return pro::uuid(t.uuid());
    return {};
}

static QString typeName(const TCfg &c) { return c.has_countdown_to_time() ? "countdownToTime" : c.has_elapsed_time() ? "elapsed" : "countdown"; }

QVariantList Timers::list() const
{
    QVariantList out;
    for (const auto &t : m_doc.timers()) {
        const auto &c = t.configuration();
        out << QVariantMap{{"uuid", pro::uuid(t.uuid())}, {"name", QString::fromStdString(t.name())}, {"type", typeName(c)},
                           {"duration", timermath::formatHms(c.countdown().duration())},
                           {"timeOfDay", timermath::formatHms(c.countdown_to_time().time_of_day()).mid(0, 5)},
                           {"period", int(c.countdown_to_time().period())},
                           {"startTime", timermath::formatHms(c.elapsed_time().start_time())},
                           {"endTime", timermath::formatHms(c.elapsed_time().end_time())},
                           {"hasEndTime", c.elapsed_time().has_end_time()}, {"overrun", c.allows_overrun()}};
    }
    return out;
}

QString Timers::add(const QString &name)
{
    auto *t = m_doc.add_timers();
    pro::newUuid(t->mutable_uuid());
    t->set_name((name.isEmpty() ? tr("Timer") : name).toStdString());
    t->mutable_configuration()->mutable_countdown()->set_duration(300);
    changed();
    return pro::uuid(t->uuid());
}

void Timers::remove(const QString &uuid)
{
    auto *ts = m_doc.mutable_timers();
    for (int i = 0; i < ts->size(); ++i)
        if (pro::uuid(ts->Get(i).uuid()) == uuid.toUpper()) { ts->DeleteSubrange(i, 1); m_run.remove(uuid.toUpper()); changed(); return; }
}

void Timers::move(int from, int to)
{
    auto *ts = m_doc.mutable_timers();
    if (from < 0 || to < 0 || from >= ts->size() || to >= ts->size() || from == to) return;
    for (int i = from; i != to; i += (to > from ? 1 : -1)) ts->SwapElements(i, i + (to > from ? 1 : -1));
    changed();
}

void Timers::rename(const QString &uuid, const QString &name)
{
    if (auto *t = mfind(uuid)) { t->set_name(name.toStdString()); changed(); }
}

void Timers::setType(const QString &uuid, const QString &type)
{
    auto *t = mfind(uuid);
    if (!t || typeName(t->configuration()) == type) return;
    auto *c = t->mutable_configuration();
    if (type == "countdownToTime") { c->mutable_countdown_to_time()->set_time_of_day(12 * 3600); c->mutable_countdown_to_time()->set_period(TCfg::TimerTypeCountdownToTime::TIME_PERIOD_PM); }
    else if (type == "elapsed") c->mutable_elapsed_time();
    else c->mutable_countdown()->set_duration(300);
    stopAndReset(uuid);
    changed();
}

void Timers::setDuration(const QString &uuid, const QString &text)
{
    if (auto *t = mfind(uuid)) { t->mutable_configuration()->mutable_countdown()->set_duration(timermath::parseDuration(text)); m_run[uuid.toUpper()].fired = false; changed(); }
}

void Timers::setTimeOfDay(const QString &uuid, const QString &text, int period)
{
    if (auto *t = mfind(uuid)) {
        auto *c = t->mutable_configuration()->mutable_countdown_to_time();
        c->set_time_of_day(timermath::parseDuration(text, true));
        c->set_period(TCfg::TimerTypeCountdownToTime::TimePeriod(period));
        m_run[uuid.toUpper()].fired = false;
        changed();
    }
}

void Timers::setElapsed(const QString &uuid, const QString &start, const QString &end, bool hasEnd)
{
    if (auto *t = mfind(uuid)) {
        auto *c = t->mutable_configuration()->mutable_elapsed_time();
        c->set_start_time(timermath::parseDuration(start));
        c->set_end_time(timermath::parseDuration(end));
        c->set_has_end_time(hasEnd);
        changed();
    }
}

void Timers::setOverrun(const QString &uuid, bool on)
{
    if (auto *t = mfind(uuid)) { t->mutable_configuration()->set_allows_overrun(on); changed(); }
}

void Timers::setConfiguration(const QString &uuid, const TCfg &c)
{
    if (auto *t = mfind(uuid)) { *t->mutable_configuration() = c; m_run[uuid.toUpper()].fired = false; changed(); }
}

double Timers::runSeconds(const QString &uuid) const
{
    Run r = m_run.value(uuid.toUpper());
    return r.accum + (r.running ? (QDateTime::currentMSecsSinceEpoch() - r.startMs) / 1000.0 : 0);
}

double Timers::seconds(const QString &uuid) const
{
    auto *t = find(uuid);
    if (!t) return 0;
    return timermath::value(t->configuration(), runSeconds(uuid), QTime(0, 0).msecsTo(QTime::currentTime()) / 1000.0);
}

bool Timers::isExpired(const QString &uuid) const
{
    auto *t = find(uuid);
    return t && timermath::reachedEnd(t->configuration(), seconds(uuid));
}

QString Timers::text(const QString &uuid) const
{
    return text(uuid, timermath::fullFormat());
}

QString Timers::text(const QString &uuid, const TFmt &f) const
{
    auto *t = find(uuid);
    return t ? timermath::format(seconds(uuid), f, timermath::isCountdown(t->configuration())) : QString();
}

void Timers::start(const QString &uuid)
{
    Run &r = m_run[uuid.toUpper()];
    const auto *t = find(uuid);
    if (r.running || !t) return;
    const auto &c = t->configuration();
    if (r.accum > 0 && !c.allows_overrun() && !c.has_countdown_to_time() && isExpired(uuid)) { r.accum = 0; r.fired = false; }   // it ran out: from the beginning
    if (c.has_countdown_to_time()) r.fired = false;   // past already: it ends again, for the message that waits for it
    r.running = true;
    r.startMs = QDateTime::currentMSecsSinceEpoch();
    emit timersChanged();
}

void Timers::stop(const QString &uuid)
{
    Run &r = m_run[uuid.toUpper()];
    if (!r.running) return;
    r.accum = runSeconds(uuid);
    r.running = false;
    emit timersChanged();
}

void Timers::reset(const QString &uuid)
{
    Run &r = m_run[uuid.toUpper()];
    r.accum = 0;
    r.fired = false;
    r.startMs = QDateTime::currentMSecsSinceEpoch();
    emit timersChanged();
}

void Timers::increment(const QString &uuid, double s)
{
    auto *t = find(uuid);
    if (!t) return;
    Run &r = m_run[uuid.toUpper()];
    r.accum += timermath::isCountdown(t->configuration()) ? -s : s;
    r.fired = false;
    emit timersChanged();
}

QString Timers::clockFormat() const { return m_doc.clock().format().empty() ? "h:mm AP" : QString::fromStdString(m_doc.clock().format()); }
void Timers::setClockFormat(const QString &f) { m_doc.mutable_clock()->set_format(f.toStdString()); changed(); }
QString Timers::clockText() const { return QLocale::c().toString(QDateTime::currentDateTime(), clockFormat()); }
