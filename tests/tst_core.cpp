#include "fakes.h"
#include "resourceids_cases.h"
#include "../src/atomicfile.h"
#include "../src/errors.h"
#include "../src/filelock.h"
#include <QDeadlineTimer>
#include <QHash>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QtTest>
#include <algorithm>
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

struct ContractCode {
    QString code;
    QString warning;
    QString message;
    QString retry;
    QString delay;
};

QList<ContractCode> contractCodes()
{
    QFile file("docs/contracts.md");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString contracts = QString::fromUtf8(file.readAll());
    const qsizetype start = contracts.indexOf("\n## 6. Error model\n");
    const qsizetype end = contracts.indexOf("\n## 7.", start);
    if (start < 0 || end <= start)
        return {};
    const QRegularExpression row(
        "^\\| `([EW]_[A-Z_]+)` \\| (?:(\\([^)]*\\)) )?\"([^\"]+)\" \\| ([^|]+) \\| ([^|]+) \\|",
        QRegularExpression::MultilineOption);
    QList<ContractCode> rows;
    for (const auto &match : row.globalMatch(contracts.mid(start, end - start))) {
        rows.append({match.captured(1), match.captured(2), match.captured(3),
                     match.captured(4).trimmed(), match.captured(5).trimmed()});
    }
    return rows;
}

