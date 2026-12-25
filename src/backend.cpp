#include "backend.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QtConcurrent>

#include "flathub.h"
#include "localapps.h"
#include "steprunner.h"
#include "system.h"

namespace {

SystemSnapshot readSystem() {
    SystemSnapshot s;
    const QString expac = System::findProgram("expac");
    if (expac.isEmpty()) {
        s.expacMissing = true;
    } else {
        int code = 0;
        s.syncText = System::runCommand(expac, Catalog::syncArguments(), &code);
        s.localText = System::runCommand(expac, Catalog::localArguments(), &code);
    }
    // Installed packages (explicit or foreign): read their .desktop and
    // metainfo files so Installed shows real icons and GUI/terminal status
    // even when Arch's AppStream data doesn't cover them.
    QSet<QString> synced;
    for (const Package &p : Catalog::parseSync(s.syncText))
        synced.insert(p.name);
    QStringList inspected;
    for (const Package &p : Catalog::parseLocal(s.localText))
        if (p.explicitInstall || !synced.contains(p.name))
            inspected << p.name;
    s.installedApps = LocalApps::read(inspected);
    s.repoOrder = System::repoOrder();
    s.channel = System::channel();
    s.mirror = System::mirror();
    s.databaseTime = System::databaseTime();
    s.pacmanLocked = System::pacmanLocked();
    s.installHelper = System::installHelperName();
    for (const QString &helper : {s.installHelper, QString("omarchy-pkg-aur-add"), QString("omarchy-pkg-drop"),
                                  QString("omarchy")})
        if (System::findProgram(helper).isEmpty())
            s.missingHelpers << helper;
    return s;
}

QString stripConstraint(const QString &dependency) {
    static const QRegularExpression constraint("[<>=:].*$");
    return QString(dependency).remove(constraint).trimmed();
}

QString queueKey(const QString &name, Source source) {
    return sourceKey(source) + ':' + name;
}

QString cacheDirectoryFor(const Backend::Options &options) {
    return options.cacheDirectory.isEmpty() ? CachedFile::cacheDirectory() : options.cacheDirectory;
}

QDateTime modified(const QString &path) {
    return QFileInfo(path).lastModified();
}

} // namespace

