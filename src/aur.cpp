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
#include <algorithm>
#include <cstdlib>
#include <cstring>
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
constexpr qint64 MaxSnapshotBytes = 16 * 1024 * 1024;

bool isSafeRelativePath(const QString &p) {
    if (p.isEmpty() || p.startsWith('/') || p.contains('\\'))
        return false;
    const QStringList segments = p.split('/', Qt::SkipEmptyParts);
    return !segments.contains(QStringLiteral(".."));
}

ReviewFile makeReviewFile(const QString &path, const QByteArray &body) {
    ReviewFile file;
    file.path = path;
    file.byteSize = body.size();
    if (body.contains('\0')) {
        file.binary = true;
        file.text = QCoreApplication::translate("AurClient", "A binary file (%1 bytes). Aisle doesn't show it here.")
                        .arg(body.size());
    } else if (body.size() > MaxFileBytes) {
        file.text = QString::fromUtf8(body.left(MaxFileBytes)) + QStringLiteral("\n…");
    } else {
        file.text = QString::fromUtf8(body);
    }
    return file;
}

bool gunzipMemory(const QByteArray &compressed, QByteArray *out, qint64 maxOutputBytes) {
    if (compressed.isEmpty())
        return false;
    z_stream zs{};
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(compressed.constData()));
    zs.avail_in = uInt(compressed.size());
    if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK)
        return false;

    out->clear();
    char buf[1 << 15];
    int ret = Z_OK;
    do {
        zs.next_out = reinterpret_cast<Bytef *>(buf);
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, 0);
        const qsizetype have = qsizetype(sizeof(buf) - zs.avail_out);
        if (have > 0) {
            if (out->size() + have > maxOutputBytes) {
                inflateEnd(&zs);
                return false;
            }
            out->append(buf, have);
        }
    } while (ret == Z_OK);

    inflateEnd(&zs);
    return ret == Z_STREAM_END;
}

qint64 parseTarOctal(const char *p, int len) {
    qint64 val = 0;
    int i = 0;
    while (i < len && (p[i] == ' ' || p[i] == '\0'))
        ++i;
    while (i < len && p[i] >= '0' && p[i] <= '7') {
        val = (val << 3) | (p[i] - '0');
        ++i;
    }
    return val;
}

QString parsePaxPath(const QByteArray &paxData) {
    // PAX records are "<len> <key>=<value>\n".
    int pos = 0;
    while (pos < paxData.size()) {
        const int sp = paxData.indexOf(' ', pos);
        if (sp <= pos)
            break;
        bool ok = false;
        const int recLen = QByteArray::fromRawData(paxData.constData() + pos, sp - pos).toInt(&ok);
        if (!ok || recLen <= 0 || pos + recLen > paxData.size())
            break;
        const QByteArray rec = paxData.mid(sp + 1, pos + recLen - sp - 1);
        if (rec.startsWith("path=")) {
            QByteArray val = rec.mid(5);
            if (val.endsWith('\n'))
                val.chop(1);
            return QString::fromUtf8(val);
        }
        pos += recLen;
    }
    return {};
}

QStringList toStrings(const QJsonValue &value) {
    QStringList out;
    for (const QJsonValue &v : value.toArray())
        out << v.toString();
    return out;
}

// Single-pass UTF-8 JSON reader for the AUR's extended metadata dump (~78 MB),
// avoiding QJsonDocument's DOM tree and per-field QJsonObject hash lookups.
struct JsonReader {
    const char *cur;
    const char *end;
    bool ok = true;

    void skipWs() {
        while (cur < end) {
            const unsigned char c = static_cast<unsigned char>(*cur);
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
                ++cur;
            else
                break;
        }
    }

    bool consume(char ch) {
        skipWs();
        if (cur < end && *cur == ch) {
            ++cur;
            return true;
        }
        return false;
    }

    bool expect(char ch) {
        if (consume(ch))
            return true;
        ok = false;
        return false;
    }

