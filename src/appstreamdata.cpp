#include "appstreamdata.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>
#include <cstdlib>

#include <component.h>
#include <developer.h>
#include <icon.h>
#include <image.h>
#include <metadata.h>
#include <pool.h>
#include <screenshot.h>

namespace {

// Cached icons live beside the catalogue XML, under the component's origin.
QString cachedIcon(const AppStream::Component &component, const QStringList &iconRoots) {
    const auto icons = component.icons();
    QString stock;
    for (const int size : {128, 64, 48}) {
        for (const AppStream::Icon &icon : icons) {
            if (icon.kind() == AppStream::Icon::KindLocal && icon.width() == uint(size) && !icon.url().isEmpty())
                return icon.url().toString();
            if (icon.kind() != AppStream::Icon::KindCached || icon.width() != uint(size))
                continue;
            for (const QString &root : iconRoots) {
                const QString path = QString("%1/%2/%3x%3/%4").arg(root, component.origin()).arg(size).arg(icon.name());
                if (QFileInfo::exists(path))
                    return QUrl::fromLocalFile(path).toString();
            }
        }
    }
    for (const AppStream::Icon &icon : icons)
        if (icon.kind() == AppStream::Icon::KindStock)
            stock = icon.name();
    // AppStream drops cached icons it can't find under its standard prefix;
    // Arch's generator names them <package>_<icon>, so look for them directly.
    if (!stock.isEmpty()) {
        for (const int size : {128, 64, 48})
            for (const QString &package : component.packageNames())
                for (const QString &root : iconRoots)
                    for (const char *extension : {".png", ".jxl"}) {
                        const QString path = QString("%1/%2/%3x%3/%4_%5%6")
                                                 .arg(root, component.origin()).arg(size)
                                                 .arg(package, stock, QLatin1String(extension));
                        if (QFileInfo::exists(path))
                            return QUrl::fromLocalFile(path).toString();
                    }
    }
    // A stock icon comes from the desktop's icon theme.
    return stock.isEmpty() ? QString() : "image://icon/" + stock;
}

} // namespace

QVector<AppData> loadAppStream(const QString &locale, const QString &extraDirectory, QString *error) {
    AppStream::Pool pool;
    pool.setFlags(AppStream::Pool::FlagLoadOsCatalog);
    QStringList iconRoots{"/usr/share/swcatalog/icons", "/var/lib/swcatalog/icons", "/var/cache/swcatalog/icons"};
    if (!extraDirectory.isEmpty()) {
        pool.setLoadStdDataLocations(false);
        pool.resetExtraDataLocations();
        pool.addExtraDataLocation(extraDirectory, AppStream::Metadata::FormatStyleCatalog);
        // Keep the cache away from the system's when reading a private copy.
        const QString cache = QDir::tempPath() + "/aisle-appstream-cache-" + qEnvironmentVariable("USER");
        QDir().mkpath(cache);
        pool.overrideCacheLocations(cache, cache);
        iconRoots = {extraDirectory + "/icons", QFileInfo(extraDirectory).absolutePath() + "/icons"};
    }
    if (!locale.isEmpty())
        pool.setLocale(QString(locale).replace('-', '_'));
    if (!pool.load()) {
        if (error)
            *error = pool.lastError();
        return {};
    }

    QVector<AppData> apps;
    const auto components = pool.componentsByKind(AppStream::Component::KindDesktopApp);
    apps.reserve(components.size());
    for (const AppStream::Component &component : components.toList()) {
        if (component.packageNames().isEmpty())
            continue;
        AppData app;
        app.id = component.id();
        app.name = component.name();
        app.summary = component.summary();
        app.description = component.description();
        app.developer = component.developer().name();
        app.icon = cachedIcon(component, iconRoots);
        app.homepage = component.url(AppStream::Component::UrlKindHomepage).toString();
        app.license = component.projectLicense();
        app.categories = component.categories();
        app.packages = component.packageNames();
        app.keywords = component.keywords();
        for (const AppStream::Screenshot &shot : component.screenshotsAll()) {
            QString source, thumbnail;
            int thumbWidth = 0;
            for (const AppStream::Image &image : shot.images()) {
                if (image.kind() == AppStream::Image::KindSource) {
                    source = image.url().toString();
                } else {
                    // The thumbnail closest to 624 px wide suits the details pane.
                    const int w = int(image.width());
                    if (thumbnail.isEmpty() || std::abs(w - 624) < std::abs(thumbWidth - 624)) {
                        thumbnail = image.url().toString();
                        thumbWidth = w;
                    }
                }
            }
            if (source.isEmpty())
                source = thumbnail;
            // The catalogue has the odd unfilled template instead of a URL.
            if (!source.startsWith("https://") && !source.startsWith("http://"))
                continue;
            if (!thumbnail.startsWith("https://") && !thumbnail.startsWith("http://"))
                thumbnail = source;
            app.screenshots << source;
            app.thumbnails << (thumbnail.isEmpty() ? source : thumbnail);
            if (app.screenshots.size() >= 6)
                break;
        }
        apps << app;
    }
    return apps;
}
