#include "schedule.h"
#include "actions.h"
#include "appcontroller.h"
#include "ctlconfig.h"
#include "macros.h"
#include "prodoc.h"
#include <QSet>
#include <functional>

using Ev = rv::data::Calendar::Event;

static QDateTime fromTs(const rv::data::Timestamp &t) { return QDateTime::fromSecsSinceEpoch(t.seconds()); }
static void toTs(rv::data::Timestamp *t, const QDateTime &d) { t->set_seconds(d.toSecsSinceEpoch()); t->set_nanos(0); }

namespace calmath {

static bool occursOn(const Ev &e, const QDate &d)
{
    const QDateTime base = fromTs(e.date());
    if (!e.recurrence_days_size()) {   // skipped until it gets another time
        for (const auto *list : {&e.recurrence_excluded_dates(), &e.recurrence_excluded_dates_v2()})
            for (const auto &x : *list) if (x.seconds() == e.date().seconds()) return false;
        return d == base.date();
    }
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
    auto *app = AppController::instance();
    connect(this, &CalendarSchedule::calendarChanged, this, &CalendarSchedule::startsChanged);
    connect(app, &AppController::playlistsChanged, this, &CalendarSchedule::startsChanged);
    connect(app, &AppController::documentsChanged, this, &CalendarSchedule::startsChanged);
    connect(Macros::instance(), &Macros::macrosChanged, this, &CalendarSchedule::startsChanged);
}

// Older files have one action (a playlist or a macro) instead of the list.
static google::protobuf::RepeatedPtrField<rv::data::Action> actionsOf(const Ev &e)
{
    auto list = e.actions();
    if (!list.empty()) return list;
    if (e.action().has_macro()) {
        const auto &id = e.action().macro().identification();
        *list.Add() = Actions::fromMap({{"type", "macro"}, {"target", pro::uuid(id.parameter_uuid())}, {"targetName", QString::fromStdString(id.parameter_name())}});
    } else if (e.action().has_playlist())
        *list.Add() = Actions::fromMap({{"type", "libraryPlaylist"}, {"playlist", pro::uuid(e.action().playlist().playlist_uuid())}, {"item", pro::uuid(e.action().playlist().playlist_item_uuid())}});
    return list;
}

QStringList CalendarSchedule::starts() const
{
    QStringList out;
    if (!m_doc.active()) return out;
    QSet<QString> seen;   // macros
    std::function<void(const google::protobuf::RepeatedPtrField<rv::data::Action> &)> walk = [&](const auto &list) {
        for (const auto &a : list) {
            if (!a.isenabled()) continue;
            if (a.has_macro()) {
                const QString id = Macros::instance()->resolve(a.macro().identification());
                if (seen.contains(id)) continue;
                seen << id;
                for (const auto &mc : std::as_const(*Macros::instance()).document().macros()) if (pro::uuid(mc.uuid()) == id) walk(mc.actions());
                continue;
            }
            const QVariantMap m = Actions::toMap(a);
            if (m["type"] != "libraryPlaylist" && m["type"] != "presentation") continue;
            const QVariantMap to = Actions::startOf(m);
            for (const char *k : {"playlist", "item", "path"}) if (to.contains(k)) out << to[k].toString();
        }
    };
    const QDateTime now = QDateTime::currentDateTime();
    for (const auto &e : m_doc.events()) if (calmath::nextOccurrence(e, now).isValid()) walk(actionsOf(e));
    return out;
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
        for (const auto &a : actionsOf(e)) summary << Actions::describe(Actions::toMap(a));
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
    if (auto *e = const_cast<CalendarSchedule *>(this)->mfind(uuid)) for (const auto &a : actionsOf(*e)) out << Actions::toMap(a);
    return out;
}

void CalendarSchedule::setActions(const QString &uuid, const QVariantList &actions)
{
    auto *e = mfind(uuid);
    if (!e) return;
    e->clear_actions();
    e->clear_action();   // it is in the list now
    for (const auto &v : actions) *e->add_actions() = Actions::fromMap(v.toMap());
    changed();
}

void CalendarSchedule::test(const QString &uuid)
{
    auto *e = mfind(uuid);
    if (!e) return;
    Actions::instance()->runList(actionsOf(*e));
    emit fired(pro::uuid(e->uuid()));
}

void CalendarSchedule::check(const QDateTime &now)
{
    const QDateTime from = m_last;
    m_last = now;
    QStringList due;
    for (const auto &e : m_doc.events()) if (calmath::occursBetween(e, from, now)) due << pro::uuid(e.uuid());
    if (m_doc.active()) for (const QString &id : std::as_const(due)) test(id);
    if (!due.isEmpty()) { emit startsChanged(); emit calendarChanged(); }   // its next time is another, or it is over
}