Backend::Backend(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_companionDirectory(options.companionDirectory),
      // The AUR regenerates its list every few minutes; a copy under six
      // hours old is plenty for browsing. Flathub's changes a few times a day.
      m_aurDump(QUrl("https://aur.archlinux.org/packages-meta-ext-v1.json.gz"),
                cacheDirectoryFor(options) + "/packages-meta-ext-v1.json.gz", 6 * 3600),
      m_flathubCatalogue(QUrl(Flathub::catalogueUrl()),
                         cacheDirectoryFor(options) + "/flathub-appstream-" + Flathub::architecture() + ".xml.gz",
                         24 * 3600),
      m_reviews(options.stateDirectory.isEmpty()
                                                         ? QString()
                                                         : options.stateDirectory + "/aur-reviews.json"),
      m_runner(options.program,
               options.runtimeDirectory.isEmpty() ? System::runtimeDirectory() : options.runtimeDirectory,
               (options.stateDirectory.isEmpty() ? System::stateDirectory() : options.stateDirectory) +
                   "/history.jsonl") {
    if (m_companionDirectory.isEmpty()) {
        if (!qEnvironmentVariableIsEmpty("AISLE_COMPANION_DIR"))
            m_companionDirectory = qEnvironmentVariable("AISLE_COMPANION_DIR");
        else {
            const QString candidate = QCoreApplication::applicationDirPath() + "/../share/aisle/companion";
            if (QDir(candidate).exists())
                m_companionDirectory = QDir(candidate).absolutePath();
            else if (QDir("/usr/share/aisle/companion").exists())
                m_companionDirectory = "/usr/share/aisle/companion";
        }
    }
    m_model.setCatalog(&m_catalog);
    m_model.queuedState = [this](int li) { return queuedState(li); };
    m_model.hasUpdate = [this](int li) {
        for (const int p : m_catalog.listings()[li].packages) {
            const QString &name = m_catalog.packages()[p].name;
            for (const auto &u : m_repoUpdates)
                if (u.name == name)
                    return true;
            for (const auto &u : m_aurUpdates)
                if (u.name == name)
                    return true;
        }
        return false;
    };

    QSettings settings = m_options.settingsPath.isEmpty() ? QSettings("aisle", "aisle")
                                                          : QSettings(m_options.settingsPath, QSettings::IniFormat);
    m_filter.aur = settings.value("aur/enabled", false).toBool();

    connect(&m_systemWatcher, &QFutureWatcher<SystemSnapshot>::finished, this, [this] {
        m_system = m_systemWatcher.result();
        applySnapshot();
    });
    connect(&m_appWatcher, &QFutureWatcher<QPair<QVector<AppData>, QString>>::finished, this, [this] {
        const auto result = m_appWatcher.result();
        m_apps = result.first;
        m_appStreamError = result.second;
        m_appStreamLoaded = true;
        m_richLoading = false;
        emit loadingChanged();
        emit problemsChanged();
        rebuildCatalog();
    });

    m_aurDebounce.setSingleShot(true);
    m_aurDebounce.setInterval(350);
    connect(&m_aurDebounce, &QTimer::timeout, this, &Backend::searchAur);
    connect(&m_aurSearch, &AurClient::searchFinished, this,
            [this](const QString &term, const QVector<Package> &packages, const QString &error) {
                if (term != m_filter.query.trimmed())
                    return;
                m_aurBusy = false;
                m_aurError = error;
                for (const Package &p : packages)
                    if (!m_aurSeen.contains(p.name) || !m_aurSeen.value(p.name).aur.detailed)
                        m_aurSeen.insert(p.name, p);
                m_catalog.mergeAur(packages);
                emit aurStateChanged();
                refilter();
            });
    auto fetched = [this](bool changed, const QString &error) {
        // A failed refresh keeps the last copy; only a missing one is a
        // problem worth reporting.
        if (!error.isEmpty() && !m_aurDump.exists())
            m_aurError = tr("Couldn't download the AUR's package list: %1").arg(error);
        if (m_aurDump.busy() || m_flathubCatalogue.busy())
            return;
        const bool stale = m_aurDump.exists() &&
                           (!aurIndexReady() || modified(m_aurDump.path()) > m_aurListLoaded ||
                            (m_flathubCatalogue.exists() && modified(m_flathubCatalogue.path()) > m_flathubLoaded));
        if (changed || stale) {
            loadAurIndex();
            return;
        }
        m_aurListLoading = false;
        emit aurStateChanged();
        if (!m_pendingRun.isEmpty())
            verifyAndRun(m_pendingRun);
    };
    connect(&m_aurDump, &CachedFile::finished, this, [this, fetched](bool changed, const QString &error) {
        // An update must see the AUR as it is now; an old copy could hide a
        // change yay would build without a review.
        if (!error.isEmpty() && m_pendingRun == "update") {
            m_aurListLoading = false;
            emit aurStateChanged();
            abortRun(tr("Couldn't refresh the AUR's package list to check for last-minute changes: %1").arg(error));
            return;
        }
        fetched(changed, error);
    });
    connect(&m_flathubCatalogue, &CachedFile::finished, this, fetched);
    connect(&m_aurIndexWatcher, &QFutureWatcher<AurIndex>::finished, this, [this] {
        const AurIndex index = m_aurIndexWatcher.result();
        m_aurListLoading = false;
        if (index.packages.isEmpty())
            m_aurError = index.error.isEmpty() ? tr("The AUR's package list was empty.") : index.error;
        else
            setAurIndex(index.packages, index.flathub);
        emit aurStateChanged();
        if (!m_pendingRun.isEmpty())
            verifyAndRun(m_pendingRun);
    });
    connect(&m_aurInfo, &AurClient::infoFinished, this,
            [this](const QString &tag, const QVector<Package> &packages, const QString &error) {
                for (const Package &p : packages)
                    m_aurSeen.insert(p.name, p);
                m_catalog.mergeAur(packages);
                if (tag.startsWith("deps:")) {
                    // deps:<root>:<depth>:<name,name>
                    const QStringList parts = tag.split(':');
                    const QString root = parts.value(1);
                    const int depth = parts.value(2).toInt();
                    const QStringList asked = parts.value(3).split(',', Qt::SkipEmptyParts);
                    QStringList next;
                    for (const QString &name : asked) {
                        const auto it = std::find_if(packages.begin(), packages.end(),
                                                     [&](const Package &p) { return p.name == name; });
                        if (it == packages.end()) {
                            if (name != root && error.isEmpty() && !m_missingDependencies[root].contains(name))
                                m_missingDependencies[root] << name;
                            continue;
                        }
                        if (name != root && !m_dependencyBases[root].contains(it->pkgbase))
                            m_dependencyBases[root] << it->pkgbase;
                        for (const QString &dep : it->aur.depends + it->aur.makeDepends) {
                            const QString depName = stripConstraint(dep);
                            if (depName.isEmpty() || m_catalog.satisfiedWithoutAur(depName) || depName == root ||
                                next.contains(depName) || asked.contains(depName))
                                continue;
                            const auto seen = m_aurSeen.constFind(depName);
                            if (seen != m_aurSeen.constEnd() && seen->aur.detailed &&
                                m_dependencyBases[root].contains(seen->pkgbase))
                                continue;
                            next << depName;
                        }
                    }
                    if (!error.isEmpty())
                        emit notify("failed", tr("Couldn't check AUR dependencies: %1").arg(error));
                    m_resolving[root] = std::max(0, m_resolving.value(root) - 1);
                    if (error.isEmpty() && !next.isEmpty() && depth < 4)
                        resolveDependencies(root, next, depth + 1);
                    refilter();
                    emit queueChanged();
                    if (m_scanAfterResolve) {
                        bool stillResolving = false;
                        for (const Queue::Item &item : m_queue.items())
                            if (m_resolving.value(item.name) > 0)
                                stillResolving = true;
                        if (!error.isEmpty()) {
                            // The dependency graph is incomplete; don't start a scan
                            // (or a run) from partial information.
                            m_scanAfterResolve = false;
                            emit scanningChanged();
                        } else if (!stillResolving) {
                            m_scanAfterResolve = false;
                            emit scanningChanged();
                            scanAndRunQueue();
                        }
                    }
                    return;
                }
                rebuildSelected();
                m_model.touch();
            });
    connect(&m_aurReview, &AurClient::reviewFinished, this, [this](const ReviewData &data) {
        if (!m_review.value("open").toBool() || data.pkgbase != m_review.value("pkgbase").toString())
            return;
        populateReview(data);
    });
    connect(&m_aurScan, &AurClient::reviewFinished, this, [this](const ReviewData &data) {
        if (!m_scanPending.remove(data.pkgbase))
            return;
        m_scanResults.insert(data.pkgbase, data);
        if (m_scanPending.isEmpty())
            finishScan();
    });

    connect(&m_updates, &UpdateChecker::finished, this,
            [this](const QVector<UpdateItem> &repo, const QVector<UpdateItem> &aur, const QStringList &errors,
                   const QVector<Package> &aurInfo) {
                m_repoUpdates = repo;
                m_aurUpdates = aur;
                m_updatesErrors = errors;
                m_updatesCheckedAt = QDateTime::currentDateTime();
                for (const Package &p : aurInfo)
                    m_aurSeen.insert(p.name, p);
                m_catalog.mergeAur(aurInfo);
                m_updateRow = std::clamp(m_updateRow, 0, std::max(0, updateCount() - 1));
                emit updatesChanged();
                if (m_filter.state == "updates")
                    refilter();
                m_model.touch();
                rebuildSelected();
            });

    connect(&m_runner, &TransactionRunner::finished, this, &Backend::onFinished);
    connect(&m_runner, &TransactionRunner::runningChanged, this, [this] { emit queueChanged(); });
}

QString Backend::version() const {
    return QCoreApplication::applicationVersion();
}

QVariantList Backend::problems() const {
    QVariantList list;
    if (m_system.expacMissing)
        list << QVariantMap{{"kind", "expac-missing"}};
    if (!m_system.missingHelpers.isEmpty())
        list << QVariantMap{{"kind", "helper-missing"}, {"detail", m_system.missingHelpers.join(", ")}};
    if (m_appStreamLoaded && m_apps.isEmpty()) {
        const bool present = !m_options.appStreamDirectory.isEmpty() || QFileInfo::exists("/usr/share/swcatalog/xml");
        list << QVariantMap{{"kind", present ? "appstream-error" : "appstream-missing"}, {"detail", m_appStreamError}};
    }
    // Arch's AppStream icons are JPEG XL, which Qt reads through kimageformats.
    if (m_appStreamLoaded && !m_apps.isEmpty() && !QImageReader::supportedImageFormats().contains("jxl"))
        list << QVariantMap{{"kind", "jxl-missing"}};
    if (!m_databaseAhead.isEmpty())
        list << QVariantMap{{"kind", "database-ahead"}, {"detail", m_databaseAhead.size()}};
    if (m_system.pacmanLocked)
        list << QVariantMap{{"kind", "pacman-locked"}};
    return list;
}

void Backend::reload() {
    if (!m_options.readSystem || m_systemWatcher.isRunning())
        return;
    m_loading = true;
    if (!m_appStreamLoaded && !m_appWatcher.isRunning()) {
        m_richLoading = true;
        const QString directory = m_options.appStreamDirectory, locale = m_options.language;
        m_appWatcher.setFuture(QtConcurrent::run([directory, locale] {
            QString error;
            QVector<AppData> apps = loadAppStream(locale, directory, &error);
            return qMakePair(apps, error);
        }));
    }
    emit loadingChanged();
    m_systemWatcher.setFuture(QtConcurrent::run(readSystem));
}

void Backend::setLanguage(const QString &language) {
    if (language == m_options.language)
        return;
    m_options.language = language;
    // Descriptions come in the new language where the catalogue has them.
    if (m_appStreamLoaded && m_options.readSystem && !m_appWatcher.isRunning()) {
        m_appStreamLoaded = false;
        reload();
    }
}

void Backend::loadSnapshot(const SystemSnapshot &snapshot, const QVector<AppData> &apps) {
    m_system = snapshot;
    m_apps = apps;
    m_appStreamLoaded = true;
    applySnapshot();
}

void Backend::applySnapshot() {
    m_loading = false;
    rebuildCatalog();
    emit systemChanged();
    emit problemsChanged();
    emit loadingChanged();

    // Trust signals for AUR packages that are already installed.
    QStringList foreign;
    for (const Package &p : m_catalog.packages())
        if (p.source == Source::Aur && p.installed && !m_aurSeen.contains(p.name))
            foreign << p.name;
    // With the AUR on, its package list brings these; otherwise ask once.
    if (!foreign.isEmpty() && m_options.readSystem && !m_filter.aur)
        m_aurInfo.info(foreign, "foreign");
    ensureAurIndex();
    // Pending updates show in the Updates tab's badge from the start.
    if (m_options.readSystem && !m_updatesCheckedAt.isValid() && !m_updates.checking())
        QTimer::singleShot(2000, this, &Backend::checkUpdates);
}

void Backend::rebuildCatalog() {
    m_catalog.build(m_system.syncText, m_system.localText, m_system.repoOrder, m_apps, m_system.installedApps);
    m_catalog.mergeAur(m_aurList);
    // Answers from the AUR's API (the fallback) are newer than the list.
    m_catalog.mergeAur(m_aurSeen.values());
    m_catalog.enrichFromFlathub(m_flathubApps);
    m_catalog.curate();
    m_databaseAhead = m_catalog.databaseAhead();
    // Queued installs that are now installed (or removals now gone) are done.
    QVector<Queue::Item> done;
    for (const Queue::Item &item : m_queue.items()) {
        const int p = m_catalog.findPackage(item.name, item.source);
        const bool installed = p >= 0 && m_catalog.packages()[p].installed;
        if ((item.action == Queue::Action::Install && installed) || (item.action == Queue::Action::Remove && !installed))
            done << item;
    }
    if (!done.isEmpty())
        m_queue.forget(done);
    refilter();
    emit queueChanged();
    emit problemsChanged();
}

void Backend::refilter() {
    m_model.setFilter(m_filter);
    QVariantMap counts;
    const QHash<QString, int> raw = m_model.categoryCounts();
    for (auto it = raw.cbegin(); it != raw.cend(); ++it)
        counts.insert(it.key(), it.value());
    if (counts != m_counts) {
        m_counts = counts;
        emit countsChanged();
    }
    int row = -1;
    if (!m_selectedId.isEmpty())
        row = m_model.rowOf(m_catalog.findListing(m_selectedId));
    if (row < 0 && m_model.count() > 0)
        row = 0;
    m_currentRow = row;
    m_selectedId = row >= 0 ? m_catalog.listings()[m_model.listingAt(row)].id : QString();
    rebuildSelected();
}

QStringList Backend::categories() const {
    QStringList ids{"apps", "omarchy"};
    ids += Catalog::categoryIds();
    ids << "all";
    return ids;
}

void Backend::setTab(const QString &tab) {
    if (tab == m_filter.tab)
        return;
    m_filter.tab = tab;
    emit tabChanged();
    refilter();
    // A stale updates list is worse than a quick check.
    if (tab == "updates" && m_options.readSystem && !m_updates.checking() &&
        (!m_updatesCheckedAt.isValid() || m_updatesCheckedAt.secsTo(QDateTime::currentDateTime()) > 1800))
        checkUpdates();
}

void Backend::setQuery(const QString &query) {
    if (query == m_filter.query)
        return;
    m_filter.query = query;
    emit queryChanged();
    m_selectedId.clear();
    refilter();
    // With the AUR's package list loaded, the search above already covered
    // the AUR; the API is only asked when the list isn't there.
    if (m_filter.aur && !aurIndexReady() && query.trimmed().size() >= 2 && m_options.readSystem) {
        m_aurBusy = true;
        emit aurStateChanged();
        m_aurDebounce.start();
    } else if (m_aurBusy) {
        m_aurBusy = false;
        emit aurStateChanged();
    }
}

void Backend::setCategory(const QString &category) {
    if (category == m_filter.category || !categories().contains(category))
        return;
    m_filter.category = category;
    emit categoryChanged();
    m_selectedId.clear();
    refilter();
}

void Backend::setAurEnabled(bool enabled) {
    if (enabled == m_filter.aur)
        return;
    m_filter.aur = enabled;
    QSettings settings = m_options.settingsPath.isEmpty() ? QSettings("aisle", "aisle")
                                                          : QSettings(m_options.settingsPath, QSettings::IniFormat);
    settings.setValue("aur/enabled", enabled);
    m_aurError.clear();
    emit aurEnabledChanged();
    emit aurStateChanged();
    refilter();
    ensureAurIndex();
    if (enabled && !aurIndexReady() && m_filter.query.trimmed().size() >= 2 && m_options.readSystem)
        searchAur();
}

void Backend::setSourceFilter(const QString &source) {
    if (source == m_filter.source || !ListingModel::sourceFilters().contains(source))
        return;
    m_filter.source = source;
    emit filtersChanged();
    refilter();
}

void Backend::setStateFilter(const QString &state) {
    if (state == m_filter.state || !ListingModel::stateFilters().contains(state))
        return;
    m_filter.state = state;
    emit filtersChanged();
    refilter();
}

void Backend::setIncludePackages(bool include) {
    if (include == m_filter.includePackages)
        return;
    m_filter.includePackages = include;
    emit filtersChanged();
    refilter();
}

void Backend::cycleSourceFilter(int delta) {
    const QStringList all = ListingModel::sourceFilters();
    setSourceFilter(all[(all.indexOf(m_filter.source) + delta + all.size()) % all.size()]);
}

void Backend::cycleStateFilter(int delta) {
    const QStringList all = ListingModel::stateFilters();
    setStateFilter(all[(all.indexOf(m_filter.state) + delta + all.size()) % all.size()]);
}

bool Backend::clearFilters() {
    if (m_filter.source.isEmpty() && m_filter.state.isEmpty() && !m_filter.includePackages)
        return false;
    m_filter.source.clear();
    m_filter.state.clear();
    m_filter.includePackages = false;
    emit filtersChanged();
    refilter();
    return true;
}

void Backend::ensureAurIndex() {
    if (!m_filter.aur || !m_options.readSystem || m_aurListLoading || m_system.syncText.isEmpty())
        return;
    const bool dump = m_aurDump.refresh(), flathub = m_flathubCatalogue.refresh();
    if (dump || flathub) {
        m_aurListLoading = true;
        emit aurStateChanged();
        return;
    }
    // Nothing to download: load the copies if they're newer than what's in.
    if (m_aurDump.exists() &&
        (!aurIndexReady() || modified(m_aurDump.path()) > m_aurListLoaded ||
         (m_flathubCatalogue.exists() && modified(m_flathubCatalogue.path()) > m_flathubLoaded)))
        loadAurIndex();
}

void Backend::loadAurIndex() {
    if (m_aurIndexWatcher.isRunning() || !m_aurDump.exists())
        return;
    m_aurListLoading = true;
    emit aurStateChanged();
    const QString dumpPath = m_aurDump.path(), flathubPath = m_flathubCatalogue.path();
    m_aurListLoaded = modified(dumpPath);
    m_flathubLoaded = modified(flathubPath);
    m_aurIndexWatcher.setFuture(QtConcurrent::run([dumpPath, flathubPath] {
        AurIndex index;
        const QByteArray json = AurClient::gunzipFile(dumpPath, &index.error);
        if (index.error.isEmpty())
            index.packages = AurClient::parseMetadata(json, &index.error);
        // Flathub's catalogue is a bonus: without it AUR apps just get no
        // pictures.
        QString flathubError;
        if (QFileInfo::exists(flathubPath)) {
            const QByteArray xml = AurClient::gunzipFile(flathubPath, &flathubError);
            if (flathubError.isEmpty())
                index.flathub = Flathub::parseAppStream(xml, Flathub::iconBase());
        }
        return index;
    }));
}

void Backend::setAurIndex(const QVector<Package> &packages, const QVector<AppData> &flathub) {
    m_aurList = packages;
    m_flathubApps = flathub;
    m_aurError.clear();
    rebuildCatalog();
    // AUR updates come from the list too.
    if (m_updatesCheckedAt.isValid()) {
        m_aurUpdates = UpdateChecker::compareAur(installedAur(), m_aurList);
        emit updatesChanged();
        m_model.touch();
    }
    emit aurStateChanged();
}

void Backend::resolveLocally(const QString &root) {
    // What yay would build from the AUR along with root: every dependency
    // (run, build and check) that neither the repos nor the system provide.
    m_dependencyBases.remove(root);
    m_missingDependencies.remove(root);
    const int rootIndex = m_catalog.findPackage(root, Source::Aur);
    const QString rootBase = rootIndex >= 0 && !m_catalog.packages()[rootIndex].pkgbase.isEmpty()
                                 ? m_catalog.packages()[rootIndex].pkgbase : root;
    QStringList pending{root};
    QSet<QString> seen{root};
    for (int guard = 0; !pending.isEmpty() && guard < 500; ++guard) {
        const QString name = pending.takeFirst();
        const int p = m_catalog.findAurProvider(name);
        if (p < 0) {
            if (name != root && !m_missingDependencies[root].contains(name))
                m_missingDependencies[root] << name;
            continue;
        }
        const Package &pkg = m_catalog.packages()[p];
        const QString base = pkg.pkgbase.isEmpty() ? pkg.name : pkg.pkgbase;
        if (base != rootBase && !m_dependencyBases[root].contains(base))
            m_dependencyBases[root] << base;
        for (const QString &dependency : pkg.aur.depends + pkg.aur.makeDepends) {
            const QString d = stripConstraint(dependency);
            if (d.isEmpty() || seen.contains(d) || m_catalog.satisfiedWithoutAur(d))
                continue;
            seen.insert(d);
            pending << d;
        }
    }
}

void Backend::searchAur() {
    const QString term = m_filter.query.trimmed();
    if (!m_filter.aur || term.size() < 2)
        return;
    m_aurBusy = true;
    emit aurStateChanged();
    m_aurSearch.search(term);
}

void Backend::setCurrentRow(int row) {
    if (m_model.count() == 0)
        row = -1;
    else
        row = std::clamp(row, 0, m_model.count() - 1);
    if (row == m_currentRow && !m_selected.isEmpty())
        return;
    m_currentRow = row;
    m_selectedId = row >= 0 ? m_catalog.listings()[m_model.listingAt(row)].id : QString();
    rebuildSelected();
}

void Backend::selectListing(const QString &id) {
    const int li = m_catalog.findListing(id);
    int row = m_model.rowOf(li);
    if (row < 0 && li >= 0) {
        // Not in the current view: show it under All packages.
        m_filter.tab = "browse";
        m_filter.query.clear();
        m_filter.category = "all";
        emit tabChanged();
        emit queryChanged();
        emit categoryChanged();
        m_model.setFilter(m_filter);
        row = m_model.rowOf(li);
    }
    setCurrentRow(row);
}

void Backend::setUpdateRow(int row) {
    row = std::clamp(row, 0, std::max(0, updateCount() - 1));
    if (row != m_updateRow) {
        m_updateRow = row;
        emit updatesChanged();
    }
}

int Backend::selectedListing() const {
    return m_model.listingAt(m_currentRow);
}

int Backend::chosenPackage(int li) const {
    if (li < 0)
        return -1;
    const Listing &l = m_catalog.listings()[li];
    QVector<int> visible;
    for (const int p : l.packages)
        if (ListingModel::visible(m_catalog.packages()[p], m_filter.aur))
            visible << p;
    if (visible.isEmpty())
        return -1;
    const QString choice = m_choice.value(l.id);
    for (const int p : visible)
        if (queueKey(m_catalog.packages()[p].name, m_catalog.packages()[p].source) == choice)
            return p;
    if (!m_filter.source.isEmpty())
        for (const int p : visible)
            if (sourceKey(m_catalog.packages()[p].source) == m_filter.source)
                return p;
    for (const int p : visible)
        if (m_catalog.packages()[p].installed)
            return p;
    for (const int p : visible)
        if (m_catalog.packages()[p].source != Source::Aur)
            return p;
    return visible.first();
}

QString Backend::queuedState(int li) const {
    if (li < 0)
        return {};
    for (const int p : m_catalog.listings()[li].packages) {
        const Package &pkg = m_catalog.packages()[p];
        const int q = m_queue.indexOf(pkg.name, pkg.source);
        if (q >= 0)
            return m_queue.items()[q].action == Queue::Action::Install ? "install" : "remove";
    }
    return {};
}

QVariantMap Backend::packageMap(int i) const {
    const Package &p = m_catalog.packages()[i];
    const int q = m_queue.indexOf(p.name, p.source);
    QString update;
    for (const auto &u : m_repoUpdates + m_aurUpdates)
        if (u.name == p.name)
            update = u.to;
    QVariantMap map{{"index", i},
                    {"name", p.name},
                    {"source", sourceKey(p.source)},
                    {"repo", p.repo},
                    {"version", p.version},
                    {"installedVersion", p.installedVersion},
                    {"installed", p.installed},
                    {"explicit", p.explicitInstall},
                    {"description", p.description},
                    {"url", p.url},
                    {"downloadSize", p.downloadSize},
                    {"installedSize", p.installedSize},
                    {"depends", p.depends},
                    {"optDepends", p.optDepends},
                    {"licenses", p.licenses},
                    {"shadows", p.shadows},
                    {"development", Flathub::isDevelopmentBuild(p.name)},
                    {"update", update},
                    {"queued", q < 0 ? QString() : m_queue.items()[q].action == Queue::Action::Install ? "install" : "remove"}};
    if (p.source == Source::Aur) {
        const QString base = p.pkgbase.isEmpty() ? p.name : p.pkgbase;
        map.insert("aur", QVariantMap{{"known", p.aur.known},
                                      {"detailed", p.aur.detailed},
                                      {"pkgbase", base},
                                      {"maintainer", p.aur.maintainer},
                                      {"votes", p.aur.votes},
                                      {"popularity", p.aur.popularity},
                                      {"outOfDate", p.aur.outOfDate},
                                      {"lastModified", p.aur.lastModified},
                                      {"firstSubmitted", p.aur.firstSubmitted},
                                      {"signals", AurClient::trustSignals(p.aur, QDateTime::currentSecsSinceEpoch())},
                                      {"reviewedCommit", m_reviews.baseline(base)},
                                      {"approved", m_approved.contains(base)},
                                      {"dependencyBases", m_dependencyBases.value(p.name)},
                                      {"missingDependencies", m_missingDependencies.value(p.name)},
                                      {"resolving", m_resolving.value(p.name) > 0}});
    }
    return map;
}

void Backend::rebuildSelected() {
    const int li = selectedListing();
    if (li < 0) {
        m_selected.clear();
        emit selectedChanged();
        return;
    }
    const Listing &l = m_catalog.listings()[li];
    const int chosen = chosenPackage(li);
    QVariantList packages;
    int chosenPosition = 0;
    for (const int p : l.packages) {
        if (!ListingModel::visible(m_catalog.packages()[p], m_filter.aur))
            continue;
        if (p == chosen)
            chosenPosition = packages.size();
        packages << packageMap(p);
    }
    m_selected = QVariantMap{{"id", l.id},
                             {"name", l.name},
                             {"summary", l.summary},
                             {"description", l.description},
                             {"developer", l.developer},
                             {"icon", l.icon},
                             {"homepage", l.homepage},
                             {"license", l.license},
                             {"rich", l.rich},
                             {"borrowedFrom", l.borrowedFrom},
                             {"category", Catalog::categoryOf(l.categories)},
                             {"screenshots", l.screenshots},
                             {"thumbnails", l.thumbnails},
                             {"packages", packages},
                             {"chosen", chosenPosition}};
    emit selectedChanged();
    if (chosen >= 0)
        requestDetail(chosen);
}

void Backend::requestDetail(int packageIndex) {
    const Package &p = m_catalog.packages()[packageIndex];
    // The AUR's package list already has everything the details show.
    if (p.source != Source::Aur || !m_options.readSystem || aurIndexReady() || m_detailRequested.contains(p.name))
        return;
    if (p.aur.detailed)
        return;
    m_detailRequested.insert(p.name);
    m_aurInfo.info({p.name}, "detail");
}

void Backend::choosePackage(int index) {
    const int li = selectedListing();
    if (li < 0)
        return;
    const QVariantList packages = m_selected.value("packages").toList();
    if (index < 0 || index >= packages.size())
        return;
    const QVariantMap p = packages[index].toMap();
    m_choice.insert(m_catalog.listings()[li].id, p.value("source").toString() + ':' + p.value("name").toString());
    rebuildSelected();
}

void Backend::cycleSource(int delta) {
    const int count = m_selected.value("packages").toList().size();
    if (count < 2)
        return;
    choosePackage((m_selected.value("chosen").toInt() + delta + count) % count);
}

bool Backend::toggleSelected() {
    if (m_runner.running() || scanning())
        return false;
    const int p = chosenPackage(selectedListing());
    if (p < 0)
        return false;
    const Package &pkg = m_catalog.packages()[p];
    const Queue::Action action = pkg.installed ? Queue::Action::Remove : Queue::Action::Install;
    const bool queuing = m_queue.indexOf(pkg.name, pkg.source) < 0;
    m_queue.toggle({pkg.name, pkg.source, action});
    if (queuing && action == Queue::Action::Install && pkg.source == Source::Aur) {
        if (aurIndexReady()) {
            resolveLocally(pkg.name);
        } else if (m_options.readSystem) {
            m_dependencyBases.remove(pkg.name);
            m_missingDependencies.remove(pkg.name);
            resolveDependencies(pkg.name, {pkg.name}, 0);
        }
    }
    queueChangedInternal();
    return true;
}

bool Backend::installSelectedNow() {
    if (m_runner.running() || scanning() || verifying())
        return false;
    const int p = chosenPackage(selectedListing());
    if (p < 0)
        return false;
    const Package &pkg = m_catalog.packages()[p];
    if (pkg.installed || pkg.source != Source::Aur || !pkg.aur.known || !m_filter.aur)
        return toggleSelected();
    if (m_queue.indexOf(pkg.name, pkg.source) < 0) {
        if (!toggleSelected())
            return false;
    }
    if (m_resolving.value(pkg.name) > 0) {
        m_scanAfterResolve = true;
        emit scanningChanged();
        return true;
    }
    return scanAndRunQueue();
}

void Backend::resolveDependencies(const QString &root, const QStringList &names, int depth) {
    m_resolving[root] = m_resolving.value(root) + 1;
    m_aurInfo.info(names, QString("deps:%1:%2:%3").arg(root).arg(depth).arg(names.join(',')));
}

void Backend::queueChangedInternal() {
    // Marks decide the Marked filter's rows and counts.
    if (m_filter.state == "queued")
        refilter();
    m_model.touch();
    rebuildSelected();
    emit queueChanged();
}

void Backend::undo() {
    if (m_runner.running())
        return;
    m_queue.undo();
    queueChangedInternal();
}

void Backend::redo() {
    if (m_runner.running())
        return;
    m_queue.redo();
    queueChangedInternal();
}

void Backend::clearQueue() {
    if (m_runner.running())
        return;
    m_queue.clear();
    queueChangedInternal();
}

void Backend::unqueue(const QString &name, const QString &source) {
    if (m_runner.running())
        return;
    const Source s = source == "aur" ? Source::Aur : source == "omarchy" ? Source::Omarchy : Source::Repo;
    m_queue.remove(name, s);
    queueChangedInternal();
}

QVariantList Backend::queue() const {
    QVariantList list;
    for (const Queue::Item &item : m_queue.items()) {
        const int p = m_catalog.findPackage(item.name, item.source);
        QVariantMap map{{"name", item.name},
                        {"source", sourceKey(item.source)},
                        {"action", item.action == Queue::Action::Install ? "install" : "remove"},
                        {"version", p >= 0 ? m_catalog.packages()[p].version : QString()}};
        if (item.source == Source::Aur && item.action == Queue::Action::Install) {
            const QStringList bases = aurBasesFor(item.name);
            bool reviewed = true;
            for (const QString &b : bases)
                reviewed &= m_approved.contains(b);
            map.insert("reviewed", reviewed);
        }
        list << map;
    }
    return list;
}

QStringList Backend::aurBasesFor(const QString &root) const {
    const int p = m_catalog.findPackage(root, Source::Aur);
    QStringList bases;
    if (p >= 0) {
        const Package &pkg = m_catalog.packages()[p];
        bases << (pkg.pkgbase.isEmpty() ? pkg.name : pkg.pkgbase);
    }
    for (const QString &b : m_dependencyBases.value(root))
        if (!bases.contains(b))
            bases << b;
    return bases;
}

QStringList Backend::pendingReviewBases(const QString &context) const {
    QStringList bases;
    if (context == "install") {
        for (const Queue::Item &item : m_queue.items())
            if (item.source == Source::Aur && item.action == Queue::Action::Install)
                for (const QString &b : aurBasesFor(item.name))
                    if (!m_approved.contains(b) && !bases.contains(b))
                        bases << b;
    } else if (context == "update") {
        for (const UpdateItem &u : m_aurUpdates)
            if (!m_approved.contains(u.pkgbase) && !m_skipped.contains(u.pkgbase) && !bases.contains(u.pkgbase))
                bases << u.pkgbase;
    }
    return bases;
}

QVector<Step> Backend::queueSteps() const {
    QStringList removals, installs, aurInstalls;
    for (const Queue::Item &item : m_queue.items()) {
        if (item.action == Queue::Action::Remove)
            removals << item.name;
        else if (item.source == Source::Aur)
            aurInstalls << item.name;
        else
            installs << item.name;
    }
    QVector<Step> steps;
    auto add = [&](const QString &kind, const QString &helper, const QStringList &packages, bool alwaysSudo) {
        if (packages.isEmpty())
            return;
        Step s;
        s.kind = kind;
        s.argv = QStringList{helper} + packages;
        s.packages = packages;
        s.requiresSudo = alwaysSudo || System::requiresSudo(System::findProgram(helper));
        steps << s;
    };
    // Removals first, so swapping one package for a conflicting one works.
    add("remove", "omarchy-pkg-drop", removals, false);
    add("install", m_system.installHelper.isEmpty() ? "omarchy-pkg-add" : m_system.installHelper, installs, false);
    // yay asks sudo for its password itself.
    add("install-aur", "omarchy-pkg-aur-add", aurInstalls, true);
    return steps;
}

QVariantMap Backend::queuePlan() const {
    QVariantList steps, blockers, notes;
    const QVector<Step> planned = queueSteps();
    bool password = false, installs = false;
    for (const Step &s : planned) {
        steps << QVariantMap{{"kind", s.kind}, {"command", StepRunner::displayCommand(s.argv)},
                             {"requiresSudo", s.requiresSudo}, {"packages", s.packages}};
        password |= s.requiresSudo;
        installs |= s.kind != "remove";
    }
    if (planned.isEmpty())
        blockers << QVariantMap{{"kind", "empty"}};
    if (m_runner.running() || verifying() || scanning())
        blockers << QVariantMap{{"kind", "running"}};
    if (m_system.pacmanLocked)
        blockers << QVariantMap{{"kind", "locked"}};
    if (installs && !m_databaseAhead.isEmpty())
        blockers << QVariantMap{{"kind", "database-ahead"}, {"detail", m_databaseAhead.size()}};
    for (const Step &s : planned)
        if (m_system.missingHelpers.contains(s.argv.first()))
            blockers << QVariantMap{{"kind", "helper-missing"}, {"detail", s.argv.first()}};
    for (const Queue::Item &item : m_queue.items())
        if (m_resolving.value(item.name) > 0)
            blockers << QVariantMap{{"kind", "resolving"}, {"detail", item.name}};
    const QStringList reviews = pendingReviewBases("install");
    if (!reviews.isEmpty())
        blockers << QVariantMap{{"kind", "review"}, {"detail", reviews.join(", ")}};
    for (auto it = m_missingDependencies.cbegin(); it != m_missingDependencies.cend(); ++it)
        if (m_queue.indexOf(it.key(), Source::Aur) >= 0 && !it.value().isEmpty())
            notes << QVariantMap{{"kind", "dependency-missing"}, {"detail", it.key()}, {"names", it.value().join(", ")}};
    if (!planned.isEmpty())
        notes << QVariantMap{{"kind", "no-snapshot"}};
    return {{"steps", steps}, {"blockers", blockers}, {"notes", notes}, {"expectsPassword", password},
            {"reviews", reviews}};
}

bool Backend::runQueue() {
    if (!queuePlan().value("blockers").toList().isEmpty())
        return false;
    m_runningItems = m_queue.items();
    m_runningReviews.clear();
    for (const Queue::Item &item : m_runningItems)
        if (item.source == Source::Aur && item.action == Queue::Action::Install)
            for (const QString &b : aurBasesFor(item.name))
                m_runningReviews.insert(b, m_approved.value(b));
    verifyAndRun("queue");
    return true;
}

bool Backend::scanAndRunQueue() {
    const QVariantList blockers = queuePlan().value("blockers").toList();
    for (const QVariant &v : blockers) {
        const QString kind = v.toMap().value("kind").toString();
        if (kind != QLatin1String("review"))
            return false;
    }
    const QStringList pending = pendingReviewBases("install");
    if (pending.isEmpty())
        return runQueue();
    if (!m_options.readSystem)
        return false;
    m_scanOrder = pending;
    m_scanPending = QSet<QString>(pending.begin(), pending.end());
    m_scanResults.clear();
    emit scanningChanged();
    emit queueChanged();
    for (const QString &base : pending)
        m_aurScan.fetchReview(base, {});
    return true;
}

bool Backend::canAutoApprove(const AurScanResult &scan, const QVariantList &trustSignals) {
    if (!scan.isClean() || scan.incomplete)
        return false;
    for (const QVariant &s : trustSignals) {
        const QString kind = s.toMap().value("kind").toString();
        if (kind == QLatin1String("orphaned") || kind == QLatin1String("low-votes"))
            return false;
    }
    return true;
}

QVariantList Backend::trustSignalsForBase(const QString &base) const {
    for (const Package &p : m_catalog.packages()) {
        if (p.source == Source::Aur && (p.pkgbase.isEmpty() ? p.name : p.pkgbase) == base)
            return AurClient::trustSignals(p.aur, QDateTime::currentSecsSinceEpoch());
    }
    return {};
}

void Backend::finishScan() {
    const QHash<QString, ReviewData> results = m_scanResults;
    const QStringList order = m_scanOrder;
    m_scanResults.clear();
    m_scanOrder.clear();
    emit scanningChanged();
    applyScanResults(results, order);
}

void Backend::applyScanResults(const QHash<QString, ReviewData> &results, const QStringList &order) {
    QStringList flagged;
    for (const QString &base : order) {
        const ReviewData data = results.value(base);
        if (data.error.isEmpty())
            m_scanCache.insert(base, data);
        else
            m_scanCache.remove(base);
        const AurScanResult scan = AurScanner::scan(data);
        const QVariantList signalsList = trustSignalsForBase(base);
        if (data.error.isEmpty() && !data.commit.isEmpty() && canAutoApprove(scan, signalsList))
            m_approved.insert(base, data.commit);
        else
            flagged << base;
    }
    queueChangedInternal();
    emit updatesChanged();
    if (flagged.isEmpty()) {
        runQueue();
        return;
    }
    m_reviewContext = "install";
    m_reviewReturnAction = "run-queue";
    m_reviewFlagged = true;
    m_reviewList = flagged;
    showReview(0);
}

QVariantList Backend::updates() const {
    QVariantList list;
    for (const UpdateItem &u : m_repoUpdates) {
        const int p = m_catalog.findPackage(u.name);
        const QString source = p >= 0 ? sourceKey(m_catalog.packages()[p].source) : QString("repo");
        list << QVariantMap{{"name", u.name}, {"source", source}, {"from", u.from}, {"to", u.to}, {"review", "none"}};
    }
    for (const UpdateItem &u : m_aurUpdates) {
        const QString review = m_approved.contains(u.pkgbase) ? "approved"
                             : m_skipped.contains(u.pkgbase) ? "skipped" : "needed";
        list << QVariantMap{{"name", u.name},
                            {"source", "aur"},
                            {"from", u.from},
                            {"to", u.to},
                            {"pkgbase", u.pkgbase},
                            {"review", review},
                            {"hasBaseline", !m_reviews.baseline(u.pkgbase).isEmpty()}};
    }
    return list;
}

void Backend::checkUpdates() {
    if (!m_options.readSystem || m_updates.checking())
        return;
    m_updates.check(installedAur(), aurIndexReady() ? &m_aurList : nullptr);
    emit updatesChanged();
}

QHash<QString, QPair<QString, QString>> Backend::installedAur() const {
    QHash<QString, QPair<QString, QString>> installed;
    for (const Package &p : m_catalog.packages())
        if (p.source == Source::Aur && p.installed)
            installed.insert(p.name, {p.installedVersion, p.pkgbase.isEmpty() ? p.name : p.pkgbase});
    return installed;
}

QVariantMap Backend::updatePlan() const {
    QVariantList blockers, notes;
    if (m_runner.running() || verifying() || scanning())
        blockers << QVariantMap{{"kind", "running"}};
    if (m_system.pacmanLocked)
        blockers << QVariantMap{{"kind", "locked"}};
    if (m_system.missingHelpers.contains("omarchy"))
        blockers << QVariantMap{{"kind", "helper-missing"}, {"detail", "omarchy"}};
    const QStringList reviews = pendingReviewBases("update");
    if (!reviews.isEmpty())
        blockers << QVariantMap{{"kind", "review"}, {"detail", reviews.join(", ")}};
    notes << QVariantMap{{"kind", "snapshot"}};
    if (!m_aurUpdates.isEmpty())
        notes << QVariantMap{{"kind", "aur-rebuild"}, {"detail", m_aurUpdates.size()}};
    if (!m_skipped.isEmpty())
        notes << QVariantMap{{"kind", "skipped"}, {"detail", QStringList(m_skipped.values()).join(", ")}};
    const QVariantList steps{QVariantMap{{"kind", "update"}, {"command", "omarchy update"}, {"requiresSudo", true},
                                         {"packages", QStringList()}}};
    return {{"steps", steps}, {"blockers", blockers}, {"notes", notes}, {"expectsPassword", true},
            {"reviews", reviews}, {"count", updateCount()}};
}

bool Backend::runUpdate() {
    if (!updatePlan().value("blockers").toList().isEmpty())
        return false;
    m_runningItems.clear();
    m_runningReviews.clear();
    m_scanCache.clear();
    verifyAndRun("update");
    return true;
}

void Backend::verifyAndRun(const QString &kind) {
    const bool resuming = m_pendingRun == kind;
    if (!resuming) {
        m_pendingRun = kind;
        emit verifyingChanged();
        emit queueChanged();
        // Before an update, fetch the AUR's list again (a conditional request,
        // so cheap when nothing changed): `omarchy update` builds whatever is
        // newest on the AUR, not what an hours-old copy says.
        if (kind == "update" && m_filter.aur && aurIndexReady() && !installedAur().isEmpty() &&
            m_aurDump.refresh(true)) {
            m_aurListLoading = true;
            emit aurStateChanged();
            return; // resumes when the list is in
        }
    }
    if (m_aurListLoading)
        return;

    QHash<QString, QString> expected;
    if (kind == "update") {
        if (aurIndexReady()) {
            m_aurUpdates = UpdateChecker::compareAur(installedAur(), m_aurList);
            emit updatesChanged();
        }
        const QStringList pending = pendingReviewBases("update");
        if (!pending.isEmpty()) {
            abortRun(tr("New AUR changes arrived for %1. Review them, then update.").arg(pending.join(", ")));
            return;
        }
        for (const UpdateItem &u : m_aurUpdates)
            if (m_approved.contains(u.pkgbase))
                expected.insert(u.pkgbase, m_approved.value(u.pkgbase));
        m_runningReviews = expected;
    } else {
        expected = m_runningReviews;
    }
    if (expected.isEmpty()) {
        checkHeads({});
        return;
    }
    checkHeads(expected);
}

void Backend::checkHeads(const QHash<QString, QString> &expected) {
    auto start = [this] {
        const QString kind = m_pendingRun;
        m_pendingRun.clear();
        emit verifyingChanged();
        if (kind == "queue") {
            m_runner.start("queue", queueSteps());
        } else {
            Step step;
            step.kind = "update";
            // Plain `omarchy update`, no -y: Omarchy's own confirmation and
            // prompts appear in the shelf exactly as from the menu.
            step.argv = {"omarchy", "update"};
            step.requiresSudo = true;
            m_runner.start("update", {step});
        }
    };
    if (expected.isEmpty()) {
        start();
        return;
    }
    // Each reviewed package's AUR head, straight from git, seconds before
    // the build: the review covered exactly what will be built.
    const QString git = System::findProgram("git");
    if (git.isEmpty()) {
        abortRun(tr("git isn't installed, so Aisle can't confirm the AUR packages you reviewed haven't changed."));
        return;
    }
    m_headChecks = int(expected.size());
    m_headProblems.clear();
    m_headChanged.clear();
    for (auto it = expected.cbegin(); it != expected.cend(); ++it) {
        auto *process = new QProcess(this);
        const QString base = it.key(), commit = it.value();
        auto done = [this, process, base, commit, start](bool ok) {
            if (process->property("done").toBool())
                return;
            process->setProperty("done", true);
            process->deleteLater();
            const QString head = QString::fromUtf8(process->readAllStandardOutput()).section('\t', 0, 0).trimmed();
            if (!ok || head.size() != 40)
                m_headProblems << base;
            else if (head != commit)
                m_headChanged << base;
            if (--m_headChecks > 0)
                return;
            if (!m_headChanged.isEmpty()) {
                for (const QString &b : m_headChanged)
                    m_approved.remove(b);
                emit queueChanged();
                emit updatesChanged();
                rebuildSelected();
                abortRun(tr("%1 changed on the AUR since you reviewed it. Review it again, then run.").arg(m_headChanged.join(", ")));
            } else if (!m_headProblems.isEmpty()) {
                abortRun(tr("Couldn't confirm with the AUR that %1 hasn't changed since your review. Try again.").arg(m_headProblems.join(", ")));
            } else {
                start();
            }
        };
        connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
            done(status == QProcess::NormalExit && code == 0);
        });
        connect(process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError) { done(false); });
        process->setProcessEnvironment([] {
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("GIT_TERMINAL_PROMPT", "0");
            return env;
        }());
        process->start(git, {"ls-remote", QString("https://aur.archlinux.org/%1.git").arg(base), "HEAD"});
        QTimer::singleShot(20000, process, [process] { process->kill(); });
    }
}

