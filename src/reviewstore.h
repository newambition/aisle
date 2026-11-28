#pragma once

#include <QDateTime>
#include <QHash>
#include <QString>

// The AUR commits the user has reviewed, per package base, in
// ~/.local/state/aisle/aur-reviews.json. The next update's diff starts there.
class ReviewStore {
public:
    struct Entry {
        QString commit;
        QDateTime reviewedAt;
        QString aisleVersion;
    };

    explicit ReviewStore(const QString &path = {});

    QString path() const { return m_path; }
    Entry entry(const QString &pkgbase) const { return m_entries.value(pkgbase); }
    QString baseline(const QString &pkgbase) const { return m_entries.value(pkgbase).commit; }

    void load();
    // Records a review after the install or update it covered succeeded, and
    // saves at once (atomically).
    bool record(const QString &pkgbase, const QString &commit, const QString &aisleVersion);

private:
    QString m_path;
    QHash<QString, Entry> m_entries;
};
