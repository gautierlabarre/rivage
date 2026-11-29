// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "transmissionclient.h"
#include "torrentmodel.h"
#include "jsonmodel.h"
#include "ignorerules.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QHostInfo>
#ifdef HAVE_QTDBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#endif
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QDateTime>
#include <QSettings>
#include <QUrl>

TransmissionClient::TransmissionClient(QObject *parent)
    : QObject(parent)
    , m_format(new Formatter(this))
    , m_model(new TorrentModel(this))
    , m_fileModel(new JsonModel({"fileIndex", "path", "size", "done", "wanted", "priority"}, "fileIndex", this))
    , m_peerModel(new JsonModel({"peerId", "address", "client", "peerFlags", "progress", "rateDown", "rateUp"}, "peerId", this))
    , m_trackerModel(new JsonModel({"trackerId", "host", "ok", "result", "seeders", "leechers", "next",
                                    "announceState", "hasAnnounced", "backup"}, "trackerId", this))
{
    QSettings s;
    m_host = s.value("rpc/host", m_host).toString();
    m_port = s.value("rpc/port", m_port).toInt();
    m_https = s.value("rpc/https", m_https).toBool();
    m_user = s.value("rpc/username").toString();
    // Prototype : mot de passe dans le fichier de config. À déplacer vers KWallet.
    m_pass = s.value("rpc/password").toString();
    m_appliedHost = m_host;
    m_appliedPort = m_port;
    m_appliedHttps = m_https;

    m_ignoreEnabled = s.value("ignore/enabled", m_ignoreEnabled).toBool();
    m_ignorePatterns = s.value("ignore/patterns", m_ignorePatterns).toString();
    m_ignoreTimer.setInterval(1000);
    connect(&m_ignoreTimer, &QTimer::timeout, this, &TransmissionClient::pollIgnoreRules);

    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, &TransmissionClient::refresh);
    m_timer.start();
    QTimer::singleShot(0, this, &TransmissionClient::refresh);

    // Le panneau de détails se rafraîchit moins souvent que la liste : sa requête est bien plus lourde
    m_detailsTimer.setInterval(5000);
    connect(&m_detailsTimer, &QTimer::timeout, this, &TransmissionClient::fetchDetails);
}

QAbstractItemModel *TransmissionClient::fileModel() const { return m_fileModel; }
QAbstractItemModel *TransmissionClient::peerModel() const { return m_peerModel; }
QAbstractItemModel *TransmissionClient::trackerModel() const { return m_trackerModel; }

void TransmissionClient::setIgnoreEnabled(bool on)
{
    if (on == m_ignoreEnabled) return;
    m_ignoreEnabled = on;
    QSettings().setValue("ignore/enabled", on);
    emit ignoreChanged();
}

void TransmissionClient::setIgnorePatterns(const QString &p)
{
    if (p == m_ignorePatterns) return;
    m_ignorePatterns = p;
    QSettings().setValue("ignore/patterns", p);
    emit ignoreChanged();
}

void TransmissionClient::setHost(const QString &h) { if (h != m_host) { m_host = h; m_sessionId.clear(); emit configChanged(); } }
void TransmissionClient::setPort(int p) { if (p != m_port) { m_port = p; m_sessionId.clear(); emit configChanged(); } }
void TransmissionClient::setHttps(bool on) { if (on != m_https) { m_https = on; m_sessionId.clear(); emit configChanged(); } }
void TransmissionClient::setUsername(const QString &u) { if (u != m_user) { m_user = u; emit configChanged(); } }
void TransmissionClient::setPassword(const QString &p) { if (p != m_pass) { m_pass = p; emit configChanged(); } }

void TransmissionClient::saveSettings()
{
    QSettings s;
    s.setValue("rpc/host", m_host);
    s.setValue("rpc/port", m_port);
    s.setValue("rpc/https", m_https);
    s.setValue("rpc/username", m_user);
    s.setValue("rpc/password", m_pass);
    // La liste affichée appartient à un démon : on ne la vide que si on en vise un autre (pas pour un simple
    // changement d'identifiants ou un « Enregistrer » sans modification)
    if (m_host != m_appliedHost || m_port != m_appliedPort || m_https != m_appliedHttps) {
        m_appliedHost = m_host;
        m_appliedPort = m_port;
        m_appliedHttps = m_https;
        m_model->clear();
        closeDetails();
        discardUndo();
        m_sessionKnown = false;
    }
    refresh();
}

