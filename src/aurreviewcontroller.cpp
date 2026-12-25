#include "aurreviewcontroller.h"

#include <QVariant>

AurReviewController::AurReviewController(QObject *parent)
    : QObject(parent), m_reviews() {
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
}

void AurReviewController::setHooks(Hooks hooks) {
    m_hooks = hooks;
}

void AurReviewController::setCatalog(const Catalog *catalog) {
    m_catalog = catalog;
}

void AurReviewController::setStateDirectory(const QString &stateDirectory) {
    m_reviews = ReviewStore(stateDirectory.isEmpty() ? QString() : stateDirectory + "/aur-reviews.json");
}

void AurReviewController::setDependencyBases(const QHash<QString, QStringList> *bases) {
    m_dependencyBases = bases;
}

QStringList AurReviewController::pendingReviewBases(const QString &context) const {
    if (m_hooks.pendingReviewBases)
        return m_hooks.pendingReviewBases(context);
    return {};
}

QStringList AurReviewController::aurBasesFor(const QString &root) const {
    if (m_hooks.aurBasesFor)
        return m_hooks.aurBasesFor(root);
    return {};
}

QVariantList AurReviewController::trustSignalsForBase(const QString &base) const {
    if (m_hooks.trustSignalsForBase)
        return m_hooks.trustSignalsForBase(base);
    return {};
}

void AurReviewController::openReview(const QString &context, int updateRow, const QVariantList &updates) {
    Q_UNUSED(updateRow);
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
        const int p = m_hooks.chosenPackageIndex ? m_hooks.chosenPackageIndex() : -1;
        if (p < 0 || !m_catalog || m_catalog->packages().at(p).source != Source::Aur ||
            !m_catalog->packages().at(p).aur.known)
            return;
        const Package &pkg = m_catalog->packages().at(p);
        list << (pkg.pkgbase.isEmpty() ? pkg.name : pkg.pkgbase);
    } else if (normalized == "update-one") {
        if (updateRow < 0 || updateRow >= updates.size())
            return;
        const QVariantMap u = updates.at(updateRow).toMap();
        if (u.value("source").toString() != "aur")
            return;
        list << u.value("pkgbase").toString();
    } else {
        list = pendingReviewBases(normalized);
    }
    if (list.isEmpty()) {
        if (m_hooks.notify)
            m_hooks.notify("info", normalized == "update" ? "nothing-to-review-update" : "nothing-to-review");
        return;
    }
    m_reviewContext = normalized == "update-one" ? "update" : normalized;
    m_reviewReturnAction = returnAction;
    m_reviewFlagged = false;
    m_reviewList = list;
    showReview(0);
}

