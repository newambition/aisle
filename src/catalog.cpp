#include "catalog.h"

#include <QRegularExpression>
#include <algorithm>

#include "flathub.h"
#include "vercmp.h"

QString sourceKey(Source source) {
    switch (source) {
    case Source::Repo: return "repo";
    case Source::Omarchy: return "omarchy";
    case Source::Aur: return "aur";
    }
    return "repo";
}

namespace {

// expac separates fields with tabs and list items with the unit separator,
// which never appears in package metadata.
const QChar ListSeparator(0x1f);

QStringList splitList(const QString &field) {
    if (field.isEmpty() || field == "None")
        return {};
    return field.split(ListSeparator, Qt::SkipEmptyParts);
}

QString stripConstraint(const QString &dependency) {
    static const QRegularExpression constraint("[<>=].*$");
    return QString(dependency).remove(constraint).trimmed();
}

} // namespace

QStringList Catalog::syncArguments() {
    // repo name version desc download-size installed-size url depends optdepends licenses provides pkgbase arch
    return {"-S", "-l", QString(ListSeparator), "%r\t%n\t%v\t%d\t%k\t%m\t%u\t%E\t%O\t%L\t%S\t%e\t%a"};
}

QStringList Catalog::localArguments() {
    // name version reason desc installed-size url depends optdepends licenses provides pkgbase arch
    return {"-Q", "-l", QString(ListSeparator), "%n\t%v\t%w\t%d\t%m\t%u\t%E\t%O\t%L\t%S\t%e\t%a"};
}

QVector<Package> Catalog::parseSync(const QByteArray &text) {
    QVector<Package> packages;
    const auto lines = QString::fromUtf8(text).split('\n', Qt::SkipEmptyParts);
    packages.reserve(lines.size());
    for (const QString &line : lines) {
        const QStringList f = line.split('\t');
        if (f.size() < 13)
            continue;
        Package p;
        p.repo = f[0];
        p.source = p.repo == "omarchy" ? Source::Omarchy : Source::Repo;
        p.name = f[1];
        p.version = f[2];
        p.description = f[3];
        p.downloadSize = f[4].toLongLong();
        p.installedSize = f[5].toLongLong();
        p.url = f[6] == "None" ? QString() : f[6];
        p.depends = splitList(f[7]);
        p.optDepends = splitList(f[8]);
        p.licenses = splitList(f[9]);
        p.provides = splitList(f[10]);
        p.pkgbase = f[11];
        p.arch = f[12];
        packages << p;
    }
    return packages;
}

QVector<Package> Catalog::parseLocal(const QByteArray &text) {
    QVector<Package> packages;
    const auto lines = QString::fromUtf8(text).split('\n', Qt::SkipEmptyParts);
    packages.reserve(lines.size());
    for (const QString &line : lines) {
        const QStringList f = line.split('\t');
        if (f.size() < 12)
            continue;
        Package p;
        p.name = f[0];
        p.installedVersion = f[1];
        p.version = f[1];
        p.installed = true;
        p.explicitInstall = f[2] == "explicit";
        p.description = f[3];
        p.installedSize = f[4].toLongLong();
        p.url = f[5] == "None" ? QString() : f[5];
        p.depends = splitList(f[6]);
        p.optDepends = splitList(f[7]);
        p.licenses = splitList(f[8]);
        p.provides = splitList(f[9]);
        p.pkgbase = f[10];
        p.arch = f[11];
        packages << p;
    }
    return packages;
}

QStringList Catalog::categoryIds() {
    return {"media", "development", "education", "games", "graphics", "internet", "office", "science", "system",
            "utilities"};
}

QString Catalog::categoryOf(const QStringList &categories) {
    // Ordered so an app's most specific main category wins.
    static const QList<QPair<QString, QString>> map{
        {"Game", "games"},         {"AudioVideo", "media"}, {"Audio", "media"},     {"Video", "media"},
        {"Graphics", "graphics"},  {"Development", "development"}, {"Education", "education"},
        {"Science", "science"},    {"Office", "office"},   {"Network", "internet"}, {"Settings", "system"},
        {"System", "system"},      {"Utility", "utilities"}};
    for (const auto &entry : map)
        if (categories.contains(entry.first))
            return entry.second;
    return {};
}