bool TransmissionClient::isLocalHost(const QString &host)
{
    QString h = host.trimmed().toLower();
    if (h.startsWith(QLatin1Char('[')) && h.endsWith(QLatin1Char(']')))   // [::1]
        h = h.mid(1, h.size() - 2);
    if (h.isEmpty() || h == QLatin1String("localhost") || h.endsWith(QLatin1String(".localhost")))
        return true;
    const QHostAddress address(h);
    if (!address.isNull())
        return address.isLoopback();
    return h == QHostInfo::localHostName().toLower();
}

QUrl TransmissionClient::rpcUrl() const
{
    QUrl url;
    url.setScheme(m_https ? QStringLiteral("https") : QStringLiteral("http"));
    url.setHost(m_host);
    url.setPort(m_port);
    url.setPath("/transmission/rpc");
    return url;
}

void TransmissionClient::call(const QString &method, const QJsonObject &args, Callback cb, ErrorCallback err, int retries)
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
                call(method, args, cb, err, retries - 1);
            else if (err)
                err(tr("session refusée par le démon"));
            return;
        }
        if (status == 401) {
            setConnected(false);
            setError(tr("Identifiants refusés par Transmission"));
            if (err) err(tr("identifiants refusés"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            setConnected(false);
            setError(tr("Impossible de joindre %1:%2 (%3)").arg(m_host).arg(m_port).arg(reply->errorString()));
            if (err) err(reply->errorString());
            return;
        }

        const QJsonObject res = QJsonDocument::fromJson(reply->readAll()).object();
        setConnected(true);
        const QString result = res.value("result").toString();
        if (result != QLatin1String("success")) {
            const QString reason = result.isEmpty() ? tr("réponse invalide") : result;
            if (err) err(reason);
            else emit notify(tr("Erreur : %1").arg(reason));
            return;
        }
        m_reportedErrors.remove(method);
        setError(QString());
        if (cb)
            cb(res.value("arguments").toObject());
    });
}

void TransmissionClient::retranslate()
{
    emit formatChanged();    // tailles, débits, durées
    emit detailsChanged();   // dates du panneau de détails (format de la langue)
    refresh();               // espace libre (déjà formaté) et messages d'erreur dans la nouvelle langue
}

void TransmissionClient::refresh()
{
    static const QJsonArray fields{
        "id", "name", "status", "percentDone", "rateDownload", "rateUpload", "eta", "sizeWhenDone",
        "uploadRatio", "peersConnected", "error", "errorString", "addedDate",
        "metadataPercentComplete", "recheckProgress", "downloadDir", "queuePosition"};

    call("torrent-get", {{"fields", fields}}, [this](const QJsonObject &a) {
        m_model->update(a.value("torrents").toArray());
    }, backgroundError("torrent-get"));

    call("session-stats", {}, [this](const QJsonObject &a) {
        m_down = a.value("downloadSpeed").toInteger();
        m_up = a.value("uploadSpeed").toInteger();
        emit statsChanged();
    }, backgroundError("session-stats"));

    call("session-get", {{"fields", QJsonArray{"download-dir", "alt-speed-enabled", "alt-speed-down",
                                                "alt-speed-up", "download-queue-enabled", "download-queue-size",
                                                "start-added-torrents"}}},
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
        m_startAdded = a.value("start-added-torrents").toBool(true);
        const bool firstContact = !m_sessionKnown;
        m_sessionKnown = true;
        if (firstContact) releaseStaleThrottles();
        if (changed) emit sessionChanged();
    }, backgroundError("session-get"));

    if (!m_downloadDir.isEmpty()) {
        // Dossier introuvable côté démon (disque démonté…) : on retire l'indication et on le dit une seule fois
        const ErrorCallback report = backgroundError("free-space", tr("Espace libre indisponible"));
        call("free-space", {{"path", m_downloadDir}}, [this](const QJsonObject &a) {
            m_freeSpace = formatBytes(a.value("size-bytes").toInteger());
            emit statsChanged();
        }, [this, report](const QString &reason) {
            if (!m_freeSpace.isEmpty()) {
                m_freeSpace.clear();
                emit statsChanged();
            }
            report(reason);
        });
    }
}

