#include "transmissionclient.h"
#include "torrentmodel.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#ifdef HAVE_QTDBUS
#include <QDBusConnection>
#include <QDBusMessage>
#endif
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSettings>
#include <QUrl>

TransmissionClient::TransmissionClient(QObject *parent)
    : QObject(parent)
    , m_model(new TorrentModel(this))
{
    QSettings s;
    m_host = s.value("rpc/host", m_host).toString();
    m_port = s.value("rpc/port", m_port).toInt();
    m_user = s.value("rpc/username").toString();
    // Prototype : mot de passe dans le fichier de config. À déplacer vers KWallet.
    m_pass = s.value("rpc/password").toString();

    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, &TransmissionClient::refresh);
    m_timer.start();
    QTimer::singleShot(0, this, &TransmissionClient::refresh);
}

void TransmissionClient::setHost(const QString &h) { if (h != m_host) { m_host = h; m_sessionId.clear(); emit configChanged(); } }
void TransmissionClient::setPort(int p) { if (p != m_port) { m_port = p; m_sessionId.clear(); emit configChanged(); } }
void TransmissionClient::setUsername(const QString &u) { if (u != m_user) { m_user = u; emit configChanged(); } }
void TransmissionClient::setPassword(const QString &p) { if (p != m_pass) { m_pass = p; emit configChanged(); } }

void TransmissionClient::saveSettings()
{
    QSettings s;
    s.setValue("rpc/host", m_host);
    s.setValue("rpc/port", m_port);
    s.setValue("rpc/username", m_user);
    s.setValue("rpc/password", m_pass);
    m_model->clear();
    refresh();
}

QUrl TransmissionClient::rpcUrl() const
{
    QUrl url;
    url.setScheme("http");
    url.setHost(m_host);
    url.setPort(m_port);
    url.setPath("/transmission/rpc");
    return url;
}

