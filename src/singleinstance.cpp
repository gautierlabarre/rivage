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

static constexpr qint64 kMaxMessage = 1024 * 1024;   // une liste de liens, pas plus

SingleInstance::SingleInstance(QObject *parent) : QObject(parent) {}

QString SingleInstance::socketPath() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + QLatin1String("/rivage.sock");
}

// Envoie les éléments à l'instance qui tourne déjà et attend son accusé de réception
bool SingleInstance::forward(const QStringList &items)
{
    QLocalSocket socket;
    socket.connectToServer(socketPath());
    if (!socket.waitForConnected(500))
        return false;   // personne n'écoute (ou reste d'une instance plantée)

    const QByteArray message = QJsonDocument(QJsonObject{{"items", QJsonArray::fromStringList(items)}})
                                   .toJson(QJsonDocument::Compact) + '\n';
    socket.write(message);
    if (!socket.waitForBytesWritten(1000))
        return false;
    // Pas d'accusé : l'autre instance est bloquée. On préfère reprendre la main que perdre le lien.
    return socket.waitForReadyRead(2000) && socket.readLine().startsWith("ok");
}

bool SingleInstance::claim(const QStringList &items)
{
    const QString path = socketPath();

    // Deux lancements simultanés (double-clic, plusieurs liens) ne doivent pas s'écraser la socket :
    // la prise de la place est sérialisée. Si le verrou ne vient pas, on tente quand même.
    QLockFile lock(path + QLatin1String(".lock"));
    lock.setStaleLockTime(10000);
    lock.tryLock(5000);

    if (forward(items))
        return false;

    QLocalServer::removeServer(path);   // socket orpheline d'une instance qui s'est mal terminée
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(path)) {
        // Pas de single-instance, mais l'appli doit démarrer quand même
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
        // Un client qui n'enverrait jamais de ligne complète ne doit pas rester là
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