// Un seul toast par requête de fond en erreur : le suivant n'arrive qu'après un succès (voir call()).
// Pas de toast si c'est le réseau qui est en cause : le bandeau de connexion s'en charge déjà.
TransmissionClient::ErrorCallback TransmissionClient::backgroundError(const QString &method, const QString &label)
{
    return [this, method, label](const QString &reason) {
        if (!m_connected || m_reportedErrors.contains(method)) return;
        m_reportedErrors.insert(method);
        const QString what = label.isEmpty() ? tr("Erreur Transmission (%1)").arg(method) : label;
        emit notify(tr("%1 : %2").arg(what, reason));
    };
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

// Un .torrent fait quelques centaines de Ko (quelques Mo pour des milliers de fichiers) : au-delà, ce n'est pas un .torrent
static constexpr qint64 kMaxTorrentFileSize = 16 * 1024 * 1024;

// Lit un .torrent en vérifiant que c'en est bien un : fichier ordinaire, taille raisonnable, dictionnaire bencodé
// avec une clé « info ». Le fichier est envoyé tel quel au démon, donc rien d'autre ne doit partir d'ici.
QByteArray TransmissionClient::readTorrentFile(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (path.isEmpty() || !info.isFile()) {   // inexistant, dossier, périphérique, tube…
        *error = tr("Impossible de lire %1").arg(info.fileName());
        return {};
    }
    if (info.size() > kMaxTorrentFileSize) {
        *error = tr("%1 n'est pas un .torrent (fichier trop volumineux)").arg(info.fileName());
        return {};
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = tr("Impossible de lire %1").arg(info.fileName());
        return {};
    }
    const QByteArray data = f.read(kMaxTorrentFileSize + 1);
    if (data.size() > kMaxTorrentFileSize || !data.startsWith('d') || !data.contains("4:info")) {
        *error = tr("%1 n'est pas un fichier .torrent valide").arg(info.fileName());
        return {};
    }
    return data;
}

void TransmissionClient::snapshotForUndo(int id, std::function<void(TrashUndo)> cb)
{
    // Le .torrent d'origine s'il est lisible d'ici (démon local), sinon le lien magnet
    call("torrent-get", {{"ids", QJsonArray{id}},
                         {"fields", QJsonArray{"magnetLink", "torrentFile", "downloadDir", "status"}}},
         [this, cb](const QJsonObject &a) {
        const QJsonArray torrents = a.value("torrents").toArray();
        if (torrents.isEmpty()) return;
        const QJsonObject t = torrents.at(0).toObject();

        TrashUndo undo;
        undo.downloadDir = t.value("downloadDir").toString();
        undo.magnet = t.value("magnetLink").toString();
        undo.paused = t.value("status").toInt() == TorrentModel::Stopped;
        QString ignored;
        const QByteArray torrentFile = readTorrentFile(t.value("torrentFile").toString(), &ignored);
        if (!torrentFile.isEmpty())
            undo.metainfo = QString::fromLatin1(torrentFile.toBase64());
        cb(undo);
    });
}

// Mémorise le retrait et propose « Annuler », sauf si on n'a de quoi ni lire le .torrent ni utiliser le magnet
void TransmissionClient::offerUndo(TrashUndo undo, const QString &message)
{
    if (undo.metainfo.isEmpty() && undo.magnet.isEmpty()) {
        emit notify(message);
        return;
    }
    undo.valid = true;
    m_undo = undo;
    emit undoAvailableChanged();
    emit undoOffered(message);
}

void TransmissionClient::remove(int id)
{
    // Fichiers conservés : l'annulation consiste à ré-ajouter le torrent, ils sont encore là
    snapshotForUndo(id, [this, id](TrashUndo undo) {
        call("torrent-remove", {{"ids", QJsonArray{id}}, {"delete-local-data", false}},
             [this, undo](const QJsonObject &) {
            offerUndo(undo, tr("Torrent retiré (fichiers conservés)"));
            refresh();
        });
    });
}

void TransmissionClient::removeAndTrash(int id, const QString &downloadDir, const QString &name)
{
    // Aucune confirmation côté UI : on ne fait rien tant qu'on n'est pas sûr de la cible.
    if (!daemonIsLocal()) {
        emit notify(tr("Corbeille réservée à un démon local : rien n'a été retiré ni supprimé"));
        return;
    }
    const QDir dir(downloadDir);
    const QString cleanName = QDir::cleanPath(name);
    if (downloadDir.isEmpty() || !dir.exists() || cleanName.isEmpty() || cleanName == QLatin1String(".")
        || cleanName.startsWith(QLatin1String("..")) || QDir::isAbsolutePath(cleanName)) {
        // Cas typique : le démon tourne sur une autre machine ou dans un conteneur
        emit notify(tr("Dossier introuvable sur ce PC, rien n'a été supprimé : %1").arg(downloadDir));
        return;
    }

    // Un fichier incomplet est stocké avec le suffixe « .part » par Transmission
    QString target = dir.filePath(cleanName);
    if (!QFileInfo::exists(target) && QFileInfo::exists(target + QLatin1String(".part")))
        target += QLatin1String(".part");

    // Avant de retirer le torrent, on garde de quoi le ré-ajouter si l'utilisateur annule
    snapshotForUndo(id, [this, id, target, downloadDir](TrashUndo undo) {
        undo.target = target;
        undo.downloadDir = downloadDir;

        call("torrent-remove", {{"ids", QJsonArray{id}}, {"delete-local-data", false}},
             [this, undo](const QJsonObject &) mutable {
            QString inTrash;
            if (!QFileInfo::exists(undo.target)) {
                emit notify(tr("Torrent retiré (aucun fichier à mettre à la corbeille)"));
            } else if (!QFile::moveToTrash(undo.target, &inTrash)) {
                emit notify(tr("Torrent retiré, mais impossible de mettre à la corbeille : %1").arg(undo.target));
            } else if (inTrash.isEmpty()) {
                emit notify(tr("Torrent retiré, fichiers mis à la corbeille"));
            } else {
                undo.pathInTrash = inTrash;
                offerUndo(undo, tr("Torrent retiré, fichiers mis à la corbeille"));
            }
            refresh();
        });
    });
}

void TransmissionClient::discardUndo()
{
    if (!m_undo.valid) return;
    m_undo = TrashUndo();
    emit undoAvailableChanged();
}

void TransmissionClient::undoTrash()
{
    if (!m_undo.valid) return;
    const TrashUndo u = m_undo;
    discardUndo();

    // Fichiers mis à la corbeille : on les remet d'abord, le démon les retrouve et les vérifie dès que le torrent est ré-ajouté
    if (!u.pathInTrash.isEmpty()) {
        if (QFileInfo::exists(u.target)) {
            emit notify(tr("Annulation impossible : %1 existe déjà").arg(u.target));
            return;
        }
        if (!QFileInfo::exists(u.pathInTrash)) {
            emit notify(tr("Annulation impossible : les fichiers ne sont plus dans la corbeille"));
            return;
        }
        const bool isDir = QFileInfo(u.pathInTrash).isDir();
        const bool moved = isDir ? QDir().rename(u.pathInTrash, u.target) : QFile::rename(u.pathInTrash, u.target);
        if (!moved) {
            emit notify(tr("Annulation impossible, les fichiers restent dans la corbeille : %1").arg(u.pathInTrash));
            return;
        }
        // Fiche .trashinfo orpheline (<corbeille>/info/<nom>.trashinfo), sinon elle resterait listée dans la corbeille
        const QFileInfo inTrash(u.pathInTrash);
        const QDir filesDir = inTrash.dir();
        if (filesDir.dirName() == QLatin1String("files"))
            QFile::remove(QDir::cleanPath(filesDir.filePath(QStringLiteral("../info/") + inTrash.fileName()
                                                             + QStringLiteral(".trashinfo"))));
    }

    QJsonObject args{{"download-dir", u.downloadDir}, {"paused", u.paused}};
    if (!u.metainfo.isEmpty())
        args.insert("metainfo", u.metainfo);
    else
        args.insert("filename", u.magnet);
    call("torrent-add", args, [this](const QJsonObject &) {
        emit notify(tr("Suppression annulée"));
        refresh();
    });
}

void TransmissionClient::showDetails(int id)
{
    if (id != m_detailsId) {
        m_detailsId = id;
        m_detailsTab = 0;
        m_detailsStatic = false;
        m_filesMeta = QJsonArray();
        m_fileModel->clear(); m_peerModel->clear(); m_trackerModel->clear();
        m_details.clear();
        emit detailsIdChanged();
        emit detailsChanged();
    }
    m_detailsTimer.start();
    fetchDetails();
}

void TransmissionClient::closeDetails()
{
    if (m_detailsId < 0) return;
    m_detailsTimer.stop();
    m_detailsId = -1;
    m_detailsTab = 0;
    m_detailsStatic = false;
    m_filesMeta = QJsonArray();
    m_fileModel->clear(); m_peerModel->clear(); m_trackerModel->clear();
    m_details.clear();
    emit detailsIdChanged();
    emit detailsChanged();
}

void TransmissionClient::setDetailsTab(int tab)
{
    if (tab == m_detailsTab) return;
    m_detailsTab = tab;
    fetchDetails();   // le nouvel onglet ne doit pas attendre le prochain tour de timer
}

// Une requête par tour, limitée à ce qui est visible : ce qui ne change pas (liste des fichiers, hash, dates…)
// n'est lu qu'une fois, les pairs seulement sur l'onglet Pairs, l'avancement des fichiers seulement sur l'onglet Fichiers.
void TransmissionClient::fetchDetails()
{
    if (m_detailsId < 0) return;
    // Toujours : peu coûteux, et utiles quel que soit l'onglet (compteurs des onglets, ratio…)
    static const QStringList liveKeys{"peersConnected", "downloadedEver", "uploadedEver", "corruptEver", "uploadRatio"};
    static const QStringList staticKeys{"hashString", "comment", "creator", "dateCreated", "addedDate", "downloadDir",
                                        "totalSize", "pieceCount", "pieceSize", "isPrivate"};

    const int id = m_detailsId, tab = m_detailsTab;
    const bool withStatic = !m_detailsStatic;
    QJsonArray fields{"trackerStats"};
    for (const QString &k : liveKeys) fields.append(k);
    if (withStatic) {
        fields.append("files");
        for (const QString &k : staticKeys) fields.append(k);
    }
    if (tab == 0) fields.append("fileStats");
    if (tab == 1) fields.append("peers");

    call("torrent-get", {{"ids", QJsonArray{id}}, {"fields", fields}},
         [this, id, tab, withStatic](const QJsonObject &a) {
        if (id != m_detailsId) return;   // l'utilisateur est passé à un autre torrent entre-temps
        const QJsonArray torrents = a.value("torrents").toArray();
        if (torrents.isEmpty()) {        // torrent retiré pendant que le panneau était ouvert
            closeDetails();
            return;
        }
        const QJsonObject t = torrents.at(0).toObject();

        QVariantMap details = m_details;
        if (withStatic) {
            m_filesMeta = t.value("files").toArray();
            m_detailsStatic = true;
            for (const QString &k : staticKeys) details.insert(k, t.value(k).toVariant());
            details.insert("fileCount", m_filesMeta.size());
        }
        for (const QString &k : liveKeys) details.insert(k, t.value(k).toVariant());
        if (details != m_details) {
            m_details = details;
            emit detailsChanged();
        }

        // Fichiers : la liste (nom, taille) lue une fois et les stats (voulu, fait, priorité) sont deux tableaux parallèles
        if (tab == 0) {
            const QJsonArray stats = t.value("fileStats").toArray();
            QJsonArray fl;
            for (int i = 0; i < m_filesMeta.size(); ++i) {
                const QJsonObject f = m_filesMeta.at(i).toObject(), s = stats.at(i).toObject();
                fl.append(QJsonObject{{"fileIndex", i}, {"path", f.value("name")}, {"size", f.value("length")},
                                      {"done", s.value("bytesCompleted")}, {"wanted", s.value("wanted")},
                                      {"priority", s.value("priority")}});
            }
            m_fileModel->update(fl);
        }

        if (tab == 1) {
            QJsonArray pl;
            for (const auto &v : t.value("peers").toArray()) {
                const QJsonObject p = v.toObject();
                pl.append(QJsonObject{
                    {"peerId", p.value("address").toString() + ':' + QString::number(p.value("port").toInt())},
                    {"address", p.value("address")}, {"client", p.value("clientName")},
                    {"peerFlags", p.value("flagStr")}, {"progress", p.value("progress")},
                    {"rateDown", p.value("rateToClient")}, {"rateUp", p.value("rateToPeer")}});
            }
            m_peerModel->update(pl);
        }

        QJsonArray tl;
        for (const auto &v : t.value("trackerStats").toArray()) {
            const QJsonObject k = v.toObject();
            tl.append(QJsonObject{
                {"trackerId", k.value("id")}, {"host", k.value("host")},
                {"ok", k.value("lastAnnounceSucceeded")}, {"result", k.value("lastAnnounceResult")},
                {"seeders", k.value("seederCount")}, {"leechers", k.value("leecherCount")},
                {"next", k.value("nextAnnounceTime")}, {"announceState", k.value("announceState")},
                {"hasAnnounced", k.value("hasAnnounced")}, {"backup", k.value("isBackup")}});
        }
        m_trackerModel->update(tl);
    });
}

void TransmissionClient::trackNewTorrent(const QJsonObject &added)
{
    const int id = added.value("id").toInt(-1);
    if (id < 0 || !m_ignoreEnabled || IgnoreRules(m_ignorePatterns).isEmpty()) return;
    // Magnet : la liste des fichiers n'existe qu'une fois les métadonnées reçues. On laisse 30 min.
    m_ignorePending.insert(id, QDateTime::currentMSecsSinceEpoch() + 30 * 60 * 1000);
    if (!m_ignoreTimer.isActive()) m_ignoreTimer.start();

    // Le torrent tourne déjà : on le bride tout de suite, et on ne cherche les fichiers qu'une fois la limite posée
    // (sinon le retrait de la limite pourrait partir avant sa pose).
    const QString hash = added.value("hashString").toString();
    call("torrent-set", {{"ids", QJsonArray{id}}, {"downloadLimited", true}, {"downloadLimit", 1}},
         [this, id, hash](const QJsonObject &) {
        m_ignoreThrottled.insert(id, hash);
        saveThrottled();
        // Déjà trié (ou abandonné) pendant que la limite se posait : on la retire aussitôt
        if (!m_ignorePending.contains(id)) releaseThrottle(id);
        else applyIgnoreRules(id);
    }, [this, id](const QString &) { applyIgnoreRules(id); });   // pas de limite : on trie comme avant
}

// Les hash à retirer de la limite si Rivage s'arrête avant d'avoir pu le faire
void TransmissionClient::saveThrottled()
{
    QSet<QString> all = m_ignoreStuck;
    for (const QString &h : std::as_const(m_ignoreThrottled)) all.insert(h);
    all.remove(QString());
    QSettings().setValue("ignore/throttled", QStringList(all.begin(), all.end()));
}

void TransmissionClient::releaseThrottle(int id)
{
    if (!m_ignoreThrottled.contains(id)) return;
    const QString hash = m_ignoreThrottled.take(id);
    saveThrottled();
    call("torrent-set", {{"ids", QJsonArray{id}}, {"downloadLimited", false}}, {},
         [this, hash](const QString &reason) {
        // Sans ça le torrent resterait à 1 Ko/s sans que personne ne le sache : on le dit, et on réessaiera à la prochaine session
        m_ignoreStuck.insert(hash);
        saveThrottled();
        emit notify(tr("Limite de débit à retirer sur un torrent : %1").arg(reason));
    });
}

// Torrents encore bridés d'une session précédente (Rivage fermé en pleine attente de métadonnées), repérés par hash.
// Ceux de la session en cours restent gérés par leur id.
void TransmissionClient::releaseStaleThrottles()
{
    QSet<QString> stale;
    for (const QString &h : QSettings().value("ignore/throttled").toStringList()) stale.insert(h);
    for (const QString &h : std::as_const(m_ignoreThrottled)) stale.remove(h);
    stale.remove(QString());
    m_ignoreStuck = stale;
    for (const QString &h : std::as_const(stale)) {
        call("torrent-set", {{"ids", QJsonArray{h}}, {"downloadLimited", false}},
             [this, h](const QJsonObject &) { m_ignoreStuck.remove(h); saveThrottled(); },
             [](const QString &) {});   // échec : reste dans la liste, nouvelle tentative à la prochaine session
    }
}

void TransmissionClient::pollIgnoreRules()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto pending = m_ignorePending;   // copie : applyIgnoreRules modifie la table
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        if (it.value() < now) { m_ignorePending.remove(it.key()); releaseThrottle(it.key()); }
        else applyIgnoreRules(it.key());
    }
    if (m_ignorePending.isEmpty()) m_ignoreTimer.stop();
}

