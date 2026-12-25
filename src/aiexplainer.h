#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

#include "aur.h"
#include "aurscanner.h"

// Opt-in, strictly tool-less explanation of AUR build files and static-scan
// findings. Never invokes permission-bypassing coding agents (`omarchy-agent`,
// `agy`, `codex`, etc.): only harnesses with verified zero-tool, read-only
// non-interactive flags (`claude`, `pi`).
class AiExplainer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString backendName READ backendName CONSTANT)
    Q_PROPERTY(QString defaultAgent READ defaultAgent CONSTANT)
    Q_PROPERTY(bool unsupportedDefault READ unsupportedDefault CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString text READ text NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    struct CommandSpec {
        QString backend; // "claude", "pi", or empty if none available
        QString program;
        QStringList args;
        QByteArray stdinData;
    };

    explicit AiExplainer(QObject *parent = nullptr);
    ~AiExplainer() override;

    bool available() const { return !m_backend.isEmpty(); }
    QString backendName() const { return m_backend; }
    QString defaultAgent() const { return m_defaultAgent; }
    bool unsupportedDefault() const { return !m_defaultAgent.isEmpty() && m_defaultAgent != m_backend; }
    bool busy() const { return m_busy; }
    QString text() const { return m_text; }
    QString error() const { return m_error; }

    void refreshAvailability(const QString &preferredAgentOverride = {});
    void explain(const ReviewData &review, const AurScanResult &scan);
    void cancel();
    void clear();

    // Pure helpers exported for unit testing.
    static QString systemPrompt();
    static QString buildUserPrompt(const ReviewData &review, const AurScanResult &scan);
    static QString chooseSafeBackend(const QString &preferredAgent, const QStringList &installedSafeBackends);
    static CommandSpec buildCommand(const QString &backend, const QString &programPath, const QString &sysPrompt,
                                    const QString &userPrompt);

signals:
    void stateChanged();

private:
    QString m_backend;
    QString m_program;
    QString m_defaultAgent;
    bool m_busy = false;
    QString m_text;
    QString m_error;
    QPointer<QProcess> m_process;
    QTimer m_timeout;
    std::unique_ptr<QTemporaryDir> m_sandboxDir;
};
