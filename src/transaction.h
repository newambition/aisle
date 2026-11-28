#pragma once

#include <QObject>
#include <QFileSystemWatcher>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVector>

// One supported-path command in a transaction.
struct Step {
    enum Status { Pending, Running, Succeeded, Failed, Unexpected, Cancelled, Skipped };

    QString kind; // "install", "install-aur", "remove", "update"
    QStringList argv; // as typed: {"omarchy-pkg-add", "firefox"}
    QStringList packages;
    bool requiresSudo = false;
    QString statusPath;
    Status status = Pending;
    int exitCode = -1, signal = 0;
    qint64 pid = 0;
};

// Runs a transaction's steps one after another in the shelf. The window
// starts each step's terminal when told to (stepLaunch), with Aisle's own
// binary as the step runner; the status file the runner writes says how the
// step ended.
class TransactionRunner : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList steps READ steps NOTIFY stepsChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QString kind READ kind NOTIFY runningChanged)
    Q_PROPERTY(int current READ current NOTIFY stepsChanged)

public:
    TransactionRunner(const QString &program, const QString &runtimeDirectory, const QString &historyPath,
                      QObject *parent = nullptr);

    QVariantList steps() const;
    bool running() const { return m_running; }
    QString kind() const { return m_kind; }
    int current() const { return m_current; }
    const QVector<Step> &stepList() const { return m_steps; }

    bool start(const QString &kind, const QVector<Step> &steps);

    // The window reports the terminal's process once it has started it, and
    // when qmltermwidget says the session finished (it doesn't always).
    Q_INVOKABLE void stepStarted(int index, qint64 pid);
    Q_INVOKABLE void stepSessionFinished(int index);
    // Ctrl+C itself goes to the terminal; this marks the step so a non-zero
    // exit reads as cancelled rather than failed.
    Q_INVOKABLE void requestCancel();
    // Forgets a finished transaction's steps (the shelf's terminals go too).
    Q_INVOKABLE void clear();

    static QString statusName(Step::Status status);
    // Parses {"exit": n} or {"signal": n}; false if it's neither.
    static bool parseStatus(const QByteArray &json, int *exitCode, int *signal);

signals:
    void stepsChanged();
    void runningChanged();
    void stepLaunch(int index, const QString &program, const QStringList &arguments, const QString &title);
    void finished(const QString &kind, bool succeeded);
    void cleared();

private:
    void launch(int index);
    void checkCurrent(bool sessionEnded);
    void complete(Step::Status status);
    void appendHistory();

    QString m_program, m_runtimeDirectory, m_historyPath, m_kind, m_id;
    QVector<Step> m_steps;
    int m_current = -1;
    bool m_running = false, m_cancelRequested = false;
    qint64 m_started = 0;
    QFileSystemWatcher m_watcher;
    QTimer m_poll, m_grace;
};
