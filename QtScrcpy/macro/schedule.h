// pandaX: scheduled tasks (run a macro on a target at a time). Timing logic
// is pure and unit tested; Scheduler only ticks and emits taskDue().
// Tasks missed while the program was closed are skipped (plan 3.7).
// New file (not part of upstream QtScrcpy).
#ifndef PANDAX_SCHEDULE_H
#define PANDAX_SCHEDULE_H

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QTimer>

class QSettings;

struct ScheduledTask {
    enum class Mode { Once, Daily };

    QString id;
    QString macro;
    QString target = "selected"; // "selected" or "group:<name>"
    Mode mode = Mode::Daily;
    QDateTime onceAt;            // Mode::Once
    QTime dailyAt;               // Mode::Daily
    int repeat = 1;
    bool enabled = true;
    QDateTime lastRun;
    QString lastResult;

    // True if the task has a run time in (from, to].
    bool isDue(const QDateTime &from, const QDateTime &to) const;
    // Next run strictly after `now`; invalid if none.
    QDateTime nextRun(const QDateTime &now) const;

    static QList<ScheduledTask> load(QSettings &s);
    static void save(QSettings &s, const QList<ScheduledTask> &tasks);
};

class Scheduler : public QObject
{
    Q_OBJECT
public:
    explicit Scheduler(QObject *parent = nullptr);

    QList<ScheduledTask> &tasks() { return m_tasks; }
    void setTasks(const QList<ScheduledTask> &tasks) { m_tasks = tasks; }
    ScheduledTask *find(const QString &id);

    void start(int intervalMs = 15000);
    // Checks (lastCheck, now]; public for tests.
    void check(const QDateTime &now);

signals:
    void taskDue(const QString &id);

private:
    QList<ScheduledTask> m_tasks;
    QTimer m_timer;
    QDateTime m_lastCheck;
};

#endif // PANDAX_SCHEDULE_H