void Backend::abortRun(const QString &message) {
    m_pendingRun.clear();
    m_runningItems.clear();
    m_runningReviews.clear();
    m_scanCache.clear();
    emit verifyingChanged();
    emit queueChanged();
    emit notify("failed", message);
}

void Backend::onFinished(const QString &kind, bool succeeded) {
    const QVector<Step> &steps = m_runner.stepList();
    if (kind == "queue") {
        QVector<Queue::Item> done;
        for (const Step &s : steps) {
            if (s.status != Step::Succeeded)
                continue;
            for (const Queue::Item &item : m_runningItems) {
                const bool matches = (s.kind == "remove" && item.action == Queue::Action::Remove) ||
                                     (s.kind == "install" && item.action == Queue::Action::Install && item.source != Source::Aur) ||
                                     (s.kind == "install-aur" && item.action == Queue::Action::Install && item.source == Source::Aur);
                if (matches && s.packages.contains(item.name))
                    done << item;
            }
            if (s.kind == "install-aur")
                for (auto it = m_runningReviews.cbegin(); it != m_runningReviews.cend(); ++it)
                    m_reviews.record(it.key(), it.value(), version());
        }
        m_queue.forget(done);
    } else if (kind == "update" && succeeded) {
        for (auto it = m_runningReviews.cbegin(); it != m_runningReviews.cend(); ++it)
            m_reviews.record(it.key(), it.value(), version());
        m_skipped.clear();
        for (auto it = m_runningReviews.cbegin(); it != m_runningReviews.cend(); ++it)
            m_approved.remove(it.key());
    }
    m_runningItems.clear();
    m_runningReviews.clear();
    m_scanCache.clear();

    QString outcome = succeeded ? "done" : "failed";
    for (const Step &s : steps) {
        if (s.status == Step::Cancelled)
            outcome = "cancelled";
        else if (s.status == Step::Unexpected)
            outcome = "unexpected";
    }
    emit notify(outcome, kind);
    // Keep the companion bar plugin's live copy in sync with the bundled one.
    if (!m_companionDirectory.isEmpty() && QDir(m_companionDirectory).exists())
        System::syncDirectory(m_companionDirectory, System::companionPluginDirectory());
    // Tell the companion bar plugin, if it's there, that the count changed.
    const QString shell = m_options.readSystem ? System::findProgram("omarchy-shell") : QString();
    if (!shell.isEmpty())
        QProcess::startDetached(shell, {"-q", "tomgreen.aisle", "refresh"});
    queueChangedInternal();
    reload();
    // After any change to installed packages, pending updates may differ.
    if (m_options.readSystem && (kind == "update" || m_updatesCheckedAt.isValid()))
        QTimer::singleShot(1500, this, &Backend::checkUpdates);
}

