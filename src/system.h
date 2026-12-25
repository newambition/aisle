#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

// Facts about the machine Aisle reads but never changes: Omarchy's helpers,
// the channel and mirror, pacman's database and lock, and Aisle's own
// directories.
namespace System {

// A helper by name, on PATH first and then in Omarchy's bin directory, which
// a launcher's environment doesn't always have on PATH. Empty when missing.
QString findProgram(const QString &name);

// Omarchy helpers declare `# omarchy:requires-sudo=true` in their header.
bool requiresSudo(const QString &path);

// The helper for repo and Omarchy-repo installs: omarchy-pkg-add-curated
// where Omarchy ships it, omarchy-pkg-add (its fallback) otherwise.
QString installHelperName();

// One trimmed line of a short-lived command's output, or empty on failure.
QString readCommand(const QString &program, const QStringList &arguments, int timeoutMs = 5000);
// The whole output of a command, its exit code in *exitCode (-1 if it could
// not run).
QByteArray runCommand(const QString &program, const QStringList &arguments, int *exitCode,
                      int timeoutMs = 60000, QByteArray *standardError = nullptr);

QString channel();
QString mirror();
QStringList repoOrder();

// When pacman's package lists were last refreshed (newest .db file).
QDateTime databaseTime(const QString &syncDirectory = "/var/lib/pacman/sync");
bool pacmanLocked(const QString &lockFile = "/var/lib/pacman/db.lck");

// $XDG_RUNTIME_DIR/aisle (0700) for status files, and ~/.local/state/aisle.
QString runtimeDirectory();
QString stateDirectory();

// Recursively copy every file from source into destination, creating
// directories as needed and overwriting existing files. Returns false on the
// first failure. Used to keep the companion plugin's live copy in sync.
bool syncDirectory(const QString &source, const QString &destination);

// Where the companion bar plugin lives (or should live) in the user's config.
QString companionPluginDirectory();

} // namespace System
