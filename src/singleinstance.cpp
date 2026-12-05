// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "singleinstance.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <QTimer>
#include <QDebug>

static constexpr qint64 kMaxMessage = 1024 * 1024;   // a list of links, nothing more

SingleInstance::SingleInstance(QObject *parent) : QObject(parent) {}

QString SingleInstance::socketPath() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + QLatin1String("/rivage.sock");
}

// Sends the items to the running instance and waits for its acknowledgement
bool SingleInstance::forward(const QStringList &items)
{
    QLocalSocket socket;
    socket.connectToServer(socketPath());
    if (!socket.waitForConnected(500))
        return false;   // nobody is listening (or leftover of a crashed instance)

    const QByteArray message = QJsonDocument(QJsonObject{{"items", QJsonArray::fromStringList(items)}})
                                   .toJson(QJsonDocument::Compact) + '\n';
    socket.write(message);
    if (!socket.waitForBytesWritten(1000))
        return false;
    // No acknowledgement: the other instance is stuck. Better to take over than to lose the link.
    return socket.waitForReadyRead(2000) && socket.readLine().startsWith("ok");
}

bool SingleInstance::claim(const QStringList &items)
{
    const QString path = socketPath();

    // Two simultaneous launches (double-click, several links) must not overwrite each other's socket:
    // claiming the place is serialised. If the lock cannot be taken, try anyway.
    QLockFile lock(path + QLatin1String(".lock"));
    lock.setStaleLockTime(10000);
    lock.tryLock(5000);

    if (forward(items))
        return false;

    QLocalServer::removeServer(path);   // orphan socket from an instance that did not exit cleanly
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(path)) {
        // No single instance, but the app must still start
        qWarning() << "Rivage : instance unique indisponible :" << m_server->errorString();
        delete m_server;
        m_server = nullptr;
        return true;
    }
    connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::onNewConnection);
    return true;
}

void SingleInstance::onNewConnection()
{
    while (QLocalSocket *socket = m_server->nextPendingConnection()) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        // A client that never sends a complete line must not linger
        QTimer::singleShot(5000, socket, [socket] { socket->abort(); socket->deleteLater(); });

        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            if (socket->bytesAvailable() > kMaxMessage) {
                socket->abort();
                return;
            }
            if (!socket->canReadLine())
                return;
            const QJsonObject message = QJsonDocument::fromJson(socket->readLine()).object();
            socket->write("ok\n");
            socket->flush();
            socket->disconnectFromServer();

            QStringList items;
            for (const QJsonValue &v : message.value("items").toArray())
                items << v.toString();
            emit received(items);
        });
    }
}
