// pandaX: runs adb commands on many phones with a concurrency limit.
// New file (not part of upstream QtScrcpy).
#include <QTimer>

#include "adbprocess.h"
#include "batchadb.h"

namespace {
// Large APKs over USB 2.0 hubs can take a while; anything longer is stuck.
constexpr int kJobTimeoutMs = 10 * 60 * 1000;

QString lastLine(const QString &text)
{
    const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    return lines.isEmpty() ? QString() : lines.last().trimmed();
}
}

BatchAdb::BatchAdb(QObject *parent) : QObject(parent) {}

BatchAdb::~BatchAdb()
{
    for (qsc::AdbProcess *p : qAsConst(m_running)) {
        p->disconnect(this);
        p->kill();
    }
}

void BatchAdb::setMaxConcurrent(int n)
{
    m_maxConcurrent = qMax(1, n);
    schedule();
}

int BatchAdb::addJob(const QString &serial, const QString &operation, const QStringList &args, Check check)
{
    Job job;
    job.id = m_nextId++;
    job.serial = serial;
    job.operation = operation;
    job.args = args;
    job.check = check;
    m_jobs.insert(job.id, job);
    emit jobAdded(job.id);
    // Defer so a whole batch is queued before anything starts.
    QTimer::singleShot(0, this, &BatchAdb::schedule);
    return job.id;
}

const BatchAdb::Job *BatchAdb::job(int id) const
{
    auto it = m_jobs.constFind(id);
    return it == m_jobs.constEnd() ? nullptr : &it.value();
}

int BatchAdb::countWithStatus(Status s) const
{
    int n = 0;
    for (const Job &j : m_jobs) {
        n += j.status == s ? 1 : 0;
    }
    return n;
}

void BatchAdb::cancelPending()
{
    for (Job &j : m_jobs) {
        if (j.status == Status::Pending) {
            j.status = Status::Cancelled;
            j.message = tr("iptal edildi");
            emit jobChanged(j.id);
        }
    }
}

void BatchAdb::clearFinished()
{
    QList<int> removed;
    for (auto it = m_jobs.begin(); it != m_jobs.end();) {
        const Status s = it->status;
        if (s == Status::Success || s == Status::Failed || s == Status::Cancelled) {
            removed.append(it.key());
            it = m_jobs.erase(it);
        } else {
            ++it;
        }
    }
    if (!removed.isEmpty()) {
        emit jobsRemoved(removed);
    }
}

void BatchAdb::schedule()
{
    for (Job &j : m_jobs) {
        if (m_running.size() >= m_maxConcurrent) {
            return;
        }
        if (j.status != Status::Pending || m_busySerials.contains(j.serial)) {
            continue;
        }
        start(j);
    }
}

void BatchAdb::start(Job &job)
{
    const int id = job.id;
    job.status = Status::Running;
    job.message = tr("sürüyor…");
    m_busySerials.insert(job.serial);

    auto *proc = new qsc::AdbProcess(this);
    m_running.insert(id, proc);

    auto *timer = new QTimer(proc);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, id, proc]() {
        proc->disconnect(this);
        proc->kill();
        finish(id, false, tr("zaman aşımı"));
    });
    timer->start(kJobTimeoutMs);

    connect(proc, &qsc::AdbProcess::adbProcessResult, this, [this, id, proc](qsc::AdbProcess::ADB_EXEC_RESULT r) {
        if (r == qsc::AdbProcess::AER_SUCCESS_START) {
            return;
        }
        auto it = m_jobs.find(id);
        const Check check = it != m_jobs.end() ? it->check : Check::ExitCode;
        const QString out = proc->getStdOut();
        const QString err = proc->getErrorOut();
        if (it != m_jobs.end()) {
            it->output = out;
        }

        bool ok = false;
        QString msg;
        switch (r) {
        case qsc::AdbProcess::AER_SUCCESS_EXEC:
            ok = true;
            break;
        case qsc::AdbProcess::AER_ERROR_MISSING_BINARY:
            msg = tr("adb bulunamadı");
            break;
        default:
            msg = lastLine(err.isEmpty() ? out : err);
            if (msg.isEmpty()) {
                msg = tr("adb hata verdi");
            }
            break;
        }

        if (ok && check == Check::OutputSuccess && !out.contains("Success")) {
            ok = false;
            msg = lastLine(out + "\n" + err);
        }
        if (ok && check == Check::Monkey
            && (out.contains("No activities found") || out.contains("monkey aborted") || err.contains("monkey aborted"))) {
            ok = false;
            msg = tr("uygulamanın açılabilir ekranı yok");
        }
        if (ok) {
            msg = lastLine(out);
            if (msg.isEmpty()) {
                msg = tr("tamam");
            }
        }
        proc->disconnect(this);
        finish(id, ok, msg);
    });

    emit jobChanged(id);
    proc->execute(job.serial, job.args);
}

void BatchAdb::finish(int id, bool ok, const QString &message)
{
    if (qsc::AdbProcess *proc = m_running.take(id)) {
        proc->deleteLater();
    }
    auto it = m_jobs.find(id);
    if (it != m_jobs.end()) {
        m_busySerials.remove(it->serial);
        it->status = ok ? Status::Success : Status::Failed;
        it->message = message;
        emit jobChanged(id);
        emit jobFinished(id);
    }
    schedule();
}
