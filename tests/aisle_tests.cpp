#include "resourceids_cases.h"
#include "fakes.h"
#include <QTcpSocket>
#include <QNetworkProxy>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

namespace {
bool writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}

class ScaffoldTests : public QObject
{
    Q_OBJECT

private slots:
    void tst_TST_01_1_propagatesSentinelFailure()
    {
        const QString root = QDir::currentPath();
        QTemporaryDir fixture;
        QVERIFY(fixture.isValid());
        QDir dir(fixture.path());
        QVERIFY(dir.mkdir("bin"));
        QVERIFY(dir.mkdir("tests"));
        QVERIFY(QFile::copy(root + "/bin/test", dir.filePath("bin/test")));
        QVERIFY(writeFile(dir.filePath("tests/aisle_tests.pro"), R"(
QT = core testlib
CONFIG += testcase
TARGET = aisle_tests
DESTDIR = $$PWD
SOURCES = aisle_tests.cpp
)"));

        const QByteArray testStart = R"(
#include <QtTest>
class Sentinel : public QObject {
    Q_OBJECT
private slots:
    void passing() { QVERIFY(true); }
)";
        const QByteArray testEnd = R"(
};
QTEST_GUILESS_MAIN(Sentinel)
#include "aisle_tests.moc"
)";
        const QString source = dir.filePath("tests/aisle_tests.cpp");
        QVERIFY(writeFile(source, testStart + "void failing() { QFAIL(\"sentinel failure\"); }\n" + testEnd));

        QProcess test;
        test.setWorkingDirectory(fixture.path());
        test.setProcessChannelMode(QProcess::MergedChannels);
        test.start(dir.filePath("bin/test"), {});
        QVERIFY(test.waitForFinished(120000));
        QCOMPARE(test.exitStatus(), QProcess::NormalExit);
        const QByteArray redOutput = test.readAll();
        QVERIFY2(redOutput.contains("Sentinel::failing()") && redOutput.contains("sentinel failure"),
                 redOutput.constData());
        QVERIFY(test.exitCode() != 0);

