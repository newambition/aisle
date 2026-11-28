// Aisle — an app store for Omarchy.

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QQmlApplicationEngine>
#include <QQmlNetworkAccessManagerFactory>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSaveFile>
#include <QTextStream>
#include <QUrl>

#include <cstdio>
#include <cstring>

#include "backend.h"
#include "cli.h"
#include "iconprovider.h"
#include "singleinstance.h"
#include "steprunner.h"
#include "system.h"
#include "theme.h"
#include "translator.h"

namespace {

constexpr const char *Version = "0.1.0";

// Icons and screenshots go through an HTTP cache in ~/.cache/aisle/http, so
// each Flathub icon is fetched once and then shown offline.
class CachingNetworkFactory : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager *create(QObject *parent) override {
        auto *manager = new QNetworkAccessManager(parent);
        auto *cache = new QNetworkDiskCache(manager);
        cache->setCacheDirectory(CachedFile::cacheDirectory() + "/http");
        cache->setMaximumCacheSize(300LL * 1024 * 1024);
        manager->setCache(cache);
        return manager;
    }
};

void usage() {
    std::printf("Aisle %s, an app store for Omarchy\n\n"
                "  aisle [open] [--tab browse|installed|updates] [--search <words>]\n"
                "  aisle search <words> [--aur] [--limit n] [--json]\n"
                "  aisle info <package> [--json]\n"
                "  aisle updates [--json]\n"
                "  aisle skill install [--dir <skills directory>]\n"
                "  aisle step --status <file> -- <command...>   (used by the shelf)\n",
                Version);
}

// Omarchy's helpers call each other by name, so the shelf's terminals need
// Omarchy's bin directory on PATH even when a launcher started Aisle without it.
void ensureOmarchyOnPath() {
    const QString omarchy = qEnvironmentVariableIsEmpty("OMARCHY_PATH") ? "/usr/share/omarchy"
                                                                       : qEnvironmentVariable("OMARCHY_PATH");
    const QString bin = omarchy + "/bin";
    const QStringList path = qEnvironmentVariable("PATH").split(':', Qt::SkipEmptyParts);
    if (QDir(bin).exists() && !path.contains(bin))
        qputenv("PATH", (QStringList(path) << bin).join(':').toLocal8Bit());
}

// Remembers how Aisle was first opened (from the companion plugin or not), on
// this machine only; nothing is sent anywhere.
void recordFirstLaunch(bool fromPlugin) {
    const QString path = System::stateDirectory() + "/state.json";
    if (QFile::exists(path))
        return;
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(QJsonObject{{"firstLaunch", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                                             {"firstLaunchFrom", fromPlugin ? "plugin" : "direct"}})
                       .toJson());
        file.commit();
    }
}

} // namespace

int main(int argc, char *argv[]) {
    // The step runner runs inside the shelf's terminal; it must not create
    // an application or touch the display.
    if (argc >= 2 && std::strcmp(argv[1], "step") == 0)
        return StepRunner::run(argc, argv);
    if (argc >= 2 && (std::strcmp(argv[1], "--version") == 0)) {
        std::printf("aisle %s\n", Version);
        return 0;
    }
    if (argc >= 2 && (std::strcmp(argv[1], "help") == 0 || std::strcmp(argv[1], "--help") == 0 ||
                      std::strcmp(argv[1], "-h") == 0)) {
        usage();
        return 0;
    }

    const bool cli = argc >= 2 && Cli::handles(QString::fromLocal8Bit(argv[1]));
    if (cli)
        qputenv("QT_QPA_PLATFORM", "offscreen");
    else if (argc >= 2 && std::strcmp(argv[1], "open") != 0 && argv[1][0] != '-') {
        std::fprintf(stderr, "aisle: unknown command %s\n\n", argv[1]);
        usage();
        return 1;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("aisle");
    app.setOrganizationName("aisle");
    app.setApplicationVersion(Version);

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    if (cli)
        return Cli::run(app.arguments().mid(1));

    QString tab, search;
    bool fromPlugin = false;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "--tab" && i + 1 < args.size())
            tab = args[++i];
        else if (args[i] == "--search" && i + 1 < args.size())
            search = args[++i];
        else if (args[i] == "--from-plugin")
            fromPlugin = true;
    }

    SingleInstance instance;
    if (instance.forward(QJsonDocument(QJsonObject{{"tab", tab}, {"search", search}}).toJson(QJsonDocument::Compact)))
        return 0;
    instance.listen();

    // Matches the window to aisle.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("aisle");
    app.setWindowIcon(QIcon::fromTheme("aisle"));
    QQuickStyle::setStyle("Material");
    ensureOmarchyOnPath();
    recordFirstLaunch(fromPlugin);

    Theme theme;
    Backend::Options options;
    options.program = QCoreApplication::applicationFilePath();
    options.appStreamDirectory = qEnvironmentVariable("AISLE_APPSTREAM_DIR");
    options.language = translator.language();
    Backend backend(options);
    QObject::connect(&translator, &Translator::changed, &backend, [&] { backend.setLanguage(translator.language()); });

    QQmlApplicationEngine engine;
    CachingNetworkFactory networkFactory;
    engine.setNetworkAccessManagerFactory(&networkFactory);
    engine.addImageProvider("icon", new IconProvider);
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("initialTab", tab);
    engine.rootContext()->setContextProperty("initialSearch", search);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // Another `aisle open` asked for this window.
    QObject::connect(&instance, &SingleInstance::received, &engine, [&](const QString &message) {
        const QJsonObject o = QJsonDocument::fromJson(message.toUtf8()).object();
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
            QMetaObject::invokeMethod(window, "handOff", Q_ARG(QVariant, o.value("tab").toString()),
                                      Q_ARG(QVariant, o.value("search").toString()));
            window->show();
            window->raise();
            window->requestActivate();
        }
    });

    backend.reload();
    return app.exec();
}
