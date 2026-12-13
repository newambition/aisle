#include "filelock.h"
#include <QFile>
#include <QScopeGuard>
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

FileLock::FileLock(const QString &path, Mode mode)
{
    if (path.isEmpty() || path.contains(QChar::Null))
        return;

    const QByteArray name = QFile::encodeName(path);
    constexpr int flags = O_RDWR | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
    int fd = TEMP_FAILURE_RETRY(::open(name.constData(), flags | O_CREAT | O_EXCL, 0600));
    const bool created = fd >= 0;
    if (!created && errno == EEXIST)
        fd = TEMP_FAILURE_RETRY(::open(name.constData(), flags));
    if (fd < 0)
        return;
    auto closeFile = qScopeGuard([fd] { ::close(fd); });

    struct stat info{};
    if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != ::getuid())
        return;
    if ((info.st_mode & 07777) != 0600 && (!created || ::fchmod(fd, 0600) != 0))
        return;

    const int operation = mode == Mode::Try ? LOCK_EX | LOCK_NB : LOCK_EX;
    if (TEMP_FAILURE_RETRY(::flock(fd, operation)) != 0) {
        if (mode == Mode::Try && errno == EWOULDBLOCK)
            state = Status::Busy;
        return;
    }
    state = Status::Locked;
    descriptor = fd;
    closeFile.dismiss();
}

FileLock::~FileLock()
{
    // Waiters may already have this inode open, so the on-disk lock file stays in place.
    if (descriptor >= 0)
        ::close(descriptor);
}
