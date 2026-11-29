// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>

#include "jsonmodel.h"
#include "torrentmodel.h"

static QJsonObject torrent(int id, int status, qint64 added, double percent = 0.5, int error = 0, int queue = 0,
                           const QString &name = QString())
{
    return {{"id", id}, {"name", name.isEmpty() ? QStringLiteral("torrent %1").arg(id) : name}, {"status", status},
            {"percentDone", percent}, {"addedDate", added}, {"error", error}, {"queuePosition", queue}};
}

class TstModels : public QObject
{
    Q_OBJECT

    static QList<int> ids(const QAbstractItemModel &m)
    {
        QList<int> out;
        for (int i = 0; i < m.rowCount(); ++i) out << m.data(m.index(i, 0), TorrentModel::IdRole).toInt();
        return out;
    }

private slots:
    // ─── TorrentModel ───
    void newTorrentsComeFirstNewestFirst()
    {
        TorrentModel m;
        m.update({torrent(1, 4, 100), torrent(2, 4, 300), torrent(3, 4, 200)});
        QCOMPARE(ids(m), (QList<int>{2, 3, 1}));
        // Un nouveau, plus récent, passe en tête sans toucher aux autres
        QSignalSpy inserted(&m, &QAbstractItemModel::rowsInserted);
        m.update({torrent(1, 4, 100), torrent(2, 4, 300), torrent(3, 4, 200), torrent(4, 4, 400)});
        QCOMPARE(ids(m), (QList<int>{4, 2, 3, 1}));
        QCOMPARE(inserted.count(), 1);
    }

    void updatesInPlaceAndOnlyWhatChanged()
    {
        TorrentModel m;
        m.update({torrent(1, 4, 100, 0.1), torrent(2, 4, 200, 0.2)});
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        QSignalSpy removed(&m, &QAbstractItemModel::rowsRemoved);
        QSignalSpy counts(&m, &TorrentModel::countChanged);

        m.update({torrent(1, 4, 100, 0.1), torrent(2, 4, 200, 0.2)});   // rien de neuf
        QCOMPARE(changed.count(), 0);
        QCOMPARE(counts.count(), 1);   // les compteurs sont recalculés à chaque mise à jour

        m.update({torrent(1, 4, 100, 0.1), torrent(2, 4, 200, 0.9)});   // un seul a bougé
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().first().toModelIndex().row(), 0);      // id 2 est en tête (le plus récent)

