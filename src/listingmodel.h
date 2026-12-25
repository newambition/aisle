#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <functional>

#include "catalog.h"

// The listings the window shows: the catalogue filtered by tab, category,
// search, source, status and the AUR toggle, ranked when there's a query.
class ListingModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int total READ total NOTIFY countChanged)
    Q_PROPERTY(int installedCount READ installedCount NOTIFY countChanged)
    Q_PROPERTY(int hiddenPackageCount READ hiddenPackageCount NOTIFY countChanged)

public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, SummaryRole, IconRole, RichRole, InstalledRole, SourcesRole,
                 QueuedRole, UpdateRole };

    explicit ListingModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    void setCatalog(const Catalog *catalog) { m_catalog = catalog; m_factsCache.clear(); }
    // "install", "remove" or "" for a listing; whether it has an update.
    std::function<QString(int)> queuedState;
    std::function<bool(int)> hasUpdate;

    struct Filter {
        QString tab = "browse", query, category = "apps";
        bool aur = false;
        bool includePackages = false;
        QString source; // "", "repo", "omarchy", "aur"
        QString state; // "", "installed", "available", "updates", "queued"
    };
    void setFilter(const Filter &filter);
    const Filter &filter() const { return m_filter; }

    static QStringList sourceFilters() { return {"", "repo", "omarchy", "aur"}; }
    static QStringList stateFilters() { return {"", "installed", "available", "updates", "queued"}; }

    int count() const { return int(m_rows.size()); }
    // Every match, including those past the cap on a search's results.
    int total() const { return m_total; }
    // How many of the shown rows are installed.
    int installedCount() const { return m_installed; }
    // How many non-GUI packages matched the current view but were hidden by the GUI-only default.
    int hiddenPackageCount() const { return m_hiddenPackages; }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int listingAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row] : -1; }
    int rowOf(int listingIndex) const { return int(m_rows.indexOf(listingIndex)); }

    // Re-filters from scratch (after the catalogue or the filter changed).
    void refresh();
    // Queue marks and update badges changed; the rows didn't.
    void touch();

    // How many listings each category would show on the Browse tab under the
    // current source, status and AUR settings, ignoring the search. Also
    // "@installed": explicitly installed apps, for the Installed tab.
    QHash<QString, int> categoryCounts() const;

    // A search shows at most this many rows; nobody scrolls past them.
    static constexpr int SearchCap = 500;

    // Whether a package should be shown for this filter: AUR packages only
    // when the AUR is on, unless they're installed.
    static bool visible(const Package &package, bool aur) {
        return package.source != Source::Aur || aur || package.installed;
    }

signals:
    void countChanged();

private:
    // installed and explicitInstalled cover only the packages the source
    // filter lets through; anyExplicit covers them all.
    struct Facts {
        bool visible = false, explicitInstalled = false, installed = false, omarchy = false, source = false,
             anyExplicit = false;
    };
    Facts facts(int listingIndex) const;
    bool passesState(int listingIndex, const Facts &f) const;
    bool matches(int listingIndex) const;

    const Catalog *m_catalog = nullptr;
    mutable QHash<int, Facts> m_factsCache;
    Filter m_filter;
    QVector<int> m_rows;
    int m_total = 0, m_installed = 0, m_hiddenPackages = 0;
};