void Catalog::build(const QByteArray &syncText, const QByteArray &localText, const QStringList &repoOrder,
                    const QVector<AppData> &apps, const QHash<QString, AppData> &installedApps) {
    m_packages.clear();
    m_listings.clear();
    m_listingOf.clear();
    m_listingIndex.clear();

    // pacman installs a name from the first repo in pacman.conf that has it,
    // so that's the package Aisle offers; the others are noted as shadowed.
    QVector<Package> sync = parseSync(syncText);
    auto rank = [&](const QString &repo) {
        const int i = repoOrder.indexOf(repo);
        return i < 0 ? repoOrder.size() : i;
    };
    std::stable_sort(sync.begin(), sync.end(), [&](const Package &a, const Package &b) { return rank(a.repo) < rank(b.repo); });
    QHash<QString, int> first;
    for (const Package &p : sync) {
        if (first.contains(p.name)) {
            Package &winner = m_packages[first.value(p.name)];
            if (winner.shadows.isEmpty())
                winner.shadows = p.repo + " " + p.version;
            continue;
        }
        first.insert(p.name, m_packages.size());
        m_packages << p;
    }

    // Installed state, and foreign packages (built from the AUR or by hand).
    for (const Package &local : parseLocal(localText)) {
        const auto it = first.constFind(local.name);
        if (it != first.constEnd()) {
            Package &p = m_packages[it.value()];
            p.installed = true;
            p.installedVersion = local.installedVersion;
            p.explicitInstall = local.explicitInstall;
        } else {
            Package p = local;
            p.source = Source::Aur;
            p.repo = "aur";
            p.aur.pkgbase = local.pkgbase;
            first.insert(p.name, m_packages.size());
            m_packages << p;
        }
    }

    index();

    // Rich listings from AppStream, merged by component id.
    for (const AppData &app : apps) {
        QVector<int> owned;
        for (const QString &name : app.packages) {
            const int i = m_byName.value(name, -1);
            if (i >= 0 && m_packages[i].source != Source::Aur && !m_listingOf.contains(i))
                owned << i;
        }
        if (owned.isEmpty())
            continue;
        int listingIndex = m_listingIndex.value(app.id, -1);
        if (listingIndex < 0) {
            Listing l;
            l.id = app.id;
            l.name = app.name;
            l.summary = app.summary;
            l.description = app.description;
            l.developer = app.developer;
            l.icon = app.icon;
            l.homepage = app.homepage;
            l.license = app.license;
            l.categories = app.categories;
            l.screenshots = app.screenshots;
            l.thumbnails = app.thumbnails;
            l.rich = true;
            l.haystack = (app.name + ' ' + app.summary + ' ' + app.keywords.join(' ') + ' ' + app.id).toLower();
            listingIndex = m_listings.size();
            m_listingIndex.insert(l.id, listingIndex);
            m_listings << l;
        }
        for (const int i : owned) {
            m_listings[listingIndex].packages << i;
            m_listings[listingIndex].haystack += ' ' + m_packages[i].name.toLower();
            m_listingOf.insert(i, listingIndex);
        }
    }

    // Every other package is a basic listing.
    for (int i = 0; i < m_packages.size(); ++i)
        if (!m_listingOf.contains(i))
            addListingForPackage(i, m_packages[i].source == Source::Aur ? "aur:" : "pkg:");

    // Installed apps without Arch AppStream data describe themselves in their
    // own .desktop and metainfo files, so Installed shows their real icons and
    // whether they're GUI or terminal apps.
    for (auto it = installedApps.cbegin(); it != installedApps.cend(); ++it) {
        const int p = m_byName.value(it.key(), -1);
        const int li = p < 0 ? -1 : m_listingOf.value(p, -1);
        if (li < 0)
            continue;
        Listing &l = m_listings[li];
        if (l.rich && l.borrowedFrom.isEmpty())
            continue;
        const AppData &app = it.value();
        if (!app.name.isEmpty())
            l.name = app.name;
        if (!app.summary.isEmpty())
            l.summary = app.summary;
        l.description = app.description;
        l.developer = app.developer;
        l.icon = app.icon;
        if (!app.homepage.isEmpty())
            l.homepage = app.homepage;
        l.categories = app.categories;
        l.screenshots = app.screenshots;
        l.thumbnails = app.thumbnails;
        l.rich = true;
        l.terminal = app.terminal;
        l.borrowedFrom = "local";
        l.haystack += ' ' + (app.name + ' ' + app.summary + ' ' + app.keywords.join(' ')).toLower();
    }
}

