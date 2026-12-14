#include "errors.h"
#include "seams.h"
#include <QCoreApplication>
#include <algorithm>

namespace {
using namespace Errors;

const Definition *findDefinition(QStringView code)
{
    const auto &table = definitions();
    const auto entry = std::find_if(table.cbegin(), table.cend(), [code](const Definition &value) {
        return QLatin1StringView(value.code) == code;
    });
    return entry == table.cend() ? nullptr : &*entry;
}

std::optional<qint64> retryDelay(const Definition &definition, const Clock &clock,
                                 const QDateTime &reference)
{
    QDateTime deadline;
    switch (definition.delay) {
    case Delay::None:
        return std::nullopt;
    case Delay::Fixed:
        return definition.fixedDelaySeconds;
    case Delay::DownloadBudget:
        deadline = reference.addSecs(86400);
        break;
    case Delay::HostSuspended:
        deadline = reference;
        break;
    case Delay::Recheck:
        deadline = reference.addSecs(60);
        break;
    }
    const QDateTime now = clock.nowUtc();
    if (!deadline.isValid() || !now.isValid())
        return std::nullopt;
    if (deadline <= now)
        return 0;

    // Round up to a whole second so the client can wait until the deadline.
    const auto milliseconds = static_cast<quint64>(deadline.toMSecsSinceEpoch())
        - static_cast<quint64>(now.toMSecsSinceEpoch());
    return milliseconds / 1000 + (milliseconds % 1000 != 0);
}

bool validEnvelopeFields(const Report &report)
{
    const Definition *definition = findDefinition(report.code);
    if (!definition || definition->kind != Kind::Error
        || report.retryable != (definition->retry == Retry::Yes))
        return false;
    if (definition->delay == Delay::None)
        return !report.retryAfterSeconds.has_value();
    if (definition->delay == Delay::Fixed)
        return report.retryAfterSeconds == definition->fixedDelaySeconds;
    return report.retryAfterSeconds.has_value() && *report.retryAfterSeconds >= 0;
}
}

