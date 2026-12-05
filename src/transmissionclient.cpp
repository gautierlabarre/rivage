// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "transmissionclient.h"
#include "torrentmodel.h"
#include "jsonmodel.h"
#include "ignorerules.h"
#include "secretstore.h"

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

#include <utility>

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
    m_appliedHost = m_host;
    m_appliedPort = m_port;
    m_appliedHttps = m_https;

    m_ignoreEnabled = s.value("ignore/enabled", m_ignoreEnabled).toBool();
    m_ignorePatterns = s.value("ignore/patterns", m_ignorePatterns).toString();
    m_ignoreTimer.setInterval(1000);
    connect(&m_ignoreTimer, &QTimer::timeout, this, &TransmissionClient::pollIgnoreRules);

    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, &TransmissionClient::refresh);

    // The password comes from the secret store (or the settings file): nothing is sent to the daemon before it is
    // known, otherwise the first requests would fail with 401
    m_secrets = new SecretStore(this);
    connect(m_secrets, &SecretStore::loaded, this, [this](const QString &password) {
        if (!m_passwordEdited)
            m_pass = password;
        m_passwordLoaded = true;
        emit configChanged();
        // Actions requested in the meantime (a magnet link given on the command line…)
        const auto waiting = std::exchange(m_waitingForPassword, {});
        for (const auto &request : waiting)
            request();
        m_timer.start();
        refresh();
    });
    m_secrets->load();

    // The details panel refreshes less often than the list: its request is much heavier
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
void TransmissionClient::setPassword(const QString &p) { m_passwordEdited = true; if (p != m_pass) { m_pass = p; emit configChanged(); } }

