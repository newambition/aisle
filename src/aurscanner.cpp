#include "aurscanner.h"

#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>

namespace {

constexpr int MaxSnippetChars = 160;

QString trimSnippet(QString s) {
    s = s.trimmed();
    if (s.size() > MaxSnippetChars)
        s = s.left(MaxSnippetChars - 1) + QChar(0x2026);
    return s;
}

bool isVcsPackage(const QString &pkgbase, const QString &pkgbuildText) {
    static const QRegularExpression vcsName("-(git|hg|svn|bzr|nightly)$");
    if (vcsName.match(pkgbase).hasMatch())
        return true;
    static const QRegularExpression vcsSource(R"((git|hg|svn|bzr)\+(https?|ssh|git|file)://)");
    return vcsSource.match(pkgbuildText).hasMatch();
}

bool isInstallScript(const QString &path) {
    return path.endsWith(".install", Qt::CaseInsensitive);
}

bool isMetadataFile(const QString &path) {
    return path == QLatin1String(".SRCINFO") || path == QLatin1String(".gitignore") ||
           path == QLatin1String(".nvchecker.toml") || path.endsWith(".md", Qt::CaseInsensitive) ||
           path.endsWith(".txt", Qt::CaseInsensitive);
}

int severityRank(const QString &severity) {
    if (severity == QLatin1String("high"))
        return 0;
    if (severity == QLatin1String("warn"))
        return 1;
    return 2;
}

void addFinding(QVector<AurFinding> &out, QSet<QString> &seen, const QString &severity, const QString &rule,
                const QString &file, int line, const QString &snippet = {}, const QString &detail = {}) {
    const QString key = QString("%1|%2|%3").arg(rule, file).arg(line);
    if (seen.contains(key))
        return;
    seen.insert(key);
    out << AurFinding{severity, rule, file, line, trimSnippet(snippet), detail};
}

// Joins trailing backslash line continuations so multi-line pipelines are scanned intact.
struct LogicalLine {
    int number = 0; // first 1-based physical line
    QString raw;
    QString code; // comments stripped
};

QVector<LogicalLine> logicalLines(const QString &text) {
    const QStringList lines = text.split('\n');
    QVector<LogicalLine> out;
    out.reserve(lines.size());
    for (int i = 0; i < lines.size(); ++i) {
        LogicalLine logical;
        logical.number = i + 1;
        QString combined = lines[i];
        QString codeCombined = AurScanner::stripShellComment(lines[i]);
        while (codeCombined.trimmed().endsWith('\\') && i + 1 < lines.size()) {
            codeCombined = codeCombined.trimmed();
            codeCombined.chop(1);
            codeCombined += ' ';
            ++i;
            combined += ' ' + lines[i].trimmed();
            codeCombined += AurScanner::stripShellComment(lines[i]).trimmed();
        }
        logical.raw = combined;
        logical.code = codeCombined;
        out << logical;
    }
    return out;
}

QSet<QString> extractHostsFromArray(const QString &pkgbuild, const QString &arrayPrefix) {
    QSet<QString> hosts;
    static const QRegularExpression urlRe(R"((https?|ftp)://([^/\s'"\)]+))");
    const QRegularExpression blockRe(
        QString(R"((?:^|\n)\s*%1(?:_[a-zA-Z0-9_]+)?\s*=\s*\(([^)]*)\))").arg(arrayPrefix));
    auto blocks = blockRe.globalMatch(pkgbuild);
    while (blocks.hasNext()) {
        const QString body = blocks.next().captured(1);
        auto urls = urlRe.globalMatch(body);
        while (urls.hasNext()) {
            const QString host = urls.next().captured(2).toLower();
            if (!host.contains('$') && !host.contains('{'))
                hosts.insert(host);
        }
    }
    return hosts;
}

QSet<QString> extractSrcinfoHosts(const QString &srcinfo) {
    QSet<QString> hosts;
    static const QRegularExpression urlRe(R"(^\s*source(?:_[a-zA-Z0-9_]+)?\s*=\s*(?:[^:\s]+::)?(?:git\+|hg\+|svn\+|bzr\+)?(https?|ftp)://([^/\s]+))");
    for (const QString &line : srcinfo.split('\n')) {
        const auto m = urlRe.match(line);
        if (m.hasMatch())
            hosts.insert(m.captured(2).toLower());
    }
    return hosts;
}

