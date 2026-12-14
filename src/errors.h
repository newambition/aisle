#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QStringList>
#include <optional>

class Clock;

namespace Errors {
enum class Kind { Error, Warning, StderrWarning };
enum class Retry { No, Yes, AfterUserAction, NotApplicable };
enum class Delay { None, Fixed, DownloadBudget, HostSuspended, Recheck };

struct Definition {
    const char *code;
    const char *messageTemplate;
    int argumentCount;
    Retry retry;
    Delay delay = Delay::None;
    int fixedDelaySeconds = 0;
    Kind kind = Kind::Error;
};

struct Report {
    QString code;
    QString message;
    bool retryable = false;
    std::optional<qint64> retryAfterSeconds;
    QJsonObject details;
};

const QList<Definition> &definitions();
// For rule-based delays, pass the oldest download, suspension deadline, or last manual check.
std::optional<Report> make(QStringView code, const Clock &clock, const QStringList &arguments = {},
                           const QJsonObject &details = {}, const QDateTime &delayReference = {});
std::optional<QJsonObject> toEnvelope(const Report &report);
std::optional<Report> fromEnvelope(const QJsonObject &envelope);
int cliExitCode(QStringView code, int currentExitCode);
}
