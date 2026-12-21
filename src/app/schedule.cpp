#include "schedule.h"
#include "actions.h"
#include "ctlconfig.h"
#include "macros.h"
#include "prodoc.h"

using Ev = rv::data::Calendar::Event;

static QDateTime fromTs(const rv::data::Timestamp &t) { return QDateTime::fromSecsSinceEpoch(t.seconds()); }
static void toTs(rv::data::Timestamp *t, const QDateTime &d) { t->set_seconds(d.toSecsSinceEpoch()); t->set_nanos(0); }

namespace calmath {

static bool occursOn(const Ev &e, const QDate &d)
{
    const QDateTime base = fromTs(e.date());
    if (!e.recurrence_days_size()) return d == base.date();
    if (d < base.date()) return false;
    if (e.has_recurrence_limit_date() && d > fromTs(e.recurrence_limit_date()).date()) return false;
    const int pp = d.dayOfWeek() % 7 + 1; // Qt Mon=1..Sun=7 -> Sun=1..Sat=7
    bool day = false;
    for (int x : e.recurrence_days()) day = day || x == pp;
    if (!day) return false;
    for (const auto *list : {&e.recurrence_excluded_dates(), &e.recurrence_excluded_dates_v2()})
        for (const auto &x : *list) if (fromTs(x).date() == d) return false;
    return true;
}

bool occursBetween(const Ev &e, const QDateTime &from, const QDateTime &to)
{
    const QTime time = fromTs(e.date()).time();
    for (QDate d = from.date(); d <= to.date(); d = d.addDays(1)) {
        QDateTime occ(d, time);
        if (occ > from && occ <= to && occursOn(e, d)) return true;
    }
    return false;
}

QDateTime nextOccurrence(const Ev &e, const QDateTime &after)
{
    const QTime time = fromTs(e.date()).time();
    for (QDate d = after.date(); d <= after.date().addDays(400); d = d.addDays(1))
        if (QDateTime occ(d, time); occ > after && occursOn(e, d)) return occ;
    return {};
}

} // namespace calmath

CalendarSchedule *CalendarSchedule::instance()
{
    static CalendarSchedule *s = new CalendarSchedule;
    return s;
}

CalendarSchedule::CalendarSchedule(QObject *parent) : QObject(parent)
{
    ctl::load("Calendar", m_doc);
    m_last = QDateTime::currentDateTime();
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, [this] { check(QDateTime::currentDateTime()); });
    m_timer.start();
}

void CalendarSchedule::changed()
{
    ctl::save("Calendar", m_doc);
    emit calendarChanged();
}

void CalendarSchedule::setActive(bool a) { m_doc.set_active(a); changed(); }

Ev *CalendarSchedule::mfind(const QString &uuid)
{
    for (auto &e : *m_doc.mutable_events()) if (pro::uuid(e.uuid()) == uuid.toUpper()) return &e;
    return nullptr;
}

QVariantList CalendarSchedule::events() const
{
    QVariantList out;
    const QDateTime now = QDateTime::currentDateTime();
    for (const auto &e : m_doc.events()) {
        QVariantList days;
        for (int d : e.recurrence_days()) days << d;
        QStringList summary;
        for (const auto &a : e.actions()) summary << Actions::describe(Actions::toMap(a));
        if (e.action().has_macro()) summary << tr("Macro: %1").arg(QString::fromStdString(e.action().macro().identification().parameter_name()));
        out << QVariantMap{{"uuid", pro::uuid(e.uuid())}, {"name", QString::fromStdString(e.name())}, {"description", QString::fromStdString(e.description())},
                           {"date", fromTs(e.date())}, {"days", days}, {"hasEnd", e.has_recurrence_limit_date()}, {"end", fromTs(e.recurrence_limit_date())},
                           {"next", calmath::nextOccurrence(e, now)}, {"upcoming", calmath::nextOccurrence(e, now).isValid()}, {"summary", summary.join(", ")}};
    }
    return out;
}

QString CalendarSchedule::add(const QString &name)
{
    auto *e = m_doc.add_events();
    pro::newUuid(e->mutable_uuid());
    e->set_name((name.isEmpty() ? tr("Event") : name).toStdString());
    toTs(e->mutable_date(), QDateTime::currentDateTime().addSecs(3600));
    changed();
    return pro::uuid(e->uuid());
}

void CalendarSchedule::remove(const QString &uuid)
{
    auto *es = m_doc.mutable_events();
    for (int i = 0; i < es->size(); ++i) if (pro::uuid(es->Get(i).uuid()) == uuid.toUpper()) { es->DeleteSubrange(i, 1); changed(); return; }
}

void CalendarSchedule::setInfo(const QString &uuid, const QString &name, const QString &description, const QDateTime &date)
{
    if (auto *e = mfind(uuid)) { e->set_name(name.toStdString()); e->set_description(description.toStdString()); toTs(e->mutable_date(), date); changed(); }
}

void CalendarSchedule::setRepeat(const QString &uuid, const QVariantList &days, bool hasEnd, const QDateTime &end)
{
    auto *e = mfind(uuid);
    if (!e) return;
    e->clear_recurrence_days();
    for (const auto &d : days) e->add_recurrence_days(Ev::DayOfWeek(d.toInt()));
    if (hasEnd) toTs(e->mutable_recurrence_limit_date(), end); else e->clear_recurrence_limit_date();
    changed();
}

void CalendarSchedule::excludeDate(const QString &uuid, const QDateTime &date)
{
    if (auto *e = mfind(uuid)) { toTs(e->add_recurrence_excluded_dates_v2(), date); changed(); }
}

QVariantList CalendarSchedule::actions(const QString &uuid) const
{
    QVariantList out;
    if (auto *e = const_cast<CalendarSchedule *>(this)->mfind(uuid)) for (const auto &a : e->actions()) out << Actions::toMap(a);
    return out;
}

void CalendarSchedule::setActions(const QString &uuid, const QVariantList &actions)
{
    auto *e = mfind(uuid);
    if (!e) return;
    e->clear_actions();
    for (const auto &v : actions) *e->add_actions() = Actions::fromMap(v.toMap());
    changed();
}

void CalendarSchedule::test(const QString &uuid)
{
    auto *e = mfind(uuid);
    if (!e) return;
    Actions::instance()->runList(e->actions());
    // legacy single action (playlist / macro)
    if (e->action().has_macro()) Macros::instance()->trigger(Macros::instance()->resolve(e->action().macro().identification()));
    if (e->action().has_playlist()) AppController::instance()->setCurrentPlaylist(pro::uuid(e->action().playlist().playlist_uuid()));
    emit fired(pro::uuid(e->uuid()));
}

void CalendarSchedule::check(const QDateTime &now)
{
    const QDateTime from = m_last;
    m_last = now;
    if (!m_doc.active()) return;
    for (const auto &e : m_doc.events())
        if (calmath::occursBetween(e, from, now)) test(pro::uuid(e.uuid()));
}