// Chemins des fichiers d'un torrent, tels que Transmission les donne
static QStringList filePaths(const QJsonArray &files)
{
    QStringList paths;
    for (const auto &f : files)
        paths << f.toObject().value("name").toString();
    return paths;
}

void TransmissionClient::applyIgnoreRules(int id)
{
    if (m_ignoreBusy.contains(id)) return;
    m_ignoreBusy.insert(id);
    call("torrent-get", {{"ids", QJsonArray{id}}, {"fields", QJsonArray{"files"}}}, [this, id](const QJsonObject &a) {
        m_ignoreBusy.remove(id);
        const QJsonArray torrents = a.value("torrents").toArray();
        if (torrents.isEmpty()) {                                         // retiré entre-temps
            m_ignorePending.remove(id);
            m_ignoreThrottled.remove(id);
            saveThrottled();
            return;
        }
        const QJsonArray files = torrents.at(0).toObject().value("files").toArray();
        if (files.isEmpty()) return;                                      // métadonnées pas encore là
        m_ignorePending.remove(id);

        const QList<int> unwanted = IgnoreRules(m_ignorePatterns).unwanted(filePaths(files));
        if (unwanted.isEmpty()) { releaseThrottle(id); return; }

        QJsonArray indices;
        for (int i : unwanted) indices.append(i);
        const int n = unwanted.size();
        // Décochage et retrait de la limite dans la même requête : le torrent n'est jamais libre avant d'être trié
        QJsonObject args{{"ids", QJsonArray{id}}, {"files-unwanted", indices}};
        if (m_ignoreThrottled.contains(id)) args.insert("downloadLimited", false);
        call("torrent-set", args, [this, id, n](const QJsonObject &) {
            m_ignoreThrottled.remove(id);
            saveThrottled();
            emit notify(tr("%n fichier(s) ignoré(s) à l'ajout", "", n));
            refresh();
        }, [this, id](const QString &reason) {
            emit notify(tr("Fichiers à ignorer non décochés : %1").arg(reason));
            releaseThrottle(id);   // au moins ne pas laisser le torrent bridé
        });
    }, [this, id](const QString &) { m_ignoreBusy.remove(id); });   // échec : le prochain tour réessaie
}