void TransmissionClient::call(const QString &method, const QJsonObject &args, Callback cb, int retries)
{
    QNetworkRequest req(rpcUrl());
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setTransferTimeout(8000);
    if (!m_sessionId.isEmpty())
        req.setRawHeader("X-Transmission-Session-Id", m_sessionId);
    if (!m_user.isEmpty()) {
        const QByteArray cred = (m_user + ':' + m_pass).toUtf8().toBase64();
        req.setRawHeader("Authorization", "Basic " + cred);
    }

    QJsonObject body{{"method", method}, {"arguments", args}};
    QNetworkReply *reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));

    connect(reply, &QNetworkReply::finished, this, [=]() {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (status == 409) { // jeton de session expiré ou absent : on le récupère et on réessaie
            m_sessionId = reply->rawHeader("X-Transmission-Session-Id");
            if (retries > 0)
                call(method, args, cb, retries - 1);
            return;
        }
        if (status == 401) {
            setConnected(false);
            setError(tr("Identifiants refusés par Transmission"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            setConnected(false);
            setError(tr("Impossible de joindre %1:%2 (%3)").arg(m_host).arg(m_port).arg(reply->errorString()));
            return;
        }

        const QJsonObject res = QJsonDocument::fromJson(reply->readAll()).object();
        setConnected(true);
        if (res.value("result").toString() != QLatin1String("success")) {
            emit notify(tr("Erreur : %1").arg(res.value("result").toString()));
            return;
        }
        setError(QString());
        if (cb)
            cb(res.value("arguments").toObject());
    });
}

void TransmissionClient::refresh()
{
    static const QJsonArray fields{
        "id", "name", "status", "percentDone", "rateDownload", "rateUpload",
        "eta", "totalSize", "sizeWhenDone", "leftUntilDone", "uploadedEver",
        "uploadRatio", "peersConnected", "error", "errorString", "addedDate",
        "isFinished", "metadataPercentComplete", "downloadDir"};

    call("torrent-get", {{"fields", fields}}, [this](const QJsonObject &a) {
        m_model->update(a.value("torrents").toArray());
    });

    call("session-stats", {}, [this](const QJsonObject &a) {
        m_down = a.value("downloadSpeed").toInteger();
        m_up = a.value("uploadSpeed").toInteger();
        emit statsChanged();
    });

    call("session-get", {{"fields", QJsonArray{"download-dir", "alt-speed-enabled", "alt-speed-down",
                                                "alt-speed-up", "download-queue-enabled", "download-queue-size"}}},
         [this](const QJsonObject &a) {
        const QString dir = a.value("download-dir").toString();
        const bool altOn = a.value("alt-speed-enabled").toBool();
        const int altDown = a.value("alt-speed-down").toInt(m_altDown);
        const int altUp = a.value("alt-speed-up").toInt(m_altUp);
        const bool qOn = a.value("download-queue-enabled").toBool(true);
        const int qSize = a.value("download-queue-size").toInt(m_queueSize);
        const bool changed = dir != m_downloadDir || altOn != m_altEnabled || altDown != m_altDown
                             || altUp != m_altUp || qOn != m_queueEnabled || qSize != m_queueSize;
        m_downloadDir = dir; m_altEnabled = altOn; m_altDown = altDown; m_altUp = altUp;
        m_queueEnabled = qOn; m_queueSize = qSize;
        if (changed) emit sessionChanged();
    });

    if (!m_downloadDir.isEmpty()) {
        call("free-space", {{"path", m_downloadDir}}, [this](const QJsonObject &a) {
            m_freeSpace = formatBytes(a.value("size-bytes").toInteger());
            emit statsChanged();
        });
    }
}

void TransmissionClient::saveSessionSettings(bool altEnabled, int altDownKBps, int altUpKBps,
                                             int maxParallel, const QString &downloadDir)
{
    QJsonObject args{
        {"alt-speed-enabled", altEnabled},
        {"alt-speed-down", qMax(1, altDownKBps)},
        {"alt-speed-up", qMax(1, altUpKBps)},
        {"download-queue-enabled", maxParallel > 0},
    };
    if (maxParallel > 0)
        args.insert("download-queue-size", maxParallel);
    if (!downloadDir.trimmed().isEmpty())
        args.insert("download-dir", downloadDir.trimmed());

    call("session-set", args, [this](const QJsonObject &) {
        emit notify(tr("Réglages enregistrés"));
        refresh();
    });
}

void TransmissionClient::setAltSpeed(bool on)
{
    call("session-set", {{"alt-speed-enabled", on}}, [this, on](const QJsonObject &) {
        emit notify(on ? tr("Mode lent activé") : tr("Mode lent désactivé"));
        refresh();
    });
}

void TransmissionClient::action(const QString &method, const QList<int> &ids)
{
    QJsonObject args;
    if (!ids.isEmpty()) {
        QJsonArray arr;
        for (int id : ids) arr.append(id);
        args.insert("ids", arr);
    }
    call(method, args, [this](const QJsonObject &) { refresh(); });
}

void TransmissionClient::start(int id) { action("torrent-start", {id}); }
void TransmissionClient::stop(int id) { action("torrent-stop", {id}); }
void TransmissionClient::startAll() { action("torrent-start", {}); }
void TransmissionClient::stopAll() { action("torrent-stop", {}); }

void TransmissionClient::remove(int id, bool deleteData)
{
    call("torrent-remove", {{"ids", QJsonArray{id}}, {"delete-local-data", deleteData}},
         [this, deleteData](const QJsonObject &) {
        emit notify(deleteData ? tr("Torrent et fichiers supprimés") : tr("Torrent retiré (fichiers conservés)"));
        refresh();
    });
}

void TransmissionClient::reannounce(int id)
{
    call("torrent-reannounce", {{"ids", QJsonArray{id}}}, [this](const QJsonObject &) {
        emit notify(tr("Nouveaux pairs demandés aux trackers"));
        refresh();
    });
}

void TransmissionClient::verify(int id)
{
    call("torrent-verify", {{"ids", QJsonArray{id}}}, [this](const QJsonObject &) {
        emit notify(tr("Vérification des données lancée"));
        refresh();
    });
}

void TransmissionClient::copyMagnet(int id)
{
    call("torrent-get", {{"ids", QJsonArray{id}}, {"fields", QJsonArray{"magnetLink"}}},
         [this](const QJsonObject &a) {
        const QJsonArray torrents = a.value("torrents").toArray();
        const QString link = torrents.isEmpty() ? QString()
                           : torrents.at(0).toObject().value("magnetLink").toString();
        if (link.isEmpty()) {
            emit notify(tr("Lien magnet indisponible"));
            return;
        }
        QGuiApplication::clipboard()->setText(link);
        emit notify(tr("Lien magnet copié"));
    });
}

void TransmissionClient::addMagnet(const QString &link)
{
    const QString l = link.trimmed();
    if (l.isEmpty()) return;
    call("torrent-add", {{"filename", l}}, [this](const QJsonObject &a) {
        if (a.contains("torrent-duplicate"))
            emit notify(tr("Ce torrent est déjà dans la liste"));
        else
            emit notify(tr("Torrent ajouté : %1").arg(a.value("torrent-added").toObject().value("name").toString()));
        refresh();
    });
}

void TransmissionClient::addTorrentFile(const QUrl &fileUrl)
{
    QFile f(fileUrl.toLocalFile());
    if (!f.open(QIODevice::ReadOnly)) {
        emit notify(tr("Impossible de lire %1").arg(fileUrl.fileName()));
        return;
    }
    // Le fichier est envoyé en base64 : marche aussi quand le démon est sur une autre machine.
    const QString meta = QString::fromLatin1(f.readAll().toBase64());
    call("torrent-add", {{"metainfo", meta}}, [this](const QJsonObject &a) {
        if (a.contains("torrent-duplicate"))
            emit notify(tr("Ce torrent est déjà dans la liste"));
        else
            emit notify(tr("Torrent ajouté : %1").arg(a.value("torrent-added").toObject().value("name").toString()));
        refresh();
    });
}

void TransmissionClient::openFolder(const QString &downloadDir, const QString &name)
{
    const QDir dir(downloadDir);
    if (downloadDir.isEmpty() || !dir.exists()) {
        // Cas typique : le démon tourne sur une autre machine ou dans un conteneur
        emit notify(tr("Dossier introuvable sur ce PC : %1").arg(downloadDir));
        return;
    }

    const QFileInfo item(dir.filePath(name));

    // Torrent multi-fichiers : c'est un dossier, on l'ouvre directement
    if (item.isDir()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(item.absoluteFilePath()));
        return;
    }

#ifdef HAVE_QTDBUS
    // Fichier unique : on ouvre le dossier parent en sélectionnant le fichier (Dolphin & co)
    if (item.exists()) {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            "org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
            "org.freedesktop.FileManager1", "ShowItems");
        msg << QStringList{QUrl::fromLocalFile(item.absoluteFilePath()).toString()} << QString();
        if (QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000).type() != QDBusMessage::ErrorMessage)
            return;
    }
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir.absolutePath()));
}

