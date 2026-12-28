#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QVector>

#include "catalog.h"

struct ReviewFile {
    QString path, text;
    bool binary = false;
    bool loadFailed = false;
    qint64 byteSize = 0;
};

// What the AUR review shows for one package base: the build files at the
// current commit, and (when there's a baseline) the diff since it.
struct ReviewData {
    QString pkgbase, commit, baseline, error;
    QString diff;
    bool diffMode = false;
    bool baselineMissing = false; // the reviewed commit is gone from the AUR history
    QVector<ReviewFile> files;
};

// The AUR web API and the AUR's git web interface, read-only.
class AurClient : public QObject {
    Q_OBJECT

public:
    explicit AurClient(QObject *parent = nullptr, const QString &base = "https://aur.archlinux.org");

    void search(const QString &term);
    // tag comes back with the result, so several callers can share a client.
    void info(const QStringList &names, const QString &tag = {});
    void fetchReview(const QString &pkgbase, const QString &baseline);

    static QVector<Package> parseRpc(const QByteArray &json, bool detailed, QString *error);
    // The AUR's metadata dump (packages-meta-v1.json.gz): every package, so
    // the AUR can be browsed, not just searched. Same fields as a search.
    static QVector<Package> parseMetadata(const QByteArray &json, QString *error);
    static Package packageFromJson(const QJsonObject &object, bool detailed);
    static QByteArray gunzipFile(const QString &path, QString *error);
    static QString parseAtomHead(const QByteArray &xml);
    static QStringList parseTreeFiles(const QByteArray &html);
    static bool parseSnapshotTarGz(const QByteArray &tarGz, QVector<ReviewFile> *files);

    // Out of date, orphaned, stale (no change for a year) and few votes, each
    // as {kind, value} for the window to explain.
    static QVariantList trustSignals(const AurInfo &aur, qint64 now);

signals:
    void searchFinished(const QString &term, const QVector<Package> &packages, const QString &error);
    void infoFinished(const QString &tag, const QVector<Package> &packages, const QString &error);
    void reviewFinished(const ReviewData &review);

private:
    QNetworkReply *get(const QString &pathAndQuery);
    void fetchFiles(ReviewData review, QStringList paths);

    QString m_base;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_search;

    friend class AisleTests;
};
