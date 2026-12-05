// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QAbstractItemModel>
#include <QNetworkAccessManager>
#include <QHash>
#include <QSet>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

class TorrentModel;
class JsonModel;
class SecretStore;

// Display formats for QML (sizes, speeds, durations), translated. Accessed through `transmission.format`: the binding
// then depends on this property and is recomputed when the language changes (a direct call to a C++ function would
// create no dependency and keep the old language).
class Formatter : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QString bytes(qint64 n) const;
    Q_INVOKABLE QString bytesBinary(qint64 n) const;
    Q_INVOKABLE QString speed(qint64 bytesPerSec) const;
    Q_INVOKABLE QString eta(qint64 seconds) const;
};

// Client for the transmission-daemon RPC API.
// Handles the X-Transmission-Session-Id token (409 response), basic
// authentication and a periodic refresh of the torrent list.
class TransmissionClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(TorrentModel *model READ model CONSTANT)
    Q_PROPERTY(Formatter *format READ format NOTIFY formatChanged)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY configChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY configChanged)
    // HTTPS: Transmission does not handle it itself, but it often sits behind a TLS reverse proxy
    Q_PROPERTY(bool https READ https WRITE setHttps NOTIFY configChanged)
    // The daemon runs on this computer: only then are its folders ours (trash allowed)
    Q_PROPERTY(bool daemonIsLocal READ daemonIsLocal NOTIFY configChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY configChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY configChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(qint64 downloadSpeed READ downloadSpeed NOTIFY statsChanged)
    Q_PROPERTY(qint64 uploadSpeed READ uploadSpeed NOTIFY statsChanged)
    Q_PROPERTY(QString freeSpace READ freeSpace NOTIFY statsChanged)
    // Daemon session settings (re-read on every refresh)
    Q_PROPERTY(bool altSpeedEnabled READ altSpeedEnabled NOTIFY sessionChanged)   // "slow mode"
    Q_PROPERTY(int altSpeedDown READ altSpeedDown NOTIFY sessionChanged)          // kB/s
    Q_PROPERTY(int altSpeedUp READ altSpeedUp NOTIFY sessionChanged)              // kB/s
    Q_PROPERTY(bool queueEnabled READ queueEnabled NOTIFY sessionChanged)
    Q_PROPERTY(int queueSize READ queueSize NOTIFY sessionChanged)                // simultaneous downloads
    Q_PROPERTY(QString downloadDir READ downloadDir NOTIFY sessionChanged)        // download folder
    // Files unchecked automatically when a torrent is added ("*" and "?" patterns, e.g. "*.nfo")
    Q_PROPERTY(bool ignoreEnabled READ ignoreEnabled WRITE setIgnoreEnabled NOTIFY ignoreChanged)
    Q_PROPERTY(QString ignorePatterns READ ignorePatterns WRITE setIgnorePatterns NOTIFY ignoreChanged)
    // Undo of the last removal (✕ or trash), offered for a few seconds
    Q_PROPERTY(bool undoAvailable READ undoAvailable NOTIFY undoAvailableChanged)
    // Details panel: torrent shown (-1 = closed) and its lists. Refreshed at their own pace (slower
    // than the list) and only for the visible tab
    Q_PROPERTY(int detailsId READ detailsId NOTIFY detailsIdChanged)
    Q_PROPERTY(QVariantMap details READ details NOTIFY detailsChanged)
    Q_PROPERTY(QAbstractItemModel *fileModel READ fileModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *peerModel READ peerModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *trackerModel READ trackerModel CONSTANT)

public:
    explicit TransmissionClient(QObject *parent = nullptr);

    TorrentModel *model() const { return m_model; }
    Formatter *format() const { return m_format; }

    QString host() const { return m_host; }
    void setHost(const QString &h);
    int port() const { return m_port; }
    void setPort(int p);
    bool https() const { return m_https; }
    void setHttps(bool on);
    bool daemonIsLocal() const { return isLocalHost(m_host); }
    // localhost, loopback address (127.0.0.0/8, ::1) or this machine's name
    static bool isLocalHost(const QString &host);
    QString username() const { return m_user; }
    void setUsername(const QString &u);
    QString password() const { return m_pass; }
    void setPassword(const QString &p);

    bool connected() const { return m_connected; }
    QString lastError() const { return m_lastError; }
    qint64 downloadSpeed() const { return m_down; }
    qint64 uploadSpeed() const { return m_up; }
    QString freeSpace() const { return m_freeSpace; }
    bool altSpeedEnabled() const { return m_altEnabled; }
    int altSpeedDown() const { return m_altDown; }
    int altSpeedUp() const { return m_altUp; }
    bool queueEnabled() const { return m_queueEnabled; }
    int queueSize() const { return m_queueSize; }
    QString downloadDir() const { return m_downloadDir; }
    bool ignoreEnabled() const { return m_ignoreEnabled; }
    void setIgnoreEnabled(bool on);
    QString ignorePatterns() const { return m_ignorePatterns; }
    void setIgnorePatterns(const QString &p);
    bool undoAvailable() const { return m_undo.valid; }
    int detailsId() const { return m_detailsId; }
    QVariantMap details() const { return m_details; }
    QAbstractItemModel *fileModel() const;
    QAbstractItemModel *peerModel() const;
    QAbstractItemModel *trackerModel() const;

    // After a language change: the strings formatted here (sizes, speeds, durations) are recomputed
    void retranslate();
    void refresh();   // re-reads the list and the daemon settings (called by the timer and after each action)
    Q_INVOKABLE void start(int id);
    Q_INVOKABLE void stop(int id);
    Q_INVOKABLE void startAll();
    Q_INVOKABLE void stopAll();
    // Removes the torrent from the list (files kept) and offers "Undo": the torrent is added again
    Q_INVOKABLE void remove(int id);
    // Removes the torrent then moves its files to the trash. Refused if the daemon is not on this computer: a remote
    // folder can have the same path as an unrelated local folder (NAS and PC with /data/torrents…)
    Q_INVOKABLE void removeAndTrash(int id, const QString &downloadDir, const QString &name);
    Q_INVOKABLE void undoTrash();      // undoes the last removal: files put back (trash) and torrent added again
    Q_INVOKABLE void discardUndo();    // undo is no longer offered
    Q_INVOKABLE void showDetails(int id);
    Q_INVOKABLE void closeDetails();
    // Visible tab of the details panel (0 files, 1 peers, 2 trackers, 3 info): only this one is refreshed
    Q_INVOKABLE void setDetailsTab(int tab);
    Q_INVOKABLE void setFileWanted(int torrentId, int fileIndex, bool wanted);
    // Moves the torrent to this queue position (the others shift); 0 = first
    Q_INVOKABLE void setQueuePosition(int id, int position);
    Q_INVOKABLE void reannounce(int id);   // ask the tracker for more peers
    Q_INVOKABLE void verify(int id);       // verify local data again
    Q_INVOKABLE void copyMagnet(int id);   // magnet link to the clipboard
    // `external`: add coming from outside (browser, double-click); the result is then also reported by a
    // desktop notification if the window is not in front (the toast would be invisible)
    Q_INVOKABLE void addMagnet(const QString &link, bool external = false);
    Q_INVOKABLE void addTorrentFile(const QUrl &fileUrl, bool external = false);
    Q_INVOKABLE void saveSettings();
    // maxParallel <= 0: no limit (queue disabled)
    Q_INVOKABLE void saveSessionSettings(bool altEnabled, int altDownKBps, int altUpKBps,
                                         int maxParallel, const QString &downloadDir);
    Q_INVOKABLE void setAltSpeed(bool on);
    Q_INVOKABLE void openFolder(const QString &downloadDir, const QString &name);

    // From QML: transmission.format (see Formatter)
    static QString formatBytes(qint64 bytes);        // kB, MB, GB… (1 kB = 1000 B, like Transmission)
    static QString formatBytesBinary(qint64 bytes);  // KiB, MiB… (1 KiB = 1024 B): piece sizes
    static QString formatSpeed(qint64 bytesPerSec);
    static QString formatEta(qint64 seconds);

signals:
    void formatChanged();
    void configChanged();
    void connectedChanged();
    void lastErrorChanged();
    void statsChanged();
    void sessionChanged();
    void notify(const QString &message);
    void undoOffered(const QString &message);   // a toast with "Undo" must be shown
    void undoAvailableChanged();
    void ignoreChanged();
    void detailsIdChanged();
    void detailsChanged();

private:
    using Callback = std::function<void(const QJsonObject &)>;
    // Called if the request fails (network, credentials, or "error" response from the daemon), with the reason.
    // When provided, the caller handles the message: no "Error: …" toast is emitted in its place.
    using ErrorCallback = std::function<void(const QString &reason)>;
    void call(const QString &method, const QJsonObject &args, Callback cb = {}, ErrorCallback err = {}, int retries = 1);
    // Error of a background request (refresh): a single toast as long as the same request keeps failing
    ErrorCallback backgroundError(const QString &method, const QString &label = {});
    void action(const QString &method, const QList<int> &ids);
    void fetchDetails();
    // Sorting the files of a torrent just added: unchecks the ones matching the patterns
    void trackNewTorrent(const QJsonObject &added);
    void applyIgnoreRules(int id);
    void pollIgnoreRules();
    // While waiting for a magnet's metadata, downloading is throttled to ~1 kB/s (metadata does not
    // count towards the limit) so that skipped files are not fetched before being unchecked.
    // `releaseThrottle` lifts this limit; `releaseStaleThrottles` catches the ones a Rivage shutdown left behind.
    void releaseThrottle(int id);
    void releaseStaleThrottles();
    void saveThrottled();
    // Add path shared by magnet links and .torrent files. `filesKnown`: the file list is known when adding (.torrent);
    // the torrent is then added paused, sorted according to the patterns, then started (nothing downloads before sorting).
    // A magnet link on the contrary must start to receive its metadata: it is sorted as soon as it arrives.
    void addTorrent(QJsonObject args, bool filesKnown, bool external);
    void desktopNotify(const QString &message);
    void filterThenStart(int id, const QString &name, bool external);
    // Last removal: what is needed to add the torrent again (and put its files back if they went to the trash)
    struct TrashUndo {
        bool valid = false;
        QString target;        // original location of the files (empty: files untouched)
        QString pathInTrash;   // where they are in the trash (empty: files untouched)
        QString downloadDir;
        QString metainfo;      // .torrent as base64 if readable, otherwise fall back to the magnet link
        QString magnet;
        bool paused = false;   // the torrent was paused: it will be again
    };
    // Collects what is needed to add torrent `id` again, before removing it
    void snapshotForUndo(int id, std::function<void(TrashUndo)> cb);
    void offerUndo(TrashUndo undo, const QString &message);
    static QByteArray readTorrentFile(const QString &path, QString *error);

    void setConnected(bool c);
    void setError(const QString &e);
    QUrl rpcUrl() const;

    QNetworkAccessManager m_nam;
    Formatter *m_format;
    TorrentModel *m_model;
    JsonModel *m_fileModel;
    JsonModel *m_peerModel;
    JsonModel *m_trackerModel;
    TrashUndo m_undo;
    bool m_ignoreEnabled = true;
    QString m_ignorePatterns = QStringLiteral("*.nfo");
    QSet<QString> m_reportedErrors;       // background requests already reported as failing
    QHash<int, qint64> m_ignorePending;   // id -> deadline (ms); magnet: waiting for metadata
    QSet<int> m_ignoreBusy;               // requests in flight
    QHash<int, QString> m_ignoreThrottled;   // id -> hash of the torrents we throttled (the hash survives a daemon restart)
    QSet<QString> m_ignoreStuck;             // hashes whose limit could not be lifted: retried next session
    QTimer m_ignoreTimer;
    int m_detailsId = -1;
    int m_detailsTab = 0;
    bool m_detailsStatic = false;   // info that does not change (file list, hash…) already read for this torrent
    QJsonArray m_filesMeta;         // name + size of each file, read only once
    QTimer m_detailsTimer;
    QVariantMap m_details;
    QTimer m_timer;
    QByteArray m_sessionId;
    QString m_host = QStringLiteral("localhost");
    int m_port = 9091;
    bool m_https = false;
    QString m_user;
    QString m_pass;
    SecretStore *m_secrets = nullptr;
    bool m_passwordLoaded = false;   // read from the secret store (or the settings file)
    bool m_passwordEdited = false;   // changed in the settings before it was loaded: keep the new one
    QList<std::function<void()>> m_waitingForPassword;   // requests made before the password was loaded
    bool m_connected = false;
    QString m_lastError;
    qint64 m_down = 0;
    qint64 m_up = 0;
    QString m_freeSpace;
    QString m_downloadDir;
    bool m_altEnabled = false;
    int m_altDown = 50;
    int m_altUp = 50;
    bool m_queueEnabled = true;
    int m_queueSize = 5;
    bool m_startAdded = true;       // the daemon's start-added-torrents
    bool m_sessionKnown = false;    // daemon settings read at least once
    QString m_appliedHost;          // daemon the displayed list belongs to
    int m_appliedPort = 0;
    bool m_appliedHttps = false;
};
