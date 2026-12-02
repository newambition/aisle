#pragma once

#include "../src/seams.h"
#include <QQueue>
#include <QTcpServer>
#include <QTemporaryDir>

class FakeProcessRunner final : public ProcessRunner
{
public:
    void enqueue(ProcessResult) {}
    ProcessResult run(const QStringList &, int) override { return {}; }
    QList<QStringList> calls;
};

class ManualClock final : public Clock
{
public:
    explicit ManualClock(QDateTime) {}
    QDateTime nowUtc() const override { return {}; }
    void advance(qint64) {}
};

class TempHome
{
public:
    bool isValid() const { return false; }
    Paths paths;
};

class FakeHttpServer
{
public:
    struct Response {
        int status;
        QList<QPair<QByteArray, QByteArray>> headers;
        QByteArray body;
        qint64 delayMs = 0;
        qsizetype bytesToSend = -1;
    };

    bool listen() { return false; }
    quint16 port() const { return 0; }
    void enqueue(Response) {}
    void advance(qint64) {}
    qsizetype requestCount() const { return 0; }
    qsizetype pendingResponseCount() const { return 0; }
};