void Backend::openReview(const QString &context) {
    QString normalized = context;
    QString returnAction;
    if (context == "install-plan") {
        normalized = "install";
        returnAction = "plan-queue";
    } else if (context == "update-plan") {
        normalized = "update";
        returnAction = "plan-update";
    }
    QStringList list;
    if (normalized == "selected") {
        const int p = chosenPackage(selectedListing());
        if (p < 0 || m_catalog.packages()[p].source != Source::Aur || !m_catalog.packages()[p].aur.known)
            return;
        const Package &pkg = m_catalog.packages()[p];
        list << (pkg.pkgbase.isEmpty() ? pkg.name : pkg.pkgbase);
    } else if (normalized == "update-one") {
        const QVariantList all = updates();
        if (m_updateRow < 0 || m_updateRow >= all.size())
            return;
        const QVariantMap u = all[m_updateRow].toMap();
        if (u.value("source").toString() != "aur")
            return;
        list << u.value("pkgbase").toString();
    } else {
        list = pendingReviewBases(normalized);
    }
    if (list.isEmpty()) {
        emit notify("info", normalized == "update" ? "nothing-to-review-update" : "nothing-to-review");
        return;
    }
    m_reviewContext = normalized == "update-one" ? "update" : normalized;
    m_reviewReturnAction = returnAction;
    m_reviewFlagged = false;
    m_reviewList = list;
    showReview(0);
}

