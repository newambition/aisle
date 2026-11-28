#pragma once

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

// A big public file Aisle keeps a copy of in ~/.cache/aisle: the AUR's
// package list, Flathub's catalogue. Refreshed only when it's older than
// maxAge (or when forced), with If-None-Match / If-Modified-Since so an
// unchanged file costs nothing, and backing off after failures so a flaky
// connection never hammers the server.
class CachedFile : public QObject {
    Q_OBJECT

public:
    CachedFile(const QUrl &url, const QString &path, qint64 maxAgeSeconds, QObject *parent = nullptr);

    QString path() const { return m_path; }
    bool exists() const;
    bool fresh() const;
    bool busy() const { return m_busy; }

    // Starts a download when the copy is missing or stale (always, when
    // forced). False when nothing was started: fresh, busy or backing off.
    bool refresh(bool force = false);

    static QString cacheDirectory();

signals:
    // changed: the copy on disk is new. error: why the refresh failed (the
    // old copy, if any, is still there).
    void finished(bool changed, const QString &error);

private:
    QUrl m_url;
    QString m_path;
    qint64 m_maxAge;
    bool m_busy = false;
    int m_failures = 0;
    QDateTime m_retryAfter;
    QNetworkAccessManager m_network;
};
