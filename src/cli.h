#pragma once

#include <QStringList>

// Display-free commands agents and scripts can use: `aisle search`, `aisle
// info`, `aisle updates` (each with --json), and `aisle skill install`. They
// only read; every change to the system goes through the window's shelf.
namespace Cli {

bool handles(const QString &command);
int run(const QStringList &arguments);
QByteArray skillMarkdown();

} // namespace Cli