void TransmissionClient::saveSettings()
{
    QSettings s;
    s.setValue("rpc/host", m_host);
    s.setValue("rpc/port", m_port);
    s.setValue("rpc/https", m_https);
    s.setValue("rpc/username", m_user);
    s.sync();
    SecretStore::restrictSettingsFile();
    m_secrets->store(m_pass);
    // The displayed list belongs to a daemon: it is only cleared when switching to another one (not for a mere
    // credentials change or a "Save" without changes)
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
    if (!m_passwordLoaded) {
        m_waitingForPassword.append([=] { call(method, args, cb, err, retries); });
        return;
    }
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

        if (status == 409) { // session token expired or missing: fetch it and retry
            m_sessionId = reply->rawHeader("X-Transmission-Session-Id");
            if (retries > 0)
                call(method, args, cb, err, retries - 1);
            else if (err)
                err(tr("session refused by the daemon"));
            return;
        }
        if (status == 401) {
            setConnected(false);
            setError(tr("Transmission rejected the credentials"));
            if (err) err(tr("credentials rejected"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            setConnected(false);
            setError(tr("Cannot reach %1:%2 (%3)").arg(m_host).arg(m_port).arg(reply->errorString()));
            if (err) err(reply->errorString());
            return;
        }

        const QJsonObject res = QJsonDocument::fromJson(reply->readAll()).object();
        setConnected(true);
        const QString result = res.value("result").toString();
        if (result != QLatin1String("success")) {
            const QString reason = result.isEmpty() ? tr("invalid response") : result;
            if (err) err(reason);
            else emit notify(tr("Error: %1").arg(reason));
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
    emit formatChanged();    // sizes, speeds, durations
    emit detailsChanged();   // dates in the details panel (language format)
    refresh();               // free space (already formatted) and error messages in the new language
}

void TransmissionClient::refresh()
{
    if (!m_passwordLoaded)
        return;   // the first refresh follows the password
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
        // Folder missing on the daemon side (unmounted disk…): drop the hint and say so only once
        const ErrorCallback report = backgroundError("free-space", tr("Free space unavailable"));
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

// A single toast per failing background request: the next one only comes after a success (see call()).
// No toast when the network is at fault: the connection banner already handles it.
TransmissionClient::ErrorCallback TransmissionClient::backgroundError(const QString &method, const QString &label)
{
    return [this, method, label](const QString &reason) {
        if (!m_connected || m_reportedErrors.contains(method)) return;
        m_reportedErrors.insert(method);
        const QString what = label.isEmpty() ? tr("Transmission error (%1)").arg(method) : label;
        emit notify(tr("%1: %2").arg(what, reason));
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
        emit notify(tr("Settings saved"));
        refresh();
    });
}

void TransmissionClient::setAltSpeed(bool on)
{
    call("session-set", {{"alt-speed-enabled", on}}, [this, on](const QJsonObject &) {
        emit notify(on ? tr("Slow mode on") : tr("Slow mode off"));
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

// A .torrent weighs a few hundred kB (a few MB for thousands of files): beyond that, it is not a .torrent
static constexpr qint64 kMaxTorrentFileSize = 16 * 1024 * 1024;

// Reads a .torrent and checks that it is one: regular file, reasonable size, bencoded dictionary
// with an "info" key. The file is sent as is to the daemon, so nothing else may leave from here.
QByteArray TransmissionClient::readTorrentFile(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (path.isEmpty() || !info.isFile()) {   // missing, folder, device, pipe…
        *error = tr("Cannot read %1").arg(info.fileName());
        return {};
    }
    if (info.size() > kMaxTorrentFileSize) {
        *error = tr("%1 is not a .torrent (file too large)").arg(info.fileName());
        return {};
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = tr("Cannot read %1").arg(info.fileName());
        return {};
    }
    const QByteArray data = f.read(kMaxTorrentFileSize + 1);
    if (data.size() > kMaxTorrentFileSize || !data.startsWith('d') || !data.contains("4:info")) {
        *error = tr("%1 is not a valid .torrent file").arg(info.fileName());
        return {};
    }
    return data;
}

void TransmissionClient::snapshotForUndo(int id, std::function<void(TrashUndo)> cb)
{
    // The original .torrent if it is readable from here (local daemon), otherwise the magnet link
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

// Remembers the removal and offers "Undo", unless there is neither a readable .torrent nor a magnet link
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
    // Files kept: undoing means adding the torrent again, the files are still there
    snapshotForUndo(id, [this, id](TrashUndo undo) {
        call("torrent-remove", {{"ids", QJsonArray{id}}, {"delete-local-data", false}},
             [this, undo](const QJsonObject &) {
            offerUndo(undo, tr("Torrent removed (files kept)"));
            refresh();
        });
    });
}

void TransmissionClient::removeAndTrash(int id, const QString &downloadDir, const QString &name)
{
    // No confirmation in the UI: do nothing until the target is certain.
    if (!daemonIsLocal()) {
        emit notify(tr("Trash is only available for a local daemon: nothing was removed or deleted"));
        return;
    }
    const QDir dir(downloadDir);
    const QString cleanName = QDir::cleanPath(name);
    if (downloadDir.isEmpty() || !dir.exists() || cleanName.isEmpty() || cleanName == QLatin1String(".")
        || cleanName.startsWith(QLatin1String("..")) || QDir::isAbsolutePath(cleanName)) {
        // Typical case: the daemon runs on another machine or in a container
        emit notify(tr("Folder not found on this computer, nothing was deleted: %1").arg(downloadDir));
        return;
    }

    // Transmission stores an incomplete file with a ".part" suffix
    QString target = dir.filePath(cleanName);
    if (!QFileInfo::exists(target) && QFileInfo::exists(target + QLatin1String(".part")))
        target += QLatin1String(".part");

    // Before removing the torrent, keep what is needed to add it again if the user undoes
    snapshotForUndo(id, [this, id, target, downloadDir](TrashUndo undo) {
        undo.target = target;
        undo.downloadDir = downloadDir;

        call("torrent-remove", {{"ids", QJsonArray{id}}, {"delete-local-data", false}},
             [this, undo](const QJsonObject &) mutable {
            QString inTrash;
            if (!QFileInfo::exists(undo.target)) {
                emit notify(tr("Torrent removed (no files to move to trash)"));
            } else if (!QFile::moveToTrash(undo.target, &inTrash)) {
                emit notify(tr("Torrent removed, but could not move to trash: %1").arg(undo.target));
            } else if (inTrash.isEmpty()) {
                emit notify(tr("Torrent removed, files moved to trash"));
            } else {
                undo.pathInTrash = inTrash;
                offerUndo(undo, tr("Torrent removed, files moved to trash"));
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

    // Files moved to the trash: put them back first, the daemon finds and verifies them as soon as the torrent is added again
    if (!u.pathInTrash.isEmpty()) {
        if (QFileInfo::exists(u.target)) {
            emit notify(tr("Cannot undo: %1 already exists").arg(u.target));
            return;
        }
        if (!QFileInfo::exists(u.pathInTrash)) {
            emit notify(tr("Cannot undo: the files are no longer in the trash"));
            return;
        }
        const bool isDir = QFileInfo(u.pathInTrash).isDir();
        const bool moved = isDir ? QDir().rename(u.pathInTrash, u.target) : QFile::rename(u.pathInTrash, u.target);
        if (!moved) {
            emit notify(tr("Cannot undo, the files stay in the trash: %1").arg(u.pathInTrash));
            return;
        }
        // Orphan .trashinfo entry (<trash>/info/<name>.trashinfo), otherwise it would stay listed in the trash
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
        emit notify(tr("Removal undone"));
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
    fetchDetails();   // the new tab must not wait for the next timer tick
}

// One request per tick, limited to what is visible: what does not change (file list, hash, dates…)
// is read once, peers only on the Peers tab, file progress only on the Files tab.
void TransmissionClient::fetchDetails()
{
    if (m_detailsId < 0) return;
    // Always: cheap, and useful whatever the tab (tab counters, ratio…)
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
        if (id != m_detailsId) return;   // the user switched to another torrent in the meantime
        const QJsonArray torrents = a.value("torrents").toArray();
        if (torrents.isEmpty()) {        // torrent removed while the panel was open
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

        // Files: the list (name, size), read once, and the stats (wanted, done, priority) are two parallel arrays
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
    // Magnet: the file list only exists once the metadata has arrived. Allow 30 min.
    m_ignorePending.insert(id, QDateTime::currentMSecsSinceEpoch() + 30 * 60 * 1000);
    if (!m_ignoreTimer.isActive()) m_ignoreTimer.start();

    // The torrent is already running: throttle it right away, and only look at the files once the limit is set
    // (otherwise removing the limit could happen before setting it).
    const QString hash = added.value("hashString").toString();
    call("torrent-set", {{"ids", QJsonArray{id}}, {"downloadLimited", true}, {"downloadLimit", 1}},
         [this, id, hash](const QJsonObject &) {
        m_ignoreThrottled.insert(id, hash);
        saveThrottled();
        // Already sorted (or given up) while the limit was being set: remove it right away
        if (!m_ignorePending.contains(id)) releaseThrottle(id);
        else applyIgnoreRules(id);
    }, [this, id](const QString &) { applyIgnoreRules(id); });   // no limit: sort as before
}

// Hashes to release from the limit if Rivage quits before it could do it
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
        // Otherwise the torrent would stay at 1 kB/s without anyone knowing: say so, and retry next session
        m_ignoreStuck.insert(hash);
        saveThrottled();
        emit notify(tr("A torrent still has a speed limit to remove: %1").arg(reason));
    });
}

// Torrents still throttled from a previous session (Rivage closed while waiting for metadata), found by hash.
// Those of the current session are still handled by their id.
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
             [](const QString &) {});   // failure: stays in the list, retried next session
    }
}

void TransmissionClient::pollIgnoreRules()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto pending = m_ignorePending;   // copy: applyIgnoreRules modifies the table
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        if (it.value() < now) { m_ignorePending.remove(it.key()); releaseThrottle(it.key()); }
        else applyIgnoreRules(it.key());
    }
    if (m_ignorePending.isEmpty()) m_ignoreTimer.stop();
}

// Paths of a torrent's files, as Transmission gives them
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
        if (torrents.isEmpty()) {                                         // removed in the meantime
            m_ignorePending.remove(id);
            m_ignoreThrottled.remove(id);
            saveThrottled();
            return;
        }
        const QJsonArray files = torrents.at(0).toObject().value("files").toArray();
        if (files.isEmpty()) return;                                      // metadata not there yet
        m_ignorePending.remove(id);

        const QList<int> unwanted = IgnoreRules(m_ignorePatterns).unwanted(filePaths(files));
        if (unwanted.isEmpty()) { releaseThrottle(id); return; }

        QJsonArray indices;
        for (int i : unwanted) indices.append(i);
        const int n = unwanted.size();
        // Unchecking and lifting the limit in the same request: the torrent is never free before being sorted
        QJsonObject args{{"ids", QJsonArray{id}}, {"files-unwanted", indices}};
        if (m_ignoreThrottled.contains(id)) args.insert("downloadLimited", false);
        call("torrent-set", args, [this, id, n](const QJsonObject &) {
            m_ignoreThrottled.remove(id);
            saveThrottled();
            emit notify(tr("%n file(s) skipped on add", "", n));
            refresh();
        }, [this, id](const QString &reason) {
            emit notify(tr("Files to skip were not unchecked: %1").arg(reason));
            releaseThrottle(id);   // at least do not leave the torrent throttled
        });
    }, [this, id](const QString &) { m_ignoreBusy.remove(id); });   // failure: the next tick retries
}

// Torrent added paused (file list known): uncheck, then start. Whatever happens, start it:
// sorting is a convenience, it must never leave a torrent paused without saying so.
void TransmissionClient::filterThenStart(int id, const QString &name, bool external)
{
    const auto start = [this, id] {
        call("torrent-start", {{"ids", QJsonArray{id}}}, [this](const QJsonObject &) { refresh(); },
             [this](const QString &reason) { emit notify(tr("The torrent stays paused: %1").arg(reason)); });
    };
    // Add confirmation, with the number of unchecked files if any
    const auto announce = [this, name, external](int ignored) {
        QString msg = tr("Torrent added: %1").arg(name);
        if (ignored > 0)
            msg += tr(" (%n file(s) skipped)", "", ignored);
        emit notify(msg);
        if (external) desktopNotify(msg);
    };
    if (id < 0) { announce(0); return; }
    call("torrent-get", {{"ids", QJsonArray{id}}, {"fields", QJsonArray{"files"}}},
         [this, id, start, announce](const QJsonObject &a) {
        const QJsonArray torrents = a.value("torrents").toArray();
        if (torrents.isEmpty()) { announce(0); return; }   // removed in the meantime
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
        emit notify(tr("Asked trackers for new peers"));
        refresh();
    });
}

void TransmissionClient::verify(int id)
{
    call("torrent-verify", {{"ids", QJsonArray{id}}}, [this](const QJsonObject &) {
        emit notify(tr("Data verification started"));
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
            emit notify(tr("Magnet link unavailable"));
            return;
        }
        QGuiApplication::clipboard()->setText(link);
        emit notify(tr("Magnet link copied"));
    });
}

void TransmissionClient::addTorrent(QJsonObject args, bool filesKnown, bool external)
{
    // No pausing if the daemon does not start added torrents anyway
    // (or if we do not know yet): we would not override its setting
    const bool filterFirst = filesKnown && m_ignoreEnabled && m_sessionKnown && m_startAdded
                             && !IgnoreRules(m_ignorePatterns).isEmpty();
    if (filterFirst)
        args.insert("paused", true);

    call("torrent-add", args, [this, filterFirst, external](const QJsonObject &a) {
        if (a.contains("torrent-duplicate")) {
            const QString msg = tr("This torrent is already in the list");
            emit notify(msg);
            if (external) desktopNotify(msg);
        } else {
            const QJsonObject added = a.value("torrent-added").toObject();
            if (filterFirst) {
                // A single message: "added" + number of skipped files (otherwise the second would overwrite the first)
                filterThenStart(added.value("id").toInt(-1), added.value("name").toString(), external);
            } else {
                const QString msg = tr("Torrent added: %1").arg(added.value("name").toString());
                emit notify(msg);
                if (external) desktopNotify(msg);
                trackNewTorrent(added);
            }
        }
        refresh();
    });
}

// Desktop notification, only if the window is not active: Wayland often refuses to give it focus
// after an add coming from the browser, and the 2.6 s toast would then go unnoticed.
void TransmissionClient::desktopNotify(const QString &message)
{
#ifdef HAVE_QTDBUS
    if (QGuiApplication::applicationState() == Qt::ApplicationActive)
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
        "org.freedesktop.Notifications", "Notify");
    msg << QStringLiteral("Rivage") << uint(0) << QStringLiteral(RIVAGE_APP_ID) << QStringLiteral("Rivage") << message
        << QStringList() << QVariantMap{{QStringLiteral("desktop-entry"), QStringLiteral(RIVAGE_APP_ID)}} << 5000;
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
    // The file is sent as base64: also works when the daemon is on another machine.
    addTorrent({{"metainfo", QString::fromLatin1(data.toBase64())}}, true, external);
}

