#pragma once

#include <QString>

// pacman's version comparison (alpm_pkg_vercmp): negative when a is older
// than b, zero when they are the same, positive when a is newer. A port, so
// AUR updates are judged exactly as yay and pacman judge them.
int vercmp(const QString &a, const QString &b);
