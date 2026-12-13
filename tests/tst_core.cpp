#include "fakes.h"
#include "resourceids_cases.h"
#include "../src/atomicfile.h"
#include "../src/filelock.h"
#include <QDeadlineTimer>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QtTest>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr int lockIterations = 1000;
constexpr int childTimeoutMs = 5000;
const QByteArray partialWrite = "first chunk of replacement data";

void reportToParent(const char *message)
{
    std::puts(message);
    std::fflush(stdout);
}

class PausedSource final : public QIODevice
{
public:
    PausedSource() { open(ReadOnly | Unbuffered); }
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        if (offset < partialWrite.size()) {
            const qint64 count = qMin(maxSize, partialWrite.size() - offset);
            std::memcpy(data, partialWrite.constData() + offset, count);
            offset += count;
            return count;
        }

        // The first chunk has been returned. Keep the write in flight until SIGKILL.
        reportToParent("partial");
        std::getchar();
        return -1;
    }

    qint64 writeData(const char *, qint64) override { return -1; }

private:
    qint64 offset = 0;
};

QByteArray readChildLine(QProcess &child)
{
    const QDeadlineTimer deadline(childTimeoutMs);
    while (!child.canReadLine() && !deadline.hasExpired())
        if (!child.waitForReadyRead(deadline.remainingTime()))
            break;
    return child.readLine().trimmed();
}

bool sendChildByte(QProcess &child)
{
    return child.write("x", 1) == 1 && child.waitForBytesWritten(childTimeoutMs);
}
}

int runCoreChild(const QStringList &arguments)
{
    if (arguments.size() != 3)
        return 2;

    const QString path = arguments.at(2);
    if (arguments.at(1) == "--child-write") {
        PausedSource source;
        return AtomicFile::write(path, source) ? 0 : 1;
    }

    for (int iteration = 0; iteration < lockIterations; ++iteration) {
        if (std::getchar() != 'x'
            || FileLock(path, FileLock::Mode::Try).status() != FileLock::Status::Busy)
            return 1;
        reportToParent("busy");

        if (std::getchar() != 'x')
            return 1;
        {
            FileLock lock(path);
            if (lock.status() != FileLock::Status::Locked)
                return 1;
            reportToParent("locked");
            if (std::getchar() != 'x')
                return 1;
        }
        reportToParent("released");
    }
    return 0;
}

class CoreTests : public QObject
{
    Q_OBJECT