void AurReviewController::showReview(int position) {
    m_explainer.clear();
    m_reviewPosition = position;
    const QString base = m_reviewList.value(position);

    bool installed = false;
    QStringList names;
    QVariantList signalList;
    QString dependencyOf;
    if (m_catalog) {
        for (const Package &p : m_catalog->packages()) {
            if (p.source != Source::Aur || (p.pkgbase.isEmpty() ? p.name : p.pkgbase) != base)
                continue;
            names << p.name;
            installed |= p.installed;
            if (signalList.isEmpty())
                signalList = AurClient::trustSignals(p.aur, QDateTime::currentSecsSinceEpoch());
        }
    }
    if (m_dependencyBases) {
        for (auto it = m_dependencyBases->cbegin(); it != m_dependencyBases->cend(); ++it)
            if (it.value().contains(base))
                dependencyOf = it.key();
    }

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

void AurReviewController::populateReview(const ReviewData &data) {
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

void AurReviewController::completeReviewFlow() {
    const QString action = m_reviewReturnAction;
    m_reviewReturnAction.clear();
    m_reviewFlagged = false;
    closeReview();
    if (action == "run-queue") {
        if (pendingReviewBases("install").isEmpty() && m_hooks.runQueue)
            m_hooks.runQueue();
    } else if (action == "plan-queue") {
        emit reopenPlan("queue");
    } else if (action == "plan-update") {
        emit reopenPlan("update");
    }
}

void AurReviewController::approveReview() {
    if (!m_review.value("open").toBool() || m_review.value("loading").toBool() ||
        !m_review.value("error").toString().isEmpty())
        return;
    m_approved.insert(m_review.value("pkgbase").toString(), m_review.value("commit").toString());
    m_skipped.remove(m_review.value("pkgbase").toString());
    if (m_reviewPosition + 1 < m_reviewList.size())
        showReview(m_reviewPosition + 1);
    else
        completeReviewFlow();
    if (m_hooks.queueChanged) m_hooks.queueChanged();
    if (m_hooks.updatesChanged) m_hooks.updatesChanged();
}

void AurReviewController::skipReview() {
    if (!m_review.value("open").toBool() || m_reviewContext != "update")
        return;
    m_skipped.insert(m_review.value("pkgbase").toString());
    if (m_reviewPosition + 1 < m_reviewList.size())
        showReview(m_reviewPosition + 1);
    else
        completeReviewFlow();
    if (m_hooks.updatesChanged) m_hooks.updatesChanged();
}

void AurReviewController::closeReview() {
    m_explainer.clear();
    m_review = QVariantMap{{"open", false}};
    m_reviewList.clear();
    m_reviewReturnAction.clear();
    m_reviewFlagged = false;
    emit reviewChanged();
}

void AurReviewController::explainCurrentReview() {
    if (!m_review.value("open").toBool() || m_review.value("loading").toBool() ||
        !m_review.value("error").toString().isEmpty())
        return;
    m_explainer.explain(m_reviewData, m_reviewScan);
}

void AurReviewController::cancelExplanation() {
    m_explainer.cancel();
}

bool AurReviewController::scanAndRunQueue() {
    // Blocker checking stays with the owner; this assumes the owner already
    // checked that only a review blocker remains.
    const QStringList pending = pendingReviewBases("install");
    if (pending.isEmpty()) {
        if (m_hooks.runQueue) m_hooks.runQueue();
        return true;
    }
    if (!(m_hooks.readSystem ? m_hooks.readSystem() : false))
        return false;
    m_scanOrder = pending;
    m_scanPending = QSet<QString>(pending.begin(), pending.end());
    m_scanResults.clear();
    emit scanningChanged();
    if (m_hooks.queueChanged) m_hooks.queueChanged();
    for (const QString &base : pending)
        m_aurScan.fetchReview(base, {});
    return true;
}

void AurReviewController::startScan(const QStringList &pending) {
    m_scanOrder = pending;
    m_scanPending = QSet<QString>(pending.begin(), pending.end());
    m_scanResults.clear();
    emit scanningChanged();
    if (m_hooks.queueChanged) m_hooks.queueChanged();
    for (const QString &base : pending)
        m_aurScan.fetchReview(base, {});
}

void AurReviewController::noteDependenciesResolved(bool error) {
    if (error) {
        m_scanAfterResolve = false;
        emit scanningChanged();
        return;
    }
    bool stillResolving = false;
    // The owner tracks resolving state; without it we cannot know, so only
    // trigger when explicitly told resolution is complete.
    if (!stillResolving) {
        m_scanAfterResolve = false;
        emit scanningChanged();
        if (m_hooks.runQueue && false) {
        }
        scanAndRunQueue();
    }
}

bool AurReviewController::canAutoApprove(const AurScanResult &scan, const QVariantList &trustSignals) {
    if (!scan.isClean() || scan.incomplete)
        return false;
    for (const QVariant &s : trustSignals) {
        const QString kind = s.toMap().value("kind").toString();
        if (kind == "orphaned" || kind == "low-votes")
            return false;
    }
    return true;
}

void AurReviewController::applyScanResults(const QHash<QString, ReviewData> &results, const QStringList &order) {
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
    if (m_hooks.queueChanged) m_hooks.queueChanged();
    if (m_hooks.updatesChanged) m_hooks.updatesChanged();
    if (flagged.isEmpty()) {
        if (m_hooks.runQueue) m_hooks.runQueue();
        return;
    }
    m_reviewContext = "install";
    m_reviewReturnAction = "run-queue";
    m_reviewFlagged = true;
    m_reviewList = flagged;
    showReview(0);
}

void AurReviewController::finishScan() {
    const QHash<QString, ReviewData> results = m_scanResults;
    const QStringList order = m_scanOrder;
    m_scanResults.clear();
    m_scanOrder.clear();
    emit scanningChanged();
    applyScanResults(results, order);
}

QHash<QString, QString> AurReviewController::approvedCommitsFor(const QStringList &bases) const {
    QHash<QString, QString> out;
    for (const QString &b : bases)
        if (m_approved.contains(b))
            out.insert(b, m_approved.value(b));
    return out;
}

void AurReviewController::removeApprovals(const QHash<QString, QString> &commits) {
    for (auto it = commits.cbegin(); it != commits.cend(); ++it)
        m_approved.remove(it.key());
}
