// pandaX: runs adb commands on many phones with a concurrency limit.
// New file (not part of upstream QtScrcpy).
#ifndef BATCHADB_H
#define BATCHADB_H

#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>

namespace qsc {
class AdbProcess;
}

class BatchAdb : public QObject
{
    Q_OBJECT
public:
    enum class Status { Pending, Running, Success, Failed, Cancelled };

    // How to decide success besides the exit code.
    enum class Check {
        ExitCode,      // exit code 0 is enough
        OutputSuccess, // stdout must contain "Success" (install, uninstall, pm clear)
        Monkey,        // fail on "No activities found" / "monkey aborted"
    };

    struct Job {
        int id = 0;
        QString serial;
        QString operation; // human readable, shown in the result table
        QStringList args;  // adb args after "-s serial"
        Check check = Check::ExitCode;
        Status status = Status::Pending;
        QString message;
        QString output;    // full stdout of a finished job
    };

    explicit BatchAdb(QObject *parent = nullptr);
    ~BatchAdb() override;

    void setMaxConcurrent(int n);
    int maxConcurrent() const { return m_maxConcurrent; }

    int addJob(const QString &serial, const QString &operation, const QStringList &args, Check check = Check::ExitCode);
    const Job *job(int id) const;

    void cancelPending();
    void clearFinished();

    int countWithStatus(Status s) const;

signals:
    void jobAdded(int id);
    void jobChanged(int id);
    void jobsRemoved(const QList<int> &ids);
    void jobFinished(int id); // after the status became Success / Failed

private:
    void schedule();
    void start(Job &job);
    void finish(int id, bool ok, const QString &message);

    int m_maxConcurrent = 5;
    int m_nextId = 1;
    QMap<int, Job> m_jobs;            // ordered by id = order of submission
    QMap<int, qsc::AdbProcess *> m_running;
    QSet<QString> m_busySerials;      // one job per phone at a time
};

#endif // BATCHADB_H