    static int hexDigit(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool readHex4(uint &out) {
        if (end - cur < 4)
            return false;
        uint v = 0;
        for (int i = 0; i < 4; ++i) {
            const int d = hexDigit(cur[i]);
            if (d < 0)
                return false;
            v = (v << 4) | uint(d);
        }
        cur += 4;
        out = v;
        return true;
    }

    QString readString() {
        skipWs();
        if (cur >= end || *cur != '"') {
            ok = false;
            return {};
        }
        ++cur;
        const char *start = cur;
        while (cur < end) {
            const unsigned char c = static_cast<unsigned char>(*cur);
            if (c == '"') {
                const QString s = QString::fromUtf8(start, int(cur - start));
                ++cur;
                return s;
            }
            if (c == '\\')
                break;
            if (c < 0x20) {
                ok = false;
                return {};
            }
            ++cur;
        }
        if (cur >= end) {
            ok = false;
            return {};
        }
        // Slow path: decode escapes.
        QString out = QString::fromUtf8(start, int(cur - start));
        while (cur < end) {
            const unsigned char c = static_cast<unsigned char>(*cur);
            if (c == '"') {
                ++cur;
                return out;
            }
            if (c < 0x20) {
                ok = false;
                return {};
            }
            if (c != '\\') {
                const char *seg = cur;
                while (cur < end && static_cast<unsigned char>(*cur) >= 0x20 && *cur != '"' && *cur != '\\')
                    ++cur;
                out += QString::fromUtf8(seg, int(cur - seg));
                continue;
            }
            ++cur;
            if (cur >= end) {
                ok = false;
                return {};
            }
            const char esc = *cur++;
            switch (esc) {
            case '"': out += QLatin1Char('"'); break;
            case '\\': out += QLatin1Char('\\'); break;
            case '/': out += QLatin1Char('/'); break;
            case 'b': out += QLatin1Char('\b'); break;
            case 'f': out += QLatin1Char('\f'); break;
            case 'n': out += QLatin1Char('\n'); break;
            case 'r': out += QLatin1Char('\r'); break;
            case 't': out += QLatin1Char('\t'); break;
            case 'u': {
                uint cp = 0;
                if (!readHex4(cp)) {
                    ok = false;
                    return {};
                }
                if (cp >= 0xD800 && cp <= 0xDBFF && end - cur >= 6 && cur[0] == '\\' && cur[1] == 'u') {
                    const char *saved = cur;
                    cur += 2;
                    uint low = 0;
                    if (readHex4(low) && low >= 0xDC00 && low <= 0xDFFF) {
                        const uint full = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                        out += QChar::fromUcs4(full);
                        break;
                    }
                    cur = saved;
                }
                out += QChar(ushort(cp));
                break;
            }
            default:
                ok = false;
                return {};
            }
        }
        ok = false;
        return {};
    }

    // Read a JSON object key as a raw UTF-8 span when unescaped (the common case),
    // falling back to readString() if escaped.
    bool readKey(QByteArrayView &rawKey, QByteArray &scratch) {
        skipWs();
        if (cur >= end || *cur != '"') {
            ok = false;
            return false;
        }
        const char *p = cur + 1;
        while (p < end) {
            const unsigned char c = static_cast<unsigned char>(*p);
            if (c == '"') {
                rawKey = QByteArrayView(cur + 1, p - (cur + 1));
                cur = p + 1;
                return true;
            }
            if (c == '\\' || c < 0x20)
                break;
            ++p;
        }
        scratch = readString().toUtf8();
        rawKey = QByteArrayView(scratch);
        return ok;
    }

    bool readNull() {
        skipWs();
        if (end - cur >= 4 && std::memcmp(cur, "null", 4) == 0) {
            cur += 4;
            return true;
        }
        return false;
    }

    double readNumber(bool *isNumber = nullptr) {
        skipWs();
        if (readNull()) {
            if (isNumber) *isNumber = false;
            return 0.0;
        }
        const char *start = cur;
        if (cur < end && *cur == '-')
            ++cur;
        if (cur >= end || *cur < '0' || *cur > '9') {
            ok = false;
            return 0.0;
        }
        while (cur < end && *cur >= '0' && *cur <= '9')
            ++cur;
        if (cur < end && *cur == '.') {
            ++cur;
            if (cur >= end || *cur < '0' || *cur > '9') {
                ok = false;
                return 0.0;
            }
            while (cur < end && *cur >= '0' && *cur <= '9')
                ++cur;
        }
        if (cur < end && (*cur == 'e' || *cur == 'E')) {
            ++cur;
            if (cur < end && (*cur == '+' || *cur == '-'))
                ++cur;
            if (cur >= end || *cur < '0' || *cur > '9') {
                ok = false;
                return 0.0;
            }
            while (cur < end && *cur >= '0' && *cur <= '9')
                ++cur;
        }
        if (isNumber) *isNumber = true;
        return QByteArray::fromRawData(start, int(cur - start)).toDouble();
    }

    QString readOptString() {
        skipWs();
        if (readNull())
            return {};
        return readString();
    }

    QStringList readStringList() {
        skipWs();
        if (readNull())
            return {};
        if (!expect('['))
            return {};
        QStringList out;
        skipWs();
        if (consume(']'))
            return out;
        while (ok) {
            out << readString();
            if (!ok)
                return {};
            skipWs();
            if (consume(','))
                continue;
            if (consume(']'))
                return out;
            ok = false;
            return {};
        }
        return {};
    }

    void skipValue() {
        skipWs();
        if (cur >= end) {
            ok = false;
            return;
        }
        const char c = *cur;
        if (c == '"') {
            readString();
        } else if (c == '{') {
            ++cur;
            if (consume('}'))
                return;
            while (ok) {
                QByteArrayView k;
                QByteArray scratch;
                if (!readKey(k, scratch) || !expect(':'))
                    return;
                skipValue();
                if (!ok)
                    return;
                if (consume(','))
                    continue;
                if (consume('}'))
                    return;
                ok = false;
                return;
            }
        } else if (c == '[') {
            ++cur;
            if (consume(']'))
                return;
            while (ok) {
                skipValue();
                if (!ok)
                    return;
                if (consume(','))
                    continue;
                if (consume(']'))
                    return;
                ok = false;
                return;
            }
        } else if (c == 't' && end - cur >= 4 && std::memcmp(cur, "true", 4) == 0) {
            cur += 4;
        } else if (c == 'f' && end - cur >= 5 && std::memcmp(cur, "false", 5) == 0) {
            cur += 5;
        } else if (c == 'n' && end - cur >= 4 && std::memcmp(cur, "null", 4) == 0) {
            cur += 4;
        } else {
            readNumber();
        }
    }
};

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
    auto fail = [&]() -> QVector<Package> {
        if (error)
            *error = QCoreApplication::translate("Aur", "The AUR's package list couldn't be read.");
        return {};
    };

