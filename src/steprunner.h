#pragma once

#include <QByteArray>
#include <QStringList>

// `aisle step --status <file> -- <command…>`: runs one command in the shelf's
// terminal and records how it ended. qmltermwidget reports neither the exit
// code nor, on an abnormal exit, that the session finished at all, so the
// status file this writes is the shelf's source of truth. Runs before any
// QGuiApplication exists.
namespace StepRunner {

int run(int argc, char *argv[]);

// The JSON written to the status file: {"exit": n} or {"signal": n}.
QByteArray statusJson(bool signalled, int value);

// Writes beside the target, then renames, so the app never reads half a file.
bool writeAtomically(const QByteArray &path, const QByteArray &contents);

// A command as it would be typed into a shell, for the header line.
QString displayCommand(const QStringList &argv);

} // namespace StepRunner