void Catalog::enrichFromFlathub(const QVector<AppData> &flathub) {
    if (flathub.isEmpty())
        return;
    const Flathub::Matcher matcher(flathub);
    QHash<int, int> listingForApp; // Flathub app -> the listing that took it
    // The same app in Arch's catalogue (same AppStream id) keeps its own
    // listing; a matching AUR package becomes another source for it.
    auto plainId = [](QString id) {
        id = id.toLower();
        if (id.endsWith(".desktop"))
            id.chop(8);
        return id;
    };
    QHash<QString, int> archListing;
    for (int li = 0; li < m_listings.size(); ++li)
        if (m_listings[li].rich && m_listings[li].borrowedFrom.isEmpty())
            archListing.insert(plainId(m_listings[li].id), li);
    for (int app = 0; app < flathub.size(); ++app) {
        const int li = archListing.value(plainId(flathub[app].id), -1);
        if (li >= 0)
            listingForApp.insert(app, li);
    }
    for (int li = 0; li < m_listings.size(); ++li) {
        Listing &l = m_listings[li];
        if (l.rich || l.packages.size() != 1 || m_packages[l.packages.first()].source != Source::Aur)
            continue;
        const int p = l.packages.first();
        const int app = matcher.match(m_packages[p]);
        if (app < 0)
            continue;
        const auto taken = listingForApp.constFind(app);
        if (taken != listingForApp.constEnd()) {
            // Another AUR package of the same app: one listing, two sources.
            Listing &target = m_listings[taken.value()];
            target.packages << p;
            target.haystack += ' ' + m_packages[p].name.toLower();
            m_listingOf.insert(p, taken.value());
            l.packages.clear();
            continue;
        }
        const AppData &a = flathub[app];
        l.name = a.name;
        l.summary = a.summary.isEmpty() ? l.summary : a.summary;
        l.description = a.description;
        l.developer = a.developer;
        l.icon = a.icon;
        l.homepage = a.homepage.isEmpty() ? l.homepage : a.homepage;
        l.license = a.license.isEmpty() ? l.license : a.license;
        l.categories = a.categories;
        l.screenshots = a.screenshots;
        l.thumbnails = a.thumbnails;
        l.rich = true;
        l.borrowedFrom = "flathub";
        l.haystack += ' ' + (a.name + ' ' + a.summary + ' ' + a.keywords.join(' ')).toLower();
        listingForApp.insert(app, li);
    }
}

void Catalog::curate() {
    for (Listing &l : m_listings) {
        l.curated = true;
        bool aurOnly = !l.packages.isEmpty(), installed = false;
        for (const int p : l.packages) {
            aurOnly &= m_packages[p].source == Source::Aur;
            installed |= m_packages[p].installed;
        }
        if (!aurOnly || installed)
            continue;
        if (l.borrowedFrom == "flathub") {
            // A recognised desktop app, unless it's only a dev build of one.
            continue;
        }
        const Package &p = m_packages[l.packages.first()];
        const QString stable = Flathub::stripSuffix(p.name);
        const bool devDuplicate = Flathub::isDevelopmentBuild(p.name) && stable != p.name.toLower() &&
                                  (m_byName.contains(stable) || m_byName.contains(stable + "-bin"));
        l.curated = p.aur.popularity > 0 && !p.name.endsWith("-debug") && !devDuplicate;
    }
}

int Catalog::findAurProvider(const QString &name) const {
    const int direct = m_byKey.value("aur:" + name, -1);
    return direct >= 0 ? direct : m_aurProviders.value(name, -1);
}

int Catalog::addListingForPackage(int packageIndex, const QString &idPrefix) {
    const Package &p = m_packages[packageIndex];
    Listing l;
    l.id = idPrefix + p.name;
    l.name = p.name;
    l.summary = p.description;
    l.homepage = p.url;
    l.license = p.licenses.join(", ");
    l.haystack = (p.name + ' ' + p.description + ' ' + p.keywords.join(' ')).toLower();
    l.packages << packageIndex;
    const int listingIndex = m_listings.size();
    m_listingIndex.insert(l.id, listingIndex);
    m_listingOf.insert(packageIndex, listingIndex);
    m_listings << l;
    return listingIndex;
}

void Catalog::index() {
    m_byKey.clear();
    m_byName.clear();
    m_provided.clear();
    m_aurProviders.clear();
    for (int i = 0; i < m_packages.size(); ++i) {
        const Package &p = m_packages[i];
        m_byKey.insert(sourceKey(p.source) + ':' + p.name, i);
        if (!m_byName.contains(p.name) || (m_packages[m_byName.value(p.name)].source == Source::Aur && p.source != Source::Aur))
            m_byName.insert(p.name, i);
        if (p.source != Source::Aur || p.installed) {
            m_provided.insert(p.name);
            for (const QString &provide : p.provides)
                m_provided.insert(stripConstraint(provide));
        }
    }
}

namespace {

QString stripAurSuffix(const QString &name) {
    static constexpr QLatin1String suffixes[] = {
        QLatin1String("-bin"),
        QLatin1String("-git"),
        QLatin1String("-appimage"),
        QLatin1String("-nightly"),
        QLatin1String("-beta"),
    };
    for (const QLatin1String s : suffixes) {
        if (name.endsWith(s))
            return name.left(name.size() - s.size());
    }
    return name;
}

} // namespace

