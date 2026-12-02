#pragma once

#include "../src/seams.h"
#include <QPointer>
#include <QQueue>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <utility>

class FakeProcessRunner final : public ProcessRunner
{
public:
    void enqueue(ProcessResult response) { responses.enqueue(std::move(response)); }

    ProcessResult run(const QStringList &argv, int) override
    {
        calls.append(argv);
        return responses.isEmpty() ? ProcessResult{} : responses.dequeue();
    }

    QList<QStringList> calls;

private:
    QQueue<ProcessResult> responses;
};

class ManualClock final : public Clock
{
public:
    explicit ManualClock(QDateTime start) : now(start.toUTC()) {}
    QDateTime nowUtc() const override { return now; }
    void advance(qint64 milliseconds) { now = now.addMSecs(milliseconds); }

private:
    QDateTime now;
};

class TempHome
{
public:
    TempHome()
    {
        if (!directory.isValid())
            return;

        for (const char *name : {"home", "runtime", "cache", "state", "config"}) {
            if (!QDir(directory.path()).mkdir(name, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
                return;
        }

        paths = {directory.filePath("home"), directory.filePath("runtime"),
                 directory.filePath("cache"), directory.filePath("state"),
                 directory.filePath("config")};
    }

    bool isValid() const { return !paths.home.isEmpty(); }
    Paths paths;

private:
    QTemporaryDir directory;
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

    FakeHttpServer();
    bool listen() { return server.listen(QHostAddress::LocalHost); }
    quint16 port() const { return server.serverPort(); }
    void enqueue(Response response) { responses.enqueue(std::move(response)); }
    void advance(qint64 milliseconds);
    qsizetype requestCount() const { return requests; }
    qsizetype pendingResponseCount() const { return pending.size(); }

private:
    struct Pending {
        QPointer<QTcpSocket> connection;
        Response response;
        qint64 dueMs;
    };

    static void send(QTcpSocket *socket, const Response &response);

    QTcpServer server;
    QQueue<Response> responses;
    QList<Pending> pending;
    qsizetype requests = 0;
    qint64 elapsedMs = 0;
};
