#include "localapps.h"

#include <QFile>
#include <QUrl>

#include "flathub.h"
#include "system.h"

namespace LocalApps {

AppData parseDesktop(const QByteArray &contents) {
    AppData app;
    bool inEntry = false, hidden = false;
    for (const QByteArray &raw : contents.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith('[')) {
            inEntry = line == "[Desktop Entry]";
            continue;
        }
        if (!inEntry || line.startsWith('#'))
            continue;
        const int eq = line.indexOf('=');
        if (eq < 0)
            continue;
        // Untranslated keys only; Name[da] and friends are left alone.
        const QString key = line.left(eq).trimmed(), value = line.mid(eq + 1).trimmed();
        if (key == "Name")
            app.name = value;
        else if (key == "Comment")
            app.summary = value;
        else if (key == "Icon")
            app.icon = value.startsWith('/') ? QUrl::fromLocalFile(value).toString() : "image://icon/" + value;
        else if (key == "Categories")
            app.categories = value.split(';', Qt::SkipEmptyParts);
        else if (key == "Keywords")
            app.keywords = value.split(';', Qt::SkipEmptyParts);
        else if ((key == "NoDisplay" || key == "Hidden") && value == "true")
            hidden = true;
        else if (key == "Type" && value != "Application")
            hidden = true;
        else if (key == "Terminal" && value == "true")
            app.terminal = true;
    }
    return hidden ? AppData() : app;
}

AppData fromFiles(const QStringList &desktopFiles, const QStringList &metainfoFiles) {
    AppData app;
    for (const QString &path : metainfoFiles) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QVector<AppData> apps = Flathub::parseAppStream(file.readAll());
        if (!apps.isEmpty()) {
            app = apps.first();
            break;
        }
    }
    // The .desktop entry fills in what metainfo left out, the icon above all.
    // If a package ships several, prefer a visible GUI entry over a terminal one.
    AppData desktop;
    for (const QString &path : desktopFiles) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const AppData candidate = parseDesktop(file.readAll());
        if (candidate.name.isEmpty())
            continue;
        if (desktop.name.isEmpty() || (desktop.terminal && !candidate.terminal))
            desktop = candidate;
        if (!desktop.terminal)
            break;
    }
    if (!desktop.name.isEmpty()) {
        if (app.name.isEmpty())
            app.name = desktop.name;
        if (app.summary.isEmpty())
            app.summary = desktop.summary;
        if (app.icon.isEmpty())
            app.icon = desktop.icon;
        if (app.categories.isEmpty())
            app.categories = desktop.categories;
        if (app.keywords.isEmpty())
            app.keywords = desktop.keywords;
        app.terminal = desktop.terminal;
    }
    return app;
}

QHash<QString, AppData> read(const QStringList &packages) {
    QHash<QString, AppData> result;
    if (packages.isEmpty())
        return result;
    int code = 0;
    const QByteArray out = System::runCommand(System::findProgram("pacman"), QStringList{"-Ql"} + packages, &code, 20000);
    QHash<QString, QStringList> desktop, metainfo;
    for (const QByteArray &line : out.split('\n')) {
        const int space = line.indexOf(' ');
        if (space < 0)
            continue;
        const QString package = QString::fromUtf8(line.left(space)), path = QString::fromUtf8(line.mid(space + 1));
        if (path.startsWith("/usr/share/applications/") && path.endsWith(".desktop"))
            desktop[package] << path;
        else if (path.startsWith("/usr/share/metainfo/") && path.endsWith(".xml"))
            metainfo[package] << path;
    }
    for (const QString &package : packages) {
        if (!desktop.contains(package) && !metainfo.contains(package))
            continue;
        const AppData app = fromFiles(desktop.value(package), metainfo.value(package));
        if (!app.name.isEmpty())
            result.insert(package, app);
    }
    return result;
}

} // namespace LocalApps
