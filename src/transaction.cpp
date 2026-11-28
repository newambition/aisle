#include "transaction.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <csignal>
#include <cerrno>

#include "steprunner.h"

namespace {

// A process that has exited but not been reaped still answers kill(pid, 0).
bool processAlive(qint64 pid) {
    if (pid <= 0)
        return true;
    if (::kill(pid_t(pid), 0) != 0 && errno == ESRCH)
        return false;
    QFile stat(QString("/proc/%1/stat").arg(pid));
    if (!stat.open(QIODevice::ReadOnly))
        return false;
    const QByteArray line = stat.readAll();
    const int close = line.lastIndexOf(')');
    return close < 0 || close + 2 >= line.size() || line.at(close + 2) != 'Z';
}

} // namespace

TransactionRunner::TransactionRunner(const QString &program, const QString &runtimeDirectory,
                                     const QString &historyPath, QObject *parent)
    : QObject(parent), m_program(program), m_runtimeDirectory(runtimeDirectory), m_historyPath(historyPath) {
    QDir().mkpath(m_runtimeDirectory);
    m_watcher.addPath(m_runtimeDirectory);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { checkCurrent(false); });
    // The directory watch is the fast path; the poll catches a step runner
    // that died without writing anything.
    m_poll.setInterval(500);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        if (m_current >= 0 && m_current < m_steps.size() && !processAlive(m_steps[m_current].pid))
            checkCurrent(true);
        else
            checkCurrent(false);
    });
    m_grace.setSingleShot(true);
    m_grace.setInterval(400);
    connect(&m_grace, &QTimer::timeout, this, [this] {
        checkCurrent(false);
        if (m_running && m_current >= 0 && m_steps[m_current].status == Step::Running)
            complete(Step::Unexpected);
    });
}

QString TransactionRunner::statusName(Step::Status status) {
    switch (status) {
    case Step::Pending: return "pending";
    case Step::Running: return "running";
    case Step::Succeeded: return "succeeded";
    case Step::Failed: return "failed";
    case Step::Unexpected: return "ended-unexpectedly";
    case Step::Cancelled: return "cancelled";
    case Step::Skipped: return "skipped";
    }
    return "pending";
}

bool TransactionRunner::parseStatus(const QByteArray &json, int *exitCode, int *signal) {
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.value("exit").isDouble()) {
        *exitCode = o.value("exit").toInt();
        *signal = 0;
        return true;
    }
    if (o.value("signal").isDouble()) {
        *exitCode = -1;
        *signal = o.value("signal").toInt();
        return true;
    }
    return false;
}

QVariantList TransactionRunner::steps() const {
    QVariantList list;
    for (int i = 0; i < m_steps.size(); ++i) {
        const Step &s = m_steps[i];
        list << QVariantMap{{"index", i},
                            {"kind", s.kind},
                            {"command", StepRunner::displayCommand(s.argv)},
                            {"packages", s.packages},
                            {"requiresSudo", s.requiresSudo},
                            {"status", statusName(s.status)},
                            {"exitCode", s.exitCode},
                            {"signal", s.signal}};
    }
    return list;
}

bool TransactionRunner::start(const QString &kind, const QVector<Step> &steps) {
    if (m_running || steps.isEmpty())
        return false;
    m_kind = kind;
    m_id = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    m_steps = steps;
    for (int i = 0; i < m_steps.size(); ++i) {
        m_steps[i].status = Step::Pending;
        m_steps[i].statusPath = QString("%1/%2-%3.json").arg(m_runtimeDirectory, m_id).arg(i);
        QFile::remove(m_steps[i].statusPath);
    }
    m_running = true;
    m_started = QDateTime::currentSecsSinceEpoch();
    emit runningChanged();
    launch(0);
    return true;
}

void TransactionRunner::launch(int index) {
    m_current = index;
    m_cancelRequested = false;
    Step &step = m_steps[index];
    step.status = Step::Running;
    step.pid = 0;
    // The status directory can be cleaned while Aisle runs; keep it there.
    QDir().mkpath(m_runtimeDirectory);
    if (!m_watcher.directories().contains(m_runtimeDirectory))
        m_watcher.addPath(m_runtimeDirectory);
    emit stepsChanged();
    QStringList arguments{"step", "--status", step.statusPath, "--"};
    arguments += step.argv;
    emit stepLaunch(index, m_program, arguments, StepRunner::displayCommand(step.argv));
    m_poll.start();
}

void TransactionRunner::stepStarted(int index, qint64 pid) {
    if (index == m_current && m_running)
        m_steps[index].pid = pid;
}

void TransactionRunner::stepSessionFinished(int index) {
    if (index != m_current || !m_running)
        return;
    checkCurrent(true);
}

void TransactionRunner::requestCancel() {
    if (m_running)
        m_cancelRequested = true;
}

void TransactionRunner::checkCurrent(bool sessionEnded) {
    if (!m_running || m_current < 0 || m_current >= m_steps.size())
        return;
    Step &step = m_steps[m_current];
    if (step.status != Step::Running)
        return;
    QFile file(step.statusPath);
    if (file.open(QIODevice::ReadOnly)) {
        int exitCode = -1, signal = 0;
        const bool ok = parseStatus(file.readAll(), &exitCode, &signal);
        file.close();
        if (ok) {
            QFile::remove(step.statusPath);
            step.exitCode = exitCode;
            step.signal = signal;
            if (signal == 0 && exitCode == 0)
                complete(Step::Succeeded);
            else
                complete(m_cancelRequested ? Step::Cancelled : Step::Failed);
            return;
        }
    }
    // The session is gone and no status file came: give the rename a moment,
    // then report the step as having ended unexpectedly.
    if (sessionEnded && !m_grace.isActive())
        m_grace.start();
}

void TransactionRunner::complete(Step::Status status) {
    m_grace.stop();
    m_steps[m_current].status = status;
    if (status == Step::Succeeded && m_current + 1 < m_steps.size()) {
        launch(m_current + 1);
        return;
    }
    for (int i = m_current + 1; i < m_steps.size(); ++i)
        m_steps[i].status = Step::Skipped;
    m_poll.stop();
    m_running = false;
    appendHistory();
    emit stepsChanged();
    emit runningChanged();
    emit finished(m_kind, status == Step::Succeeded);
}

void TransactionRunner::appendHistory() {
    // Commands and how they ended; never the terminal's output.
    QJsonArray steps;
    for (const Step &s : m_steps)
        steps << QJsonObject{{"argv", QJsonArray::fromStringList(s.argv)},
                             {"outcome", statusName(s.status)},
                             {"exit", s.exitCode},
                             {"signal", s.signal}};
    const QJsonObject entry{{"id", m_id},
                            {"kind", m_kind},
                            {"started", m_started},
                            {"finished", QDateTime::currentSecsSinceEpoch()},
                            {"steps", steps}};
    QDir().mkpath(QFileInfo(m_historyPath).absolutePath());
    QFile file(m_historyPath);
    if (file.open(QIODevice::Append))
        file.write(QJsonDocument(entry).toJson(QJsonDocument::Compact) + '\n');
}

void TransactionRunner::clear() {
    if (m_running)
        return;
    m_steps.clear();
    m_current = -1;
    emit stepsChanged();
    emit cleared();
}
