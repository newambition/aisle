#include "atomicfile.h"

bool AtomicFile::write(const QString &, const QByteArray &)
{
    return false;
}

bool AtomicFile::write(const QString &, QIODevice &)
{
    return false;
}

bool ensurePrivateDirectory(const QString &, bool)
{
    return false;
}
