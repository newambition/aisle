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
};

QTEST_GUILESS_MAIN(ScaffoldTests)
#include "aisle_tests.moc"
