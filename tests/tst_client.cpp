// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>

#include "fakedaemon.h"
#include "torrentmodel.h"
#include "transmissionclient.h"

#include <memory>

// Le client réel face à un faux démon RPC local. Les réglages (QSettings) sont isolés dans un dossier temporaire et
// pointent vers le faux démon avant la construction du client : rien ne touche localhost:9091 ni ~/.config.
class TstClient : public QObject
{
    Q_OBJECT

    QTemporaryDir m_settingsDir;
    QTemporaryDir m_files;
    std::unique_ptr<FakeDaemon> d;
    std::unique_ptr<TransmissionClient> c;
    std::unique_ptr<QSignalSpy> notified;

    static QJsonObject torrent(int id, int status = 4, const QString &name = QString())
    {
        return {{"id", id}, {"name", name.isEmpty() ? QStringLiteral("t%1").arg(id) : name}, {"status", status},
                {"percentDone", 0.5}, {"addedDate", id}, {"error", 0}, {"queuePosition", id}};
    }

    void startClient()
    {
        QSettings s;
        s.clear();
        s.setValue("rpc/host", "127.0.0.1");
        s.setValue("rpc/port", int(d->port()));
        s.sync();
        c = std::make_unique<TransmissionClient>();
        notified = std::make_unique<QSignalSpy>(c.get(), &TransmissionClient::notify);
        // Premier tour de rafraîchissement terminé (liste, statistiques, réglages de session)
        QTRY_VERIFY(d->count("torrent-get") >= 1 && d->count("session-stats") >= 1 && d->count("session-get") >= 1);
        QTRY_VERIFY(c->connected());
        QTest::qWait(30);
        d->served.clear();
        notified->clear();
    }

    bool notifiedWith(const QString &text) const
    {
        for (const auto &args : *notified)
            if (args.first().toString().contains(text)) return true;
        return false;
    }

    QUrl writeFile(const QString &name, const QByteArray &content)
    {
        const QString path = m_files.filePath(name);
        QFile f(path);
        [&] { QVERIFY(f.open(QIODevice::WriteOnly)); }();
        f.write(content);
        f.close();
        return QUrl::fromLocalFile(path);
    }

    static const QByteArray kTorrent;

private slots:
    void initTestCase()
    {
        QVERIFY(m_settingsDir.isValid() && m_files.isValid());
        QCoreApplication::setOrganizationName("rivage-tests");
        QCoreApplication::setApplicationName("tst_client");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    }

    void init()
    {
        d = std::make_unique<FakeDaemon>();
        QVERIFY(d->listening());
    }

    void cleanup()
    {
        notified.reset();
        c.reset();
        d.reset();
    }

    // ─── Protocole ───
    void sessionHandshakeAndModel()
    {
        d->torrents = {torrent(1), torrent(2, 6)};
        startClient();
        QTRY_COMPARE(c->model()->rowCount(), 2);
        QCOMPARE(c->downloadDir(), QStringLiteral("/nonexistent-rivage-test"));
        QVERIFY(c->connected());
        // Sans jeton, le démon a répondu 409 ; les requêtes journalisées sont celles qui ont ensuite présenté le bon
        QVERIFY(d->conflicts > 0);
    }

    void actionErrorToast()
    {
        startClient();
        d->handlers["torrent-start"] = [](const QJsonObject &) { return FakeDaemon::fail("no such torrent"); };
        c->start(42);
        QTRY_VERIFY(notifiedWith("Erreur : no such torrent"));
    }

    void backgroundErrorsToastOnlyOnce()
    {
        startClient();
        bool failing = true;
        d->handlers["session-get"] = [&](const QJsonObject &a) {
            return failing ? FakeDaemon::fail("boom") : d->defaultReply("session-get", a);
        };
        auto refreshAndWait = [&] {
            const int before = d->count("session-get");
            c->refresh();
            QTRY_VERIFY(d->count("session-get") > before);
            QTest::qWait(30);
        };
        refreshAndWait(); refreshAndWait(); refreshAndWait();
        int toasts = 0;
        for (const auto &args : *notified) toasts += args.first().toString().contains("session-get");
        QCOMPARE(toasts, 1);

        failing = false;      // un succès réarme le signalement
        refreshAndWait();
        failing = true;
        refreshAndWait();
        toasts = 0;
        for (const auto &args : *notified) toasts += args.first().toString().contains("session-get");
        QCOMPARE(toasts, 2);
    }

