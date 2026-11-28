#include "listingmodel.h"

#include <algorithm>

QHash<int, QByteArray> ListingModel::roleNames() const {
    return {{IdRole, "listingId"},   {NameRole, "name"},       {SummaryRole, "summary"},
            {IconRole, "iconSource"}, {RichRole, "rich"},       {InstalledRole, "installed"},
            {SourcesRole, "sources"}, {QueuedRole, "queued"},   {UpdateRole, "hasUpdate"}};
}

QVariant ListingModel::data(const QModelIndex &index, int role) const {
    const int li = listingAt(index.row());
    if (!m_catalog || li < 0)
        return {};
    const Listing &l = m_catalog->listings()[li];
    switch (role) {
    case IdRole: return l.id;
    case NameRole: return l.name;
    case SummaryRole: return l.summary;
    case IconRole: return l.icon;
    case RichRole: return l.rich;
    case InstalledRole:
        return std::any_of(l.packages.begin(), l.packages.end(),
                           [&](int p) { return m_catalog->packages()[p].installed; });
    case SourcesRole: {
        QStringList sources;
        for (const int p : l.packages) {
            const Package &pkg = m_catalog->packages()[p];
            if (visible(pkg, m_filter.aur) && !sources.contains(sourceKey(pkg.source)))
                sources << sourceKey(pkg.source);
        }
        return sources;
    }
    case QueuedRole: return queuedState ? queuedState(li) : QString();
    case UpdateRole: return hasUpdate ? hasUpdate(li) : false;
    }
    return {};
}

void ListingModel::setFilter(const Filter &filter) {
    m_filter = filter;
    refresh();
}

bool ListingModel::matchesTab(const Listing &l) const {
    const auto &packages = m_catalog->packages();
    bool anyVisible = false, explicitInstalled = false, omarchy = false;
    for (const int p : l.packages) {
        const Package &pkg = packages[p];
        anyVisible |= visible(pkg, m_filter.aur);
        explicitInstalled |= pkg.installed && pkg.explicitInstall;
        omarchy |= pkg.source == Source::Omarchy;
    }
    if (!anyVisible)
        return false;
    if (m_filter.tab == "installed")
        return explicitInstalled;
    // A search looks through everything, whatever the category.
    if (!m_filter.query.trimmed().isEmpty())
        return true;
    if (m_filter.category == "all")
        return true;
    if (m_filter.category == "omarchy")
        return omarchy;
    if (m_filter.category == "apps")
        return l.rich;
    return l.rich && Catalog::categoryOf(l.categories) == m_filter.category;
}

void ListingModel::refresh() {
    beginResetModel();
    m_rows.clear();
    if (m_catalog) {
        const auto &listings = m_catalog->listings();
        QVector<QPair<int, int>> scored;
        for (int i = 0; i < listings.size(); ++i) {
            const Listing &l = listings[i];
            if (!matchesTab(l))
                continue;
            QStringList names;
            for (const int p : l.packages)
                names << m_catalog->packages()[p].name;
            const int s = Catalog::score(l, m_filter.query, names);
            if (s > 0)
                scored << qMakePair(s, i);
        }
        const bool ranked = !m_filter.query.trimmed().isEmpty();
        std::sort(scored.begin(), scored.end(), [&](const QPair<int, int> &a, const QPair<int, int> &b) {
            if (ranked && a.first != b.first)
                return a.first > b.first;
            const Listing &x = listings[a.second], &y = listings[b.second];
            if (!ranked && x.rich != y.rich)
                return x.rich;
            const int c = QString::compare(x.name, y.name, Qt::CaseInsensitive);
            return c != 0 ? c < 0 : a.second < b.second;
        });
        // A search shows its best results; nobody scrolls past a few hundred.
        if (ranked && scored.size() > 500)
            scored.resize(500);
        m_rows.reserve(scored.size());
        for (const auto &s : scored)
            m_rows << s.second;
    }
    endResetModel();
    emit countChanged();
}

void ListingModel::touch() {
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {QueuedRole, UpdateRole, InstalledRole});
}
