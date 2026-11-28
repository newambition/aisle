#pragma once

#include <QHash>
#include <QVector>

#include "appstreamdata.h"
#include "catalog.h"

// AppStream XML read by hand (Flathub's catalogue, and the metainfo files an
// installed package ships), plus the rules for pairing an AUR package with a
// Flathub app so it can borrow its icon and screenshots before it's built.
namespace Flathub {

// Desktop apps from an AppStream catalogue or metainfo file. Icons come out
// as Flathub icon URLs when iconBase is set ("https://dl.flathub.org/repo/
// appstream/x86_64/icons/128x128/"), otherwise as a theme icon name.
QVector<AppData> parseAppStream(const QByteArray &xml, const QString &iconBase = {});

// Flathub's catalogue and icons for this machine's architecture.
QString architecture();
QString catalogueUrl();
QString iconBase();

// "https://www.Obsidian.md/" -> "obsidian.md"
QString normalizeUrl(const QString &url);
// "obsidian-bin" -> "obsidian"; "Visual Studio Code" -> "visualstudiocode"
QString stripSuffix(const QString &name);
QString squash(const QString &text);
// A development build (-git, -nightly…), which may not look like the app's
// release.
bool isDevelopmentBuild(const QString &name);

class Matcher {
public:
    explicit Matcher(const QVector<AppData> &apps);
    // The index into apps, or -1. Tier 1: the homepage belongs to exactly
    // one Flathub app and the names are the same once the AUR suffix is
    // gone; vendor homepages shared by many apps never match on URL alone. Tier 2: the name without its AUR
    // suffix is the last part of exactly one app's id.
    int match(const Package &package) const;

private:
    bool namesAgree(const QString &stripped, int app) const;

    const QVector<AppData> &m_apps;
    QHash<QString, QVector<int>> m_byUrl, m_byIdTail;
};

} // namespace Flathub