void TransmissionClient::openFolder(const QString &downloadDir, const QString &name)
{
    const QDir dir(downloadDir);
    if (downloadDir.isEmpty() || !dir.exists()) {
        // Typical case: the daemon runs on another machine or in a container
        emit notify(tr("Folder not found on this computer: %1").arg(downloadDir));
        return;
    }

    const QFileInfo item(dir.filePath(name));

    // Multi-file torrent: it is a folder, open it directly
    if (item.isDir()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(item.absoluteFilePath()));
        return;
    }

#ifdef HAVE_QTDBUS
    // Single file: open the parent folder with the file selected (Dolphin & co)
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

// Like Transmission: 1 kB = 1000 bytes (the daemon says so in session-get: size-bytes and speed-bytes = 1000),
// which gives the same figures as other clients and as the speed limits we send it in kB/s.
QString TransmissionClient::formatBytes(qint64 b)
{
    // No cache: the language can change at runtime
    const QString units[5] = {tr("B", "unit"), tr("kB", "unit"), tr("MB", "unit"), tr("GB", "unit"),
                              tr("TB", "unit")};
    return scaleBytes(b, 1000.0, units);
}

// Piece sizes: powers of two, which Transmission shows in KiB/MiB (memory-bytes = 1024)
QString TransmissionClient::formatBytesBinary(qint64 b)
{
    const QString units[5] = {tr("B", "unit"), tr("KiB", "unit"), tr("MiB", "unit"), tr("GiB", "unit"),
                              tr("TiB", "unit")};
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
    return tr("%1 d").arg(s / 86400);
}
