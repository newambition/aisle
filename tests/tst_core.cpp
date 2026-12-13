#include "fakes.h"
#include "resourceids_cases.h"
#include <QRegularExpression>
#include <QtTest>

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
};

int runCoreTests(const QStringList &arguments)
{
    CoreTests tests;
    return QTest::qExec(&tests, arguments);
}

#include "tst_core.moc"
