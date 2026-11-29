// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <functional>

// Faux transmission-daemon : un serveur HTTP minimal dans le processus du test (même boucle d'événements que le
// client). Reproduit la poignée de main X-Transmission-Session-Id (409 tant que le jeton n'est pas le bon) et
// journalise les requêtes servies ; chaque test peut remplacer la réponse d'une méthode.
class FakeDaemon : public QObject
{
public:
    struct Request {
        QString method;
        QJsonObject args;
    };
    using Handler = std::function<QJsonObject(const QJsonObject &args)>;

    static constexpr const char *kSessionId = "TESTSESSION";

    explicit FakeDaemon(QObject *parent = nullptr) : QObject(parent)
    {
        connect(&m_server, &QTcpServer::newConnection, this, &FakeDaemon::accept);
        m_server.listen(QHostAddress::LocalHost, 0);
    }

    bool listening() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }

    // Contenu de la réponse « torrent-get » de la liste (sans ids)
    QJsonArray torrents;
    QJsonObject sessionGet{{"download-dir", "/nonexistent-rivage-test"}, {"start-added-torrents", true},
                           {"download-queue-enabled", true}, {"download-queue-size", 5}};
    int conflicts = 0;                     // réponses 409 données (jeton absent ou faux)
    QList<Request> served;                 // requêtes ayant passé la poignée de main, dans l'ordre
    QHash<QString, Handler> handlers;      // méthode -> réponse complète (« result » + « arguments »)

    static QJsonObject ok(const QJsonObject &arguments = {}) { return {{"result", "success"}, {"arguments", arguments}}; }
    static QJsonObject fail(const QString &reason) { return {{"result", reason}, {"arguments", QJsonObject()}}; }

    // Réponse par défaut, utilisable par un handler qui ne veut remplacer qu'un cas
    QJsonObject defaultReply(const QString &method, const QJsonObject &args) const
    {
        if (method == QLatin1String("torrent-get"))
            return ok(args.contains("ids") ? QJsonObject{{"torrents", QJsonArray()}} : QJsonObject{{"torrents", torrents}});
        if (method == QLatin1String("session-stats"))
            return ok({{"downloadSpeed", 0}, {"uploadSpeed", 0}});
        if (method == QLatin1String("session-get"))
            return ok(sessionGet);
        if (method == QLatin1String("free-space"))
            return ok({{"size-bytes", 5000000000LL}});
        return ok();
    }

    // ─── Aides pour les assertions ───
    int count(const QString &method) const
    {
        int n = 0;
        for (const Request &r : served) n += r.method == method;
        return n;
    }
    // Index de la première requête de cette méthode (à partir de `from`) satisfaisant `pred`, -1 sinon
    int find(const QString &method, const std::function<bool(const QJsonObject &)> &pred = {}, int from = 0) const
    {
        for (int i = from; i < served.size(); ++i)
            if (served.at(i).method == method && (!pred || pred(served.at(i).args))) return i;
        return -1;
    }
    // Requêtes d'un torrent précis (« ids » = [id]), par opposition à celles de la liste
    static std::function<bool(const QJsonObject &)> forId(int id)
    {
        return [id](const QJsonObject &a) { return a.value("ids").toArray() == QJsonArray{id}; };
    }

private:

    void accept()
    {
        while (QTcpSocket *s = m_server.nextPendingConnection()) {
            connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
        }
    }

    void read(QTcpSocket *s)
    {
        QByteArray &buf = m_buffers[s];
        buf += s->readAll();
        const int headerEnd = buf.indexOf("\r\n\r\n");
        if (headerEnd < 0) return;
        const QByteArray headers = buf.left(headerEnd);
        int length = 0;
        QByteArray sid;
        for (const QByteArray &line : headers.split('\n')) {
            const QByteArray l = line.trimmed();
            if (l.toLower().startsWith("content-length:")) length = l.mid(15).trimmed().toInt();
            if (l.toLower().startsWith("x-transmission-session-id:")) sid = l.mid(26).trimmed();
        }
        if (buf.size() < headerEnd + 4 + length) return;
        const QByteArray body = buf.mid(headerEnd + 4, length);
        m_buffers.remove(s);

        if (sid != kSessionId) {
            ++conflicts;
            respond(s, 409, "Conflict", {}, QByteArray("X-Transmission-Session-Id: ") + kSessionId + "\r\n");
            return;
        }
        const QJsonObject req = QJsonDocument::fromJson(body).object();
        const QString method = req.value("method").toString();
        const QJsonObject args = req.value("arguments").toObject();
        served.append({method, args});
        const QJsonObject reply = handlers.contains(method) ? handlers.value(method)(args) : defaultReply(method, args);
        respond(s, 200, "OK", QJsonDocument(reply).toJson(QJsonDocument::Compact));
    }

    void respond(QTcpSocket *s, int status, const char *text, const QByteArray &body, const QByteArray &extraHeaders = {})
    {
        QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + ' ' + text + "\r\n";
        out += "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n";
        out += extraHeaders + "Connection: close\r\n\r\n" + body;
        s->write(out);
        s->disconnectFromHost();
    }

    QTcpServer m_server;
    QHash<QTcpSocket *, QByteArray> m_buffers;
};