void Backend::showReview(int position) {
    m_explainer.clear();
    m_reviewPosition = position;
    const QString base = m_reviewList.value(position);
    // A package Aisle hasn't seen installed gets the full files; an update
    // gets the diff since the last commit the user reviewed.
    bool installed = false;
    QStringList names;
    QVariantList signalList;
    QString dependencyOf;
    for (const Package &p : m_catalog.packages()) {
        if (p.source != Source::Aur || (p.pkgbase.isEmpty() ? p.name : p.pkgbase) != base)
            continue;
        names << p.name;
        installed |= p.installed;
        if (signalList.isEmpty())
            signalList = AurClient::trustSignals(p.aur, QDateTime::currentSecsSinceEpoch());
    }
    for (auto it = m_dependencyBases.cbegin(); it != m_dependencyBases.cend(); ++it)
        if (it.value().contains(base))
            dependencyOf = it.key();
    const QString baseline = installed ? m_reviews.baseline(base) : QString();
    m_review = QVariantMap{{"open", true},
                           {"loading", true},
                           {"context", m_reviewContext},
                           {"flaggedMode", m_reviewFlagged},
                           {"returnAction", m_reviewReturnAction},
                           {"position", position},
                           {"total", m_reviewList.size()},
                           {"pkgbase", base},
                           {"packages", names},
                           {"signals", signalList},
                           {"dependencyOf", dependencyOf},
                           {"installed", installed},
                           {"files", QVariantList()},
                           {"diff", QString()},
                           {"scan", QVariantMap()},
                           {"error", QString()}};
    if (baseline.isEmpty() && m_scanCache.contains(base)) {
        populateReview(m_scanCache.value(base));
        return;
    }
    emit reviewChanged();
    m_aurReview.fetchReview(base, baseline);
}

