#include "atomicfile.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

bool AtomicFile::write(const QString &target, const QByteArray &data)
{
    QBuffer source;
    source.setData(data);
    return source.open(QIODevice::ReadOnly) && write(target, source);
}

bool AtomicFile::write(const QString &target, QIODevice &source)
{
    if (target.isEmpty() || target.contains(QChar::Null) || !source.isReadable())
        return false;

    const QByteArray path = QFile::encodeName(target);
    const QByteArray temp = path + ".tmp";
    const int fd = TEMP_FAILURE_RETRY(::open(
        temp.constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
    if (fd < 0)
        return false;

    auto removeTemp = qScopeGuard([&temp] { ::unlink(temp.constData()); });
    auto closeFile = qScopeGuard([fd] { ::close(fd); });
    if (TEMP_FAILURE_RETRY(::fchmod(fd, 0600)) != 0)
        return false;

    char chunk[64 * 1024];
    for (;;) {
        const qint64 size = source.read(chunk, sizeof(chunk));
        if (size < 0)
            return false;
        if (size == 0)
            break;

        qint64 offset = 0;
        while (offset < size) {
            const ssize_t written = TEMP_FAILURE_RETRY(::write(fd, chunk + offset, size - offset));
            if (written <= 0)
                return false;
            offset += written;
        }
    }

    if (TEMP_FAILURE_RETRY(::fsync(fd)) != 0)
        return false;
    // On Linux the descriptor is released even if close reports an error.
    closeFile.dismiss();
    if (::close(fd) != 0 || ::rename(temp.constData(), path.constData()) != 0)
        return false;

    removeTemp.dismiss();
    return true;
}

bool ensurePrivateDirectory(const QString &path, bool createParents)
{
    if (path.isEmpty() || path.contains(QChar::Null))
        return false;

    const QString directory = QDir::cleanPath(path);
    const QByteArray name = QFile::encodeName(directory);
    int created = ::mkdir(name.constData(), 0700);
    if (created != 0 && errno == ENOENT && createParents) {
        const QString parent = QFileInfo(directory).absolutePath();
        if (!QFileInfo(parent).isDir() && !ensurePrivateDirectory(parent, true))
            return false;
        created = ::mkdir(name.constData(), 0700);
    }
    if (created != 0 && errno != EEXIST)
        return false;

    struct stat info{};
    if (::lstat(name.constData(), &info) != 0 || !S_ISDIR(info.st_mode)
        || info.st_uid != ::getuid())
        return false;
    if ((info.st_mode & 07777) == 0700)
        return true;

    // Only directories we created may have their inherited permissions adjusted.
    return created == 0
        && ::fchmodat(AT_FDCWD, name.constData(), 0700, AT_SYMLINK_NOFOLLOW) == 0;
}
