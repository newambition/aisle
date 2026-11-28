#include "reviewstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include "system.h"

ReviewStore::ReviewStore(const QString &path)
    : m_path(path.isEmpty() ? System::stateDirectory() + "/aur-reviews.json" : path) {
    load();
}

void ReviewStore::load() {
    m_entries.clear();
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object().value("reviews").toObject();
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        Entry e;
        e.commit = o.value("commit").toString();
        e.reviewedAt = QDateTime::fromString(o.value("reviewedAt").toString(), Qt::ISODate);
        e.aisleVersion = o.value("aisleVersion").toString();
        if (!e.commit.isEmpty())
            m_entries.insert(it.key(), e);
    }
}

bool ReviewStore::record(const QString &pkgbase, const QString &commit, const QString &aisleVersion) {
    if (pkgbase.isEmpty() || commit.isEmpty())
        return false;
    // Re-read first so two Aisle windows (or a CLI run) don't drop each
    // other's reviews.
    load();
    m_entries.insert(pkgbase, {commit, QDateTime::currentDateTimeUtc(), aisleVersion});

    QJsonObject reviews;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        reviews.insert(it.key(), QJsonObject{{"commit", it->commit},
                                             {"reviewedAt", it->reviewedAt.toString(Qt::ISODate)},
                                             {"aisleVersion", it->aisleVersion}});
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(QJsonObject{{"version", 1}, {"reviews", reviews}}).toJson());
    return file.commit();
}
