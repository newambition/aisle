#pragma once

#include <QHash>
#include <QStringList>

#include "appstreamdata.h"

// What installed packages say about themselves: the .desktop entries and
// AppStream metainfo files they ship. Used for AUR packages, which Arch's
// catalogue doesn't cover, so Installed shows their real icons and names.
namespace LocalApps {

// Package -> app data, from `pacman -Ql` of those packages. Off the GUI
// thread; it reads files.
QHash<QString, AppData> read(const QStringList &packages);

// Parsing, for tests: one package's files, as paths on disk.
AppData fromFiles(const QStringList &desktopFiles, const QStringList &metainfoFiles);
AppData parseDesktop(const QByteArray &contents);

} // namespace LocalApps
