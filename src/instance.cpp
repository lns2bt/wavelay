#include "instance.h"

#include <QDir>
#include <QLocalSocket>
#include <QStandardPaths>

Instance::Instance(const QString &socket, QObject *parent) : QObject(parent), m_socket(socket) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            auto answer = [this, client] {
                if (!client->canReadLine())
                    return;
                QString problem;
                const bool ok = m_handler(QString::fromUtf8(client->readLine()).trimmed(), &problem);
                client->write(ok ? "ok\n" : problem.toUtf8() + '\n');
                client->flush(); // At once: after "quit" there is no event loop to do it.
                client->disconnectFromServer();
            };
            connect(client, &QLocalSocket::readyRead, this, answer);
            answer();
        }
    });
}

QString Instance::defaultSocket() {
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wavelay.sock";
}

Instance::Answer Instance::send(const QString &line, QString *problem, const QString &socket) {
    QLocalSocket client;
    client.connectToServer(socket);
    if (!client.waitForConnected(500))
        return NotRunning;
    client.write(line.toUtf8() + '\n');
    client.flush();
    while (!client.canReadLine()) {
        if (!client.waitForReadyRead(2000)) {
            *problem = "the running wavelay doesn't answer";
            return Refused;
        }
    }
    const QString answer = QString::fromUtf8(client.readLine()).trimmed();
    if (answer == "ok")
        return Done;
    *problem = answer;
    return Refused;
}

bool Instance::listen(const std::function<bool(const QString &, QString *)> &handler) {
    m_handler = handler;
    // send() has just found nobody there, so a leftover socket is from a crash.
    QLocalServer::removeServer(m_socket);
    return m_server.listen(m_socket);
}