void TransmissionClient::setConnected(bool c)
{
    if (c != m_connected) { m_connected = c; emit connectedChanged(); }
}

void TransmissionClient::setError(const QString &e)
{
    if (e != m_lastError) { m_lastError = e; emit lastErrorChanged(); }
}

QString TransmissionClient::formatBytes(qint64 b)
{
    const char *units[] = {"o", "Ko", "Mo", "Go", "To"};
    double v = b;
    int i = 0;
    while (v >= 1024.0 && i < 4) { v /= 1024.0; ++i; }
    return QStringLiteral("%1 %2").arg(QLocale().toString(v, 'f', i == 0 ? 0 : 1), units[i]);
}

QString TransmissionClient::formatSpeed(qint64 bps)
{
    return bps <= 0 ? QStringLiteral("—") : formatBytes(bps) + QStringLiteral("/s");
}

QString TransmissionClient::formatEta(qint64 s)
{
    if (s < 0) return QString();
    if (s < 60) return QStringLiteral("%1 s").arg(s);
    if (s < 3600) return QStringLiteral("%1 min").arg(s / 60);
    if (s < 86400) return QStringLiteral("%1 h %2").arg(s / 3600).arg((s % 3600) / 60, 2, 10, QChar('0'));
    return QStringLiteral("%1 j").arg(s / 86400);
}
