#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// What Aisle takes from one AppStream component: plain data, so it can be
// read off the GUI thread and handed over.
struct AppData {
    QString id, name, summary, description, developer, icon, homepage, license;
    QStringList categories, screenshots, thumbnails, packages, keywords;
    bool terminal = false;
};

// Reads Arch's AppStream catalogue (archlinux-appstream-data) through
// AppStreamQt, read-only. extraDirectory, when set, replaces the system
// locations (tests and development point it at an unpacked copy). locale is
// an Omarchy language code; descriptions come in that language when the
// catalogue has it.
QVector<AppData> loadAppStream(const QString &locale, const QString &extraDirectory, QString *error);
