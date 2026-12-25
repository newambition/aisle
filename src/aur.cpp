#include "aur.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>
#include <functional>
#include <memory>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <zlib.h>

namespace {

constexpr qint64 StaleSeconds = 365LL * 24 * 3600;
constexpr int LowVotes = 10;
constexpr qint64 MaxFileBytes = 512 * 1024;

QStringList toStrings(const QJsonValue &value) {
    QStringList out;
    for (const QJsonValue &v : value.toArray())
        out << v.toString();
    return out;
}

} // namespace

AurClient::AurClient(QObject *parent, const QString &base) : QObject(parent), m_base(base) {}

QNetworkReply *AurClient::get(const QString &pathAndQuery) {
    QNetworkRequest request(QUrl(m_base + pathAndQuery));
    // A plain client name; nothing about the user.
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QString("Aisle/%1").arg(QCoreApplication::applicationVersion()));
    request.setTransferTimeout(20000);
    return m_network.get(request);
}

QVector<Package> AurClient::parseRpc(const QByteArray &json, bool detailed, QString *error) {
    QJsonParseError parseError;
    const QJsonObject root = QJsonDocument::fromJson(json, &parseError).object();
    if (parseError.error != QJsonParseError::NoError) {
        if (error)
            *error = QCoreApplication::translate("Aur", "The AUR sent a reply Aisle couldn't read.");
        return {};
    }
    if (root.value("type").toString() == "error") {
        if (error)
            *error = root.value("error").toString();
        return {};
    }
    QVector<Package> packages;
    for (const QJsonValue &value : root.value("results").toArray()) {
        const Package p = packageFromJson(value.toObject(), detailed);
        if (!p.name.isEmpty())
            packages << p;
    }
    return packages;
}

QVector<Package> AurClient::parseMetadata(const QByteArray &json, QString *error) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        if (error)
            *error = QCoreApplication::translate("Aur", "The AUR's package list couldn't be read.");
        return {};
    }
    const QJsonArray array = document.array();
    QVector<Package> packages;
    packages.reserve(array.size());
    for (const QJsonValue &value : array) {
        // The extended dump carries dependencies, so its entries are as
        // complete as an info call.
        const Package p = packageFromJson(value.toObject(), true);
        if (!p.name.isEmpty())
            packages << p;
    }
    return packages;
}

QByteArray AurClient::gunzipFile(const QString &path, QString *error) {
    gzFile file = gzopen(QFile::encodeName(path).constData(), "rb");
    if (!file) {
        if (error)
            *error = QCoreApplication::translate("Aur", "The AUR's package list couldn't be read.");
        return {};
    }
    QByteArray out;
    char buffer[1 << 16];
    int n = 0;
    while ((n = gzread(file, buffer, sizeof buffer)) > 0)
        out.append(buffer, n);
    const bool failed = n < 0;
    gzclose(file);
    if (failed) {
        if (error)
            *error = QCoreApplication::translate("Aur", "The AUR's package list couldn't be read.");
        return {};
    }
    return out;
}

Package AurClient::packageFromJson(const QJsonObject &o, bool detailed) {
    Package p;
    p.name = o.value("Name").toString();
    p.source = Source::Aur;
    p.repo = "aur";
    p.version = o.value("Version").toString();
    p.description = o.value("Description").toString();
    p.url = o.value("URL").toString();
    p.pkgbase = o.value("PackageBase").toString();
    p.licenses = toStrings(o.value("License"));
    p.provides = toStrings(o.value("Provides"));
    p.aur.known = true;
    p.aur.detailed = detailed;
    p.aur.pkgbase = p.pkgbase;
    p.aur.version = p.version;
    p.aur.maintainer = o.value("Maintainer").toString();
    p.aur.votes = o.value("NumVotes").toInt();
    p.aur.popularity = o.value("Popularity").toDouble();
    p.aur.outOfDate = o.value("OutOfDate").isDouble() ? qint64(o.value("OutOfDate").toDouble()) : 0;
    p.aur.lastModified = qint64(o.value("LastModified").toDouble());
    p.aur.firstSubmitted = qint64(o.value("FirstSubmitted").toDouble());
    p.aur.depends = toStrings(o.value("Depends"));
    // yay installs check dependencies too, so they count as build ones.
    p.aur.makeDepends = toStrings(o.value("MakeDepends")) + toStrings(o.value("CheckDepends"));
    p.keywords = toStrings(o.value("Keywords"));
    p.depends = p.aur.depends;
    p.optDepends = toStrings(o.value("OptDepends"));
    return p;
}

