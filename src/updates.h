#pragma once

#include <QDateTime>
#include <QObject>
#include <QProcess>
#include <QVector>

#include "aur.h"
#include "catalog.h"

struct UpdateItem {
    QString name, from, to, pkgbase;
    Source source = Source::Repo;
};

// Pending updates: the repos through checkupdates (which syncs a private
// copy of the database, so it never causes a partial upgrade), and AUR
// packages by comparing installed versions with the AUR's.
class UpdateChecker : public QObject {
    Q_OBJECT

public:
    explicit UpdateChecker(QObject *parent = nullptr);

    bool checking() const { return m_checking; }
    // installedAur: foreign packages as name -> {version, pkgbase}.
    // With the AUR's package list (aurIndex), AUR updates are compared
    // locally; without it, the AUR's API is asked.
    void check(const QHash<QString, QPair<QString, QString>> &installedAur, const QVector<Package> *aurIndex = nullptr);

    static QVector<UpdateItem> parseCheckupdates(const QByteArray &text);
    static QVector<UpdateItem> compareAur(const QHash<QString, QPair<QString, QString>> &installed,
                                          const QVector<Package> &aur);

signals:
    void finished(const QVector<UpdateItem> &repo, const QVector<UpdateItem> &aur, const QStringList &errors,
                  const QVector<Package> &aurInfo);

private:
    void maybeFinish();

    AurClient m_aur;
    QProcess m_process;
    bool m_checking = false, m_repoDone = false, m_aurDone = false;
    QVector<UpdateItem> m_repo, m_aurUpdates;
    QVector<Package> m_aurInfo;
    QStringList m_errors;
    QHash<QString, QPair<QString, QString>> m_installed;
};