        m.update({torrent(2, 4, 200, 0.9)});                             // id 1 a disparu
        QCOMPARE(removed.count(), 1);
        QCOMPARE(ids(m), (QList<int>{2}));
    }

    void categories()
    {
        QCOMPARE(TorrentModel::category(torrent(1, 0, 0)), QStringLiteral("paused"));
        QCOMPARE(TorrentModel::category(torrent(1, 1, 0)), QStringLiteral("checking"));
        QCOMPARE(TorrentModel::category(torrent(1, 2, 0)), QStringLiteral("checking"));
        QCOMPARE(TorrentModel::category(torrent(1, 3, 0)), QStringLiteral("downloading"));
        QCOMPARE(TorrentModel::category(torrent(1, 4, 0)), QStringLiteral("downloading"));
        QCOMPARE(TorrentModel::category(torrent(1, 5, 0)), QStringLiteral("seeding"));
        QCOMPARE(TorrentModel::category(torrent(1, 6, 0)), QStringLiteral("seeding"));
        // Une erreur prime sur le statut, même si le torrent tourne encore (erreur de tracker)
        QCOMPARE(TorrentModel::category(torrent(1, 6, 0, 1.0, 2)), QStringLiteral("error"));
    }

    void counters()
    {
        TorrentModel m;
        m.update({torrent(1, 4, 1), torrent(2, 3, 2), torrent(3, 6, 3), torrent(4, 0, 4), torrent(5, 6, 5, 1.0, 2)});
        QCOMPARE(m.rowCount(), 5);
        QCOMPARE(m.downloadingCount(), 2);
        QCOMPARE(m.seedingCount(), 1);
        QCOMPARE(m.pausedCount(), 1);
        QCOMPARE(m.errorCount(), 1);
    }

    void progressDependsOnState()
    {
        TorrentModel m;
        QJsonObject downloading = torrent(1, 4, 1, 0.42);
        QJsonObject checking = torrent(2, 2, 2, 0.9);
        checking["recheckProgress"] = 0.25;
        QJsonObject magnet = torrent(3, 4, 3, 0.0);
        magnet["metadataPercentComplete"] = 0.6;
        QJsonObject waiting = torrent(4, 1, 4, 0.9);   // en attente de vérification : pas encore de recheckProgress utile
        waiting["recheckProgress"] = 0.0;
        m.update({downloading, checking, magnet, waiting});

        auto progress = [&](int id) {
            for (int i = 0; i < m.rowCount(); ++i)
                if (m.data(m.index(i, 0), TorrentModel::IdRole).toInt() == id)
                    return m.data(m.index(i, 0), TorrentModel::ProgressRole).toDouble();
            return -1.0;
        };
        QCOMPARE(progress(1), 0.42);
        QCOMPARE(progress(2), 0.25);   // pendant la vérification : recheckProgress
        QCOMPARE(progress(3), 0.6);    // magnet sans métadonnées : metadataPercentComplete
        QCOMPARE(progress(4), 0.9);    // en attente de vérification : percentDone
    }

    void clearEmitsOnceAndIsNoOpWhenEmpty()
    {
        TorrentModel m;
        QSignalSpy reset(&m, &QAbstractItemModel::modelReset);
        QSignalSpy counts(&m, &TorrentModel::countChanged);
        m.clear();
        QCOMPARE(reset.count(), 0);
        m.update({torrent(1, 4, 1)});
        counts.clear();
        m.clear();
        QCOMPARE(reset.count(), 1);
        QCOMPARE(counts.count(), 1);
        QCOMPARE(m.rowCount(), 0);
    }

    // ─── JsonModel ───
    void jsonModelAppendsInReceivedOrderAndKeepsKeys()
    {
        JsonModel m({"fileIndex", "path", "wanted"}, "fileIndex");
        QCOMPARE(m.roleNames().size(), 3);
        auto file = [](int i, const QString &p, bool w) { return QJsonObject{{"fileIndex", i}, {"path", p}, {"wanted", w}}; };

        m.update({file(2, "c", true), file(0, "a", true), file(1, "b", true)});
        QCOMPARE(m.rowCount(), 3);
        const int path = Qt::UserRole + 2;
        QCOMPARE(m.data(m.index(0, 0), path).toString(), QStringLiteral("c"));   // l'ordre reçu est conservé

        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        QSignalSpy inserted(&m, &QAbstractItemModel::rowsInserted);
        m.update({file(2, "c", true), file(0, "a", false), file(1, "b", true), file(3, "d", true)});
        QCOMPARE(changed.count(), 1);                                            // seul « a » a changé (case décochée)
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(m.data(m.index(3, 0), path).toString(), QStringLiteral("d"));  // le nouveau arrive en fin de liste
    }

    void jsonModelClear()
    {
        JsonModel m({"k"}, "k");
        m.update({QJsonObject{{"k", 1}}});
        QCOMPARE(m.rowCount(), 1);
        m.clear();
        QCOMPARE(m.rowCount(), 0);
    }

    // ─── TorrentFilter ───
    void filterByCategoryAndSearch()
    {
        TorrentModel m;
        m.update({torrent(1, 4, 1, 0.5, 0, 0, "Ubuntu ISO"), torrent(2, 6, 2, 1.0, 0, 1, "Debian ISO"),
                  torrent(3, 0, 3, 0.1, 0, 2, "Movie"), torrent(4, 6, 4, 1.0, 2, 3, "Broken")});
        TorrentFilter f;
        f.setSourceModel(&m);
        QCOMPARE(f.rowCount(), 4);

        f.setCategory("seeding");
        QCOMPARE(f.rowCount(), 1);                       // « Broken » est en erreur, pas en partage
        f.setCategory("error");
        QCOMPARE(f.rowCount(), 1);
        f.setCategory("all");
        f.setSearch("iso");                              // sans tenir compte de la casse
        QCOMPARE(f.rowCount(), 2);
        f.setCategory("downloading");
        QCOMPARE(f.rowCount(), 1);
    }

    void filterSortsByQueuePositionThenId()
    {
        TorrentModel m;
        m.update({torrent(1, 4, 1, 0.5, 0, 2), torrent(2, 4, 2, 0.5, 0, 0), torrent(3, 4, 3, 0.5, 0, 0), torrent(4, 4, 4, 0.5, 0, 1)});
        TorrentFilter f;
        f.setSourceModel(&m);
        QList<int> order;
        for (int i = 0; i < f.rowCount(); ++i) order << f.data(f.index(i, 0), TorrentModel::IdRole).toInt();
        QCOMPARE(order, (QList<int>{2, 3, 4, 1}));
        QCOMPARE(f.queuePositionAt(2), 1);
        QCOMPARE(f.queuePositionAt(9), -1);
    }
};

QTEST_MAIN(TstModels)
#include "tst_models.moc"
