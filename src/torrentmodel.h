// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "jsonlistmodel.h"

#include <QSortFilterProxyModel>

// List of torrents, updated in place by id (see JsonListModel). New ones go on top, the most
// recent first.
class TorrentModel : public JsonListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int downloadingCount READ downloadingCount NOTIFY countChanged)
    Q_PROPERTY(int seedingCount READ seedingCount NOTIFY countChanged)
    Q_PROPERTY(int pausedCount READ pausedCount NOTIFY countChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY countChanged)

public:
    // Transmission RPC statuses
    enum Status { Stopped = 0, CheckWait = 1, Check = 2, DownloadWait = 3,
                  Download = 4, SeedWait = 5, Seed = 6 };
    Q_ENUM(Status)

    enum Roles {
        IdRole = Qt::UserRole + 1, NameRole, StatusRole, ProgressRole,
        RateDownRole, RateUpRole, EtaRole, SizeRole,
        RatioRole, PeersRole, ErrorRole, ErrorStringRole, CategoryRole, DownloadDirRole,
        QueuePositionRole
    };

    explicit TorrentModel(QObject *parent = nullptr);

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int downloadingCount() const { return countIn(QStringLiteral("downloading")); }
    int seedingCount() const { return countIn(QStringLiteral("seeding")); }
    int pausedCount() const { return countIn(QStringLiteral("paused")); }
    int errorCount() const { return countIn(QStringLiteral("error")); }

    // Display category of a torrent: error / paused / checking / downloading / seeding
    static QString category(const QJsonObject &t);

signals:
    void countChanged();

protected:
    QString keyOf(const QJsonObject &item) const override;
    bool newItemsFirst() const override { return true; }
    void orderNewItems(QVector<QJsonObject> &fresh) const override;
    // Per-status counters can change even when the size does not
    void changed() override { emit countChanged(); }

private:
    int countIn(const QString &category) const;
};

// Filter by category (all / downloading / seeding / paused / error) and by name.
// Sorted by position in Transmission's queue (tie: by id).
class TorrentFilter : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)

public:
    explicit TorrentFilter(QObject *parent = nullptr);
    QString category() const { return m_category; }
    void setCategory(const QString &c);
    QString search() const { return m_search; }
    void setSearch(const QString &s);

    // Queue position of the torrent shown at row `row` (-1 if not in the list)
    Q_INVOKABLE int queuePositionAt(int row) const;

signals:
    void categoryChanged();
    void searchChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    // Qt 6.10 replaces invalidateFilter() (deprecated) with begin/endFilterChange() around the change
    void beginFilterUpdate();
    void endFilterUpdate();

    QString m_category = QStringLiteral("all");
    QString m_search;
};
