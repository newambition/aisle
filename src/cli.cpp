#include "cli.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>

#include <cstdio>

#include "appstreamdata.h"
#include "aur.h"
#include "catalog.h"
#include "listingmodel.h"
#include "system.h"
#include "updates.h"

namespace Cli {

namespace {

QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}
QTextStream &err() {
    static QTextStream stream(stderr);
    return stream;
}

QString tr(const char *text) {
    return QCoreApplication::translate("Cli", text);
}

struct Loaded {
    Catalog catalog;
    QString error;
};

// The same read-only sources the window uses.
bool loadCatalog(Catalog &catalog, QString *error) {
    const QString expac = System::findProgram("expac");
    if (expac.isEmpty()) {
        *error = tr("expac isn't installed; Aisle needs it to read pacman's database.");
        return false;
    }
    int code = 0;
    const QByteArray sync = System::runCommand(expac, Catalog::syncArguments(), &code);
    const QByteArray local = System::runCommand(expac, Catalog::localArguments(), &code);
    QString appError;
    const QVector<AppData> apps = loadAppStream({}, qEnvironmentVariable("AISLE_APPSTREAM_DIR"), &appError);
    catalog.build(sync, local, System::repoOrder(), apps);
    return true;
}

QVector<Package> aurSearch(const QString &term, QString *error) {
    AurClient aur;
    QEventLoop loop;
    QVector<Package> result;
    QObject::connect(&aur, &AurClient::searchFinished, &loop,
                     [&](const QString &, const QVector<Package> &packages, const QString &e) {
                         result = packages;
                         *error = e;
                         loop.quit();
                     });
    aur.search(term);
    loop.exec();
    return result;
}

QVector<Package> aurInfo(const QStringList &names, QString *error) {
    AurClient aur;
    QEventLoop loop;
    QVector<Package> result;
    QObject::connect(&aur, &AurClient::infoFinished, &loop,
                     [&](const QString &, const QVector<Package> &packages, const QString &e) {
                         result = packages;
                         *error = e;
                         loop.quit();
                     });
    aur.info(names);
    loop.exec();
    return result;
}

QJsonObject packageJson(const Package &p) {
    QJsonObject o{{"name", p.name},
                  {"source", sourceKey(p.source)},
                  {"repo", p.repo},
                  {"version", p.version},
                  {"installed", p.installed},
                  {"installedVersion", p.installedVersion},
                  {"description", p.description},
                  {"url", p.url},
                  {"downloadSize", p.downloadSize},
                  {"installedSize", p.installedSize},
                  {"depends", QJsonArray::fromStringList(p.depends)},
                  {"licenses", QJsonArray::fromStringList(p.licenses)}};
    if (!p.shadows.isEmpty())
        o.insert("shadows", p.shadows);
    if (p.source == Source::Aur) {
        QJsonArray signalArray;
        for (const QVariant &s : AurClient::trustSignals(p.aur, QDateTime::currentSecsSinceEpoch()))
            signalArray << s.toMap().value("kind").toString();
        o.insert("aur", QJsonObject{{"known", p.aur.known},
                                    {"pkgbase", p.pkgbase},
                                    {"maintainer", p.aur.maintainer.isEmpty() ? QJsonValue() : QJsonValue(p.aur.maintainer)},
                                    {"votes", p.aur.votes},
                                    {"popularity", p.aur.popularity},
                                    {"lastModified", p.aur.lastModified},
                                    {"outOfDate", p.aur.outOfDate ? QJsonValue(p.aur.outOfDate) : QJsonValue()},
                                    {"trustSignals", signalArray}});
    }
    return o;
}

QJsonObject listingJson(const Catalog &catalog, const Listing &l, bool aur) {
    QJsonArray packages;
    for (const int p : l.packages)
        if (ListingModel::visible(catalog.packages()[p], aur))
            packages << packageJson(catalog.packages()[p]);
    QJsonObject o{{"id", l.id}, {"name", l.name}, {"summary", l.summary}, {"rich", l.rich}, {"packages", packages}};
    if (l.rich) {
        o.insert("homepage", l.homepage);
        o.insert("license", l.license);
        o.insert("category", Catalog::categoryOf(l.categories));
        o.insert("screenshots", QJsonArray::fromStringList(l.screenshots));
    }
    return o;
}

int fail(const QString &message, bool json) {
    if (json)
        out() << QJsonDocument(QJsonObject{{"error", message}}).toJson(QJsonDocument::Compact) << "\n";
    err() << "aisle: " << message << "\n";
    return 1;
}

int search(const QStringList &args) {
    const bool json = args.contains("--json"), aur = args.contains("--aur");
    int limit = 20;
    QStringList words;
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == "--limit" && i + 1 < args.size())
            limit = args[++i].toInt();
        else if (!args[i].startsWith("--"))
            words << args[i];
    }
    const QString term = words.join(' ');
    if (term.isEmpty())
        return fail(tr("Usage: aisle search <words> [--aur] [--limit n] [--json]"), json);

    Catalog catalog;
    QString error;
    if (!loadCatalog(catalog, &error))
        return fail(error, json);
    if (aur && term.size() >= 2) {
        const QVector<Package> found = aurSearch(term, &error);
        if (!error.isEmpty())
            return fail(tr("The AUR search failed: %1").arg(error), json);
        catalog.mergeAur(found);
    }

    ListingModel model;
    model.setCatalog(&catalog);
    ListingModel::Filter filter;
    filter.query = term;
    filter.category = "all";
    filter.includePackages = true;
    filter.aur = aur;
    model.setFilter(filter);

    QJsonArray results;
    for (int row = 0; row < model.count() && row < limit; ++row)
        results << listingJson(catalog, catalog.listings()[model.listingAt(row)], aur);
    if (json) {
        out() << QJsonDocument(QJsonObject{{"query", term}, {"results", results}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    for (const QJsonValue &v : results) {
        const QJsonObject l = v.toObject();
        const QJsonObject p = l.value("packages").toArray().first().toObject();
        out() << l.value("name").toString() << "  [" << p.value("source").toString() << "/" << p.value("name").toString()
              << " " << p.value("version").toString() << (p.value("installed").toBool() ? ", installed" : "") << "]\n"
              << "    " << l.value("summary").toString() << "\n";
    }
    if (results.isEmpty())
        out() << tr("Nothing matches \"%1\".").arg(term) << "\n";
    return 0;
}

int info(const QStringList &args) {
    const bool json = args.contains("--json");
    QString name;
    for (const QString &a : args)
        if (!a.startsWith("--"))
            name = a;
    if (name.isEmpty())
        return fail(tr("Usage: aisle info <package> [--json]"), json);

    Catalog catalog;
    QString error;
    if (!loadCatalog(catalog, &error))
        return fail(error, json);
    int p = catalog.findPackage(name);
    // Not in the repos: ask the AUR, which is where the rest lives.
    if (p < 0 || catalog.packages()[p].source == Source::Aur) {
        const QVector<Package> found = aurInfo({name}, &error);
        catalog.mergeAur(found);
        p = catalog.findPackage(name);
    }
    if (p < 0)
        return fail(tr("No package called %1 in the repos or the AUR.").arg(name), json);
    const Listing &l = catalog.listings()[catalog.listingOf(p)];
    const QJsonObject o = listingJson(catalog, l, true);
    if (json) {
        out() << QJsonDocument(o).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    out() << l.name << "\n" << l.summary << "\n";
    for (const QJsonValue &v : o.value("packages").toArray()) {
        const QJsonObject pkg = v.toObject();
        out() << "  " << pkg.value("source").toString() << "/" << pkg.value("name").toString() << " "
              << pkg.value("version").toString();
        if (pkg.value("installed").toBool())
            out() << " (" << tr("installed %1").arg(pkg.value("installedVersion").toString()) << ")";
        out() << "\n";
        const QJsonObject a = pkg.value("aur").toObject();
        if (!a.isEmpty()) {
            out() << "    " << tr("votes %1, maintainer %2").arg(a.value("votes").toInt())
                         .arg(a.value("maintainer").toString().isEmpty() ? tr("none (orphaned)") : a.value("maintainer").toString())
                  << "\n";
            QStringList signalNames;
            for (const QJsonValue &s : a.value("trustSignals").toArray())
                signalNames << s.toString();
            if (!signalNames.isEmpty())
                out() << "    " << tr("trust signals: %1").arg(signalNames.join(", ")) << "\n";
        }
    }
    return 0;
}

int updates(const QStringList &args) {
    const bool json = args.contains("--json");
    Catalog catalog;
    QString error;
    if (!loadCatalog(catalog, &error))
        return fail(error, json);
    QHash<QString, QPair<QString, QString>> installed;
    for (const Package &p : catalog.packages())
        if (p.source == Source::Aur && p.installed)
            installed.insert(p.name, {p.installedVersion, p.pkgbase});

    UpdateChecker checker;
    QEventLoop loop;
    QVector<UpdateItem> repo, aur;
    QStringList errors;
    QObject::connect(&checker, &UpdateChecker::finished, &loop,
                     [&](const QVector<UpdateItem> &r, const QVector<UpdateItem> &a, const QStringList &e,
                         const QVector<Package> &) {
                         repo = r;
                         aur = a;
                         errors = e;
                         loop.quit();
                     });
    checker.check(installed);
    loop.exec();

    auto toJson = [](const QVector<UpdateItem> &items) {
        QJsonArray array;
        for (const UpdateItem &u : items) {
            QJsonObject o{{"name", u.name}, {"from", u.from}, {"to", u.to}};
            if (!u.pkgbase.isEmpty())
                o.insert("pkgbase", u.pkgbase);
            array << o;
        }
        return array;
    };
    if (json) {
        out() << QJsonDocument(QJsonObject{{"repo", toJson(repo)},
                                           {"aur", toJson(aur)},
                                           {"count", repo.size() + aur.size()},
                                           {"errors", QJsonArray::fromStringList(errors)}})
                     .toJson(QJsonDocument::Compact)
              << "\n";
    } else {
        for (const UpdateItem &u : repo)
            out() << u.name << " " << u.from << " -> " << u.to << "\n";
        for (const UpdateItem &u : aur)
            out() << u.name << " " << u.from << " -> " << u.to << " (AUR)\n";
        if (repo.isEmpty() && aur.isEmpty() && errors.isEmpty())
            out() << tr("Everything is up to date.") << "\n";
        for (const QString &e : errors)
            err() << "aisle: " << e << "\n";
    }
    // An update check that couldn't reach a source didn't really answer.
    return errors.isEmpty() ? 0 : 1;
}

int skill(const QStringList &args) {
    if (args.value(0) != "install") {
        err() << tr("Usage: aisle skill install [--dir <skills directory>]") << "\n";
        return 1;
    }
    QString directory = QDir::homePath() + "/.claude/skills";
    const int i = args.indexOf("--dir");
    if (i >= 0 && i + 1 < args.size())
        directory = args[i + 1];
    const QString path = directory + "/aisle/SKILL.md";
    QDir().mkpath(directory + "/aisle");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(skillMarkdown()) < 0 || !file.commit()) {
        err() << "aisle: " << tr("Couldn't write %1.").arg(path) << "\n";
        return 1;
    }
    out() << tr("Installed the Aisle skill at %1").arg(path) << "\n";
    return 0;
}

} // namespace

bool handles(const QString &command) {
    return command == "search" || command == "info" || command == "updates" || command == "skill";
}

QByteArray skillMarkdown() {
    return R"(---
name: aisle
description: Look up apps and packages on an Omarchy machine with Aisle's read-only CLI - search the repos, the Omarchy repo and the AUR, read an AUR package's trust signals, and list pending updates. Use when asked what to install, whether a package exists or can be trusted, or what updates are waiting.
---

# Aisle

Aisle is Omarchy's app store. Its CLI only reads; installs, removals and
updates happen in Aisle's window, where the user sees every command.

- `aisle search <words> [--aur] [--limit n] --json`: apps and packages,
  best match first. Each result lists its packages with `source`
  (`repo`, `omarchy`, `aur`), version and whether it's installed.
- `aisle info <package> --json`: one package, from the repos or the AUR.
  AUR packages carry `aur.trustSignals`: `out-of-date`, `orphaned`, `stale`
  (unchanged for a year), `low-votes`.
- `aisle updates --json`: pending repo and AUR updates. Exits 1 if a source
  couldn't be checked (see `errors`).

Every command exits 0 on success and 1 on failure, with the error on stderr.

To change the system, tell the user what to do in Aisle (`aisle open`), or
the supported Omarchy command: `omarchy-pkg-add`, `omarchy-pkg-aur-add`,
`omarchy-pkg-drop`, `omarchy update`. Never run `pacman -Sy` on its own.
)";
}

int run(const QStringList &arguments) {
    const QString command = arguments.value(0);
    const QStringList rest = arguments.mid(1);
    if (command == "search")
        return search(rest);
    if (command == "info")
        return info(rest);
    if (command == "updates")
        return updates(rest);
    if (command == "skill")
        return skill(rest);
    return 1;
}

} // namespace Cli
