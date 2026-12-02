#pragma once

#include <QDateTime>
#include <QDir>
#include <QStringList>

struct Paths {
    QString home;
    QString runtime;
    QString cache;
    QString state;
    QString config;

    static Paths fromEnvironment()
    {
        const QString home = QDir::homePath();
        const auto root = [](const char *variable, const QString &fallback = {}) {
            const QString value = qEnvironmentVariable(variable);
            return value.startsWith('/') ? value : fallback;
        };
        return {home, root("XDG_RUNTIME_DIR"), root("XDG_CACHE_HOME", home + "/.cache"),
                root("XDG_STATE_HOME", home + "/.local/state"),
                root("XDG_CONFIG_HOME", home + "/.config")};
    }
};

class Clock
{
public:
    virtual ~Clock() = default;
    virtual QDateTime nowUtc() const = 0;
};

class SystemClock final : public Clock
{
public:
    QDateTime nowUtc() const override { return QDateTime::currentDateTimeUtc(); }
};

struct ProcessResult {
    QByteArray stdoutBytes;
    QByteArray stderrBytes;
    int exitCode = -1;
};

class ProcessRunner
{
public:
    virtual ~ProcessRunner() = default;
    virtual ProcessResult run(const QStringList &argv, int timeoutMs) = 0;
};
