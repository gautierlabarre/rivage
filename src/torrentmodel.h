// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "jsonlistmodel.h"

#include <QSortFilterProxyModel>

// Liste des torrents, mise à jour en place par id (voir JsonListModel). Les nouveaux passent en tête, les plus
// récents d'abord.
class TorrentModel : public JsonListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int downloadingCount READ downloadingCount NOTIFY countChanged)
    Q_PROPERTY(int seedingCount READ seedingCount NOTIFY countChanged)
    Q_PROPERTY(int pausedCount READ pausedCount NOTIFY countChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY countChanged)

public:
    // Statuts RPC de Transmission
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

    // Catégorie d'affichage d'un torrent : error / paused / checking / downloading / seeding
    static QString category(const QJsonObject &t);

signals:
    void countChanged();

protected:
    QString keyOf(const QJsonObject &item) const override;
    bool newItemsFirst() const override { return true; }
    void orderNewItems(QVector<QJsonObject> &fresh) const override;
    // Les compteurs par statut peuvent bouger même sans changement de taille
    void changed() override { emit countChanged(); }

private:
    int countIn(const QString &category) const;
};

// Filtre par catégorie (all / downloading / seeding / paused / error) et par nom.
// Trié selon la position dans la file d'attente de Transmission (égalité : par id).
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

    // Position dans la file du torrent affiché à la ligne `row` (-1 si hors liste)
    Q_INVOKABLE int queuePositionAt(int row) const;

signals:
    void categoryChanged();
    void searchChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    // Qt 6.10 remplace invalidateFilter() (déprécié) par begin/endFilterChange() autour du changement
    void beginFilterUpdate();
    void endFilterUpdate();

    QString m_category = QStringLiteral("all");
    QString m_search;
};