    JsonReader r{json.constData(), json.constData() + json.size(), true};
    if (!r.consume('['))
        return fail();

    QVector<Package> packages;
    packages.reserve(std::max<qsizetype>(16, json.size() / 600));

    if (r.consume(']')) {
        r.skipWs();
        return r.cur == r.end ? packages : fail();
    }

    QByteArray keyScratch;
    while (r.ok) {
        if (!r.expect('{'))
            return fail();

        Package p;
        p.source = Source::Aur;
        p.repo = QStringLiteral("aur");
        p.aur.known = true;
        // The extended dump carries dependencies, so its entries are as
        // complete as an info call.
        p.aur.detailed = true;
        QStringList checkDepends;

        if (!r.consume('}')) {
            while (r.ok) {
                QByteArrayView key;
                if (!r.readKey(key, keyScratch) || !r.expect(':'))
                    return fail();

                if (key == "Name") {
                    p.name = r.readOptString();
                } else if (key == "Version") {
                    p.version = r.readOptString();
                    p.aur.version = p.version;
                } else if (key == "Description") {
                    p.description = r.readOptString();
                } else if (key == "URL") {
                    p.url = r.readOptString();
                } else if (key == "PackageBase") {
                    p.pkgbase = r.readOptString();
                    p.aur.pkgbase = p.pkgbase;
                } else if (key == "License") {
                    p.licenses = r.readStringList();
                } else if (key == "Provides") {
                    p.provides = r.readStringList();
                } else if (key == "Maintainer") {
                    p.aur.maintainer = r.readOptString();
                } else if (key == "NumVotes") {
                    p.aur.votes = int(r.readNumber());
                } else if (key == "Popularity") {
                    p.aur.popularity = r.readNumber();
                } else if (key == "OutOfDate") {
                    bool isNum = false;
                    const double v = r.readNumber(&isNum);
                    p.aur.outOfDate = isNum ? qint64(v) : 0;
                } else if (key == "LastModified") {
                    p.aur.lastModified = qint64(r.readNumber());
                } else if (key == "FirstSubmitted") {
                    p.aur.firstSubmitted = qint64(r.readNumber());
                } else if (key == "Depends") {
                    p.aur.depends = r.readStringList();
                    p.depends = p.aur.depends;
                } else if (key == "MakeDepends") {
                    p.aur.makeDepends = r.readStringList();
                } else if (key == "CheckDepends") {
                    checkDepends = r.readStringList();
                } else if (key == "Keywords") {
                    p.keywords = r.readStringList();
                } else if (key == "OptDepends") {
                    p.optDepends = r.readStringList();
                } else {
                    r.skipValue();
                }

                if (!r.ok)
                    return fail();
                if (r.consume(','))
                    continue;
                if (r.consume('}'))
                    break;
                return fail();
            }
        }

        if (!checkDepends.isEmpty())
            p.aur.makeDepends += checkDepends;
        if (!p.name.isEmpty())
            packages << std::move(p);

        if (r.consume(','))
            continue;
        if (r.consume(']'))
            break;
        return fail();
    }

