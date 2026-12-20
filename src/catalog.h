#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include "appstreamdata.h"

// Where a package comes from. Flatpak arrives later.
enum class Source { Repo, Omarchy, Aur };

QString sourceKey(Source source); // "repo", "omarchy", "aur"

// What the AUR says about a package: the trust signals and the commit the
// review step compares against.
struct AurInfo {
    bool known = false; // false for a foreign package the AUR doesn't have
    bool detailed = false; // true once an info query (with dependencies) came back
    QString pkgbase, maintainer, version;
    int votes = 0;
    double popularity = 0;
    qint64 outOfDate = 0, lastModified = 0, firstSubmitted = 0; // seconds since the epoch
    QStringList depends, makeDepends;
};

struct Package {
    QString name, repo, version, installedVersion, description, url, arch, pkgbase;
    // Another repo's package of the same name that pacman won't pick, because
    // this repo comes first in pacman.conf: "extra 158.0.1-1".
    QString shadows;
    QStringList depends, optDepends, licenses, provides, keywords;
    qint64 downloadSize = 0, installedSize = 0;
    Source source = Source::Repo;
    bool installed = false, explicitInstall = false;
    AurInfo aur;
};

// One app as shown in the catalogue, and the packages that provide it.
struct Listing {
    QString id, name, summary, description, developer, icon, homepage, license;
    QStringList categories, screenshots, thumbnails;
    QString haystack; // lowercased text search runs over
    bool rich = false;
    bool terminal = false;
    bool isGui() const { return rich && !terminal; }
    // Where an AUR listing's icon, screenshots and description came from:
    // "flathub" (borrowed, matched by name or homepage), "local" (the
    // installed package's own .desktop and metainfo files), or "".
    QString borrowedFrom;
    // Shown when browsing. Searches find everything; browsing leaves out the
    // AUR's long tail (unused, debug and duplicate development packages).
    bool curated = true;
    QVector<int> packages;
};

// The browsable catalogue, built read-only from pacman's local and sync
// databases (through expac), Arch's AppStream data, and the AUR web API.
class Catalog {
public:
    // The expac formats build() expects, one package per line.
    static QStringList syncArguments();
    static QStringList localArguments();

    void build(const QByteArray &syncText, const QByteArray &localText, const QStringList &repoOrder,
               const QVector<AppData> &apps, const QHash<QString, AppData> &installedApps = {});

    // Gives AUR-only listings a Flathub app's icon, screenshots, description
    // and categories when the package matches it (see Flathub::Matcher).
    // AUR packages that match the same app share one listing.
    void enrichFromFlathub(const QVector<AppData> &flathub);
    // Decides which AUR-only listings browsing shows.
    void curate();

    // An AUR package that is, or provides, this name; -1 if none.
    int findAurProvider(const QString &name) const;

    // Adds or refreshes AUR packages (search or info results). A package
    // whose name matches an app's repo package, or that name with a -bin,
    // -git or -appimage suffix, becomes another source for that app.
    void mergeAur(const QVector<Package> &aurPackages);

    const QVector<Package> &packages() const { return m_packages; }
    const QVector<Listing> &listings() const { return m_listings; }
    Package &package(int index) { return m_packages[index]; }

    int findPackage(const QString &name, Source source) const;
    int findPackage(const QString &name) const; // any source, repos first
    int listingOf(int packageIndex) const { return m_listingOf.value(packageIndex, -1); }
    int findListing(const QString &id) const { return m_listingIndex.value(id, -1); }

    // True when a dependency (name, maybe with a version constraint) is
    // provided by the repos or already installed, so yay won't fetch it from
    // the AUR.
    bool satisfiedWithoutAur(const QString &dependency) const;

    // Installed packages the sync database has newer versions of. Non-empty
    // means the package lists were refreshed without a full upgrade, so any
    // install now would be a partial upgrade.
    QStringList databaseAhead() const;

    // Higher is better; 0 means the listing doesn't match.
    static int score(const Listing &listing, const QString &query, const QStringList &packageNames);

    // AppStream's main categories mapped to Aisle's category ids.
    static QString categoryOf(const QStringList &appStreamCategories);
    static QStringList categoryIds();

    static QVector<Package> parseSync(const QByteArray &text);
    static QVector<Package> parseLocal(const QByteArray &text);

private:
    int addListingForPackage(int packageIndex, const QString &idPrefix);
    void index();

    QVector<Package> m_packages;
    QVector<Listing> m_listings;
    QHash<QString, int> m_byKey; // "repo:name"
    QHash<QString, int> m_byName; // the first source's package
    QHash<int, int> m_listingOf;
    QHash<QString, int> m_listingIndex;
    QSet<QString> m_provided; // names and provides of repo and installed packages
    QHash<QString, int> m_aurProviders; // AUR provides -> package
};