const auto errorTestTime = QDateTime::fromString("2026-11-28T09:14:03Z", Qt::ISODate);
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

    void tst_TST_05_1_matchesEveryContractCode()
    {
        using namespace Errors;
        const auto rows = contractCodes();
        QCOMPARE(rows.size(), 35);
        const auto &table = definitions();
        QCOMPARE(table.size(), rows.size());
        const QHash<QString, Retry> retryValues{
            {"no", Retry::No}, {"yes", Retry::Yes}, {"after user action", Retry::AfterUserAction},
            {"—", Retry::NotApplicable}};
        const QHash<QString, Delay> delayRules{
            {"—", Delay::None}, {"until oldest download + 86400", Delay::DownloadBudget},
            {"until `suspended_until[host]`", Delay::HostSuspended}, {"`60 − elapsed`", Delay::Recheck}};

        const ManualClock clock(errorTestTime);
        QSet<QString> seen;
        for (const auto &row : rows) {
            QVERIFY2(!seen.contains(row.code), qPrintable(row.code));
            seen.insert(row.code);
            const auto entry = std::find_if(table.cbegin(), table.cend(), [&row](const Definition &value) {
                return row.code == QLatin1StringView(value.code);
            });
            QVERIFY2(entry != table.cend(), qPrintable(row.code));
            QCOMPARE(QString::fromUtf8(entry->messageTemplate), row.message);
            QVERIFY2(retryValues.contains(row.retry), qPrintable(row.code));
            QCOMPARE(entry->retry, retryValues.value(row.retry));
            const Kind kind = row.warning.isEmpty() ? Kind::Error
                : row.warning == "(warning, stderr only)" ? Kind::StderrWarning : Kind::Warning;
            QCOMPARE(entry->kind, kind);

            bool numeric = false;
            const int seconds = row.delay.toInt(&numeric);
            QVERIFY2(numeric || delayRules.contains(row.delay), qPrintable(row.code));
            QCOMPARE(entry->delay, numeric ? Delay::Fixed : delayRules.value(row.delay));
            if (numeric)
                QCOMPARE(entry->fixedDelaySeconds, seconds);

            QStringList arguments;
            QString rendered = row.message;
            for (int i = 1; i <= 9; ++i) {
                const QString token = "%" + QString::number(i);
                if (row.message.contains(token)) {
                    const QString argument = "<value-" + QString::number(i) + ">";
                    arguments.append(argument);
                    rendered.replace(token, argument);
                }
            }
            QCOMPARE(entry->argumentCount, arguments.size());
            const auto report = make(row.code, clock, arguments, {}, errorTestTime);
            QVERIFY2(report.has_value(), qPrintable(row.code));
            QCOMPARE(report->message, rendered);
            QCOMPARE(report->retryable, row.retry == "yes");
            if (numeric) {
                QVERIFY2(report->retryAfterSeconds.has_value(), qPrintable(row.code));
                QCOMPARE(*report->retryAfterSeconds, seconds);
            } else if (row.delay == "—") {
                QVERIFY2(!report->retryAfterSeconds.has_value(), qPrintable(row.code));
            }
        }

        QVERIFY(!make(u"E_UNKNOWN", clock));
        QVERIFY(!make(u"E_INVALID_NAME", clock));
        const auto literal = make(u"E_REVIEW_FETCH", clock, {"literal %2", "failure"});
        QVERIFY(literal.has_value());
        QCOMPARE(literal->message, "Couldn't fetch literal %2's build files: failure.");
    }

    void tst_TST_05_2_roundTripsAndValidatesEnvelope()
    {
        using namespace Errors;
        const Report example{
            "E_DOWNLOAD_BUDGET",
            "AUR data was downloaded 12 times in the last 24 h. Using data from 3 h ago.",
            true, 5400, {{"downloads_24h", 12}}};
        const QJsonObject expected{{"error", QJsonObject{
            {"code", example.code}, {"message", example.message},
            {"retryable", true}, {"retry_after_s", 5400}, {"details", example.details}}}};

        const auto encoded = toEnvelope(example);
        QVERIFY(encoded.has_value());
        QCOMPARE(*encoded, expected);
        const QByteArray wire = QJsonDocument(*encoded).toJson(QJsonDocument::Compact);
        const auto decoded = fromEnvelope(QJsonDocument::fromJson(wire).object());
        QVERIFY(decoded.has_value());
        QCOMPARE(decoded->code, example.code);
        QCOMPARE(decoded->message, example.message);
        QCOMPARE(decoded->retryable, example.retryable);
        QVERIFY(decoded->retryAfterSeconds.has_value());
        QCOMPARE(*decoded->retryAfterSeconds, 5400);
        QCOMPARE(decoded->details, example.details);

        const ManualClock clock(errorTestTime);
        const auto transaction = make(u"E_TX_RUNNING", clock);
        QVERIFY(transaction.has_value());
        const auto noDelay = toEnvelope(*transaction);
        QVERIFY(noDelay.has_value());
        const auto error = noDelay->value("error").toObject();
        QCOMPARE(error.value("retryable"), QJsonValue(true));
        QCOMPARE(error.value("retry_after_s"), QJsonValue(QJsonValue::Null));
        const auto noDelayDecoded = fromEnvelope(*noDelay);
        QVERIFY(noDelayDecoded.has_value());
        QVERIFY(!noDelayDecoded->retryAfterSeconds.has_value());

        const QJsonObject fields = expected.value("error").toObject();
        for (const auto &key : fields.keys()) {
            auto missing = fields;
            missing.remove(key);
            QVERIFY2(!fromEnvelope({{"error", missing}}), qPrintable(key));
        }
        for (const QJsonValue &invalidDelay : {QJsonValue(1.5), QJsonValue(-1), QJsonValue("5400")}) {
            auto invalid = fields;
            invalid.insert("retry_after_s", invalidDelay);
            QVERIFY(!fromEnvelope({{"error", invalid}}));
        }
        auto invalid = fields;
        invalid.insert("retryable", "true");
        QVERIFY(!fromEnvelope({{"error", invalid}}));
        invalid = fields;
        invalid.insert("details", QJsonValue(QJsonValue::Null));
        QVERIFY(!fromEnvelope({{"error", invalid}}));
        invalid = fields;
        invalid.insert("code", "E_UNKNOWN");
        QVERIFY(!fromEnvelope({{"error", invalid}}));
    }

    void tst_TST_05_3_mapsAllCliExitCodes()
    {
        const auto rows = contractCodes();
        QCOMPARE(rows.size(), 35);
        for (const auto &row : rows) {
            for (int current : {0, 1, 42}) {
                const int expected = row.code.startsWith("E_") ? 1 : current;
                QCOMPARE(Errors::cliExitCode(row.code, current), expected);
            }
        }
    }

    void tst_TST_05_4_userActionIsNotRetryable()
    {
        const ManualClock clock(errorTestTime);
        const auto report = Errors::make(u"E_REVIEW_REQUIRED", clock, {"obsidian-bin"});
        QVERIFY(report.has_value());
        QCOMPARE(report->message, "Review obsidian-bin's build files first.");
        const auto envelope = Errors::toEnvelope(*report);
        QVERIFY(envelope.has_value());
        const QJsonObject error = envelope->value("error").toObject();
        QCOMPARE(error.value("retryable"), QJsonValue(false));
        QCOMPARE(error.value("retry_after_s"), QJsonValue(QJsonValue::Null));
    }

    void tst_TST_05_5_computesRuleBasedDelaysFromClock()
    {
        ManualClock clock(errorTestTime);
        const auto oldestDownload = errorTestTime.addSecs(-81000);
        const auto suspendedUntil = errorTestTime.addSecs(43);
        const auto lastRecheck = errorTestTime.addSecs(-17);
        const auto verifyDelay = [&](QStringView code, const QStringList &arguments,
                                     const QDateTime &reference, qint64 expected) {
            const auto report = Errors::make(code, clock, arguments, {}, reference);
            QVERIFY2(report.has_value(), qPrintable(code.toString()));
            const auto envelope = Errors::toEnvelope(*report);
            QVERIFY(envelope.has_value());
            QCOMPARE(envelope->value("error").toObject().value("retry_after_s"), QJsonValue(expected));
        };

        verifyDelay(u"E_DOWNLOAD_BUDGET", {"3 h"}, oldestDownload, 5400);
        verifyDelay(u"E_HOST_SUSPENDED", {"aur.archlinux.org", "1"}, suspendedUntil, 43);
        verifyDelay(u"E_RECHECK_TOO_SOON", {"17", "43"}, lastRecheck, 43);
        clock.advance(43000);
        verifyDelay(u"E_DOWNLOAD_BUDGET", {"3 h"}, oldestDownload, 5357);
        verifyDelay(u"E_HOST_SUSPENDED", {"aur.archlinux.org", "0"}, suspendedUntil, 0);
        verifyDelay(u"E_RECHECK_TOO_SOON", {"60", "0"}, lastRecheck, 0);
        clock.advance(5400000);
        verifyDelay(u"E_DOWNLOAD_BUDGET", {"4 h"}, oldestDownload, 0);
        QVERIFY(!Errors::make(u"E_DOWNLOAD_BUDGET", clock, {"4 h"}));
    }

    void tst_TST_05_6_rejectsWarningsInErrorEnvelopes()
    {
        const ManualClock clock(errorTestTime);
        const auto valid = Errors::make(u"E_INVALID_NAME", clock, {"-"});
        QVERIFY(valid.has_value());
        QVERIFY(Errors::toEnvelope(*valid).has_value());

        for (const auto code : {u"W_DUMP_STALE", u"W_THEME_FALLBACK"}) {
            const QStringList arguments = QStringView(code) == u"W_DUMP_STALE"
                ? QStringList{"3 h"} : QStringList{};
            const auto warning = Errors::make(code, clock, arguments);
            QVERIFY(warning.has_value());
            QVERIFY(!Errors::toEnvelope(*warning));
            const QJsonObject fields{{"code", warning->code}, {"message", warning->message},
                                     {"retryable", false}, {"retry_after_s", QJsonValue::Null},
                                     {"details", QJsonObject{}}};
            QVERIFY(!Errors::fromEnvelope({{"error", fields}}));
        }
    }
};

int runCoreTests(const QStringList &arguments)
{
    CoreTests tests;
    return QTest::qExec(&tests, arguments);
}

#include "tst_core.moc"