        QVERIFY(writeFile(source, testStart + testEnd));
        test.start(dir.filePath("bin/test"), {});
        QVERIFY(test.waitForFinished(120000));
        QCOMPARE(test.exitStatus(), QProcess::NormalExit);
        const QByteArray greenOutput = test.readAll();
        QVERIFY2(greenOutput.contains("Sentinel::passing()") && !greenOutput.contains("Sentinel::failing()"),
                 greenOutput.constData());
        QCOMPARE(test.exitCode(), 0);
    }

    void tst_TST_01_2_exportsOffscreenPlatform()
    {
        QCOMPARE(qgetenv("QT_QPA_PLATFORM"), QByteArray("offscreen"));
    }

    void tst_TST_01_3_buildsWithQmakeAndMake()
    {
        const QString root = QDir::currentPath();
        QTemporaryDir fixture;
        QVERIFY(fixture.isValid());
        QDir dir(fixture.path());
        QVERIFY(dir.mkdir("bin"));
        QVERIFY(dir.mkdir("src"));
        QVERIFY(QFile::copy(root + "/bin/build", dir.filePath("bin/build")));
        QVERIFY(QFile::copy(root + "/aisle.pro", dir.filePath("aisle.pro")));
        for (const QString &file : QDir(root + "/src").entryList(QDir::Files))
            QVERIFY(QFile::copy(root + "/src/" + file, dir.filePath("src/" + file)));

        QProcess build;
        build.setWorkingDirectory(fixture.path());
        build.setProcessChannelMode(QProcess::MergedChannels);
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("PS4", "+ ");
        build.setProcessEnvironment(environment);
        build.start("/bin/bash", {"-x", dir.filePath("bin/build")});
        QVERIFY(build.waitForFinished(120000));
        QCOMPARE(build.exitStatus(), QProcess::NormalExit);
        const QString log = QString::fromLocal8Bit(build.readAll());
        QVERIFY2(build.exitCode() == 0, qPrintable(log));

        QStringList tools;
        const QRegularExpression command(R"(^\+ ([^\s]+))");
        const QStringList housekeeping{"set", "cd", "mkdir"};
        for (const QString &line : log.split('\n')) {
            const auto match = command.match(line);
            if (!match.hasMatch())
                continue;
            const QString tool = match.captured(1);
            if (!housekeeping.contains(tool) && !tool.startsWith("root="))
                tools.append(tool);
        }
        QCOMPARE(tools, (QStringList{"qmake6", "make"}));
        QVERIFY(QFileInfo(dir.filePath("build/aisle")).isExecutable());
    }

    void tst_TST_01_4_configuresMaterialGui()
    {
        const QByteArray main = readFile("src/main.cpp");
        QVERIFY(main.contains("QGuiApplication app("));
        QVERIFY(!main.contains("QApplication"));
        QVERIFY(main.contains("app.setDesktopFileName(\"aisle\")"));
        QVERIFY(main.contains("QQuickStyle::setStyle(\"Material\")"));
        QVERIFY(readFile("src/Main.qml").contains("Material.theme: Material.Dark"));
    }

    void tst_TST_02_1_scriptsProcessesAndRecordsArgv()
    {
        FakeProcessRunner runner;
        runner.enqueue({"first\n", "diagnostic\n", 2});
        runner.enqueue({QByteArray("bytes\0here", 10), {}, 0});
        const QStringList first{"expac", "-S", "-l", QString(QChar(0x1e)),
                                QStringLiteral("%n\x1f%v")};
        const QStringList second{"program", "with spaces", "", "$literal;arg"};

        const ProcessResult one = runner.run(first, 1000);
        const ProcessResult two = runner.run(second, 2000);
        QCOMPARE(one.stdoutBytes, QByteArray("first\n"));
        QCOMPARE(one.stderrBytes, QByteArray("diagnostic\n"));
        QCOMPARE(one.exitCode, 2);
        QCOMPARE(two.stdoutBytes, QByteArray("bytes\0here", 10));
        QCOMPARE(two.stderrBytes, QByteArray());
        QCOMPARE(two.exitCode, 0);
        QCOMPARE(runner.calls, (QList<QStringList>{first, second}));
    }

    void tst_TST_02_2_servesScriptedHttpResponses()
    {
        FakeHttpServer server;
        server.enqueue({200, {{"ETag", "\"a\""}}, "catalogue"});
        server.enqueue({429, {{"Retry-After", "3600"}}, "wait", 40});
        server.enqueue({200, {}, "incomplete", 0, 3});
        QVERIFY(server.listen());

        const auto request = [&server](QTcpSocket &socket) {
            socket.setProxy(QNetworkProxy::NoProxy);
            socket.connectToHost(QHostAddress::LocalHost, server.port());
            QTRY_COMPARE(socket.state(), QAbstractSocket::ConnectedState);
            const QByteArray get = "GET /catalogue HTTP/1.1\r\nHost: localhost\r\n\r\n";
            QCOMPARE(socket.write(get), get.size());
        };

        QTcpSocket first;
        request(first);
        QTRY_COMPARE(server.requestCount(), 1);
        QTRY_COMPARE(first.state(), QAbstractSocket::UnconnectedState);
        const QByteArray good = first.readAll();
        QVERIFY(good.startsWith("HTTP/1.1 200 "));
        QVERIFY(good.contains("\r\nETag: \"a\"\r\n"));
        QCOMPARE(good.mid(good.indexOf("\r\n\r\n") + 4), QByteArray("catalogue"));

        QTcpSocket second;
        request(second);
        QTRY_COMPARE(server.requestCount(), 2);
        QCOMPARE(second.bytesAvailable(), 0);
        QCOMPARE(server.pendingResponseCount(), 1);
        server.advance(39);
        QCOMPARE(server.pendingResponseCount(), 1);
        QCOMPARE(second.bytesAvailable(), 0);
        server.advance(1);
        QCOMPARE(server.pendingResponseCount(), 0);
        QTRY_COMPARE(second.state(), QAbstractSocket::UnconnectedState);
        const QByteArray delayed = second.readAll();
        QVERIFY(delayed.startsWith("HTTP/1.1 429 "));
        QVERIFY(delayed.contains("\r\nRetry-After: 3600\r\n"));
        QCOMPARE(delayed.mid(delayed.indexOf("\r\n\r\n") + 4), QByteArray("wait"));

        QTcpSocket third;
        request(third);
        QTRY_COMPARE(server.requestCount(), 3);
        QTRY_COMPARE(third.state(), QAbstractSocket::UnconnectedState);
        const QByteArray truncated = third.readAll();
        QVERIFY(truncated.startsWith("HTTP/1.1 200 "));
        QVERIFY(truncated.contains("\r\nContent-Length: 10\r\n"));
        QCOMPARE(truncated.mid(truncated.indexOf("\r\n\r\n") + 4), QByteArray("inc"));
    }

    void tst_TST_02_3_controlsTimeAndIsolatesPaths()
    {
        const auto start = QDateTime::fromString("2026-11-28T09:14:03Z", Qt::ISODate);
        ManualClock clock(start);
        QCOMPARE(clock.nowUtc(), start);
        QCOMPARE(clock.nowUtc(), start);
        clock.advance(250);
        QCOMPARE(clock.nowUtc(), start.addMSecs(250));
        QCOMPARE(clock.nowUtc(), start.addMSecs(250));

        QStringList roots;
        const TempHome other;
        QVERIFY(other.isValid());
        {
            const TempHome fake;
            QVERIFY(fake.isValid());
            const Paths &paths = fake.paths;
            roots = {paths.home, paths.runtime, paths.cache, paths.state, paths.config};
            const Paths &different = other.paths;
            const QStringList otherRoots{different.home, different.runtime, different.cache,
                                         different.state, different.config};
            const Paths real = Paths::fromEnvironment();
            const QStringList liveRoots{real.home, real.runtime, real.cache, real.state, real.config};
            QCOMPARE(QSet<QString>(roots.begin(), roots.end()).size(), roots.size());
            for (const QString &root : roots) {
                QVERIFY(QFileInfo(root).isDir());
                QVERIFY(!otherRoots.contains(root));
                QVERIFY(!liveRoots.contains(root));
            }
            QVERIFY(writeFile(paths.home + "/marker", "owned by the test"));
        }
        for (const QString &root : roots)
            QVERIFY(!QFileInfo::exists(root));
        QVERIFY(QFileInfo(other.paths.home).isDir());
    }

    void tst_TST_02_4_limitsNetworkManagerToHttpClient()
    {
        const QDir source("src");
        QStringList locations;
        for (const QString &file : source.entryList({"*.cpp", "*.h", "*.qml"}, QDir::Files)) {
            if (readFile(source.filePath(file)).contains("QNetworkAccessManager"))
                locations.append(file);
        }
        QCOMPARE(locations, QStringList{"httpclient.cpp"});
    }

    void tst_TST_03_1_acceptsGeneratedPackageNames()
    {
        QRandomGenerator random(propertySeed);
        QString shortest;
        for (int i = 0; i < propertyCases; ++i) {
            const QString name = packageName(random, 1 + i % 255);
            if (!ResourceIds::isValidPackageName(name))
                shortenFailure(shortest, name);
        }
        QVERIFY2(shortest.isNull(), qPrintable(failureDetail(shortest)));
    }

    void tst_TST_03_2_rejectsGeneratedNameMutations()
    {
        QRandomGenerator random(propertySeed);
        QString invalidBaseline;
        QString shortest;
        for (int i = 0; i < propertyCases; ++i) {
            const QString baseline = packageName(random, 1 + i % 254);
            const QString name = nameMutation(random, i % 8, baseline);
            if (!ResourceIds::isValidPackageName(baseline))
                shortenFailure(invalidBaseline, baseline);
            if (ResourceIds::isValidPackageName(name))
                shortenFailure(shortest, name);
        }
        QVERIFY2(invalidBaseline.isNull(), qPrintable(failureDetail(invalidBaseline)));
        QVERIFY2(shortest.isNull(), qPrintable(failureDetail(shortest)));
    }

    void tst_TST_03_3_roundTripsGeneratedResourceIds()
    {
        using namespace ResourceIds;
        QRandomGenerator random(propertySeed);
        const QStringList repos{"omarchy", "core", "extra", "multilib", "aur"};
        const auto start = QDateTime::fromString("2026-01-01T00:00:00Z", Qt::ISODate);
        QString shortest;
        for (int i = 0; i < propertyCases; ++i) {
            const QString repo = repos.at(random.bounded(5));
            const QString name = packageName(random, 1 + i % 255);
            const QString action = random.bounded(2) == 0 ? "install" : "remove";
            const QString time = start.addSecs(random.bounded(86400 * 365)).toString("yyyyMMdd'T'HHmmss'Z'");
            const QString nonce = QString("%1").arg(random.bounded(65536), 4, 16, QChar('0'));
            const QString index = QString::number(random.bounded(1, 1000000));
            const QString package = "pkg:" + repo + "/" + name;
            const QString queue = "q:" + action + ":" + package;
            const QString transaction = "tx-" + time + "-" + nonce;
            const QString step = transaction + "-" + index;
            if (formatPackage(repo, name) != package || parsePackage(package) != QStringList{repo, name})
                shortenFailure(shortest, package);
            if (formatQueueItem(action, package) != queue || parseQueueItem(queue) != QStringList{action, package})
                shortenFailure(shortest, queue);
            if (formatTransaction(time, nonce) != transaction || parseTransaction(transaction) != QStringList{time, nonce})
                shortenFailure(shortest, transaction);
            if (formatStep(transaction, index) != step || parseStep(step) != QStringList{transaction, index})
                shortenFailure(shortest, step);
        }
        QVERIFY2(shortest.isNull(), qPrintable(failureDetail(shortest)));
    }

    void tst_TST_03_4_generatesTransactionIdFromUtcClock()
    {
        const ManualClock clock(QDateTime::fromString("2026-11-28T00:14:03+02:00", Qt::ISODate));
        const QString id = ResourceIds::generateTransaction(clock);
        const QRegularExpression pattern(R"(^tx-\d{8}T\d{6}Z-[0-9a-f]{4}$)");
        QVERIFY(pattern.match(id).hasMatch());
        QVERIFY(id.startsWith("tx-20261127T221403Z-"));
    }

    void tst_TST_03_5_rejectsReservedPluginPrefix()
    {
        QCOMPARE(ResourceIds::parsePlugin("aisle"), QString("aisle"));
        QCOMPARE(ResourceIds::formatPlugin("aisle"), QString("aisle"));
        QVERIFY(ResourceIds::parsePlugin("omarchy.aisle").isEmpty());
        QVERIFY(ResourceIds::formatPlugin("omarchy.aisle").isEmpty());
    }
};

QTEST_GUILESS_MAIN(ScaffoldTests)
#include "aisle_tests.moc"