QString AurClient::parseAtomHead(const QByteArray &xml) {
    // The feed lists the branch's commits newest first; the first entry's id
    // is urn:sha1:<commit>.
    QXmlStreamReader reader(xml);
    bool inEntry = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QLatin1String("entry"))
            inEntry = true;
        else if (inEntry && reader.isStartElement() && reader.name() == QLatin1String("id")) {
            const QString id = reader.readElementText();
            static const QRegularExpression sha("^urn:sha1:([0-9a-f]{40})$");
            const auto match = sha.match(id);
            return match.hasMatch() ? match.captured(1) : QString();
        }
    }
    return {};
}

QStringList AurClient::parseTreeFiles(const QByteArray &html) {
    static const QRegularExpression blob("class='ls-blob[^']*' href='/cgit/aur\\.git/tree/([^?']+)\\?");
    QStringList files;
    auto it = blob.globalMatch(QString::fromUtf8(html));
    while (it.hasNext()) {
        const QString path = QUrl::fromPercentEncoding(it.next().captured(1).toUtf8());
        if (!files.contains(path))
            files << path;
    }
    // PKGBUILD first: it's what the user most needs to read.
    if (files.removeAll("PKGBUILD"))
        files.prepend("PKGBUILD");
    return files;
}

QVariantList AurClient::trustSignals(const AurInfo &aur, qint64 now) {
    QVariantList signalsList;
    if (!aur.known)
        return signalsList;
    if (aur.outOfDate > 0)
        signalsList << QVariantMap{{"kind", "out-of-date"}, {"value", aur.outOfDate}};
    if (aur.maintainer.isEmpty())
        signalsList << QVariantMap{{"kind", "orphaned"}, {"value", 0}};
    if (aur.lastModified > 0 && now - aur.lastModified > StaleSeconds)
        signalsList << QVariantMap{{"kind", "stale"}, {"value", aur.lastModified}};
    if (aur.votes < LowVotes)
        signalsList << QVariantMap{{"kind", "low-votes"}, {"value", aur.votes}};
    return signalsList;
}

void AurClient::search(const QString &term) {
    if (m_search)
        m_search->abort();
    QNetworkReply *reply = get("/rpc/v5/search/" + QString::fromUtf8(QUrl::toPercentEncoding(term)) + "?by=name-desc");
    m_search = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, term] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::OperationCanceledError)
            return;
        QString error;
        QVector<Package> packages;
        if (reply->error() != QNetworkReply::NoError)
            error = reply->errorString();
        else
            packages = parseRpc(reply->readAll(), false, &error);
        emit searchFinished(term, packages, error);
    });
}

void AurClient::info(const QStringList &names, const QString &tag) {
    if (names.isEmpty()) {
        emit infoFinished(tag, {}, {});
        return;
    }
    // The RPC takes up to a couple of hundred names per request; batch them.
    auto pending = std::make_shared<int>(0);
    auto results = std::make_shared<QVector<Package>>();
    auto errors = std::make_shared<QString>();
    for (int start = 0; start < names.size(); start += 150) {
        QUrlQuery query;
        for (const QString &name : names.mid(start, 150))
            query.addQueryItem("arg[]", QString::fromUtf8(QUrl::toPercentEncoding(name)));
        ++*pending;
        QNetworkReply *reply = get("/rpc/v5/info?" + query.toString(QUrl::FullyEncoded));
        connect(reply, &QNetworkReply::finished, this, [this, reply, pending, results, errors, tag] {
            reply->deleteLater();
            QString error;
            if (reply->error() != QNetworkReply::NoError)
                error = reply->errorString();
            else
                *results += parseRpc(reply->readAll(), true, &error);
            if (!error.isEmpty())
                *errors = error;
            if (--*pending == 0)
                emit infoFinished(tag, *results, *errors);
        });
    }
}