    // ─── Retrait et annulation ───
    void removeOffersUndoAndUndoReAdds()
    {
        d->torrents = {torrent(5, 0)};   // en pause
        startClient();
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() == QJsonArray{5})
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{
                    {"magnetLink", "magnet:?xt=urn:btih:abc"}, {"torrentFile", ""}, {"downloadDir", "/dl"}, {"status", 0}}}}});
            return d->defaultReply("torrent-get", a);
        };
        QSignalSpy offered(c.get(), &TransmissionClient::undoOffered);

        c->remove(5);
        QTRY_COMPARE(offered.count(), 1);
        QVERIFY(c->undoAvailable());
        const int rm = d->find("torrent-remove");
        QVERIFY(rm >= 0);
        QCOMPARE(d->served.at(rm).args.value("delete-local-data").toBool(true), false);   // fichiers conservés

        c->undoTrash();
        QVERIFY(!c->undoAvailable());
        QTRY_VERIFY(d->find("torrent-add") >= 0);
        const QJsonObject add = d->served.at(d->find("torrent-add")).args;
        QCOMPARE(add.value("filename").toString(), QStringLiteral("magnet:?xt=urn:btih:abc"));
        QCOMPARE(add.value("download-dir").toString(), QStringLiteral("/dl"));
        QCOMPARE(add.value("paused").toBool(), true);   // il était en pause : il le reste
        QTRY_VERIFY(notifiedWith("Suppression annulée"));
    }

    void undoPrefersTheTorrentFileWhenReadable()
    {
        startClient();
        const QUrl file = writeFile("orig.torrent", kTorrent);
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() == QJsonArray{5})
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{
                    {"magnetLink", "magnet:?xt=urn:btih:abc"}, {"torrentFile", file.toLocalFile()},
                    {"downloadDir", "/dl"}, {"status", 4}}}}});
            return d->defaultReply("torrent-get", a);
        };
        QSignalSpy offered(c.get(), &TransmissionClient::undoOffered);
        c->remove(5);
        QTRY_COMPARE(offered.count(), 1);
        c->undoTrash();
        QTRY_VERIFY(d->find("torrent-add") >= 0);
        const QJsonObject add = d->served.at(d->find("torrent-add")).args;
        QCOMPARE(QByteArray::fromBase64(add.value("metainfo").toString().toLatin1()), kTorrent);
        QVERIFY(!add.contains("filename"));
        QCOMPARE(add.value("paused").toBool(), false);
    }

    void noUndoWithoutAnythingToReAdd()
    {
        startClient();
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.contains("ids"))
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{
                    {"magnetLink", ""}, {"torrentFile", ""}, {"downloadDir", "/dl"}, {"status", 4}}}}});
            return d->defaultReply("torrent-get", a);
        };
        QSignalSpy offered(c.get(), &TransmissionClient::undoOffered);
        c->remove(5);
        QTRY_VERIFY(notifiedWith("Torrent retiré"));
        QCOMPARE(offered.count(), 0);
        QVERIFY(!c->undoAvailable());
    }

    // ─── Ajout d'un .torrent ───
    void trashIsRefusedForARemoteDaemon()
    {
        startClient();
        const QString file = writeFile("keep.bin", "data").toLocalFile();
        c->setHost("nas.example");   // pas enregistré : seul compte l'hôte visé
        QVERIFY(!c->daemonIsLocal());
        c->removeAndTrash(5, m_files.path(), "keep.bin");
        QVERIFY(notifiedWith("démon local"));
        QVERIFY(QFileInfo::exists(file));
        QTest::qWait(50);
        QCOMPARE(d->find("torrent-remove"), -1);
    }

    void localHostDetection()
    {
        for (const char *h : {"localhost", "LocalHost", "127.0.0.1", "127.1.2.3", "::1", "[::1]", "foo.localhost", ""})
            QVERIFY2(TransmissionClient::isLocalHost(QString::fromLatin1(h)), h);
        for (const char *h : {"192.168.1.10", "10.0.0.2", "nas.example", "::ffff:192.168.1.1", "localhost.example.com"})
            QVERIFY2(!TransmissionClient::isLocalHost(QString::fromLatin1(h)), h);
    }

    void rejectsInvalidTorrentFiles()
    {
        startClient();
        QFile big(m_files.filePath("big.torrent"));
        QVERIFY(big.open(QIODevice::WriteOnly));
        QVERIFY(big.resize(17 * 1024 * 1024));
        big.close();
        const QList<QUrl> bad{
            QUrl::fromLocalFile(m_files.filePath("missing.torrent")),
            QUrl::fromLocalFile(m_files.path()),   // un dossier
            writeFile("text.torrent", "just some text, not bencode"),
            writeFile("noinfo.torrent", "d3:fooi1ee"),
            QUrl::fromLocalFile(big.fileName()),
            QUrl("https://example.org/a.torrent"),   // pas un fichier local
        };
        for (const QUrl &u : bad) {
            notified->clear();
            c->addTorrentFile(u);
            QCOMPARE(notified->count(), 1);          // erreur signalée tout de suite, sans réseau
        }
        QTest::qWait(50);
        QCOMPARE(d->count("torrent-add"), 0);
    }

    void pausedAddThenFilterThenStart()
    {
        startClient();
        const QUrl file = writeFile("ok.torrent", kTorrent);
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-added", QJsonObject{{"id", 7}, {"name", "T"}}}});
        };
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() == QJsonArray{7})
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{{"files", QJsonArray{
                    QJsonObject{{"name", "T/a.mkv"}}, QJsonObject{{"name", "T/a.nfo"}}}}}}}});
            return d->defaultReply("torrent-get", a);
        };

        c->addTorrentFile(file);
        QTRY_VERIFY(d->find("torrent-start") >= 0);

        // Ordre : ajout en pause → lecture des fichiers → décochage → démarrage. Rien ne démarre avant le tri.
        const int add = d->find("torrent-add");
        const int get = d->find("torrent-get", FakeDaemon::forId(7));
        const int set = d->find("torrent-set", FakeDaemon::forId(7));
        const int start = d->find("torrent-start", FakeDaemon::forId(7));
        QVERIFY(add >= 0 && get > add && set > get && start > set);
        QCOMPARE(d->served.at(add).args.value("paused").toBool(), true);
        QCOMPARE(d->served.at(set).args.value("files-unwanted").toArray(), QJsonArray{1});
        QVERIFY(notifiedWith("Torrent ajouté : T (1 fichier(s) ignoré(s))"));
    }

    void pausedAddStartsEvenWhenSortingFails()
    {
        startClient();
        const QUrl file = writeFile("ok.torrent", kTorrent);
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-added", QJsonObject{{"id", 7}, {"name", "T"}}}});
        };
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() == QJsonArray{7})
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{{"files", QJsonArray{
                    QJsonObject{{"name", "T/a.mkv"}}, QJsonObject{{"name", "T/a.nfo"}}}}}}}});
            return d->defaultReply("torrent-get", a);
        };
        d->handlers["torrent-set"] = [](const QJsonObject &) { return FakeDaemon::fail("nope"); };
        c->addTorrentFile(file);
        QTRY_VERIFY(d->find("torrent-start", FakeDaemon::forId(7)) >= 0);   // jamais laissé en pause
    }

    void pausedAddStartsDirectlyWhenNothingToIgnore()
    {
        startClient();
        const QUrl file = writeFile("ok.torrent", kTorrent);
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-added", QJsonObject{{"id", 7}, {"name", "T"}}}});
        };
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() == QJsonArray{7})
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{{"files", QJsonArray{
                    QJsonObject{{"name", "T/a.mkv"}}}}}}}});
            return d->defaultReply("torrent-get", a);
        };
        c->addTorrentFile(file);
        QTRY_VERIFY(d->find("torrent-start", FakeDaemon::forId(7)) >= 0);
        QCOMPARE(d->count("torrent-set"), 0);
    }

    void noPausedAddWhenIgnoringIsOff()
    {
        c.reset();
        startClient();
        c->setIgnoreEnabled(false);
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-added", QJsonObject{{"id", 7}, {"name", "T"}}}});
        };
        c->addTorrentFile(writeFile("ok.torrent", kTorrent));
        QTRY_VERIFY(d->find("torrent-add") >= 0);
        QVERIFY(!d->served.at(d->find("torrent-add")).args.contains("paused"));
        QTest::qWait(100);
        QCOMPARE(d->count("torrent-start"), 0);
    }

    void noPausedAddWhenDaemonDoesNotStartAddedTorrents()
    {
        d->sessionGet["start-added-torrents"] = false;   // on ne passe pas outre le réglage du démon
        startClient();
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-added", QJsonObject{{"id", 7}, {"name", "T"}}}});
        };
        c->addTorrentFile(writeFile("ok.torrent", kTorrent));
        QTRY_VERIFY(d->find("torrent-add") >= 0);
        QVERIFY(!d->served.at(d->find("torrent-add")).args.contains("paused"));
        QTest::qWait(100);
        QCOMPARE(d->count("torrent-start"), 0);
    }

    // ─── Magnet : démarre pour recevoir ses métadonnées, trié ensuite ; une requête en échec est retentée ───
    void magnetIsNotPausedAndIsSortedOnceMetadataArrive()
    {
        startClient();
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-added", QJsonObject{{"id", 8}, {"name", "M"}}}});
        };
        int filesRequests = 0;
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() == QJsonArray{8}) {
                ++filesRequests;
                if (filesRequests == 1) return FakeDaemon::fail("boom");           // échec : le tour suivant réessaie
                if (filesRequests == 2) return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{{"files", QJsonArray()}}}}});   // pas encore de métadonnées
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{{"files", QJsonArray{
                    QJsonObject{{"name", "M/a.mkv"}}, QJsonObject{{"name", "M/x.NFO"}}}}}}}});
            }
            return d->defaultReply("torrent-get", a);
        };
        c->addMagnet("  magnet:?xt=urn:btih:def  ");
        QTRY_VERIFY(d->find("torrent-add") >= 0);
        const QJsonObject add = d->served.at(d->find("torrent-add")).args;
        QCOMPARE(add.value("filename").toString(), QStringLiteral("magnet:?xt=urn:btih:def"));   // espaces retirés
        QVERIFY(!add.contains("paused"));
        // Bridé dès l'ajout, puis décoché + libéré dans une même requête une fois les métadonnées là
        const auto isThrottle = [](const QJsonObject &a) { return a.value("downloadLimited").toBool(); };
        QTRY_VERIFY_WITH_TIMEOUT(d->find("torrent-set", [](const QJsonObject &a) { return a.contains("files-unwanted"); }) >= 0, 6000);
        const int throttle = d->find("torrent-set", [&](const QJsonObject &a) { return FakeDaemon::forId(8)(a) && isThrottle(a); });
        const int sort = d->find("torrent-set", [](const QJsonObject &a) { return a.contains("files-unwanted"); });
        QVERIFY(throttle >= 0 && sort > throttle);
        QCOMPARE(d->served.at(throttle).args.value("downloadLimit").toInt(), 1);
        QCOMPARE(d->served.at(sort).args.value("files-unwanted").toArray(), QJsonArray{1});
        QCOMPARE(d->served.at(sort).args.value("downloadLimited").toBool(true), false);
        QCOMPARE(d->count("torrent-start"), 0);
    }

    void magnetWithNothingToIgnoreIsStillReleased()
    {
        startClient();
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-added", QJsonObject{{"id", 8}, {"name", "M"}, {"hashString", "abc"}}}});
        };
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() == QJsonArray{8})
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{{"files", QJsonArray{QJsonObject{{"name", "M/a.mkv"}}}}}}}});
            return d->defaultReply("torrent-get", a);
        };
        c->addMagnet("magnet:?xt=urn:btih:def");
        const auto released = [](const QJsonObject &a) { return a.contains("downloadLimited") && !a.value("downloadLimited").toBool(); };
        QTRY_VERIFY_WITH_TIMEOUT(d->find("torrent-set", released) >= 0, 6000);
        QVERIFY(!d->served.at(d->find("torrent-set", released)).args.contains("files-unwanted"));
        QVERIFY(QSettings().value("ignore/throttled").toStringList().isEmpty());
    }

    void staleThrottlesFromPreviousSessionAreReleased()
    {
        c.reset();
        {   // pas startClient() : il efface les réglages et le journal du premier tour, où la libération a lieu
            QSettings s;
            s.clear();
            s.setValue("rpc/host", "127.0.0.1");
            s.setValue("rpc/port", int(d->port()));
            s.setValue("ignore/throttled", QStringList{"deadbeef"});
            s.sync();
        }
        c = std::make_unique<TransmissionClient>();
        QTRY_VERIFY(d->find("torrent-set", [](const QJsonObject &a) {
            return a.value("ids").toArray() == QJsonArray{"deadbeef"} && !a.value("downloadLimited").toBool(true);
        }) >= 0);
        QTRY_VERIFY(QSettings().value("ignore/throttled").toStringList().isEmpty());
    }

    void emptyMagnetIsIgnored()
    {
        startClient();
        c->addMagnet("   ");
        QTest::qWait(50);
        QCOMPARE(d->count("torrent-add"), 0);
    }

    void duplicateTorrentIsReported()
    {
        startClient();
        d->handlers["torrent-add"] = [](const QJsonObject &) {
            return FakeDaemon::ok({{"torrent-duplicate", QJsonObject{{"id", 7}}}});
        };
        c->addMagnet("magnet:?xt=urn:btih:def");
        QTRY_VERIFY(notifiedWith("déjà dans la liste"));
        QCOMPARE(d->count("torrent-start"), 0);
    }

    // ─── Panneau de détails ───
    void detailsFetchOnlyWhatTheTabNeeds()
    {
        startClient();
        auto has = [](const QJsonObject &args, const char *field) {
            return args.value("fields").toArray().contains(QJsonValue(field));
        };
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.value("ids").toArray() != QJsonArray{3}) return d->defaultReply("torrent-get", a);
            QJsonObject t{{"peersConnected", 2}, {"trackerStats", QJsonArray{QJsonObject{{"id", 1}, {"host", "tracker.example"}}}}};
            if (has(a, "files")) {
                t["files"] = QJsonArray{QJsonObject{{"name", "T/a"}, {"length", 10}}, QJsonObject{{"name", "T/b"}, {"length", 20}}};
                t["hashString"] = "abc";
            }
            if (has(a, "fileStats"))
                t["fileStats"] = QJsonArray{QJsonObject{{"bytesCompleted", 1}, {"wanted", true}, {"priority", 0}},
                                            QJsonObject{{"bytesCompleted", 2}, {"wanted", false}, {"priority", 0}}};
            if (has(a, "peers"))
                t["peers"] = QJsonArray{QJsonObject{{"address", "1.2.3.4"}, {"port", 6881}, {"clientName", "X"}}};
            return FakeDaemon::ok({{"torrents", QJsonArray{t}}});
        };

        c->showDetails(3);
        QTRY_VERIFY(d->find("torrent-get", FakeDaemon::forId(3)) >= 0);
        QJsonObject first = d->served.at(d->find("torrent-get", FakeDaemon::forId(3))).args;
        QVERIFY(has(first, "files") && has(first, "hashString") && has(first, "fileStats"));   // lecture initiale + onglet Fichiers
        QVERIFY(!has(first, "peers"));
        QTRY_COMPARE(c->fileModel()->rowCount(), 2);
        QCOMPARE(c->trackerModel()->rowCount(), 1);
        QCOMPARE(c->details().value("fileCount").toInt(), 2);
        QCOMPARE(c->details().value("hashString").toString(), QStringLiteral("abc"));

        // Onglet Pairs : la liste des fichiers (statique) n'est plus redemandée, ni leur avancement
        d->served.clear();
        c->setDetailsTab(1);
        QTRY_VERIFY(d->find("torrent-get", FakeDaemon::forId(3)) >= 0);
        QJsonObject second = d->served.at(d->find("torrent-get", FakeDaemon::forId(3))).args;
        QVERIFY(has(second, "peers"));
        QVERIFY(!has(second, "files") && !has(second, "fileStats") && !has(second, "hashString"));
        QTRY_COMPARE(c->peerModel()->rowCount(), 1);

        // Onglet Infos : ni pairs ni fichiers
        d->served.clear();
        c->setDetailsTab(3);
        QTRY_VERIFY(d->find("torrent-get", FakeDaemon::forId(3)) >= 0);
        QJsonObject third = d->served.at(d->find("torrent-get", FakeDaemon::forId(3))).args;
        QVERIFY(!has(third, "peers") && !has(third, "fileStats") && !has(third, "files"));
        QVERIFY(has(third, "trackerStats"));

        c->closeDetails();
        QCOMPARE(c->detailsId(), -1);
        QCOMPARE(c->fileModel()->rowCount(), 0);
    }

    void detailsClosesWhenTheTorrentVanishes()
    {
        startClient();
        c->showDetails(99);   // le faux démon ne connaît pas ce torrent : liste vide
        QTRY_COMPARE(c->detailsId(), -1);
    }

    // ─── Réglages (item « Enregistrer ne vide plus la liste ») ───
    void saveSettingsKeepsTheListWhenTheDaemonIsTheSame()
    {
        d->torrents = {torrent(1)};
        startClient();
        QTRY_COMPARE(c->model()->rowCount(), 1);
        d->handlers["torrent-get"] = [&](const QJsonObject &a) {
            if (a.contains("ids"))
                return FakeDaemon::ok({{"torrents", QJsonArray{QJsonObject{{"peersConnected", 0}}}}});
            return d->defaultReply("torrent-get", a);
        };
        c->showDetails(1);
        QTRY_VERIFY(d->find("torrent-get", FakeDaemon::forId(1)) >= 0);

        c->setPassword("autre");   // identifiants modifiés, même démon
        c->saveSettings();
        QCOMPARE(c->model()->rowCount(), 1);   // pas de liste vide le temps du rafraîchissement
        QCOMPARE(c->detailsId(), 1);           // le panneau de détails reste ouvert

        c->saveSettings();                     // « Enregistrer » sans rien changer
        QCOMPARE(c->model()->rowCount(), 1);
        QCOMPARE(c->detailsId(), 1);
    }

    void saveSettingsSwitchingDaemonClearsTheList()
    {
        d->torrents = {torrent(1)};
        startClient();
        QTRY_COMPARE(c->model()->rowCount(), 1);
        c->showDetails(1);

        FakeDaemon other;
        QVERIFY(other.listening());
        other.torrents = {torrent(9)};
        c->setPort(other.port());
        c->saveSettings();
        QCOMPARE(c->model()->rowCount(), 0);   // la liste de l'ancien démon disparaît tout de suite
        QCOMPARE(c->detailsId(), -1);
        QTRY_COMPARE(c->model()->rowCount(), 1);
        QCOMPARE(c->model()->data(c->model()->index(0, 0), TorrentModel::IdRole).toInt(), 9);
    }
};

const QByteArray TstClient::kTorrent = "d8:announce3:foo4:infod6:lengthi1e4:name1:a12:piece lengthi16384e6:pieces20:01234567890123456789ee";

QTEST_GUILESS_MAIN(TstClient)
#include "tst_client.moc"