    r.skipWs();
    if (!r.ok || r.cur != r.end)
        return fail();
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

bool AurClient::parseSnapshotTarGz(const QByteArray &tarGz, QVector<ReviewFile> *files) {
    files->clear();
    QByteArray tar;
    if (!gunzipMemory(tarGz, &tar, MaxSnapshotBytes))
        return false;

    QString nextLongName;
    QString nextPaxPath;
    qsizetype pos = 0;
    while (pos + 512 <= tar.size()) {
        const char *hdr = tar.constData() + pos;
        pos += 512;

        bool allZero = true;
        for (int i = 0; i < 512; ++i) {
            if (hdr[i] != '\0') {
                allZero = false;
                break;
            }
        }
        if (allZero)
            break;

        const qint64 size = parseTarOctal(hdr + 124, 12);
        if (size < 0 || size > MaxSnapshotBytes || pos + size > tar.size())
            return false;

        const char type = hdr[156];
        const QByteArray payload = QByteArray::fromRawData(tar.constData() + pos, qsizetype(size));
        const qsizetype padded = ((size + 511) / 512) * 512;
        if (pos + padded > tar.size())
            return false;
        pos += padded;

        if (type == 'L') {
            QByteArray raw = payload;
            while (raw.endsWith('\0'))
                raw.chop(1);
            nextLongName = QString::fromUtf8(raw);
            continue;
        }
        if (type == 'x') {
            nextPaxPath = parsePaxPath(payload);
            continue;
        }
        if (type == 'g') {
            continue;
        }

        QString entryPath;
        if (!nextPaxPath.isEmpty()) {
            entryPath = nextPaxPath;
        } else if (!nextLongName.isEmpty()) {
            entryPath = nextLongName;
        } else {
            const QByteArray nameRaw(hdr, int(qstrnlen(hdr, 100)));
            const QByteArray prefixRaw(hdr + 345, int(qstrnlen(hdr + 345, 155)));
            entryPath = prefixRaw.isEmpty()
                            ? QString::fromUtf8(nameRaw)
                            : QString::fromUtf8(prefixRaw) + QLatin1Char('/') + QString::fromUtf8(nameRaw);
        }
        nextLongName.clear();
        nextPaxPath.clear();

        if (type != '0' && type != '\0')
            continue;

        // Snapshot archives wrap files in "<pkgbase>/<path>".
        const qsizetype slash = entryPath.indexOf('/');
        const QString relPath = slash >= 0 ? entryPath.mid(slash + 1) : entryPath;
        if (!isSafeRelativePath(relPath))
            continue;

        files->append(makeReviewFile(relPath, payload));
    }

    if (files->isEmpty())
        return false;

    // PKGBUILD first: it's what the user most needs to read.
    for (int i = 1; i < files->size(); ++i) {
        if (files->at(i).path == QLatin1String("PKGBUILD")) {
            files->move(i, 0);
            break;
        }
    }
    return true;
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

        const bool needDiff = !review.baseline.isEmpty() && review.baseline != review.commit;
        auto state = std::make_shared<ReviewData>(review);
        auto pending = std::make_shared<int>(needDiff ? 2 : 1);
        auto snapshotOk = std::make_shared<bool>(false);

        auto finishOrFallback = [this, state, pending, snapshotOk, h]() {
            if (--*pending > 0)
                return;
            if (*snapshotOk) {
                emit reviewFinished(*state);
                return;
            }
            // Fallback to tree + per-file plain requests if snapshot failed.
            QNetworkReply *tree = get("/cgit/aur.git/tree/?h=" + h + "&id=" + state->commit);
            connect(tree, &QNetworkReply::finished, this, [this, tree, state]() {
                tree->deleteLater();
                QStringList files = tree->error() == QNetworkReply::NoError ? parseTreeFiles(tree->readAll()) : QStringList();
                if (files.isEmpty())
                    files = {"PKGBUILD", ".SRCINFO"};
                fetchFiles(*state, files);
            });
        };

        QNetworkReply *snap = get("/cgit/aur.git/snapshot/" + h + ".tar.gz?id=" + review.commit);
        connect(snap, &QNetworkReply::finished, this, [snap, state, snapshotOk, finishOrFallback]() {
            snap->deleteLater();
            if (snap->error() == QNetworkReply::NoError) {
                QVector<ReviewFile> files;
                if (parseSnapshotTarGz(snap->readAll(), &files)) {
                    state->files = std::move(files);
                    *snapshotOk = true;
                }
            }
            finishOrFallback();
        });

        if (needDiff) {
            QNetworkReply *diff = get("/cgit/aur.git/rawdiff/?h=" + h + "&id=" + review.commit + "&id2=" + review.baseline);
            connect(diff, &QNetworkReply::finished, this, [diff, state, finishOrFallback]() {
                diff->deleteLater();
                const QByteArray body = diff->readAll();
                // cgit answers an unknown commit with an HTML error page.
                if (diff->error() == QNetworkReply::NoError && body.startsWith("diff --git")) {
                    state->diffMode = true;
                    state->diff = QString::fromUtf8(body.left(2 * MaxFileBytes));
                } else {
                    state->baselineMissing = true;
                }
                finishOrFallback();
            });
        }
    });
}

void AurClient::fetchFiles(ReviewData review, QStringList paths) {
    // Drop anything that isn't a plain relative path: cgit is addressed with
    // the path verbatim, so a traversal segment could escape the repo tree.
    QStringList valid;
    for (const QString &p : paths) {
        if (isSafeRelativePath(p))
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
                if (reply->error() != QNetworkReply::NoError) {
                    file.path = path;
                    file.loadFailed = true;
                    file.text = tr("Couldn't load this file: %1").arg(reply->errorString());
                } else {
                    file = makeReviewFile(path, reply->readAll());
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