const QList<Errors::Definition> &Errors::definitions()
{
    static const QList<Definition> table{
        {"E_INVALID_NAME",
         QT_TRANSLATE_NOOP("AisleErrors", "“%1” is not a valid package name."), 1, Retry::No},
        {"E_PACKAGE_NOT_FOUND",
         QT_TRANSLATE_NOOP("AisleErrors", "No package %1 in your repositories or the AUR."), 1, Retry::No},
        {"E_QUEUE_FULL",
         QT_TRANSLATE_NOOP("AisleErrors", "The queue holds 50 items, the maximum."), 0, Retry::AfterUserAction},
        {"E_TX_RUNNING",
         QT_TRANSLATE_NOOP("AisleErrors", "A transaction is already running."), 0, Retry::Yes},
        {"E_PACMAN_LOCKED",
         QT_TRANSLATE_NOOP("AisleErrors", "Another package operation is running."), 0, Retry::Yes, Delay::Fixed, 5},
        {"E_RUNTIME_DIR",
         QT_TRANSLATE_NOOP("AisleErrors", "Can't use the runtime directory: %1."), 1, Retry::No},
        {"E_HELPER_MISSING",
         QT_TRANSLATE_NOOP("AisleErrors", "%1 is missing, so this action is unavailable."), 1, Retry::No},
        {"E_NOT_OMARCHY",
         QT_TRANSLATE_NOOP("AisleErrors", "Aisle requires Omarchy 4."), 0, Retry::No},
        {"E_APPSTREAM_MISSING",
         QT_TRANSLATE_NOOP("AisleErrors", "App details are unavailable: archlinux-appstream-data couldn't be loaded."), 0, Retry::No},
        {"E_STATE_UNWRITABLE",
         QT_TRANSLATE_NOOP("AisleErrors", "AUR reviews and settings can't be saved in %1; they'll last until Aisle closes."), 1, Retry::No},
        {"E_CACHE_UNWRITABLE",
         QT_TRANSLATE_NOOP("AisleErrors", "Can't write to %1, so AUR packages are unavailable."), 1, Retry::No},
        {"E_STATE_CORRUPT",
         QT_TRANSLATE_NOOP("AisleErrors", "%1 was unreadable and has been moved to %2."), 2, Retry::No},
        {"E_STATE_NEWER",
         QT_TRANSLATE_NOOP("AisleErrors", "%1 was written by a newer Aisle; it will be left unchanged."), 1, Retry::No},
        {"E_OFFLINE",
         QT_TRANSLATE_NOOP("AisleErrors", "You're offline. %1 is unavailable."), 1, Retry::Yes, Delay::Fixed, 30},
        {"E_OFFLINE_CONFIRM",
         QT_TRANSLATE_NOOP("AisleErrors", "You're offline. Start anyway?"), 0, Retry::AfterUserAction},
        {"E_HTTP_TIMEOUT",
         QT_TRANSLATE_NOOP("AisleErrors", "%1 didn't respond within 10 s."), 1, Retry::Yes, Delay::Fixed, 0},
        {"E_DOWNLOAD_TIMEOUT",
         QT_TRANSLATE_NOOP("AisleErrors", "Downloading %1 took longer than 120 s. Using the copy from %2."), 2, Retry::Yes, Delay::Fixed, 0},
        {"E_DOWNLOAD_BUDGET",
         QT_TRANSLATE_NOOP("AisleErrors", "AUR data was downloaded 12 times in the last 24 h. Using data from %1 ago."), 1, Retry::Yes, Delay::DownloadBudget},
        {"E_HOST_SUSPENDED",
         QT_TRANSLATE_NOOP("AisleErrors", "%1 asked Aisle to slow down. Requests resume in %2 min."), 2, Retry::Yes, Delay::HostSuspended},
        {"E_DUMP_INVALID",
         QT_TRANSLATE_NOOP("AisleErrors", "The downloaded AUR data was invalid. Using the copy from %1."), 1, Retry::Yes, Delay::Fixed, 0},
        {"E_CATALOGUE_INVALID",
         QT_TRANSLATE_NOOP("AisleErrors", "The downloaded Flathub catalogue was invalid. Using the copy from %1."), 1, Retry::Yes, Delay::Fixed, 0},
        {"E_AUR_UNAVAILABLE",
         QT_TRANSLATE_NOOP("AisleErrors", "AUR packages are unavailable until AUR data has been downloaded."), 0, Retry::Yes, Delay::Fixed, 0},
        {"E_AUR_NOT_FOUND",
         QT_TRANSLATE_NOOP("AisleErrors", "%1 isn't in the AUR."), 1, Retry::No},
        {"E_REVIEW_REQUIRED",
         QT_TRANSLATE_NOOP("AisleErrors", "Review %1's build files first."), 1, Retry::AfterUserAction},
        {"E_REVIEW_FETCH",
         QT_TRANSLATE_NOOP("AisleErrors", "Couldn't fetch %1's build files: %2."), 2, Retry::Yes, Delay::Fixed, 0},
        {"E_REVIEW_STALE",
         QT_TRANSLATE_NOOP("AisleErrors", "%1 changed while you were reviewing it. Review the new version."), 1, Retry::AfterUserAction},
        {"E_STEP_FAILED",
         QT_TRANSLATE_NOOP("AisleErrors", "Step %1 of %2 failed with exit code %3."), 3, Retry::Yes},
        {"E_STEP_SIGNALLED",
         QT_TRANSLATE_NOOP("AisleErrors", "Step %1 of %2 was stopped by signal %3."), 3, Retry::Yes},
        {"E_EXEC_FAILED",
         QT_TRANSLATE_NOOP("AisleErrors", "Couldn't run %1 (exit 127)."), 1, Retry::No},
        {"E_STEP_UNEXPECTED",
         QT_TRANSLATE_NOOP("AisleErrors", "Step %1 of %2 ended unexpectedly."), 2, Retry::Yes},
        {"E_CHECKUPDATES_FAILED",
         QT_TRANSLATE_NOOP("AisleErrors", "Couldn't check for repository updates."), 0, Retry::Yes, Delay::Fixed, 60},
        {"E_RECHECK_TOO_SOON",
         QT_TRANSLATE_NOOP("AisleErrors", "Checked %1 s ago. Try again in %2 s."), 2, Retry::Yes, Delay::Recheck},
        {"E_NOTHING_TO_UPDATE",
         QT_TRANSLATE_NOOP("AisleErrors", "Up to date."), 0, Retry::No},
        {"W_DUMP_STALE",
         QT_TRANSLATE_NOOP("AisleErrors", "AUR data is %1 old."), 1, Retry::NotApplicable, Delay::None, 0, Kind::Warning},
        {"W_THEME_FALLBACK",
         QT_TRANSLATE_NOOP("AisleErrors", "Theme accent unavailable; using #FFD60A."), 0, Retry::NotApplicable, Delay::None, 0, Kind::StderrWarning},
    };
    return table;
}

