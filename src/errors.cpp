#include "errors.h"

const QList<Errors::Definition> &Errors::definitions()
{
    static const QList<Definition> table;
    return table;
}

std::optional<Errors::Report> Errors::make(QStringView, const Clock &, const QStringList &,
                                            const QJsonObject &, const QDateTime &)
{
    return std::nullopt;
}

std::optional<QJsonObject> Errors::toEnvelope(const Report &)
{
    return std::nullopt;
}

std::optional<Errors::Report> Errors::fromEnvelope(const QJsonObject &)
{
    return std::nullopt;
}

int Errors::cliExitCode(QStringView, int currentExitCode)
{
    return currentExitCode;
}
