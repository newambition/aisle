#include <QCoreApplication>
#include <QProcess>
#include <cstdio>

int runBuildTests(const QStringList &arguments);
int runCoreTests(const QStringList &arguments);
int runCoreChild(const QStringList &arguments);

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setAttribute(Qt::AA_Use96Dpi);

    const struct {
        const char *name;
        int (*run)(const QStringList &);
    } suites[] = {{"build", runBuildTests}, {"core", runCoreTests}};

    auto arguments = app.arguments();
    if (arguments.value(1) == "--child-write" || arguments.value(1) == "--child-lock")
        return runCoreChild(arguments);

    if (arguments.value(1) == "--suite") {
        const QString name = arguments.value(2);
        for (const auto &suite : suites) {
            if (name == QLatin1String(suite.name)) {
                arguments.removeAt(2);
                arguments.removeAt(1);
                return suite.run(arguments);
            }
        }
        std::fprintf(stderr, "Unknown test suite: %s\n", qPrintable(name));
        return 1;
    }

    // Qt Test expects one qExec call per process for command-line logging and test selection.
    arguments.removeFirst();
    int result = 0;
    for (const auto &suite : suites) {
        QProcess child;
        child.setProcessChannelMode(QProcess::ForwardedChannels);
        child.start(app.applicationFilePath(), QStringList{"--suite", suite.name} + arguments);
        if (!child.waitForStarted() || !child.waitForFinished(-1)
            || child.exitStatus() != QProcess::NormalExit) {
            std::fprintf(stderr, "Test suite %s failed to run: %s\n", suite.name,
                         qPrintable(child.errorString()));
            result = 1;
        } else if (child.exitCode() != 0) {
            result = 1;
        }
    }
    return result;
}
