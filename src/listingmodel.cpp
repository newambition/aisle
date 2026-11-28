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

ListingModel::Facts ListingModel::facts(int li) const {
    Facts f;
    for (const int p : m_catalog->listings()[li].packages) {
        const Package &pkg = m_catalog->packages()[p];
        if (!visible(pkg, m_filter.aur))
            continue;
        f.visible = true;
        f.installed |= pkg.installed;
        f.explicitInstalled |= pkg.installed && pkg.explicitInstall;
        f.omarchy |= pkg.source == Source::Omarchy;
        f.source |= m_filter.source.isEmpty() || sourceKey(pkg.source) == m_filter.source;
    }
    return f;
}

bool ListingModel::passesState(int li, const Facts &f) const {
    const QString &state = m_filter.state;
    if (state.isEmpty())
        return true;
    if (state == "installed")
        return f.installed;
    if (state == "available")
        return !f.installed;
    if (state == "updates")
        return hasUpdate && hasUpdate(li);
    if (state == "queued")
        return queuedState && !queuedState(li).isEmpty();
    return true;
}

bool ListingModel::matches(int li) const {
    const Listing &l = m_catalog->listings()[li];
    const Facts f = facts(li);
    if (!f.visible || !f.source || !passesState(li, f))
        return false;
    if (m_filter.tab == "installed")
        return f.explicitInstalled;
    // A search looks through everything, whatever the category.
    if (!m_filter.query.trimmed().isEmpty())
        return true;
    if (m_filter.category == "all")
        return true;
    if (m_filter.category == "omarchy")
        return f.omarchy;
    if (m_filter.category == "apps")
        return l.rich;
    return l.rich && Catalog::categoryOf(l.categories) == m_filter.category;
}

QHash<QString, int> ListingModel::categoryCounts() const {
    QHash<QString, int> counts;
    if (!m_catalog)
        return counts;
    const auto &listings = m_catalog->listings();
    for (int li = 0; li < listings.size(); ++li) {
        const Facts f = facts(li);
        if (!f.visible)
            continue;
        // The Installed tab's count ignores the filters: it's how many apps
        // you have.
        if (f.explicitInstalled)
            ++counts["@installed"];
        if (!f.source || !passesState(li, f))
            continue;
        const Listing &l = listings[li];
        ++counts["all"];
        if (f.omarchy)
            ++counts["omarchy"];
        if (l.rich) {
            ++counts["apps"];
            const QString category = Catalog::categoryOf(l.categories);
            if (!category.isEmpty())
                ++counts[category];
        }
    }
    return counts;
}

void ListingModel::refresh() {
    beginResetModel();
    m_rows.clear();
    m_total = 0;
    m_installed = 0;
    if (m_catalog) {
        const auto &listings = m_catalog->listings();
        QVector<QPair<int, int>> scored;
        for (int i = 0; i < listings.size(); ++i) {
            if (!matches(i))
                continue;
            const Listing &l = listings[i];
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
        m_total = int(scored.size());
        if (ranked && scored.size() > SearchCap)
            scored.resize(SearchCap);
        m_rows.reserve(scored.size());
        for (const auto &s : scored) {
            m_rows << s.second;
            for (const int p : listings[s.second].packages)
                if (m_catalog->packages()[p].installed) {
                    ++m_installed;
                    break;
                }
        }
    }
    endResetModel();
    emit countChanged();
}

void ListingModel::touch() {
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {QueuedRole, UpdateRole, InstalledRole});
}
