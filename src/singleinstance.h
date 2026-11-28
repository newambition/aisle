#pragma once

#include <QLocalServer>
#include <QObject>

// One Aisle window per user: a second `aisle open` (from the launcher or the
// companion plugin) hands its arguments to the running window and exits.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);

    // True if another instance took the message, so this one should exit.
    bool forward(const QString &message);
    void listen();

signals:
    void received(const QString &message);

private:
    QString m_name;
    QLocalServer m_server;
};
