#include "steprunner.h"

#include <QRegularExpression>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace StepRunner {

QByteArray statusJson(bool signalled, int value) {
    return QByteArray(signalled ? "{\"signal\": " : "{\"exit\": ") + QByteArray::number(value) + "}\n";
}

bool writeAtomically(const QByteArray &path, const QByteArray &contents) {
    const QByteArray temporary = path + ".tmp";
    const int fd = ::open(temporary.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0)
        return false;
    qsizetype written = 0;
    while (written < contents.size()) {
        const ssize_t n = ::write(fd, contents.constData() + written, contents.size() - written);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            ::close(fd);
            ::unlink(temporary.constData());
            return false;
        }
        written += n;
    }
    ::fsync(fd);
    ::close(fd);
    return ::rename(temporary.constData(), path.constData()) == 0;
}

QString displayCommand(const QStringList &argv) {
    static const QRegularExpression plain("^[A-Za-z0-9_@%+=:,./-]+$");
    QStringList words;
    for (const QString &word : argv) {
        if (!word.isEmpty() && plain.match(word).hasMatch())
            words << word;
        else
            words << "'" + QString(word).replace("'", "'\\''") + "'";
    }
    return words.join(' ');
}

static void usage() {
    std::fprintf(stderr, "Usage: aisle step --status <file> -- <command...>\n");
}

int run(int argc, char *argv[]) {
    // argv: aisle step --status <file> -- cmd...
    QByteArray statusPath;
    int commandStart = -1;
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--status") == 0 && i + 1 < argc) {
            statusPath = argv[++i];
        } else if (std::strcmp(argv[i], "--") == 0) {
            commandStart = i + 1;
            break;
        } else {
            usage();
            return 2;
        }
    }
    if (statusPath.isEmpty() || commandStart < 0 || commandStart >= argc) {
        usage();
        return 2;
    }

    QStringList command;
    for (int i = commandStart; i < argc; ++i)
        command << QString::fromLocal8Bit(argv[i]);
    // The exact command, so the shelf teaches the CLI equivalent.
    std::printf("\033[1m$ %s\033[0m\n", displayCommand(command).toLocal8Bit().constData());
    std::fflush(stdout);

    // Ctrl+C in the shelf goes to the command, not to us: like system(), the
    // runner ignores the keyboard signals while it waits, so it always lives
    // long enough to record how the command ended.
    struct sigaction ignore {}, oldInt {}, oldQuit {};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    sigaction(SIGINT, &ignore, &oldInt);
    sigaction(SIGQUIT, &ignore, &oldQuit);

    const pid_t child = fork();
    if (child < 0) {
        std::fprintf(stderr, "aisle: could not start %s: %s\n", argv[commandStart], std::strerror(errno));
        writeAtomically(statusPath, statusJson(false, 127));
        return 127;
    }
    if (child == 0) {
        sigaction(SIGINT, &oldInt, nullptr);
        sigaction(SIGQUIT, &oldQuit, nullptr);
        execvp(argv[commandStart], argv + commandStart);
        std::fprintf(stderr, "aisle: could not run %s: %s\n", argv[commandStart], std::strerror(errno));
        _exit(127);
    }

    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) {
            status = 127 << 8;
            break;
        }
    }

    const bool signalled = WIFSIGNALED(status);
    const int value = signalled ? WTERMSIG(status) : WEXITSTATUS(status);
    if (!writeAtomically(statusPath, statusJson(signalled, value)))
        std::fprintf(stderr, "aisle: could not record the result in %s\n", statusPath.constData());

    if (signalled)
        std::printf("\n\033[31m✗ Stopped by signal %d\033[0m\n", value);
    else if (value == 0)
        std::printf("\n\033[32m✓ Done\033[0m\n");
    else
        std::printf("\n\033[31m✗ Failed with exit code %d\033[0m\n", value);
    std::fflush(stdout);
    return signalled ? 128 + value : value;
}

} // namespace StepRunner
