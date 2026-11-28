#pragma once

#include <QAbstractListModel>
#include <functional>

#include "catalog.h"

// The listings the window shows: the catalogue filtered by tab, category,
// search and the AUR toggle, ranked when there's a query.
class ListingModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, SummaryRole, IconRole, RichRole, InstalledRole, SourcesRole,
                 QueuedRole, UpdateRole };

    explicit ListingModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    void setCatalog(const Catalog *catalog) { m_catalog = catalog; }
    // "install", "remove" or "" for a listing; whether it has an update.
    std::function<QString(int)> queuedState;
    std::function<bool(int)> hasUpdate;

    struct Filter {
        QString tab = "browse", query, category = "apps";
        bool aur = false;
    };
    void setFilter(const Filter &filter);
    const Filter &filter() const { return m_filter; }

    int count() const { return int(m_rows.size()); }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int listingAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row] : -1; }
    int rowOf(int listingIndex) const { return int(m_rows.indexOf(listingIndex)); }

    // Re-filters from scratch (after the catalogue or the filter changed).
    void refresh();
    // Queue marks and update badges changed; the rows didn't.
    void touch();

    // Whether a package should be shown for this filter: AUR packages only
    // when the AUR is on, unless they're installed.
    static bool visible(const Package &package, bool aur) {
        return package.source != Source::Aur || aur || package.installed;
    }

signals:
    void countChanged();

private:
    bool matchesTab(const Listing &listing) const;

    const Catalog *m_catalog = nullptr;
    Filter m_filter;
    QVector<int> m_rows;
};
