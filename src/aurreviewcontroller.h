#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include "aiexplainer.h"
#include "aur.h"
#include "aurscanner.h"
#include "catalog.h"
#include "queue.h"
#include "reviewstore.h"
#include "updates.h"

// Owns the AUR review and static-scan flow: opening reviews, scanning queued
// AUR packages, holding in-memory approvals, and explaining flagged files.
// It does not run transactions; it asks the owner to do that through callbacks.
class AurReviewController : public QObject {
    friend class AisleTests;
    Q_OBJECT

public:
    struct Hooks {
        std::function<QStringList(const QString &context)> pendingReviewBases;
        std::function<QStringList(const QString &root)> aurBasesFor;
        std::function<QVariantList(const QString &base)> trustSignalsForBase;
        std::function<void()> runQueue;
        std::function<void()> queueChanged;
        std::function<void()> updatesChanged;
        std::function<void(const QString &kind)> reopenPlan;
        std::function<void(const QString &kind, const QString &message)> notify;
        std::function<int()> chosenPackageIndex;
        std::function<void()> rebuildSelected;
        std::function<bool()> readSystem;
    };

    explicit AurReviewController(QObject *parent = nullptr);

    void setHooks(Hooks hooks);
    void setCatalog(const Catalog *catalog);
    void setStateDirectory(const QString &stateDirectory);
    void setDependencyBases(const QHash<QString, QStringList> *bases);

    AiExplainer *explainer() { return &m_explainer; }
    const AiExplainer *explainer() const { return &m_explainer; }

    bool scanning() const { return !m_scanPending.isEmpty() || m_scanAfterResolve; }
    bool scanAfterResolve() const { return m_scanAfterResolve; }
    void setScanAfterResolve(bool value) { m_scanAfterResolve = value; }
    QVariantMap review() const { return m_review; }
    bool isApproved(const QString &pkgbase) const { return m_approved.contains(pkgbase); }
    QString approvedCommit(const QString &pkgbase) const { return m_approved.value(pkgbase); }
    bool isSkipped(const QString &pkgbase) const { return m_skipped.contains(pkgbase); }
    const QHash<QString, QString> &approved() const { return m_approved; }
    const QSet<QString> &skipped() const { return m_skipped; }
    ReviewStore &store() { return m_reviews; }
    const ReviewStore &store() const { return m_reviews; }

    void clearApproved(const QString &pkgbase) { m_approved.remove(pkgbase); }
    void clearSkipped() { m_skipped.clear(); }
    void clearScanCache() { m_scanCache.clear(); }
    void removeApprovals(const QHash<QString, QString> &commits);

    QStringList pendingReviewBases(const QString &context) const;
    QStringList aurBasesFor(const QString &root) const;
    QVariantList trustSignalsForBase(const QString &base) const;

    void openReview(const QString &context, int updateRow, const QVariantList &updates);
    void approveReview();
    void skipReview();
    void closeReview();
    void explainCurrentReview();
    void cancelExplanation();

    bool scanAndRunQueue();
    void startScan(const QStringList &pending);
    void noteDependenciesResolved(bool error);

    static bool canAutoApprove(const AurScanResult &scan, const QVariantList &trustSignals);
    void applyScanResults(const QHash<QString, ReviewData> &results, const QStringList &order);

    // The commits to verify before a run: approved bases for items being acted on.
    QHash<QString, QString> approvedCommitsFor(const QStringList &bases) const;

signals:
    void reviewChanged();
    void scanningChanged();
    void queueChanged();
    void updatesChanged();
    void reopenPlan(const QString &kind);
    void notify(const QString &kind, const QString &message);

private:
    void showReview(int position);
    void populateReview(const ReviewData &data);
    void finishScan();
    void completeReviewFlow();

    Hooks m_hooks;
    const Catalog *m_catalog = nullptr;
    const QHash<QString, QStringList> *m_dependencyBases = nullptr;
    ReviewStore m_reviews;
    QHash<QString, QString> m_approved; // pkgbase -> commit reviewed this session
    QSet<QString> m_skipped;             // pkgbases whose update review was skipped for this run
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
    AurClient m_aurReview;
    AurClient m_aurScan;
    AiExplainer m_explainer;
};
