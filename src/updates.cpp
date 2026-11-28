#include "updates.h"

#include <QRegularExpression>

#include "system.h"
#include "vercmp.h"

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent) {
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QByteArray out = m_process.readAllStandardOutput();
        const QString err = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
        // checkupdates: 0 updates, 2 none, anything else an error.
        if (status != QProcess::NormalExit || (code != 0 && code != 2))
            m_errors << (err.isEmpty() ? tr("checkupdates failed (exit code %1).").arg(code) : err.section('\n', -1));
        else
            m_repo = parseCheckupdates(out);
        m_repoDone = true;
        maybeFinish();
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_errors << tr("checkupdates isn't installed (it comes with pacman-contrib).");
        m_repoDone = true;
        maybeFinish();
    });
    connect(&m_aur, &AurClient::infoFinished, this, [this](const QString &, const QVector<Package> &packages, const QString &error) {
        if (!error.isEmpty())
            m_errors << tr("The AUR couldn't be reached: %1").arg(error);
        m_aurInfo = packages;
        m_aurUpdates = compareAur(m_installed, packages);
        m_aurDone = true;
        maybeFinish();
    });
}

QVector<UpdateItem> UpdateChecker::parseCheckupdates(const QByteArray &text) {
    // "name 1.0-1 -> 1.1-1", possibly with "[ignored]".
    static const QRegularExpression line("^(\\S+)\\s+(\\S+)\\s+->\\s+(\\S+)");
    QVector<UpdateItem> items;
    for (const QString &row : QString::fromUtf8(text).split('\n', Qt::SkipEmptyParts)) {
        const auto match = line.match(row.trimmed());
        if (!match.hasMatch())
            continue;
        UpdateItem item;
        item.name = match.captured(1);
        item.from = match.captured(2);
        item.to = match.captured(3);
        items << item;
    }
    return items;
}

QVector<UpdateItem> UpdateChecker::compareAur(const QHash<QString, QPair<QString, QString>> &installed,
                                              const QVector<Package> &aur) {
    QVector<UpdateItem> items;
    for (const Package &p : aur) {
        const auto it = installed.constFind(p.name);
        if (it == installed.constEnd() || vercmp(p.version, it->first) <= 0)
            continue;
        UpdateItem item;
        item.name = p.name;
        item.from = it->first;
        item.to = p.version;
        item.pkgbase = p.pkgbase.isEmpty() ? it->second : p.pkgbase;
        item.source = Source::Aur;
        items << item;
    }
    std::sort(items.begin(), items.end(), [](const UpdateItem &a, const UpdateItem &b) { return a.name < b.name; });
    return items;
}

void UpdateChecker::check(const QHash<QString, QPair<QString, QString>> &installedAur, const QVector<Package> *aurIndex) {
    if (m_checking)
        return;
    m_checking = true;
    m_repoDone = m_aurDone = false;
    m_repo.clear();
    m_aurUpdates.clear();
    m_aurInfo.clear();
    m_errors.clear();
    m_installed = installedAur;
    const QString checkupdates = System::findProgram("checkupdates");
    m_process.start(checkupdates.isEmpty() ? "checkupdates" : checkupdates, {"--nocolor"});
    if (aurIndex) {
        m_aurUpdates = compareAur(installedAur, *aurIndex);
        m_aurDone = true;
        return;
    }
    m_aur.info(installedAur.keys(), "updates");
}

void UpdateChecker::maybeFinish() {
    if (!m_repoDone || !m_aurDone)
        return;
    m_checking = false;
    emit finished(m_repo, m_aurUpdates, m_errors, m_aurInfo);
}
