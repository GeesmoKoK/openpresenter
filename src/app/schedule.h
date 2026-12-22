#pragma once
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include "calendar.pb.h"

namespace calmath {
bool occursBetween(const rv::data::Calendar::Event &e, const QDateTime &from, const QDateTime &to); // (from, to]
QDateTime nextOccurrence(const rv::data::Calendar::Event &e, const QDateTime &after);
}

// Calendar (SPEC §4.20): scheduled events that fire actions. Document: <proRoot>/Configuration/Calendar (rv.data.Calendar).
class CalendarSchedule : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY calendarChanged)
    Q_PROPERTY(QVariantList events READ events NOTIFY calendarChanged)
    Q_PROPERTY(QStringList starts READ starts NOTIFY startsChanged)
public:
    static CalendarSchedule *instance();
    static CalendarSchedule *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    bool active() const { return m_doc.active(); }
    void setActive(bool a);
    QVariantList events() const;
    QStringList starts() const;   // what events to come will start: uuids of playlists and items, paths of presentations; empty while the calendar is off

    Q_INVOKABLE QString add(const QString &name = {});
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE void setInfo(const QString &uuid, const QString &name, const QString &description, const QDateTime &date);
    Q_INVOKABLE void setRepeat(const QString &uuid, const QVariantList &days, bool hasEnd, const QDateTime &end); // days: 1=Sun..7=Sat
    Q_INVOKABLE void excludeDate(const QString &uuid, const QDateTime &date);
    Q_INVOKABLE QVariantList actions(const QString &uuid) const;
    Q_INVOKABLE void setActions(const QString &uuid, const QVariantList &actions);
    Q_INVOKABLE void test(const QString &uuid);
    Q_INVOKABLE void openWindow() { emit windowRequested(); }
    void check(const QDateTime &now);

signals:
    void calendarChanged();
    void startsChanged();
    void fired(const QString &uuid);
    void windowRequested();

private:
    explicit CalendarSchedule(QObject *parent = nullptr);
    rv::data::Calendar::Event *mfind(const QString &uuid);
    void changed();
    rv::data::Calendar m_doc;
    QTimer m_timer;
    QDateTime m_last;
};