QString extractPkgbuildInstallField(const QString &pkgbuild) {
    static const QRegularExpression re(R"((?:^|\n)\s*install\s*=\s*['"]?([^'"\s#]+))");
    const auto m = re.match(pkgbuild);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

QString extractSrcinfoInstallField(const QString &srcinfo) {
    static const QRegularExpression re(R"((?:^|\n)\s*install\s*=\s*(\S+))");
    const auto m = re.match(srcinfo);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

bool hasChecksumArray(const QString &pkgbuild) {
    static const QRegularExpression re(
        R"((?:^|\n)\s*(?:sha256sums|sha512sums|b2sums|sha1sums|md5sums|cksums)(?:_[a-zA-Z0-9_]+)?\s*=)");
    return re.match(pkgbuild).hasMatch();
}

bool hasRemoteSource(const QString &pkgbuild) {
    static const QRegularExpression re(
        R"((?:^|\n)\s*source(?:_[a-zA-Z0-9_]+)?\s*=\s*\([^)]*(?:https?|ftp)://)");
    return re.match(pkgbuild).hasMatch();
}

void scanScriptContent(const ReviewFile &file, bool isPkgbuild, bool isInstall, bool vcsPackage,
                       QVector<AurFinding> &findings, QSet<QString> &seen) {
    const QVector<LogicalLine> lines = logicalLines(file.text);
    const QString path = file.path;

    static const QRegularExpression pipeToShellRe(
        R"(\b(?:curl|wget|fetch|aria2c)\b[^|;\n]*\|\s*(?:sudo\s+)?(?:env\s+\S+\s+)?(?:sh|bash|zsh|dash|ksh|python3?|perl|ruby|node)\b)");
    static const QRegularExpression reverseShellRe(
        R"((?:/dev/(?:tcp|udp)/|\bmkfifo\b.*\b(?:sh|bash|nc|ncat|netcat)\b|\b(?:nc|ncat|netcat)\b[^\n]*\s-e\s|\bsocat\b[^\n]*\bEXEC:))");
    static const QRegularExpression encodedDecodeRe(
        R"(\b(?:base64\s+(?:-d|--decode)|base32\s+(?:-d|--decode)|xxd\s+-r|openssl\s+enc\s+-d)\b|\bb64decode\s*\(|\bdecode_base64\s*\()");
    static const QRegularExpression execPipeRe(
        R"(\|\s*(?:sudo\s+)?(?:sh|bash|zsh|dash|eval|python3?|perl)\b|\beval\b|\bexec\s*\()");
    static const QRegularExpression evalRe(R"((?:^|[;&|(\s])eval\s+)");
    static const QRegularExpression sensitivePathRe(
        R"((?:(?:~|\$HOME|\$\{HOME\})/\.(?:ssh|gnupg|aws|kube|config/gcloud|config/google-chrome|mozilla/firefox|local/share/keyrings|password-store)|/etc/shadow\b|/etc/sudoers\b|sudoers\.d|Login Data|cookies\.sqlite|\bgnome-keyring\b|\bkwallet\b))");
    static const QRegularExpression privEscRe(R"((?:^|[;&|(\s])(?:sudo|doas|pkexec)\s+)");
    static const QRegularExpression rawIpUrlRe(R"(https?://\d{1,3}(?:\.\d{1,3}){3}(?::\d+)?(?:/|\b))");
    static const QRegularExpression shortenerUrlRe(
        R"(https?://(?:[a-z0-9-]+\.)?(?:pastebin\.com|ix\.io|0x0\.st|bit\.ly|tinyurl\.com|t\.co|transfer\.sh|paste\.ee|dpaste\.org)/)");
    static const QRegularExpression insecureHttpRe(R"(\bhttp://(?!localhost\b|127\.0\.0\.1\b)[^\s'"\)]+)");
    static const QRegularExpression dangerousRmRe(
        R"(\brm\s+-[a-zA-Z]*[rf][a-zA-Z]*\s+(?:/\s*$|/\*|(?:~|\$HOME|\$\{HOME\})(?:/\*|/\s*$|\s*$)|/(?:etc|usr|var|home|boot|root)(?:/\*|\s*$)))");
    static const QRegularExpression chmodSuidRe(
        R"(\bchmod\s+(?:-[a-zA-Z]+\s+)*(?:[ugoa]*\+s|[246]755|777|a\+rwx)\b|\bsetcap\b)");
    static const QRegularExpression persistenceRe(
        R"((?:/etc/cron|\bcrontab\b|\.(?:bashrc|zshrc|bash_profile|profile)\b|\.config/autostart|/etc/systemd/system))");
    static const QRegularExpression networkCmdRe(
        R"((?:^|[;&|(\s])(?:curl|wget|aria2c|nc|ncat|socat|rsync)\s+)");
    static const QRegularExpression installRiskyRe(
        R"((?:^|[;&|(\s])(?:curl|wget|useradd|usermod|groupadd|crontab|systemctl\s+enable)\b)");
    static const QRegularExpression skipSumRe(R"(['"]?SKIP['"]?)");
    static const QRegularExpression sumArrayRe(
        R"(^\s*(?:sha256sums|sha512sums|b2sums|sha1sums|md5sums|cksums)(?:_[a-zA-Z0-9_]+)?\s*=)");

    bool inFunction = false;
    int braceDepth = 0;

    for (const LogicalLine &ll : lines) {
        const QString code = ll.code.trimmed();
        if (code.isEmpty())
            continue;

        // Track PKGBUILD function scope to distinguish declarative source=() from build steps.
        if (isPkgbuild && braceDepth == 0) {
            static const QRegularExpression fnStart(
                R"(^(?:prepare|build|check|package(?:_[a-zA-Z0-9_.-]+)?)\s*\(\s*\)\s*\{?)");
            if (fnStart.match(code).hasMatch())
                inFunction = true;
        }
        if (isPkgbuild) {
            for (const QChar ch : code) {
                if (ch == '{')
                    ++braceDepth;
                else if (ch == '}' && braceDepth > 0)
                    --braceDepth;
            }
        }

        if (pipeToShellRe.match(code).hasMatch())
            addFinding(findings, seen, "high", "pipe-to-shell", path, ll.number, ll.raw);

        if (reverseShellRe.match(code).hasMatch())
            addFinding(findings, seen, "high", "reverse-shell", path, ll.number, ll.raw);

        if (encodedDecodeRe.match(code).hasMatch()) {
            const bool execs = execPipeRe.match(code).hasMatch() || evalRe.match(code).hasMatch();
            addFinding(findings, seen, execs ? "high" : "warn", execs ? "encoded-exec" : "base64-decode", path,
                       ll.number, ll.raw);
        }

        if (evalRe.match(code).hasMatch()) {
            const bool high = code.contains("base64") || code.contains("curl") || code.contains("wget") ||
                              code.contains("xxd") || code.contains("printf");
            addFinding(findings, seen, high ? "high" : "warn", high ? "eval-obfuscation" : "eval-dynamic", path,
                       ll.number, ll.raw);
        }

        if (sensitivePathRe.match(code).hasMatch())
            addFinding(findings, seen, "high", "sensitive-path", path, ll.number, ll.raw);

        if (isPkgbuild && privEscRe.match(code).hasMatch())
            addFinding(findings, seen, "high", "sudo-in-pkgbuild", path, ll.number, ll.raw);

        if (rawIpUrlRe.match(code).hasMatch())
            addFinding(findings, seen, "high", "raw-ip-url", path, ll.number, ll.raw);

        if (shortenerUrlRe.match(code).hasMatch())
            addFinding(findings, seen, "high", "untrusted-host", path, ll.number, ll.raw);

        if (dangerousRmRe.match(code).hasMatch() && !code.contains("pkgdir") && !code.contains("srcdir"))
            addFinding(findings, seen, "high", "dangerous-rm", path, ll.number, ll.raw);

        if (chmodSuidRe.match(code).hasMatch())
            addFinding(findings, seen, isInstall ? "high" : "warn", "chmod-suid", path, ll.number, ll.raw);

        if (persistenceRe.match(code).hasMatch() && !code.contains("pkgdir"))
            addFinding(findings, seen, isInstall ? "high" : "warn", "persistence", path, ll.number, ll.raw);

        if (isInstall && installRiskyRe.match(code).hasMatch())
            addFinding(findings, seen, "high", "install-script-command", path, ll.number, ll.raw);

        if (isPkgbuild && inFunction && networkCmdRe.match(code).hasMatch())
            addFinding(findings, seen, "warn", "network-in-build", path, ll.number, ll.raw);

        if (isPkgbuild && sumArrayRe.match(code).hasMatch() && skipSumRe.match(code).hasMatch())
            addFinding(findings, seen, vcsPackage ? "info" : "warn", "skip-checksum", path, ll.number, ll.raw);

        if (isPkgbuild && !inFunction && insecureHttpRe.match(code).hasMatch())
            addFinding(findings, seen, "info", "insecure-http", path, ll.number, ll.raw);

        if (isPkgbuild && braceDepth == 0)
            inFunction = false;
    }
}

} // namespace

QVariantMap AurFinding::toVariantMap() const {
    return {{"severity", severity},
            {"rule", rule},
            {"file", file},
            {"line", line},
            {"snippet", snippet},
            {"detail", detail}};
}

QVariantList AurScanResult::findingsVariant() const {
    QVariantList list;
    list.reserve(findings.size());
    for (const AurFinding &f : findings)
        list << f.toVariantMap();
    return list;
}

QVariantMap AurScanResult::toVariantMap() const {
    return {{"risk", risk},
            {"findings", findingsVariant()},
            {"highCount", highCount},
            {"warnCount", warnCount},
            {"infoCount", infoCount},
            {"hasInstallScript", hasInstallScript},
            {"hasBinary", hasBinary},
            {"incomplete", incomplete}};
}

namespace AurScanner {

QString stripShellComment(const QString &line) {
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (c == '\\' && !inSingle) {
            escaped = true;
            continue;
        }
        if (c == '\'' && !inDouble) {
            inSingle = !inSingle;
            continue;
        }
        if (c == '"' && !inSingle) {
            inDouble = !inDouble;
            continue;
        }
        if (c == '#' && !inSingle && !inDouble) {
            // In bash, # starts a comment only at start of line or after whitespace/operator.
            if (i == 0 || line[i - 1].isSpace() || line[i - 1] == ';' || line[i - 1] == '&' || line[i - 1] == '|')
                return line.left(i);
        }
    }
    return line;
}

AurScanResult scan(const ReviewData &review) {
    AurScanResult result;
    QSet<QString> seen;

    if (!review.error.isEmpty()) {
        result.incomplete = true;
        addFinding(result.findings, seen, "warn", "fetch-incomplete", "PKGBUILD", 0, {}, review.error);
    }

    QString pkgbuildText;
    QString srcinfoText;
    bool hasPkgbuild = false;
    for (const ReviewFile &file : review.files) {
        if (file.path == QLatin1String("PKGBUILD")) {
            hasPkgbuild = true;
            pkgbuildText = file.text;
        } else if (file.path == QLatin1String(".SRCINFO")) {
            srcinfoText = file.text;
        }
    }

    if (!hasPkgbuild && review.error.isEmpty()) {
        result.incomplete = true;
        addFinding(result.findings, seen, "warn", "fetch-incomplete", "PKGBUILD", 0, {}, "missing");
    }

    const bool vcs = isVcsPackage(review.pkgbase, pkgbuildText);

    for (const ReviewFile &file : review.files) {
        if (file.loadFailed) {
            result.incomplete = true;
            addFinding(result.findings, seen, "warn", "fetch-incomplete", file.path, 0, {}, file.text);
            continue;
        }
        if (file.binary) {
            result.hasBinary = true;
            addFinding(result.findings, seen, "high", "binary-in-repo", file.path, 0, {},
                       QString::number(file.byteSize));
            continue;
        }
        const bool pkgbuild = file.path == QLatin1String("PKGBUILD");
        const bool install = isInstallScript(file.path);
        if (install) {
            result.hasInstallScript = true;
            addFinding(result.findings, seen, "warn", "install-script", file.path, 0);
        }
        if (isMetadataFile(file.path))
            continue;
        scanScriptContent(file, pkgbuild, install, vcs, result.findings, seen);
    }

    // Cross-file checks for PKGBUILD and .SRCINFO.
    if (hasPkgbuild) {
        if (hasRemoteSource(pkgbuildText) && !hasChecksumArray(pkgbuildText))
            addFinding(result.findings, seen, "warn", "missing-checksum", "PKGBUILD", 0);

        if (!srcinfoText.isEmpty()) {
            const QSet<QString> pkgHosts = extractHostsFromArray(pkgbuildText, "source");
            const QSet<QString> srcHosts = extractSrcinfoHosts(srcinfoText);
            for (const QString &host : pkgHosts) {
                if (!srcHosts.contains(host)) {
                    addFinding(result.findings, seen, "high", "srcinfo-mismatch", "PKGBUILD", 0, host, host);
                    break;
                }
            }
            const QString pkgInstall = extractPkgbuildInstallField(pkgbuildText);
            const QString srcInstall = extractSrcinfoInstallField(srcinfoText);
            if (!pkgInstall.isEmpty() && pkgInstall != srcInstall)
                addFinding(result.findings, seen, "high", "srcinfo-mismatch", "PKGBUILD", 0,
                           "install=" + pkgInstall, pkgInstall);
        }
    }

    std::stable_sort(result.findings.begin(), result.findings.end(), [](const AurFinding &a, const AurFinding &b) {
        return severityRank(a.severity) < severityRank(b.severity);
    });

    for (const AurFinding &f : result.findings) {
        if (f.severity == QLatin1String("high"))
            ++result.highCount;
        else if (f.severity == QLatin1String("warn"))
            ++result.warnCount;
        else
            ++result.infoCount;
    }

    if (result.highCount > 0)
        result.risk = "high";
    else if (result.warnCount > 0 || result.incomplete)
        result.risk = "warn";
    else
        result.risk = "clean";

    return result;
}

} // namespace AurScanner
