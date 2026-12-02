#include "fakes.h"

FakeHttpServer::FakeHttpServer()
{
    QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
        auto *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        const auto receive = [this, socket] {
            if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
                return;
            socket->readAll();
            socket->disconnect(&server);
            ++requests;
            if (responses.isEmpty()) {
                socket->disconnectFromHost();
                return;
            }

            const auto response = responses.dequeue();
            if (response.delayMs > 0)
                pending.append({socket, response, elapsedMs + response.delayMs});
            else
                send(socket, response);
        };
        QObject::connect(socket, &QTcpSocket::readyRead, &server, receive);
        receive();
    });
}

void FakeHttpServer::advance(qint64 milliseconds)
{
    elapsedMs += milliseconds;
    for (auto response = pending.begin(); response != pending.end();) {
        if (response->dueMs > elapsedMs) {
            ++response;
            continue;
        }
        if (response->connection)
            send(response->connection, response->response);
        response = pending.erase(response);
    }
}

void FakeHttpServer::send(QTcpSocket *socket, const Response &response)
{
    QByteArray header = "HTTP/1.1 " + QByteArray::number(response.status) + " \r\n";
    header += "Connection: close\r\nContent-Length: " + QByteArray::number(response.body.size()) + "\r\n";
    for (const auto &[name, value] : response.headers)
        header += name + ": " + value + "\r\n";
    socket->write(header + "\r\n" + response.body.mid(0, response.bytesToSend));
    socket->disconnectFromHost();
}
