#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "aur.h"

struct AurFinding {
    QString severity; // "high", "warn", "info"
    QString rule; // stable id; QML maps it to translated text
    QString file;
    int line = 0; // 1-based; 0 for file-level findings
    QString snippet;
    QString detail;

    QVariantMap toVariantMap() const;
};

struct AurScanResult {
    QString risk; // "clean", "warn", "high"
    QVector<AurFinding> findings;
    int highCount = 0;
    int warnCount = 0;
    int infoCount = 0;
    bool hasInstallScript = false;
    bool hasBinary = false;
    bool incomplete = false;

    bool isClean() const { return risk == QLatin1String("clean"); }
    QVariantMap toVariantMap() const;
    QVariantList findingsVariant() const;
};

// Deterministic local static analyzer for AUR build files.
// Surfaces concrete risk signals; absence of findings is never a safety guarantee.
namespace AurScanner {

AurScanResult scan(const ReviewData &review);
// Strips unquoted shell comments (#...) so prose comments don't trigger code rules.
QString stripShellComment(const QString &line);

} // namespace AurScanner