void Backend::populateReview(const ReviewData &data) {
    m_reviewData = data;
    m_reviewScan = AurScanner::scan(data);
    QVariantList files;
    for (const ReviewFile &f : data.files)
        files << QVariantMap{{"path", f.path}, {"text", f.text}, {"binary", f.binary}, {"loadFailed", f.loadFailed}};
    m_review.insert("loading", false);
    m_review.insert("error", data.error);
    m_review.insert("commit", data.commit);
    m_review.insert("baseline", data.baseline);
    m_review.insert("diffMode", data.diffMode);
    m_review.insert("baselineMissing", data.baselineMissing);
    m_review.insert("diff", data.diff);
    m_review.insert("files", files);
    m_review.insert("scan", m_reviewScan.toVariantMap());
    m_review.insert("flaggedMode", m_reviewFlagged);
    m_review.insert("returnAction", m_reviewReturnAction);
    emit reviewChanged();
}

void Backend::completeReviewFlow() {
    const QString action = m_reviewReturnAction;
    m_reviewReturnAction.clear();
    m_reviewFlagged = false;
    closeReview();
    if (action == QLatin1String("run-queue")) {
        if (pendingReviewBases("install").isEmpty())
            runQueue();
    } else if (action == QLatin1String("plan-queue")) {
        emit reopenPlan("queue");
    } else if (action == QLatin1String("plan-update")) {
        emit reopenPlan("update");
    }
}

