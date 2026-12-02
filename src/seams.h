#pragma once

#include <QDateTime>
#include <QStringList>

struct Paths {
    QString home;
    QString runtime;
    QString cache;
    QString state;
    QString config;

    static Paths fromEnvironment() { return {}; }
};

class Clock
{
public:
    virtual ~Clock() = default;
    virtual QDateTime nowUtc() const = 0;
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

class QNetworkReply;
class QNetworkRequest;

class HttpClient
{
public:
    virtual ~HttpClient() = default;
    virtual QNetworkReply *get(const QNetworkRequest &request) = 0;
};
