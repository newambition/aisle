#pragma once

#include <QStringList>

class Clock;

namespace ResourceIds {
inline bool isValidPackageName(const QString &) { return false; }
inline QStringList parsePackage(const QString &) { return {}; }
inline QString formatPackage(const QString &, const QString &) { return {}; }
inline QString parseListing(const QString &) { return {}; }
inline QString formatListing(const QString &) { return {}; }
inline QStringList parseQueueItem(const QString &) { return {}; }
inline QString formatQueueItem(const QString &, const QString &) { return {}; }
inline QStringList parseTransaction(const QString &) { return {}; }
inline QString formatTransaction(const QString &, const QString &) { return {}; }
inline QString generateTransaction(const Clock &) { return {}; }
inline QStringList parseStep(const QString &) { return {}; }
inline QString formatStep(const QString &, const QString &) { return {}; }
inline QString parseStatusFile(const QString &, const QString &) { return {}; }
inline QString formatStatusFile(const QString &, const QString &) { return {}; }
inline QString parseAurReview(const QString &) { return {}; }
inline QString formatAurReview(const QString &) { return {}; }
inline QString parseAurCommit(const QString &) { return {}; }
inline QString formatAurCommit(const QString &) { return {}; }
inline QString parsePlugin(const QString &) { return {}; }
inline QString formatPlugin(const QString &) { return {}; }
}