std::optional<Errors::Report> Errors::make(QStringView code, const Clock &clock,
                                         const QStringList &arguments, const QJsonObject &details,
                                         const QDateTime &delayReference)
{
    const Definition *definition = findDefinition(code);
    if (!definition || arguments.size() != definition->argumentCount)
        return std::nullopt;

    const auto delay = retryDelay(*definition, clock, delayReference);
    if (definition->delay != Delay::None && !delay.has_value())
        return std::nullopt;

    QString message = QCoreApplication::translate("AisleErrors", definition->messageTemplate);
    switch (arguments.size()) {
    case 0:
        break;
    case 1:
        message = message.arg(arguments.at(0));
        break;
    case 2:
        message = message.arg(arguments.at(0), arguments.at(1));
        break;
    case 3:
        message = message.arg(arguments.at(0), arguments.at(1), arguments.at(2));
        break;
    default:
        return std::nullopt;
    }
    return Report{code.toString(), message, definition->retry == Retry::Yes, delay, details};
}

std::optional<QJsonObject> Errors::toEnvelope(const Report &report)
{
    if (!validEnvelopeFields(report))
        return std::nullopt;

    const QJsonValue delay = report.retryAfterSeconds
        ? QJsonValue(*report.retryAfterSeconds) : QJsonValue(QJsonValue::Null);
    return QJsonObject{{"error", QJsonObject{
        {"code", report.code}, {"message", report.message}, {"retryable", report.retryable},
        {"retry_after_s", delay}, {"details", report.details}}}};
}

std::optional<Errors::Report> Errors::fromEnvelope(const QJsonObject &envelope)
{
    const auto error = envelope.value("error");
    if (envelope.size() != 1 || !error.isObject())
        return std::nullopt;

    const auto fields = error.toObject();
    const auto code = fields.value("code");
    const auto message = fields.value("message");
    const auto retryable = fields.value("retryable");
    const auto delay = fields.value("retry_after_s");
    const auto details = fields.value("details");
    if (fields.size() != 5 || !code.isString() || !message.isString() || !retryable.isBool()
        || !details.isObject())
        return std::nullopt;

    Report report{code.toString(), message.toString(), retryable.toBool(), std::nullopt,
                  details.toObject()};
    if (!delay.isNull()) {
        const qint64 seconds = delay.toInteger(-1);
        if (seconds < 0)
            return std::nullopt;
        report.retryAfterSeconds = seconds;
    }
    if (!validEnvelopeFields(report))
        return std::nullopt;
    return report;
}

int Errors::cliExitCode(QStringView code, int currentExitCode)
{
    const Definition *definition = findDefinition(code);
    return definition && definition->kind == Kind::Error ? 1 : currentExitCode;
}