void Backend::approveReview() {
    if (!m_review.value("open").toBool() || m_review.value("loading").toBool() ||
        !m_review.value("error").toString().isEmpty())
        return;
    m_approved.insert(m_review.value("pkgbase").toString(), m_review.value("commit").toString());
    m_skipped.remove(m_review.value("pkgbase").toString());
    if (m_reviewPosition + 1 < m_reviewList.size())
        showReview(m_reviewPosition + 1);
    else
        completeReviewFlow();
    queueChangedInternal();
    emit updatesChanged();
}

void Backend::skipReview() {
    if (!m_review.value("open").toBool() || m_reviewContext != "update")
        return;
    m_skipped.insert(m_review.value("pkgbase").toString());
    if (m_reviewPosition + 1 < m_reviewList.size())
        showReview(m_reviewPosition + 1);
    else
        completeReviewFlow();
    emit updatesChanged();
}

void Backend::closeReview() {
    m_explainer.clear();
    m_review = QVariantMap{{"open", false}};
    m_reviewList.clear();
    m_reviewReturnAction.clear();
    m_reviewFlagged = false;
    emit reviewChanged();
}

void Backend::explainCurrentReview() {
    if (!m_review.value("open").toBool() || m_review.value("loading").toBool() ||
        !m_review.value("error").toString().isEmpty())
        return;
    m_explainer.explain(m_reviewData, m_reviewScan);
}

void Backend::cancelExplanation() {
    m_explainer.cancel();
}