// Torrent ajouté en pause (liste de fichiers connue) : on décoche, puis on démarre. Quoi qu'il arrive, on démarre :
// le tri est un confort, il ne doit jamais laisser un torrent en pause sans le dire.
void TransmissionClient::filterThenStart(int id, const QString &name, bool external)
{
    const auto start = [this, id] {
        call("torrent-start", {{"ids", QJsonArray{id}}}, [this](const QJsonObject &) { refresh(); },
             [this](const QString &reason) { emit notify(tr("Le torrent reste en pause : %1").arg(reason)); });
    };
    // Confirmation d'ajout, avec le nombre de fichiers décochés s'il y en a
    const auto announce = [this, name, external](int ignored) {
        QString msg = tr("Torrent ajouté : %1").arg(name);
        if (ignored > 0)
            msg += tr(" (%n fichier(s) ignoré(s))", "", ignored);
        emit notify(msg);
        if (external) desktopNotify(msg);
    };
    if (id < 0) { announce(0); return; }
    call("torrent-get", {{"ids", QJsonArray{id}}, {"fields", QJsonArray{"files"}}},
         [this, id, start, announce](const QJsonObject &a) {
        const QJsonArray torrents = a.value("torrents").toArray();
        if (torrents.isEmpty()) { announce(0); return; }   // retiré entre-temps
        const QList<int> unwanted = IgnoreRules(m_ignorePatterns).unwanted(
            filePaths(torrents.at(0).toObject().value("files").toArray()));
        if (unwanted.isEmpty()) { announce(0); start(); return; }

        QJsonArray indices;
        for (int i : unwanted) indices.append(i);
        const int n = unwanted.size();
        call("torrent-set", {{"ids", QJsonArray{id}}, {"files-unwanted", indices}},
             [n, start, announce](const QJsonObject &) { announce(n); start(); },
             [start, announce](const QString &) { announce(0); start(); });
    }, [start, announce](const QString &) { announce(0); start(); });
}

