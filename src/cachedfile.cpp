#include "cachedfile.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QSaveFile>

CachedFile::CachedFile(const QUrl &url, const QString &path, qint64 maxAgeSeconds, QObject *parent)
    : QObject(parent), m_url(url), m_path(path), m_maxAge(maxAgeSeconds) {}

QString CachedFile::cacheDirectory() {
    QString base = qEnvironmentVariable("XDG_CACHE_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + "/.cache";
    return base + "/aisle";
}

bool CachedFile::exists() const {
    return QFileInfo::exists(m_path);
}

bool CachedFile::fresh() const {
    const QFileInfo info(m_path);
    return info.exists() && info.lastModified().secsTo(QDateTime::currentDateTime()) < m_maxAge;
}

bool CachedFile::refresh(bool force) {
    if (m_busy || (!force && fresh()))
        return false;
    if (m_retryAfter.isValid() && QDateTime::currentDateTime() < m_retryAfter)
        return false;
    m_busy = true;

    QNetworkRequest request(m_url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QString("Aisle/%1").arg(QCoreApplication::applicationVersion()));
    request.setTransferTimeout(30000);
    QFile etag(m_path + ".etag");
    if (exists()) {
        if (etag.open(QIODevice::ReadOnly))
            request.setRawHeader("If-None-Match", etag.readAll().trimmed());
        request.setHeader(QNetworkRequest::IfModifiedSinceHeader, QFileInfo(m_path).lastModified().toUTC());
    }
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_busy = false;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        auto fail = [this](const QString &error) {
            // 15 minutes, then 30, 60…, capped at a day.
            ++m_failures;
            m_retryAfter = QDateTime::currentDateTime().addSecs(std::min<qint64>(86400, 900LL << std::min(m_failures - 1, 7)));
            emit finished(false, error);
        };
        if (status == 304) {
            // Unchanged: the copy counts as checked now. Touch the file so
            // `fresh()` keeps working; fall back to rewriting nothing if the
            // touch fails (the server already confirmed it's unchanged).
            QFile touched(m_path);
            const bool opened = touched.open(QIODevice::ReadWrite);
            const bool ok = opened && touched.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
            touched.close();
            Q_UNUSED(ok);
            m_failures = 0;
            emit finished(false, {});
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            fail(reply->errorString());
            return;
        }
        QDir().mkpath(QFileInfo(m_path).absolutePath());
        QSaveFile file(m_path);
        if (!file.open(QIODevice::WriteOnly) || file.write(reply->readAll()) < 0 || !file.commit()) {
            fail(tr("Couldn't save %1.").arg(m_path));
            return;
        }
        const QByteArray tag = reply->rawHeader("ETag");
        QSaveFile etagFile(m_path + ".etag");
        if (!tag.isEmpty() && etagFile.open(QIODevice::WriteOnly)) {
            etagFile.write(tag);
            etagFile.commit();
        }
        m_failures = 0;
        emit finished(true, {});
    });
    return true;
}
