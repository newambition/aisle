#include "flathub.h"

#include <QRegularExpression>
#include <QSysInfo>
#include <QXmlStreamReader>

namespace Flathub {

namespace {

// <description> markup into the small HTML subset QML's rich text shows.
QString readDescription(QXmlStreamReader &reader) {
    QString html;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement() && reader.name() == QLatin1String("description"))
            break;
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (reader.attributes().hasAttribute("xml:lang")) {
                reader.skipCurrentElement();
                continue;
            }
            if (name == "p" || name == "ul" || name == "ol" || name == "li" || name == "em" || name == "code")
                html += "<" + name + ">";
        } else if (reader.isEndElement()) {
            const QString name = reader.name().toString();
            if (name == "p" || name == "ul" || name == "ol" || name == "li" || name == "em" || name == "code")
                html += "</" + name + ">";
        } else if (reader.isCharacters()) {
            html += reader.text().toString().toHtmlEscaped();
        }
    }
    return html.simplified();
}

bool untranslated(const QXmlStreamReader &reader) {
    return !reader.attributes().hasAttribute("xml:lang");
}

} // namespace

QVector<AppData> parseAppStream(const QByteArray &xml, const QString &iconBase) {
    QVector<AppData> apps;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement() || reader.name() != QLatin1String("component"))
            continue;
        const QStringView type = reader.attributes().value(QLatin1String("type"));
        if (type != QLatin1String("desktop-application") && type != QLatin1String("desktop")) {
            reader.skipCurrentElement();
            continue;
        }
        AppData app;
        QString stockIcon;
        int depth = 1;
        while (!reader.atEnd() && depth > 0) {
            reader.readNext();
            if (reader.isEndElement()) {
                --depth;
                continue;
            }
            if (!reader.isStartElement())
                continue;
            ++depth;
            const QStringView name = reader.name();
            if (name == QLatin1String("id") && depth == 2) {
                app.id = reader.readElementText().trimmed();
                --depth;
            } else if (name == QLatin1String("name") && depth == 2) {
                if (untranslated(reader))
                    app.name = reader.readElementText().trimmed();
                else
                    reader.skipCurrentElement();
                --depth;
            } else if (name == QLatin1String("summary") && depth == 2) {
                if (untranslated(reader))
                    app.summary = reader.readElementText().trimmed();
                else
                    reader.skipCurrentElement();
                --depth;
            } else if (name == QLatin1String("description") && depth == 2) {
                if (untranslated(reader))
                    app.description = readDescription(reader);
                else
                    reader.skipCurrentElement();
                --depth;
            } else if (name == QLatin1String("project_license")) {
                app.license = reader.readElementText().trimmed();
                --depth;
            } else if (name == QLatin1String("url") && reader.attributes().value(QLatin1String("type")) == QLatin1String("homepage")) {
                app.homepage = reader.readElementText().trimmed();
                --depth;
            } else if (name == QLatin1String("category")) {
                app.categories << reader.readElementText().trimmed();
                --depth;
            } else if (name == QLatin1String("keyword")) {
                if (untranslated(reader))
                    app.keywords << reader.readElementText().trimmed();
                else
                    reader.skipCurrentElement();
                --depth;
            } else if (name == QLatin1String("pkgname")) {
                app.packages << reader.readElementText().trimmed();
                --depth;
            } else if (name == QLatin1String("developer_name")) {
                if (untranslated(reader))
                    app.developer = reader.readElementText().trimmed();
                else
                    reader.skipCurrentElement();
                --depth;
            } else if (name == QLatin1String("name") && depth == 3 && app.developer.isEmpty()) {
                // <developer><name>…</name></developer>
                if (untranslated(reader))
                    app.developer = reader.readElementText().trimmed();
                else
                    reader.skipCurrentElement();
                --depth;
            } else if (name == QLatin1String("icon") && reader.attributes().value(QLatin1String("type")) == QLatin1String("stock")) {
                stockIcon = reader.readElementText().trimmed();
                --depth;
            } else if (name == QLatin1String("screenshot")) {
                QString source, thumbnail;
                int thumbWidth = 0;
                while (!reader.atEnd()) {
                    reader.readNext();
                    if (reader.isEndElement() && reader.name() == QLatin1String("screenshot"))
                        break;
                    if (!reader.isStartElement() || reader.name() != QLatin1String("image"))
                        continue;
                    const bool isSource = reader.attributes().value(QLatin1String("type")) != QLatin1String("thumbnail");
                    const int w = reader.attributes().value(QLatin1String("width")).toInt();
                    const QString url = reader.readElementText().trimmed();
                    if (!url.startsWith("https://") && !url.startsWith("http://"))
                        continue;
                    if (isSource)
                        source = url;
                    else if (thumbnail.isEmpty() || std::abs(w - 624) < std::abs(thumbWidth - 624)) {
                        thumbnail = url;
                        thumbWidth = w;
                    }
                }
                --depth;
                if (source.isEmpty())
                    source = thumbnail;
                if (!source.isEmpty() && app.screenshots.size() < 6) {
                    app.screenshots << source;
                    app.thumbnails << (thumbnail.isEmpty() ? source : thumbnail);
                }
            } else if (name == QLatin1String("releases") || name == QLatin1String("provides") ||
                       name == QLatin1String("content_rating") || name == QLatin1String("custom")) {
                reader.skipCurrentElement();
                --depth;
            }
        }
        if (app.id.isEmpty() || app.name.isEmpty())
            continue;
        QString id = app.id;
        if (id.endsWith(".desktop"))
            id.chop(8);
        app.icon = !iconBase.isEmpty() ? iconBase + id + ".png"
                 : !stockIcon.isEmpty() ? "image://icon/" + stockIcon : QString();
        apps << app;
    }
    return apps;
}