void TransmissionClient::setFileWanted(int torrentId, int fileIndex, bool wanted)
{
    call("torrent-set", {{"ids", QJsonArray{torrentId}},
                         {wanted ? "files-wanted" : "files-unwanted", QJsonArray{fileIndex}}},
         [this](const QJsonObject &) { fetchDetails(); });
}

void TransmissionClient::setQueuePosition(int id, int position)
{
    call("torrent-set", {{"ids", QJsonArray{id}}, {"queuePosition", qMax(0, position)}},
         [this](const QJsonObject &) { refresh(); });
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

void TransmissionClient::addTorrent(QJsonObject args, bool filesKnown, bool external)
{
    // Pas de mise en pause si le démon n'a de toute façon pas l'habitude de démarrer les torrents ajoutés
    // (ou si on ne sait pas encore) : on ne passerait pas outre son réglage
    const bool filterFirst = filesKnown && m_ignoreEnabled && m_sessionKnown && m_startAdded
                             && !IgnoreRules(m_ignorePatterns).isEmpty();
    if (filterFirst)
        args.insert("paused", true);

    call("torrent-add", args, [this, filterFirst, external](const QJsonObject &a) {
        if (a.contains("torrent-duplicate")) {
            const QString msg = tr("Ce torrent est déjà dans la liste");
            emit notify(msg);
            if (external) desktopNotify(msg);
        } else {
            const QJsonObject added = a.value("torrent-added").toObject();
            if (filterFirst) {
                // Un seul message : « ajouté » + nombre de fichiers ignorés (sinon le second écraserait le premier)
                filterThenStart(added.value("id").toInt(-1), added.value("name").toString(), external);
            } else {
                const QString msg = tr("Torrent ajouté : %1").arg(added.value("name").toString());
                emit notify(msg);
                if (external) desktopNotify(msg);
                trackNewTorrent(added);
            }
        }
        refresh();
    });
}

// Notification du bureau, seulement si la fenêtre n'est pas active : Wayland refuse souvent de lui donner le focus
// après un ajout venu du navigateur, et le toast de 2,6 s passerait alors inaperçu.
void TransmissionClient::desktopNotify(const QString &message)
{
#ifdef HAVE_QTDBUS
    if (QGuiApplication::applicationState() == Qt::ApplicationActive)
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
        "org.freedesktop.Notifications", "Notify");
    msg << QStringLiteral("Rivage") << uint(0) << QStringLiteral("rivage") << QStringLiteral("Rivage") << message
        << QStringList() << QVariantMap{{QStringLiteral("desktop-entry"), QStringLiteral("rivage")}} << 5000;
    QDBusConnection::sessionBus().asyncCall(msg);
#else
    Q_UNUSED(message)
#endif
}