    quint32 propertySeed = defaultPropertySeed;

private slots:
    void initTestCase()
    {
        if (qEnvironmentVariableIsSet("AISLE_PROPERTY_SEED")) {
            const QByteArray value = qgetenv("AISLE_PROPERTY_SEED");
            const QRegularExpression decimal(R"(\A[0-9]+\z)");
            bool ok = false;
            propertySeed = value.toUInt(&ok, 10);
            QVERIFY2(ok && decimal.match(QString::fromLatin1(value)).hasMatch(),
                     "AISLE_PROPERTY_SEED must be a decimal unsigned 32-bit integer");
        }
        qInfo("AISLE_PROPERTY_SEED=%u", propertySeed);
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
        QVERIFY2(shortest.isNull(), qPrintable(failureDetail(propertySeed, shortest)));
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
        QVERIFY2(invalidBaseline.isNull(), qPrintable(failureDetail(propertySeed, invalidBaseline)));
        QVERIFY2(shortest.isNull(), qPrintable(failureDetail(propertySeed, shortest)));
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
        QVERIFY2(shortest.isNull(), qPrintable(failureDetail(propertySeed, shortest)));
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

    void tst_TST_04_1_writesCompletePrivateFileWithoutTemporaryFile()
    {
        TempHome home;
        QVERIFY(home.isValid());
        const QString path = home.paths.state + "/settings.json";
        const QByteArray data = QByteArray("prefix\0", 7) + QByteArray(256 * 1024, 'a') + "suffix";
        QVERIFY(AtomicFile::write(path, data));

        struct stat info{};
        QCOMPARE(::lstat(QFile::encodeName(path).constData(), &info), 0);
        QVERIFY(S_ISREG(info.st_mode));
        QCOMPARE(info.st_mode & 07777, 0600);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), data);
        QCOMPARE(QDir(home.paths.state).entryList(QDir::Files | QDir::Hidden),
                 QStringList{"settings.json"});
    }

    void tst_TST_04_2_sigkillPreservesPreviousTarget()
    {
        TempHome home;
        QVERIFY(home.isValid());
        const QString path = home.paths.state + "/settings.json";
        const QByteArray previous = "previous contents";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(previous), previous.size());
        file.close();

        QProcess child;
        const auto cleanup = qScopeGuard([&child] {
            if (child.state() != QProcess::NotRunning) {
                child.kill();
                child.waitForFinished(childTimeoutMs);
            }
        });
        child.start(QCoreApplication::applicationFilePath(), {"--child-write", path});
        QVERIFY(child.waitForStarted(childTimeoutMs));
        QCOMPARE(readChildLine(child), QByteArray("partial"));

        QFile sibling(path + ".tmp");
        QVERIFY(sibling.open(QIODevice::ReadOnly));
        QCOMPARE(sibling.readAll(), partialWrite);
        QVERIFY(child.state() == QProcess::Running);
        child.kill();
        QVERIFY(child.waitForFinished(childTimeoutMs));
        QCOMPARE(child.exitStatus(), QProcess::CrashExit);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), previous);
    }

    void tst_TST_04_3_excludesTwoProcessesOverThousandIterations()
    {
        TempHome home;
        QVERIFY(home.isValid());
        const QString path = home.paths.cache + "/fetch-state.lock";
        QProcess child;
        const auto cleanup = qScopeGuard([&child] {
            if (child.state() != QProcess::NotRunning) {
                child.kill();
                child.waitForFinished(childTimeoutMs);
            }
        });
        child.start(QCoreApplication::applicationFilePath(), {"--child-lock", path});
        QVERIFY(child.waitForStarted(childTimeoutMs));

        for (int iteration = 0; iteration < lockIterations; ++iteration) {
            {
                FileLock lock(path);
                QCOMPARE(lock.status(), FileLock::Status::Locked);
                QVERIFY(sendChildByte(child));
                QCOMPARE(readChildLine(child), QByteArray("busy"));
            }
            QVERIFY(sendChildByte(child));
            QCOMPARE(readChildLine(child), QByteArray("locked"));
            QCOMPARE(FileLock(path, FileLock::Mode::Try).status(), FileLock::Status::Busy);
            QVERIFY(sendChildByte(child));
            QCOMPARE(readChildLine(child), QByteArray("released"));
        }
        QVERIFY(child.state() == QProcess::NotRunning || child.waitForFinished(childTimeoutMs));
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QCOMPARE(child.exitCode(), 0);
    }

    void tst_TST_04_4_createsAndValidatesPrivateDirectories()
    {
        TempHome home;
        QVERIFY(home.isValid());
        const QString runtime = home.paths.runtime + "/aisle";
        QVERIFY(ensurePrivateDirectory(runtime));
        QVERIFY(ensurePrivateDirectory(runtime));

        const QString parent = home.paths.state + "/nested";
        const QString state = parent + "/aisle";
        QVERIFY(ensurePrivateDirectory(state, true));
        struct stat info{};
        for (const QString &path : {runtime, parent, state}) {
            QCOMPARE(::lstat(QFile::encodeName(path).constData(), &info), 0);
            QVERIFY(S_ISDIR(info.st_mode));
            QCOMPARE(info.st_mode & 07777, 0700);
            QCOMPARE(info.st_uid, ::getuid());
        }

        const QByteArray runtimePath = QFile::encodeName(runtime);
        QCOMPARE(::chmod(runtimePath.constData(), 0755), 0);
        QVERIFY(!ensurePrivateDirectory(runtime));
        QCOMPARE(::lstat(runtimePath.constData(), &info), 0);
        QCOMPARE(info.st_mode & 07777, 0755);

        const QByteArray link = QFile::encodeName(home.paths.runtime + "/alias");
        QCOMPARE(::symlink(QFile::encodeName(state).constData(), link.constData()), 0);
        QVERIFY(!ensurePrivateDirectory(QFile::decodeName(link)));
        QVERIFY(!ensurePrivateDirectory(home.paths.runtime + "/missing/aisle"));
    }
};

int runCoreTests(const QStringList &arguments)
{
    CoreTests tests;
    return QTest::qExec(&tests, arguments);
}

#include "tst_core.moc"
