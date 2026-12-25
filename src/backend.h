#pragma once

#include <QDateTime>
#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "aiexplainer.h"
#include "appstreamdata.h"
#include "aur.h"
#include "aurscanner.h"
#include "cachedfile.h"
#include "catalog.h"
#include "listingmodel.h"
#include "queue.h"
#include "reviewstore.h"
#include "transaction.h"
#include "updates.h"

// What Aisle reads from the machine in one go, off the GUI thread.
struct SystemSnapshot {
    QByteArray syncText, localText;
    QStringList repoOrder;
    QString channel, mirror, installHelper;
    QDateTime databaseTime;
    bool expacMissing = false, pacmanLocked = false;
    QStringList missingHelpers;
    // Installed AUR packages' own .desktop and metainfo data.
    QHash<QString, AppData> installedApps;
};

// The AUR's package list and Flathub's catalogue, parsed off the GUI thread.
struct AurIndex {
    QVector<Package> packages;
    QVector<AppData> flathub;
    QString error;
};

// Aisle's state and work, exposed to QML as `backend`. QML lays out and binds
// keys; everything that reads the system, talks to the AUR or can fail is
// here.
class Backend : public QObject {
    friend class AisleTests;
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool richLoading READ richLoading NOTIFY loadingChanged)
    Q_PROPERTY(QVariantList problems READ problems NOTIFY problemsChanged)
    Q_PROPERTY(QString channel READ channel NOTIFY systemChanged)
    Q_PROPERTY(QString mirror READ mirror NOTIFY systemChanged)
    Q_PROPERTY(QDateTime databaseTime READ databaseTime NOTIFY systemChanged)
    Q_PROPERTY(QStringList databaseAhead READ databaseAhead NOTIFY systemChanged)
    Q_PROPERTY(bool pacmanLocked READ pacmanLocked NOTIFY systemChanged)
    Q_PROPERTY(QString installHelper READ installHelper NOTIFY systemChanged)
    Q_PROPERTY(ListingModel *listings READ listings CONSTANT)
    Q_PROPERTY(TransactionRunner *runner READ runner CONSTANT)
    Q_PROPERTY(QString tab READ tab WRITE setTab NOTIFY tabChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QStringList categories READ categories CONSTANT)
    Q_PROPERTY(bool aurEnabled READ aurEnabled WRITE setAurEnabled NOTIFY aurEnabledChanged)
    Q_PROPERTY(QString sourceFilter READ sourceFilter WRITE setSourceFilter NOTIFY filtersChanged)
    Q_PROPERTY(QString stateFilter READ stateFilter WRITE setStateFilter NOTIFY filtersChanged)
    Q_PROPERTY(bool includePackages READ includePackages WRITE setIncludePackages NOTIFY filtersChanged)
    Q_PROPERTY(QStringList sourceFilters READ sourceFilters CONSTANT)
    Q_PROPERTY(QStringList stateFilters READ stateFilters CONSTANT)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY countsChanged)
    Q_PROPERTY(bool aurBusy READ aurBusy NOTIFY aurStateChanged)
    Q_PROPERTY(bool aurListLoading READ aurListLoading NOTIFY aurStateChanged)
    Q_PROPERTY(int aurListSize READ aurListSize NOTIFY aurStateChanged)
    Q_PROPERTY(bool verifying READ verifying NOTIFY verifyingChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(AiExplainer *explainer READ explainer CONSTANT)
    Q_PROPERTY(QString aurError READ aurError NOTIFY aurStateChanged)
    Q_PROPERTY(int currentRow READ currentRow WRITE setCurrentRow NOTIFY selectedChanged)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(QVariantList queue READ queue NOTIFY queueChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY queueChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY queueChanged)
    Q_PROPERTY(QVariantMap review READ review NOTIFY reviewChanged)
    Q_PROPERTY(QVariantList updates READ updates NOTIFY updatesChanged)
    Q_PROPERTY(bool updatesChecking READ updatesChecking NOTIFY updatesChanged)
    Q_PROPERTY(QStringList updatesErrors READ updatesErrors NOTIFY updatesChanged)
    Q_PROPERTY(QDateTime updatesCheckedAt READ updatesCheckedAt NOTIFY updatesChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY updatesChanged)
    Q_PROPERTY(int updateRow READ updateRow WRITE setUpdateRow NOTIFY updatesChanged)

public:
    struct Options {
        QString program; // the step runner: Aisle's own binary
        QString appStreamDirectory; // empty: the system's catalogue
        QString stateDirectory; // empty: ~/.local/state/aisle
        QString runtimeDirectory; // empty: $XDG_RUNTIME_DIR/aisle
        QString settingsPath; // empty: ~/.config/aisle/aisle.conf
        QString cacheDirectory; // empty: ~/.cache/aisle
        QString companionDirectory; // empty: auto-detect (env or /usr/share/aisle/companion)
        QString language = "en";
        bool readSystem = true; // false in tests, which feed data in
    };

    explicit Backend(const Options &options, QObject *parent = nullptr);

    QString version() const;
    bool loading() const { return m_loading; }
    bool richLoading() const { return m_richLoading; }
    QVariantList problems() const;
    QString channel() const { return m_system.channel; }
    QString mirror() const { return m_system.mirror; }
    QDateTime databaseTime() const { return m_system.databaseTime; }
    QStringList databaseAhead() const { return m_databaseAhead; }
    bool pacmanLocked() const { return m_system.pacmanLocked; }
    QString installHelper() const { return m_system.installHelper; }
    ListingModel *listings() { return &m_model; }
    TransactionRunner *runner() { return &m_runner; }
    const Catalog &catalog() const { return m_catalog; }

    QString tab() const { return m_filter.tab; }
    void setTab(const QString &tab);
    QString query() const { return m_filter.query; }
    void setQuery(const QString &query);
    QString category() const { return m_filter.category; }
    void setCategory(const QString &category);
    QStringList categories() const;
    bool aurEnabled() const { return m_filter.aur; }
    void setAurEnabled(bool enabled);
    QString sourceFilter() const { return m_filter.source; }
    void setSourceFilter(const QString &source);
    QString stateFilter() const { return m_filter.state; }
    void setStateFilter(const QString &state);
    bool includePackages() const { return m_filter.includePackages; }
    void setIncludePackages(bool include);
    QStringList sourceFilters() const { return ListingModel::sourceFilters(); }
    QStringList stateFilters() const { return ListingModel::stateFilters(); }
    // Listings per category id under the current filters, and "@installed".
    QVariantMap counts() const { return m_counts; }
    bool aurBusy() const { return m_aurBusy; }
    bool aurListLoading() const { return m_aurListLoading; }
    int aurListSize() const { return int(m_aurList.size()); }
    // Searches, details, dependencies and update checks come from the AUR's
    // package list once it's loaded; the AUR's API is only the fallback.
    bool aurIndexReady() const { return !m_aurList.isEmpty(); }
    // Checking the AUR for changes made since the user's review, right
    // before a run.
    bool verifying() const { return !m_pendingRun.isEmpty(); }
    bool scanning() const { return !m_scanPending.isEmpty() || m_scanAfterResolve; }
    AiExplainer *explainer() { return &m_explainer; }
    // Tests (and the loader) hand the index over here.
    void setAurIndex(const QVector<Package> &packages, const QVector<AppData> &flathub);
    QString aurError() const { return m_aurError; }

    int currentRow() const { return m_currentRow; }
    void setCurrentRow(int row);
    QVariantMap selected() const { return m_selected; }

    QVariantList queue() const;
    bool canUndo() const { return m_queue.canUndo(); }
    bool canRedo() const { return m_queue.canRedo(); }

    QVariantMap review() const { return m_review; }

    QVariantList updates() const;
    bool updatesChecking() const { return m_updates.checking(); }
    QStringList updatesErrors() const { return m_updatesErrors; }
    QDateTime updatesCheckedAt() const { return m_updatesCheckedAt; }
    int updateCount() const { return int(m_repoUpdates.size() + m_aurUpdates.size()); }
    int updateRow() const { return m_updateRow; }
    void setUpdateRow(int row);

    // Loading. reload() re-reads pacman's databases (after a transaction,
    // or on request); AppStream is read once and again on a language change.
    Q_INVOKABLE void reload();
    void setLanguage(const QString &language);
    // Tests feed the system in directly.
    void loadSnapshot(const SystemSnapshot &snapshot, const QVector<AppData> &apps);

    // The selected app: Space marks its chosen package for install (or
    // removal, when it's installed); S picks another source.
    // F and Shift+F step through the filters; Esc clears them.
    Q_INVOKABLE void cycleSourceFilter(int delta = 1);
    Q_INVOKABLE void cycleStateFilter(int delta = 1);
    Q_INVOKABLE bool clearFilters();

    Q_INVOKABLE bool toggleSelected();
    // Single-click install for AUR packages: queues (if needed), runs the
    // local static scanner, installs straight away when clean, or opens the
    // flagged warning view when findings or risky trust signals appear.
    Q_INVOKABLE bool installSelectedNow();
    Q_INVOKABLE void cycleSource(int delta = 1);
    Q_INVOKABLE void choosePackage(int index);
    Q_INVOKABLE void selectListing(const QString &id);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void clearQueue();
    Q_INVOKABLE void unqueue(const QString &name, const QString &source);

    // The steps the queue would run, what blocks it, and what to tell the
    // user first.
    Q_INVOKABLE QVariantMap queuePlan() const;
    Q_INVOKABLE bool runQueue();
    Q_INVOKABLE bool scanAndRunQueue();

    // The AUR review: install context covers queued AUR packages and the AUR
    // dependencies yay would build with them; update context covers pending
    // AUR updates. "selected" reads the selected package's files at any time.
    Q_INVOKABLE void openReview(const QString &context);
    Q_INVOKABLE void approveReview();
    Q_INVOKABLE void skipReview();
    Q_INVOKABLE void closeReview();
    Q_INVOKABLE void explainCurrentReview();
    Q_INVOKABLE void cancelExplanation();

    // Pure policy helper (exported for unit tests): whether a base's static
    // scan and trust signals allow silent single-click approval.
    static bool canAutoApprove(const AurScanResult &scan, const QVariantList &trustSignals);
    // Test helper: feeds pre-fetched scan results through the exact same
    // approval / warning-overlay decision path as live cgit fetches.
    void applyScanResults(const QHash<QString, ReviewData> &results, const QStringList &order);

    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE QVariantMap updatePlan() const;
    Q_INVOKABLE bool runUpdate();

    // Arguments to the step runner, for tests and the CLI's dry runs.
    QVector<Step> queueSteps() const;

signals:
    void loadingChanged();
    void problemsChanged();
    void systemChanged();
    void tabChanged();
    void queryChanged();
    void categoryChanged();
    void aurEnabledChanged();
    void verifyingChanged();
    void scanningChanged();
    void reopenPlan(const QString &kind);
    void filtersChanged();
    void countsChanged();
    void aurStateChanged();
    void selectedChanged();
    void queueChanged();
    void reviewChanged();
    void updatesChanged();
    // A short message for the window to show: kind is "done", "failed",
    // "cancelled", "info".
    void notify(const QString &kind, const QString &message);

private:
    void applySnapshot();
    void rebuildCatalog();
    void refilter();
    void rebuildSelected();
    void queueChangedInternal();
    void searchAur();
    // The AUR's full package list and Flathub's catalogue, so the AUR can be
    // browsed and searched locally: downloaded only while the AUR is on,
    // refreshed when the copy is over six hours old, never polled.
    void ensureAurIndex();
    void loadAurIndex();
    void resolveLocally(const QString &root);
    // Runs a queue or update after confirming, with `git ls-remote`, that no
    // reviewed AUR package changed since its review.
    void verifyAndRun(const QString &kind);
    void checkHeads(const QHash<QString, QString> &expected);
    void abortRun(const QString &message);
    QStringList pendingReviewBasesFor(const QVector<UpdateItem> &aurUpdates) const;
    void requestDetail(int packageIndex);
    void resolveDependencies(const QString &root, const QStringList &names, int depth);
    QStringList pendingReviewBases(const QString &context) const;
    QStringList aurBasesFor(const QString &root) const;
    void showReview(int position);
    void populateReview(const ReviewData &data);
    void finishScan();
    void completeReviewFlow();
    QVariantList trustSignalsForBase(const QString &base) const;
    void onFinished(const QString &kind, bool succeeded);
    int selectedListing() const;
    int chosenPackage(int listingIndex) const;
    QVariantMap packageMap(int packageIndex) const;
    QString queuedState(int listingIndex) const;
    QHash<QString, QPair<QString, QString>> installedAur() const;

    Options m_options;
    QString m_companionDirectory;
    SystemSnapshot m_system;
    QVector<AppData> m_apps;
    QString m_appStreamError;
    bool m_loading = false, m_richLoading = false, m_appStreamLoaded = false;
    QFutureWatcher<SystemSnapshot> m_systemWatcher;
    QFutureWatcher<QPair<QVector<AppData>, QString>> m_appWatcher;

    Catalog m_catalog;
    ListingModel m_model;
    ListingModel::Filter m_filter;
    QStringList m_databaseAhead;
    int m_currentRow = -1;
    QString m_selectedId;
    QHash<QString, QString> m_choice; // listing id -> "source:name"
    QVariantMap m_selected;
    QVariantMap m_counts;

    AurClient m_aurSearch, m_aurInfo, m_aurReview, m_aurScan;
    QTimer m_aurDebounce;
    QHash<QString, Package> m_aurSeen; // AUR packages from searches and info, merged into each rebuild
    CachedFile m_aurDump, m_flathubCatalogue;
    QVector<Package> m_aurList; // the whole AUR, from its extended metadata dump
    QVector<AppData> m_flathubApps;
    QDateTime m_aurListLoaded, m_flathubLoaded; // the copies' times when loaded
    bool m_aurListLoading = false;
    QFutureWatcher<AurIndex> m_aurIndexWatcher;
    QString m_pendingRun; // "queue" or "update" while verifying
    int m_headChecks = 0;
    QStringList m_headProblems, m_headChanged;
    bool m_aurBusy = false;
    QString m_aurError;
    QSet<QString> m_detailRequested;
    QHash<QString, QStringList> m_dependencyBases; // root package -> AUR dependency bases
    QHash<QString, QStringList> m_missingDependencies; // root package -> deps found nowhere
    QHash<QString, int> m_resolving; // root package -> requests in flight

    Queue m_queue;
    ReviewStore m_reviews;
    QHash<QString, QString> m_approved; // pkgbase -> commit reviewed this session
    QSet<QString> m_skipped; // pkgbases whose update review was skipped for this run
    QVariantMap m_review;
    QStringList m_reviewList;
    QString m_reviewContext;
    QString m_reviewReturnAction; // "", "plan-queue", "plan-update", "run-queue"
    bool m_reviewFlagged = false;
    int m_reviewPosition = 0;
    ReviewData m_reviewData;
    AurScanResult m_reviewScan;
    QSet<QString> m_scanPending;
    QStringList m_scanOrder;
    QHash<QString, ReviewData> m_scanResults;
    QHash<QString, ReviewData> m_scanCache;
    bool m_scanAfterResolve = false;
    AiExplainer m_explainer;

    UpdateChecker m_updates;
    QVector<UpdateItem> m_repoUpdates, m_aurUpdates;
    QStringList m_updatesErrors;
    QDateTime m_updatesCheckedAt;
    int m_updateRow = 0;

    TransactionRunner m_runner;
    QVector<Queue::Item> m_runningItems;
    QHash<QString, QString> m_runningReviews; // pkgbase -> commit, recorded on success
};