QString architecture() {
    const QString cpu = QSysInfo::currentCpuArchitecture();
    return cpu == "arm64" ? "aarch64" : "x86_64";
}

QString catalogueUrl() {
    return QString("https://dl.flathub.org/repo/appstream/%1/appstream.xml.gz").arg(architecture());
}

QString iconBase() {
    return QString("https://dl.flathub.org/repo/appstream/%1/icons/128x128/").arg(architecture());
}

QString normalizeUrl(const QString &url) {
    QString u = url.trimmed().toLower();
    static const QRegularExpression scheme("^[a-z]+://");
    u.remove(scheme);
    if (u.startsWith("www."))
        u.remove(0, 4);
    while (u.endsWith('/'))
        u.chop(1);
    if (u.endsWith(".git"))
        u.chop(4);
    while (u.endsWith('/'))
        u.chop(1);
    return u;
}

QString stripSuffix(const QString &name) {
    static const QRegularExpression suffix("-(bin|git|appimage|nightly|beta|dev|stable|electron|wayland|latest|preview|canary|esr|lts)$");
    QString n = name.toLower();
    QString previous;
    while (previous != n) {
        previous = n;
        n.remove(suffix);
    }
    return n;
}

QString squash(const QString &text) {
    static const QRegularExpression other("[^a-z0-9]");
    return text.toLower().remove(other);
}

bool isDevelopmentBuild(const QString &name) {
    static const QRegularExpression dev("-(git|nightly|beta|dev|canary|preview|svn|hg|bzr)$");
    return dev.match(name.toLower()).hasMatch();
}

Matcher::Matcher(const QVector<AppData> &apps) : m_apps(apps) {
    for (int i = 0; i < apps.size(); ++i) {
        if (!apps[i].homepage.isEmpty())
            m_byUrl[normalizeUrl(apps[i].homepage)] << i;
        m_byIdTail[squash(apps[i].id.section('.', -1))] << i;
    }
}

bool Matcher::namesAgree(const QString &stripped, int app) const {
    const QString a = squash(stripped);
    if (a.size() < 3)
        return false;
    // Exact, once the AUR suffix is gone: "firefox-esr" is Firefox, but
    // "firefox-nightly-i18n-af" (a language pack) is not.
    for (const QString &b : {squash(m_apps[app].id.section('.', -1)), squash(m_apps[app].name)})
        if (a == b)
            return true;
    return false;
}

int Matcher::match(const Package &package) const {
    const QString stripped = stripSuffix(package.name);
    if (!package.url.isEmpty()) {
        const auto it = m_byUrl.constFind(normalizeUrl(package.url));
        if (it != m_byUrl.constEnd() && it->size() == 1 && namesAgree(stripped, it->first()))
            return it->first();
    }
    const auto tail = m_byIdTail.constFind(squash(stripped));
    if (squash(stripped).size() >= 3 && tail != m_byIdTail.constEnd() && tail->size() == 1)
        return tail->first();
    return -1;
}

} // namespace Flathub