void AurClient::fetchReview(const QString &pkgbase, const QString &baseline) {
    const QString h = QString::fromUtf8(QUrl::toPercentEncoding(pkgbase));
    QNetworkReply *atom = get("/cgit/aur.git/atom/?h=" + h);
    connect(atom, &QNetworkReply::finished, this, [this, atom, pkgbase, baseline, h] {
        atom->deleteLater();
        ReviewData review;
        review.pkgbase = pkgbase;
        review.baseline = baseline;
        if (atom->error() != QNetworkReply::NoError) {
            review.error = atom->errorString();
            emit reviewFinished(review);
            return;
        }
        review.commit = parseAtomHead(atom->readAll());
        if (review.commit.isEmpty()) {
            review.error = tr("The AUR has no build files for %1.").arg(pkgbase);
            emit reviewFinished(review);
            return;
        }

        QNetworkReply *tree = get("/cgit/aur.git/tree/?h=" + h + "&id=" + review.commit);
        connect(tree, &QNetworkReply::finished, this, [this, tree, review, h]() mutable {
            tree->deleteLater();
            QStringList files = tree->error() == QNetworkReply::NoError ? parseTreeFiles(tree->readAll()) : QStringList();
            if (files.isEmpty())
                files = {"PKGBUILD", ".SRCINFO"};

            if (review.baseline.isEmpty() || review.baseline == review.commit) {
                fetchFiles(review, files);
                return;
            }
            QNetworkReply *diff = get("/cgit/aur.git/rawdiff/?h=" + h + "&id=" + review.commit + "&id2=" + review.baseline);
            connect(diff, &QNetworkReply::finished, this, [this, diff, review, files]() mutable {
                diff->deleteLater();
                const QByteArray body = diff->readAll();
                // cgit answers an unknown commit with an HTML error page.
                if (diff->error() != QNetworkReply::NoError || !body.startsWith("diff --git")) {
                    review.baselineMissing = true;
                } else {
                    review.diffMode = true;
                    review.diff = QString::fromUtf8(body.left(2 * MaxFileBytes));
                }
                fetchFiles(review, files);
            });
        });
    });
}

void AurClient::fetchFiles(ReviewData review, QStringList paths) {
    // Drop anything that isn't a plain relative path: cgit is addressed with
    // the path verbatim, so a traversal segment could escape the repo tree.
    QStringList valid;
    for (const QString &p : paths) {
        if (p.isEmpty() || p.startsWith('/') || p.contains('\\'))
            continue;
        const QStringList segments = p.split('/', Qt::SkipEmptyParts);
        if (segments.contains(QStringLiteral("..")))
            continue;
        valid << p;
    }
    if (valid.isEmpty()) {
        emit reviewFinished(review);
        return;
    }
    const QString h = QString::fromUtf8(QUrl::toPercentEncoding(review.pkgbase));
    const int total = int(valid.size());
    auto files = std::make_shared<QVector<ReviewFile>>(total);
    auto remaining = std::make_shared<int>(total);
    auto state = std::make_shared<ReviewData>(review);
    auto nextIndex = std::make_shared<int>(0);
    constexpr int MaxConcurrent = 8;
    auto active = std::make_shared<int>(0);
    auto launch = std::make_shared<std::function<void()>>();
    *launch = [this, h, review, valid, files, remaining, state, nextIndex, active, total, launch]() {
        while (*active < MaxConcurrent && *nextIndex < total) {
            const int i = *nextIndex;
            ++*nextIndex;
            ++*active;
            const QString path = valid[i];
            QNetworkReply *reply = get("/cgit/aur.git/plain/" + QString::fromUtf8(QUrl::toPercentEncoding(path, "/")) +
                                       "?h=" + h + "&id=" + review.commit);
            connect(reply, &QNetworkReply::finished, this, [this, reply, files, remaining, state, active, launch, i, path]() {
                reply->deleteLater();
                ReviewFile file;
                file.path = path;
                if (reply->error() != QNetworkReply::NoError) {
                    file.loadFailed = true;
                    file.text = tr("Couldn't load this file: %1").arg(reply->errorString());
                } else {
                    const QByteArray body = reply->readAll();
                    file.byteSize = body.size();
                    if (body.contains('\0')) {
                        file.binary = true;
                        file.text = tr("A binary file (%1 bytes). Aisle doesn't show it here.").arg(body.size());
                    } else if (body.size() > MaxFileBytes) {
                        file.text = QString::fromUtf8(body.left(MaxFileBytes)) + "\n…";
                    } else {
                        file.text = QString::fromUtf8(body);
                    }
                }
                (*files)[i] = file;
                --*active;
                if (--*remaining == 0) {
                    state->files = *files;
                    emit reviewFinished(*state);
                } else {
                    (*launch)();
                }
            });
        }
    };
    (*launch)();
}
