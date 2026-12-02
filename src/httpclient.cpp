#include "httpclient.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <utility>

class QtHttpClient::Manager : public QNetworkAccessManager {};

QtHttpClient::QtHttpClient(QSet<QUrl> archScreenshots)
    : manager(std::make_unique<Manager>()), archScreenshots(std::move(archScreenshots))
{
}

QtHttpClient::~QtHttpClient() = default;

QNetworkReply *QtHttpClient::get(const QNetworkRequest &request)
{
    const QUrl url = request.url();
    const QString host = url.host();
    const bool https = url.scheme() == "https";
    if (!url.isValid() || host.isEmpty() || (!https && url.scheme() != "http"))
        return nullptr;
    if (host == "aur.archlinux.org") {
        const QString path = url.path();
        if (path == "/rpc" || path.startsWith("/rpc/"))
            return nullptr;
    }
    const bool service = https && (host == "aur.archlinux.org" || host == "dl.flathub.org");
    if (!service && !archScreenshots.contains(url))
        return nullptr;

    // Every redirect destination needs the same approval as the original URL.
    QNetworkRequest guarded(request);
    guarded.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    return manager->get(guarded);
}
