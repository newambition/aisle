#include "resourceids.h"
#include "seams.h"

#include <QRegularExpression>
#include <QRandomGenerator>

namespace ResourceIds {
namespace {
QString statusPrefix(const QString &runtimeDir)
{
    if (!runtimeDir.startsWith('/') || runtimeDir.contains(QChar::Null))
        return {};
    return QDir(runtimeDir).filePath("aisle/");
}
}

bool isValidPackageName(const QString &name)
{
    static const QRegularExpression pattern(R"(\A[A-Za-z0-9@_+][A-Za-z0-9@._+-]{0,254}\z)");
    return pattern.match(name).hasMatch();
}

QStringList parsePackage(const QString &id)
{
    const auto slash = id.indexOf('/');
    if (!id.startsWith("pkg:") || slash < 4)
        return {};
    const QString repo = id.mid(4, slash - 4);
    const QString name = id.mid(slash + 1);
    static const QStringList repos{"omarchy", "core", "extra", "multilib", "aur"};
    if (!repos.contains(repo) || !isValidPackageName(name))
        return {};
    return {repo, name};
}

QString formatPackage(const QString &repo, const QString &name)
{
    const QString id = "pkg:" + repo + '/' + name;
    return parsePackage(id).isEmpty() ? QString() : id;
}

QString parseListing(const QString &id)
{
    static const QRegularExpression rich(R"(\A[A-Za-z0-9._-]+\z)");
    return rich.match(id).hasMatch() || !parsePackage(id).isEmpty() ? id : QString();
}

QString formatListing(const QString &id)
{
    return parseListing(id);
}

QStringList parseQueueItem(const QString &id)
{
    const auto colon = id.indexOf(':', 2);
    if (!id.startsWith("q:") || colon < 2)
        return {};
    const QString action = id.mid(2, colon - 2);
    const QString package = id.mid(colon + 1);
    if ((action != "install" && action != "remove") || parsePackage(package).isEmpty())
        return {};
    return {action, package};
}

QString formatQueueItem(const QString &action, const QString &packageId)
{
    const QString id = "q:" + action + ':' + packageId;
    return parseQueueItem(id).isEmpty() ? QString() : id;
}

QStringList parseTransaction(const QString &id)
{
    static const QRegularExpression pattern(R"(\Atx-([0-9]{8}T[0-9]{6}Z)-([0-9a-f]{4})\z)");
    const auto match = pattern.match(id);
    return match.hasMatch() ? QStringList{match.captured(1), match.captured(2)} : QStringList();
}

QString formatTransaction(const QString &utcStamp, const QString &nonce)
{
    const QString id = "tx-" + utcStamp + '-' + nonce;
    return parseTransaction(id).isEmpty() ? QString() : id;
}

QString generateTransaction(const Clock &clock)
{
    const QString stamp = clock.nowUtc().toUTC().toString("yyyyMMdd'T'HHmmss'Z'");
    const QString nonce = QString("%1").arg(QRandomGenerator::global()->bounded(65536), 4, 16, QChar('0'));
    return formatTransaction(stamp, nonce);
}

QStringList parseStep(const QString &id)
{
    const auto dash = id.lastIndexOf('-');
    if (dash < 0)
        return {};
    const QString transaction = id.left(dash);
    const QString index = id.mid(dash + 1);
    static const QRegularExpression positiveDecimal(R"(\A[1-9][0-9]*\z)");
    if (parseTransaction(transaction).isEmpty() || !positiveDecimal.match(index).hasMatch())
        return {};
    return {transaction, index};
}

QString formatStep(const QString &transactionId, const QString &index)
{
    const QString id = transactionId + '-' + index;
    return parseStep(id).isEmpty() ? QString() : id;
}

QString parseStatusFile(const QString &runtimeDir, const QString &path)
{
    const QString prefix = statusPrefix(runtimeDir);
    if (prefix.isEmpty() || !path.startsWith(prefix) || !path.endsWith(".json"))
        return {};
    const QString step = path.mid(prefix.size(), path.size() - prefix.size() - 5);
    return parseStep(step).isEmpty() ? QString() : step;
}

QString formatStatusFile(const QString &runtimeDir, const QString &stepId)
{
    const QString prefix = statusPrefix(runtimeDir);
    return prefix.isEmpty() || parseStep(stepId).isEmpty() ? QString() : prefix + stepId + ".json";
}

QString parseAurReview(const QString &name)
{
    return isValidPackageName(name) ? name : QString();
}

QString formatAurReview(const QString &name)
{
    return parseAurReview(name);
}

QString parseAurCommit(const QString &commit)
{
    static const QRegularExpression pattern(R"(\A[0-9a-f]{40}\z)");
    return pattern.match(commit).hasMatch() ? commit : QString();
}

QString formatAurCommit(const QString &commit)
{
    return parseAurCommit(commit);
}

QString parsePlugin(const QString &id)
{
    static const QRegularExpression pattern(R"(\A[A-Za-z0-9][A-Za-z0-9._-]*\z)");
    return !id.startsWith("omarchy.") && pattern.match(id).hasMatch() ? id : QString();
}

QString formatPlugin(const QString &id)
{
    return parsePlugin(id);
}
}
