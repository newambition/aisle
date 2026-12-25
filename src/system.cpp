#include "system.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace System {

QString findProgram(const QString &name) {
    const QString onPath = QStandardPaths::findExecutable(name);
    if (!onPath.isEmpty())
        return onPath;
    QStringList extra;
    if (!qEnvironmentVariableIsEmpty("OMARCHY_PATH"))
        extra << qEnvironmentVariable("OMARCHY_PATH") + "/bin";
    extra << "/usr/share/omarchy/bin";
    return QStandardPaths::findExecutable(name, extra);
}

bool requiresSudo(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    // The header sits in the first few lines; don't read a whole binary.
    for (int i = 0; i < 20 && !file.atEnd(); ++i) {
        const QByteArray line = file.readLine().trimmed();
        if (line == "# omarchy:requires-sudo=true")
            return true;
    }
    return false;
}

QString installHelperName() {
    return findProgram("omarchy-pkg-add-curated").isEmpty() ? "omarchy-pkg-add" : "omarchy-pkg-add-curated";
}

QByteArray runCommand(const QString &program, const QStringList &arguments, int *exitCode, int timeoutMs,
                      QByteArray *standardError) {
    QProcess process;
    process.start(program, arguments);
    if (!process.waitForStarted(3000)) {
        if (exitCode)
            *exitCode = -1;
        return {};
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(1000);
        if (exitCode)
            *exitCode = -1;
        return {};
    }
    if (exitCode)
        *exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    if (standardError)
        *standardError = process.readAllStandardError();
    return process.readAllStandardOutput();
}

QString readCommand(const QString &program, const QStringList &arguments, int timeoutMs) {
    if (program.isEmpty())
        return {};
    int code = 0;
    const QByteArray out = runCommand(program, arguments, &code, timeoutMs);
    return code == 0 ? QString::fromUtf8(out).section('\n', 0, 0).trimmed() : QString();
}

QString channel() {
    return readCommand(findProgram("omarchy-channel-current"), {});
}

QString mirror() {
    const QString server = readCommand(findProgram("pacman-conf"), {"-r", "extra", "Server"});
    // https://stable-mirror.omarchy.org/extra/os/x86_64 -> stable-mirror.omarchy.org
    const QString host = QUrl(server).host();
    return host.isEmpty() ? server : host;
}

QStringList repoOrder() {
    int code = 0;
    const QString out = QString::fromUtf8(runCommand(findProgram("pacman-conf"), {"--repo-list"}, &code, 5000));
    if (code != 0)
        return {"core", "extra", "multilib"};
    return out.split('\n', Qt::SkipEmptyParts);
}

QDateTime databaseTime(const QString &syncDirectory) {
    QDateTime newest;
    const auto entries = QDir(syncDirectory).entryInfoList({"*.db"}, QDir::Files);
    for (const QFileInfo &info : entries)
        if (!newest.isValid() || info.lastModified() > newest)
            newest = info.lastModified();
    return newest;
}

bool pacmanLocked(const QString &lockFile) {
    return QFileInfo::exists(lockFile);
}

QString runtimeDirectory() {
    QString base = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (base.isEmpty())
        base = QDir::tempPath();
    const QString path = base + "/aisle";
    QDir().mkpath(path);
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QString stateDirectory() {
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + "/.local/state";
    const QString path = base + "/aisle";
    QDir().mkpath(path);
    return path;
}

bool syncDirectory(const QString &source, const QString &destination) {
    QDir src(source);
    if (!src.exists())
        return false;
    if (!QDir().mkpath(destination))
        return false;
    const auto entries = src.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries);
    for (const QFileInfo &info : entries) {
        const QString srcPath = info.absoluteFilePath();
        const QString dstPath = destination + "/" + info.fileName();
        if (info.isDir()) {
            if (!syncDirectory(srcPath, dstPath))
                return false;
        } else {
            QFile::remove(dstPath);
            if (!QFile::copy(srcPath, dstPath))
                return false;
        }
    }
    return true;
}

QString companionPluginDirectory() {
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + "/.config";
    return base + "/omarchy/plugins/tomgreen.aisle";
}

} // namespace System