void Catalog::mergeAur(const QVector<Package> &aurPackages) {
    const qsizetype expectedTotal = m_packages.size() + aurPackages.size();
    m_packages.reserve(expectedTotal);
    m_listings.reserve(m_listings.size() + aurPackages.size());
    m_byKey.reserve(expectedTotal);
    m_byName.reserve(expectedTotal);
    m_listingOf.reserve(expectedTotal);
    m_listingIndex.reserve(m_listings.size() + aurPackages.size());
    m_aurProviders.reserve(m_aurProviders.size() + aurPackages.size() / 4);

    for (const Package &incoming : aurPackages) {
        const QString aurKey = QLatin1String("aur:") + incoming.name;
        const int existing = m_byKey.value(aurKey, -1);
        if (existing >= 0) {
            Package &p = m_packages[existing];
            const bool hadDetail = p.aur.detailed;
            const QStringList depends = p.aur.depends, makeDepends = p.aur.makeDepends;
            p.aur = incoming.aur;
            // A search result carries no dependencies; keep what info gave us.
            if (hadDetail && !incoming.aur.detailed) {
                p.aur.detailed = true;
                p.aur.depends = depends;
                p.aur.makeDepends = makeDepends;
            }
            p.version = incoming.version;
            if (p.description.isEmpty())
                p.description = incoming.description;
            if (p.url.isEmpty())
                p.url = incoming.url;
            if (!incoming.licenses.isEmpty())
                p.licenses = incoming.licenses;
            continue;
        }
        // The repos win over an AUR package of the same name, as in yay.
        if (m_byKey.contains(QLatin1String("repo:") + incoming.name) ||
            m_byKey.contains(QLatin1String("omarchy:") + incoming.name))
            continue;

        const int packageIndex = m_packages.size();
        m_packages << incoming;
        m_byKey.insert(aurKey, packageIndex);
        for (const QString &provide : incoming.provides)
            m_aurProviders.insert(stripConstraint(provide), packageIndex);
        if (!m_byName.contains(incoming.name))
            m_byName.insert(incoming.name, packageIndex);

        const QString base = stripAurSuffix(incoming.name);
        int target = -1;
        const int exactRepo = m_byName.value(incoming.name, -1);
        if (exactRepo >= 0 && m_packages[exactRepo].source != Source::Aur) {
            target = m_listingOf.value(exactRepo, -1);
        } else if (base != incoming.name) {
            const int baseRepo = m_byName.value(base, -1);
            if (baseRepo >= 0 && m_packages[baseRepo].source != Source::Aur)
                target = m_listingOf.value(baseRepo, -1);
        }
        if (target >= 0) {
            m_listings[target].packages << packageIndex;
            m_listings[target].haystack += ' ' + incoming.name.toLower();
            m_listingOf.insert(packageIndex, target);
        } else {
            addListingForPackage(packageIndex, QStringLiteral("aur:"));
        }
    }
}

int Catalog::findPackage(const QString &name, Source source) const {
    return m_byKey.value(sourceKey(source) + ':' + name, -1);
}

int Catalog::findPackage(const QString &name) const {
    return m_byName.value(name, -1);
}

bool Catalog::satisfiedWithoutAur(const QString &dependency) const {
    return m_provided.contains(stripConstraint(dependency));
}

QStringList Catalog::databaseAhead() const {
    QStringList ahead;
    for (const Package &p : m_packages)
        if (p.installed && p.source != Source::Aur && vercmp(p.version, p.installedVersion) > 0)
            ahead << p.name;
    return ahead;
}

int Catalog::score(const Listing &listing, const QString &query, const QStringList &packageNames) {
    const QString q = query.trimmed().toLower();
    if (q.isEmpty())
        return 1;
    for (const QString &token : q.split(' ', Qt::SkipEmptyParts))
        if (!listing.haystack.contains(token))
            return 0;

    const QString name = listing.name.toLower();
    int score = 100;
    if (name == q)
        score = 1000;
    else if (packageNames.contains(q))
        score = 950;
    else if (name.startsWith(q))
        score = 800;
    else if (std::any_of(packageNames.begin(), packageNames.end(), [&](const QString &n) { return n.startsWith(q); }))
        score = 700;
    else if (name.contains(q))
        score = 500;
    else if (listing.summary.toLower().contains(q))
        score = 200;
    // Apps with descriptions and screenshots rank above bare packages, and
    // shorter names above longer ones that merely contain the query.
    if (listing.rich)
        score += 60;
    score -= std::min<int>(40, name.size());
    return std::max(score, 1);
}