void TransmissionClient::addMagnet(const QString &link, bool external)
{
    const QString l = link.trimmed();
    if (l.isEmpty()) return;
    addTorrent({{"filename", l}}, false, external);
}

void TransmissionClient::addTorrentFile(const QUrl &fileUrl, bool external)
{
    QString error;
    const QByteArray data = readTorrentFile(fileUrl.toLocalFile(), &error);
    if (data.isEmpty()) {
        emit notify(error);
        if (external) desktopNotify(error);
        return;
    }
    // Le fichier est envoyé en base64 : marche aussi quand le démon est sur une autre machine.
    addTorrent({{"metainfo", QString::fromLatin1(data.toBase64())}}, true, external);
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

static QString scaleBytes(qint64 b, double base, const QString (&units)[5])
{
    double v = b;
    int i = 0;
    while (v >= base && i < 4) { v /= base; ++i; }
    return QStringLiteral("%1 %2").arg(QLocale().toString(v, 'f', i == 0 ? 0 : 1), units[i]);
}

// Comme Transmission : 1 ko = 1000 octets (le démon l'annonce dans session-get : size-bytes et speed-bytes = 1000),
// ce qui donne les mêmes chiffres que les autres clients et que les limites de vitesse qu'on lui envoie en ko/s.
QString TransmissionClient::formatBytes(qint64 b)
{
    // Pas de cache : la langue peut changer en cours de route
    const QString units[5] = {tr("o", "unité"), tr("ko", "unité"), tr("Mo", "unité"), tr("Go", "unité"),
                              tr("To", "unité")};
    return scaleBytes(b, 1000.0, units);
}

// Tailles de pièces : des puissances de deux, que Transmission affiche en Kio/Mio (memory-bytes = 1024)
QString TransmissionClient::formatBytesBinary(qint64 b)
{
    const QString units[5] = {tr("o", "unité"), tr("Kio", "unité"), tr("Mio", "unité"), tr("Gio", "unité"),
                              tr("Tio", "unité")};
    return scaleBytes(b, 1024.0, units);
}

QString TransmissionClient::formatSpeed(qint64 bps)
{
    return bps <= 0 ? QStringLiteral("—") : formatBytes(bps) + QStringLiteral("/s");
}

QString Formatter::bytes(qint64 b) const { return TransmissionClient::formatBytes(b); }
QString Formatter::bytesBinary(qint64 b) const { return TransmissionClient::formatBytesBinary(b); }
QString Formatter::speed(qint64 bps) const { return TransmissionClient::formatSpeed(bps); }
QString Formatter::eta(qint64 s) const { return TransmissionClient::formatEta(s); }

QString TransmissionClient::formatEta(qint64 s)
{
    if (s < 0) return QString();
    if (s < 60) return tr("%1 s").arg(s);
    if (s < 3600) return tr("%1 min").arg(s / 60);
    if (s < 86400) return tr("%1 h %2").arg(s / 3600).arg((s % 3600) / 60, 2, 10, QChar('0'));
    return tr("%1 j").arg(s / 86400);
}
