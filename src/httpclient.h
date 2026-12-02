#pragma once

#include <QSet>
#include <QUrl>
#include <memory>

class QNetworkReply;
class QNetworkRequest;

class HttpClient
{
public:
    virtual ~HttpClient() = default;
    virtual QNetworkReply *get(const QNetworkRequest &request) = 0;
};

class QtHttpClient final : public HttpClient
{
public:
    explicit QtHttpClient(QSet<QUrl> archScreenshots = {});
    ~QtHttpClient() override;
    QNetworkReply *get(const QNetworkRequest &request) override;

private:
    class Manager;
    std::unique_ptr<Manager> manager;
    QSet<QUrl> archScreenshots;
};
