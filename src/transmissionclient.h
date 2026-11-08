#pragma once

#include <QObject>
#include <QNetworkAccessManager>
#include <QJsonObject>
#include <QTimer>
#include <functional>

class TorrentModel;

// Client pour l'API RPC de transmission-daemon.
// Gère le jeton X-Transmission-Session-Id (réponse 409), l'authentification
// basique et un rafraîchissement périodique de la liste des torrents.
class TransmissionClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(TorrentModel *model READ model CONSTANT)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY configChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY configChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY configChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY configChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(qint64 downloadSpeed READ downloadSpeed NOTIFY statsChanged)
    Q_PROPERTY(qint64 uploadSpeed READ uploadSpeed NOTIFY statsChanged)
    Q_PROPERTY(QString freeSpace READ freeSpace NOTIFY statsChanged)
    // Réglages de session du démon (relus à chaque rafraîchissement)
    Q_PROPERTY(bool altSpeedEnabled READ altSpeedEnabled NOTIFY sessionChanged)   // « mode lent »
    Q_PROPERTY(int altSpeedDown READ altSpeedDown NOTIFY sessionChanged)          // Ko/s
    Q_PROPERTY(int altSpeedUp READ altSpeedUp NOTIFY sessionChanged)              // Ko/s
    Q_PROPERTY(bool queueEnabled READ queueEnabled NOTIFY sessionChanged)
    Q_PROPERTY(int queueSize READ queueSize NOTIFY sessionChanged)                // téléchargements simultanés
    Q_PROPERTY(QString downloadDir READ downloadDir NOTIFY sessionChanged)        // dossier de sauvegarde

public:
    explicit TransmissionClient(QObject *parent = nullptr);

    TorrentModel *model() const { return m_model; }

    QString host() const { return m_host; }
    void setHost(const QString &h);
    int port() const { return m_port; }
    void setPort(int p);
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

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void start(int id);
    Q_INVOKABLE void stop(int id);
    Q_INVOKABLE void startAll();
    Q_INVOKABLE void stopAll();
    Q_INVOKABLE void remove(int id, bool deleteData);
    Q_INVOKABLE void reannounce(int id);   // demander plus de pairs au tracker
    Q_INVOKABLE void verify(int id);       // revérifier les données locales
    Q_INVOKABLE void copyMagnet(int id);   // lien magnet dans le presse-papiers
    Q_INVOKABLE void addMagnet(const QString &link);
    Q_INVOKABLE void addTorrentFile(const QUrl &fileUrl);
    Q_INVOKABLE void saveSettings();
    // maxParallel <= 0 : pas de limite (file d'attente désactivée)
    Q_INVOKABLE void saveSessionSettings(bool altEnabled, int altDownKBps, int altUpKBps,
                                         int maxParallel, const QString &downloadDir);
    Q_INVOKABLE void setAltSpeed(bool on);
    Q_INVOKABLE void openFolder(const QString &downloadDir, const QString &name);

    Q_INVOKABLE static QString formatBytes(qint64 bytes);
    Q_INVOKABLE static QString formatSpeed(qint64 bytesPerSec);
    Q_INVOKABLE static QString formatEta(qint64 seconds);

signals:
    void configChanged();
    void connectedChanged();
    void lastErrorChanged();
    void statsChanged();
    void sessionChanged();
    void notify(const QString &message);

private:
    using Callback = std::function<void(const QJsonObject &)>;
    void call(const QString &method, const QJsonObject &args, Callback cb = {}, int retries = 1);
    void action(const QString &method, const QList<int> &ids);
    void setConnected(bool c);
    void setError(const QString &e);
    QUrl rpcUrl() const;

    QNetworkAccessManager m_nam;
    TorrentModel *m_model;
    QTimer m_timer;
    QByteArray m_sessionId;
    QString m_host = QStringLiteral("localhost");
    int m_port = 9091;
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
};
