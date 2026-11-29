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

// Formats d'affichage pour QML (tailles, débits, durées), traduits. On y accède par `transmission.format` : la liaison
// dépend alors de cette propriété et se recalcule quand la langue change (un appel direct à une fonction C++ ne
// créerait aucune dépendance et garderait l'ancienne langue).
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

// Client pour l'API RPC de transmission-daemon.
// Gère le jeton X-Transmission-Session-Id (réponse 409), l'authentification
// basique et un rafraîchissement périodique de la liste des torrents.
class TransmissionClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(TorrentModel *model READ model CONSTANT)
    Q_PROPERTY(Formatter *format READ format NOTIFY formatChanged)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY configChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY configChanged)
    // HTTPS : Transmission ne le gère pas lui-même, mais il est souvent placé derrière un reverse proxy TLS
    Q_PROPERTY(bool https READ https WRITE setHttps NOTIFY configChanged)
    // Le démon tourne sur ce PC : seulement alors ses dossiers sont les nôtres (corbeille autorisée)
    Q_PROPERTY(bool daemonIsLocal READ daemonIsLocal NOTIFY configChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY configChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY configChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(qint64 downloadSpeed READ downloadSpeed NOTIFY statsChanged)
    Q_PROPERTY(qint64 uploadSpeed READ uploadSpeed NOTIFY statsChanged)
    Q_PROPERTY(QString freeSpace READ freeSpace NOTIFY statsChanged)
    // Réglages de session du démon (relus à chaque rafraîchissement)
    Q_PROPERTY(bool altSpeedEnabled READ altSpeedEnabled NOTIFY sessionChanged)   // « mode lent »
    Q_PROPERTY(int altSpeedDown READ altSpeedDown NOTIFY sessionChanged)          // ko/s
    Q_PROPERTY(int altSpeedUp READ altSpeedUp NOTIFY sessionChanged)              // ko/s
    Q_PROPERTY(bool queueEnabled READ queueEnabled NOTIFY sessionChanged)
    Q_PROPERTY(int queueSize READ queueSize NOTIFY sessionChanged)                // téléchargements simultanés
    Q_PROPERTY(QString downloadDir READ downloadDir NOTIFY sessionChanged)        // dossier de sauvegarde
    // Fichiers décochés automatiquement à l'ajout d'un torrent (motifs « * » et « ? », ex. « *.nfo »)
    Q_PROPERTY(bool ignoreEnabled READ ignoreEnabled WRITE setIgnoreEnabled NOTIFY ignoreChanged)
    Q_PROPERTY(QString ignorePatterns READ ignorePatterns WRITE setIgnorePatterns NOTIFY ignoreChanged)
    // Annulation du dernier retrait (✕ ou corbeille), proposée quelques secondes
    Q_PROPERTY(bool undoAvailable READ undoAvailable NOTIFY undoAvailableChanged)
    // Panneau de détails : torrent affiché (-1 = fermé) et ses listes. Rafraîchis à leur propre rythme (plus lent
    // que la liste) et seulement pour l'onglet visible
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
    // localhost, adresse de bouclage (127.0.0.0/8, ::1) ou nom de cette machine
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

    // Après un changement de langue : les textes formatés ici (tailles, débits, durées) sont recalculés
    void retranslate();
    void refresh();   // relit la liste et les réglages du démon (appelé par le timer et après chaque action)
    Q_INVOKABLE void start(int id);
    Q_INVOKABLE void stop(int id);
    Q_INVOKABLE void startAll();
    Q_INVOKABLE void stopAll();
    // Retire le torrent de la liste (fichiers conservés) et propose « Annuler » : le torrent est ré-ajouté
    Q_INVOKABLE void remove(int id);
    // Retire le torrent puis déplace ses fichiers à la corbeille. Refusé si le démon n'est pas sur ce PC : un dossier
    // distant peut porter le même chemin qu'un dossier local sans rapport (NAS et PC avec /data/torrents…)
    Q_INVOKABLE void removeAndTrash(int id, const QString &downloadDir, const QString &name);
    Q_INVOKABLE void undoTrash();      // annule le dernier retrait : fichiers remis en place (corbeille) et torrent ré-ajouté
    Q_INVOKABLE void discardUndo();    // l'annulation n'est plus proposée
    Q_INVOKABLE void showDetails(int id);
    Q_INVOKABLE void closeDetails();
    // Onglet visible du panneau de détails (0 fichiers, 1 pairs, 2 trackers, 3 infos) : seul lui est rafraîchi
    Q_INVOKABLE void setDetailsTab(int tab);
    Q_INVOKABLE void setFileWanted(int torrentId, int fileIndex, bool wanted);
    // Place le torrent à cette position de la file (les autres se décalent) ; 0 = en premier
    Q_INVOKABLE void setQueuePosition(int id, int position);
    Q_INVOKABLE void reannounce(int id);   // demander plus de pairs au tracker
    Q_INVOKABLE void verify(int id);       // revérifier les données locales
    Q_INVOKABLE void copyMagnet(int id);   // lien magnet dans le presse-papiers
    // `external` : ajout venu de l'extérieur (navigateur, double-clic) ; le résultat est alors aussi signalé par une
    // notification du bureau si la fenêtre n'est pas au premier plan (le toast serait invisible)
    Q_INVOKABLE void addMagnet(const QString &link, bool external = false);
    Q_INVOKABLE void addTorrentFile(const QUrl &fileUrl, bool external = false);
    Q_INVOKABLE void saveSettings();
    // maxParallel <= 0 : pas de limite (file d'attente désactivée)
    Q_INVOKABLE void saveSessionSettings(bool altEnabled, int altDownKBps, int altUpKBps,
                                         int maxParallel, const QString &downloadDir);
    Q_INVOKABLE void setAltSpeed(bool on);
    Q_INVOKABLE void openFolder(const QString &downloadDir, const QString &name);

    // Côté QML : transmission.format (voir Formatter)
    static QString formatBytes(qint64 bytes);        // ko, Mo, Go… (1 ko = 1000 o, comme Transmission)
    static QString formatBytesBinary(qint64 bytes);  // Kio, Mio… (1 Kio = 1024 o) : tailles de pièces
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
    void undoOffered(const QString &message);   // un toast avec « Annuler » doit s'afficher
    void undoAvailableChanged();
    void ignoreChanged();
    void detailsIdChanged();
    void detailsChanged();

private:
    using Callback = std::function<void(const QJsonObject &)>;
    // Appelé si la requête échoue (réseau, identifiants, ou réponse « erreur » du démon), avec la raison.
    // Quand il est fourni, l'appelant gère le message : aucun toast « Erreur : … » n'est émis à sa place.
    using ErrorCallback = std::function<void(const QString &reason)>;
    void call(const QString &method, const QJsonObject &args, Callback cb = {}, ErrorCallback err = {}, int retries = 1);
    // Erreur d'une requête de fond (rafraîchissement) : un seul toast tant que la même requête reste en erreur
    ErrorCallback backgroundError(const QString &method, const QString &label = {});
    void action(const QString &method, const QList<int> &ids);
    void fetchDetails();
    // Tri des fichiers d'un torrent qu'on vient d'ajouter : décoche ceux qui correspondent aux motifs
    void trackNewTorrent(const QJsonObject &added);
    void applyIgnoreRules(int id);
    void pollIgnoreRules();
    // Pendant l'attente des métadonnées d'un magnet, le téléchargement est bridé à ~1 Ko/s (les métadonnées ne
    // comptent pas dans la limite) pour ne pas récupérer les fichiers ignorés avant de les avoir décochés.
    // `releaseThrottle` retire cette limite ; `releaseStaleThrottles` rattrape ceux qu'une fermeture de Rivage a laissés.
    void releaseThrottle(int id);
    void releaseStaleThrottles();
    void saveThrottled();
    // Ajout commun au magnet et au .torrent. `filesKnown` : la liste des fichiers est connue dès l'ajout (.torrent) ;
    // le torrent est alors ajouté en pause, trié selon les motifs, puis démarré (rien ne se télécharge avant le tri).
    // Un magnet doit au contraire démarrer pour recevoir ses métadonnées : il est trié dès qu'elles arrivent.
    void addTorrent(QJsonObject args, bool filesKnown, bool external);
    void desktopNotify(const QString &message);
    void filterThenStart(int id, const QString &name, bool external);
    // Dernier retrait : de quoi ré-ajouter le torrent (et remettre ses fichiers si on les a mis à la corbeille)
    struct TrashUndo {
        bool valid = false;
        QString target;        // emplacement d'origine des fichiers (vide : fichiers non touchés)
        QString pathInTrash;   // où ils sont dans la corbeille (vide : fichiers non touchés)
        QString downloadDir;
        QString metainfo;      // .torrent en base64 si lisible, sinon on retombe sur le magnet
        QString magnet;
        bool paused = false;   // le torrent était en pause : il le redevient
    };
    // Relève ce qu'il faut pour ré-ajouter le torrent `id`, avant de le retirer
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
    QSet<QString> m_reportedErrors;       // requêtes de fond déjà signalées en erreur
    QHash<int, qint64> m_ignorePending;   // id -> échéance (ms) ; magnet : on attend les métadonnées
    QSet<int> m_ignoreBusy;               // requêtes en vol
    QHash<int, QString> m_ignoreThrottled;   // id -> hash des torrents bridés par nous (le hash survit à une relance du démon)
    QSet<QString> m_ignoreStuck;             // hash dont le retrait de la limite a échoué : on réessaie à la prochaine session
    QTimer m_ignoreTimer;
    int m_detailsId = -1;
    int m_detailsTab = 0;
    bool m_detailsStatic = false;   // infos qui ne bougent pas (liste des fichiers, hash…) déjà lues pour ce torrent
    QJsonArray m_filesMeta;         // nom + taille de chaque fichier, lus une seule fois
    QTimer m_detailsTimer;
    QVariantMap m_details;
    QTimer m_timer;
    QByteArray m_sessionId;
    QString m_host = QStringLiteral("localhost");
    int m_port = 9091;
    bool m_https = false;
    QString m_user;
    QString m_pass;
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
    bool m_startAdded = true;       // start-added-torrents du démon
    bool m_sessionKnown = false;    // réglages du démon déjà lus au moins une fois
    QString m_appliedHost;          // démon auquel la liste affichée correspond
    int m_appliedPort = 0;
    bool m_appliedHttps = false;
};
