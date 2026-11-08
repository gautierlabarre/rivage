#pragma once

#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>

// Liste des torrents, mise à jour en place par id pour garder
// les animations et la position de défilement stables dans la vue.
class TorrentModel : public QAbstractListModel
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
        RateDownRole, RateUpRole, EtaRole, SizeRole, DoneRole, UploadedRole,
        RatioRole, PeersRole, ErrorRole, ErrorStringRole, AddedRole, CategoryRole, DownloadDirRole
    };

    explicit TorrentModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void update(const QJsonArray &torrents);
    void clear();

    int downloadingCount() const;
    int seedingCount() const;
    int pausedCount() const;
    int errorCount() const;

signals:
    void countChanged();

private:
    static QString category(const QJsonObject &t);
    QVector<QJsonObject> m_items;
};

// Filtre par catégorie (all / downloading / seeding / paused / error) et par nom.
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

signals:
    void categoryChanged();
    void searchChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    QString m_category = QStringLiteral("all");
    QString m_search;
};
