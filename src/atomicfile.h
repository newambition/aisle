#pragma once

#include <QByteArray>
#include <QString>

class QIODevice;

namespace AtomicFile {
bool write(const QString &target, const QByteArray &data);
// The source must be open for synchronous reading through EOF.
bool write(const QString &target, QIODevice &source);
}

bool ensurePrivateDirectory(const QString &path, bool createParents = false);
