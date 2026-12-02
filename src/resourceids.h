#pragma once

#include <QStringList>

class Clock;

namespace ResourceIds {
bool isValidPackageName(const QString &name);
QStringList parsePackage(const QString &id);
QString formatPackage(const QString &repo, const QString &name);
QString parseListing(const QString &id);
QString formatListing(const QString &id);
QStringList parseQueueItem(const QString &id);
QString formatQueueItem(const QString &action, const QString &packageId);
QStringList parseTransaction(const QString &id);
QString formatTransaction(const QString &utcStamp, const QString &nonce);
QString generateTransaction(const Clock &clock);
QStringList parseStep(const QString &id);
QString formatStep(const QString &transactionId, const QString &index);
QString parseStatusFile(const QString &runtimeDir, const QString &path);
QString formatStatusFile(const QString &runtimeDir, const QString &stepId);
QString parseAurReview(const QString &name);
QString formatAurReview(const QString &name);
QString parseAurCommit(const QString &commit);
QString formatAurCommit(const QString &commit);
QString parsePlugin(const QString &id);
QString formatPlugin(const QString &id);
}
