#include "listingmodel.h"

#include <algorithm>
#include <cmath>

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
    m_factsCache.clear();
    refresh();
}

ListingModel::Facts ListingModel::facts(int li) const {
    const auto cached = m_factsCache.constFind(li);
    if (cached != m_factsCache.constEnd())
        return *cached;
    Facts f;
    for (const int p : m_catalog->listings()[li].packages) {
        const Package &pkg = m_catalog->packages()[p];
        if (!visible(pkg, m_filter.aur))
            continue;
        f.visible = true;
        f.omarchy |= pkg.source == Source::Omarchy;
        f.anyExplicit |= pkg.installed && pkg.explicitInstall;
        if (!m_filter.source.isEmpty() && sourceKey(pkg.source) != m_filter.source)
            continue;
        f.source = true;
        f.installed |= pkg.installed;
        f.explicitInstalled |= pkg.installed && pkg.explicitInstall;
    }
    m_factsCache.insert(li, f);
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
    const bool allowPackages = m_filter.includePackages;
    if (m_filter.tab == "installed")
        return f.explicitInstalled && (allowPackages || l.isGui());
    // A search looks through everything, whatever the category, defaulting to GUI apps.
    if (!m_filter.query.trimmed().isEmpty())
        return allowPackages || l.isGui();
    // Browsing leaves out the AUR's long tail.
    if (!l.curated)
        return false;
    if (m_filter.category == "all")
        return true;
    if (m_filter.category == "omarchy")
        return f.omarchy && (allowPackages || l.isGui());
    if (m_filter.category == "apps")
        return l.isGui();
    return l.isGui() && Catalog::categoryOf(l.categories) == m_filter.category;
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
        const Listing &l = listings[li];
        // The Installed tab's count ignores the source/state filters: it's how
        // many items the Installed tab will show.
        if (f.anyExplicit && (m_filter.includePackages || l.isGui()))
            ++counts["@installed"];
        if (!f.source || !passesState(li, f) || !l.curated)
            continue;
        ++counts["all"];
        if (f.omarchy && (m_filter.includePackages || l.isGui()))
            ++counts["omarchy"];
        if (l.isGui()) {
            ++counts["apps"];
            const QString category = Catalog::categoryOf(l.categories);
            if (!category.isEmpty())
                ++counts[category];
        }
    }
    return counts;
}

void ListingModel::refresh() {
    m_factsCache.clear();
    beginResetModel();
    m_rows.clear();
    m_total = 0;
    m_installed = 0;
    m_hiddenPackages = 0;
    if (m_catalog) {
        const auto &listings = m_catalog->listings();
        QVector<QPair<int, int>> scored;
        QHash<int, int> votes; // listing -> its most-voted AUR package's votes
        const bool ranked = !m_filter.query.trimmed().isEmpty();
        const bool byVotes = !ranked && m_filter.source == "aur";
        const bool checkHidden = !m_filter.includePackages &&
                                 (ranked || m_filter.tab == "installed" || m_filter.category == "omarchy");
        for (int i = 0; i < listings.size(); ++i) {
            const Listing &l = listings[i];
            const bool isMatch = matches(i);
            const bool hiddenCandidate = !isMatch && checkHidden && !l.isGui();
            if (!isMatch && !hiddenCandidate)
                continue;
            QStringList names;
            bool fromRepos = false;
            int mostVotes = -1;
            for (const int p : l.packages) {
                const Package &pkg = m_catalog->packages()[p];
                names << pkg.name;
                if (!visible(pkg, m_filter.aur))
                    continue;
                if (pkg.source == Source::Aur)
                    mostVotes = std::max(mostVotes, pkg.aur.votes);
                else
                    fromRepos = true;
            }
            if (hiddenCandidate) {
                const Facts f = facts(i);
                if (!f.visible || !f.source || !passesState(i, f))
                    continue;
                if (m_filter.tab == "installed") {
                    if (!f.explicitInstalled || (ranked && Catalog::score(l, m_filter.query, names) <= 0))
                        continue;
                } else if (ranked) {
                    if (Catalog::score(l, m_filter.query, names) <= 0)
                        continue;
                } else if (m_filter.category == "omarchy") {
                    if (!l.curated || !f.omarchy)
                        continue;
                }
                ++m_hiddenPackages;
                continue;
            }
            int s = Catalog::score(l, m_filter.query, names);
            if (s <= 0)
                continue;
            // Within a match tier, prefer the repos, then well-used AUR
            // packages over the long tail of unused ones.
            if (ranked)
                s += fromRepos ? 25 : mostVotes > 0 ? std::min(35, int(7 * std::log10(1.0 + mostVotes))) : 0;
            if (byVotes)
                votes.insert(i, mostVotes);
            scored << qMakePair(s, i);
        }
        std::sort(scored.begin(), scored.end(), [&](const QPair<int, int> &a, const QPair<int, int> &b) {
            if (ranked && a.first != b.first)
                return a.first > b.first;
            if (byVotes) {
                const int va = votes.value(a.second), vb = votes.value(b.second);
                if (va != vb)
                    return va > vb;
            }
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
            if (facts(s.second).installed)
                ++m_installed;
        }
    }
    endResetModel();
    emit countChanged();
}

void ListingModel::touch() {
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {QueuedRole, UpdateRole, InstalledRole});
}
