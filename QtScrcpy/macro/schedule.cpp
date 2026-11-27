// pandaX: scheduled tasks. See schedule.h.
#include <QSettings>
#include <QUuid>

#include "schedule.h"

bool ScheduledTask::isDue(const QDateTime &from, const QDateTime &to) const
{
    if (!enabled || !from.isValid() || !to.isValid() || to <= from) {
        return false;
    }
    if (mode == Mode::Once) {
        return onceAt.isValid() && onceAt > from && onceAt <= to;
    }
    if (!dailyAt.isValid()) {
        return false;
    }
    // Check every day the window touches (it may cross midnight).
    for (QDate d = from.date(); d <= to.date(); d = d.addDays(1)) {
        const QDateTime t(d, dailyAt, to.timeSpec());
        if (t > from && t <= to) {
            return true;
        }
    }
    return false;
}

QDateTime ScheduledTask::nextRun(const QDateTime &now) const
{
    if (!enabled) {
        return QDateTime();
    }
    if (mode == Mode::Once) {
        return (onceAt.isValid() && onceAt > now) ? onceAt : QDateTime();
    }
    if (!dailyAt.isValid()) {
        return QDateTime();
    }
    QDateTime t(now.date(), dailyAt, now.timeSpec());
    if (t <= now) {
        t = t.addDays(1);
    }
    return t;
}

QList<ScheduledTask> ScheduledTask::load(QSettings &s)
{
    QList<ScheduledTask> out;
    const int n = s.beginReadArray("schedules");
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        ScheduledTask t;
        t.id = s.value("id").toString();
        t.macro = s.value("macro").toString();
        t.target = s.value("target", "selected").toString();
        t.mode = s.value("mode").toString() == "once" ? Mode::Once : Mode::Daily;
        t.onceAt = QDateTime::fromString(s.value("onceAt").toString(), Qt::ISODate);
        t.dailyAt = QTime::fromString(s.value("dailyAt").toString(), "HH:mm");
        t.repeat = qMax(1, s.value("repeat", 1).toInt());
        t.enabled = s.value("enabled", true).toBool();
        t.lastRun = QDateTime::fromString(s.value("lastRun").toString(), Qt::ISODate);
        t.lastResult = s.value("lastResult").toString();
        if (t.id.isEmpty()) {
            t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        out.append(t);
    }
    s.endArray();
    return out;
}

void ScheduledTask::save(QSettings &s, const QList<ScheduledTask> &tasks)
{
    s.remove("schedules");
    s.beginWriteArray("schedules", tasks.size());
    for (int i = 0; i < tasks.size(); ++i) {
        const ScheduledTask &t = tasks[i];
        s.setArrayIndex(i);
        s.setValue("id", t.id);
        s.setValue("macro", t.macro);
        s.setValue("target", t.target);
        s.setValue("mode", t.mode == Mode::Once ? "once" : "daily");
        s.setValue("onceAt", t.onceAt.toString(Qt::ISODate));
        s.setValue("dailyAt", t.dailyAt.toString("HH:mm"));
        s.setValue("repeat", t.repeat);
        s.setValue("enabled", t.enabled);
        s.setValue("lastRun", t.lastRun.toString(Qt::ISODate));
        s.setValue("lastResult", t.lastResult);
    }
    s.endArray();
    s.sync();
}

Scheduler::Scheduler(QObject *parent) : QObject(parent)
{
    connect(&m_timer, &QTimer::timeout, this, [this]() { check(QDateTime::currentDateTime()); });
}

ScheduledTask *Scheduler::find(const QString &id)
{
    for (ScheduledTask &t : m_tasks) {
        if (t.id == id) {
            return &t;
        }
    }
    return nullptr;
}

void Scheduler::start(int intervalMs)
{
    // Starting "now" means times that passed while the program was closed are skipped.
    m_lastCheck = QDateTime::currentDateTime();
    m_timer.start(intervalMs);
}

void Scheduler::check(const QDateTime &now)
{
    if (!m_lastCheck.isValid()) {
        m_lastCheck = now;
        return;
    }
    if (now <= m_lastCheck) {
        return;
    }
    QStringList due;
    for (ScheduledTask &t : m_tasks) {
        if (t.isDue(m_lastCheck, now)) {
            due << t.id;
            if (t.mode == ScheduledTask::Mode::Once) {
                t.enabled = false; // one-shot
            }
        }
    }
    m_lastCheck = now;
    for (const QString &id : qAsConst(due)) {
        emit taskDue(id);
    }
}
