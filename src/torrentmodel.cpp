// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "torrentmodel.h"

#include <algorithm>

TorrentModel::TorrentModel(QObject *parent) : JsonListModel(parent) {}

QString TorrentModel::keyOf(const QJsonObject &item) const
{
    return QString::number(item.value("id").toInt());
}

void TorrentModel::orderNewItems(QVector<QJsonObject> &fresh) const
{
    std::sort(fresh.begin(), fresh.end(), [](const QJsonObject &a, const QJsonObject &b) {
        const qint64 da = a.value("addedDate").toInteger(), db = b.value("addedDate").toInteger();
        return da != db ? da > db : a.value("id").toInt() > b.value("id").toInt();
    });
}

QString TorrentModel::category(const QJsonObject &t)
{
    if (t.value("error").toInt() != 0) return QStringLiteral("error");
    switch (t.value("status").toInt()) {
    case Stopped: return QStringLiteral("paused");
    case CheckWait: case Check: return QStringLiteral("checking");
    case DownloadWait: case Download: return QStringLiteral("downloading");
    default: return QStringLiteral("seeding");
    }
}

int TorrentModel::countIn(const QString &cat) const
{
    int n = 0;
    for (const auto &t : m_items)
        if (category(t) == cat) ++n;
    return n;
}

QVariant TorrentModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const QJsonObject &t = m_items.at(index.row());

    switch (role) {
    case IdRole: return t.value("id").toInt();
    case NameRole: return t.value("name").toString();
    case StatusRole: return t.value("status").toInt();
    case ProgressRole: {
        // Pendant la récupération des métadonnées d'un magnet, percentDone reste à 0
        const double metadata = t.value("metadataPercentComplete").toDouble(1.0);
        if (metadata < 1.0) return metadata;
        // Pendant une vérification, percentDone reste celui d'avant : l'avancement est dans recheckProgress
        if (t.value("status").toInt() == Check && t.contains("recheckProgress"))
            return t.value("recheckProgress").toDouble();
        return t.value("percentDone").toDouble();
    }
    case RateDownRole: return t.value("rateDownload").toInteger();
    case RateUpRole: return t.value("rateUpload").toInteger();
    case EtaRole: return t.value("eta").toInteger();
    case SizeRole: return t.value("sizeWhenDone").toInteger();
    case RatioRole: return t.value("uploadRatio").toDouble();
    case PeersRole: return t.value("peersConnected").toInt();
    case ErrorRole: return t.value("error").toInt();
    case ErrorStringRole: return t.value("errorString").toString();
    case CategoryRole: return category(t);
    case DownloadDirRole: return t.value("downloadDir").toString();
    case QueuePositionRole: return t.value("queuePosition").toInt();
    }
    return {};
}

QHash<int, QByteArray> TorrentModel::roleNames() const
{
    return {
        {IdRole, "torrentId"}, {NameRole, "name"}, {StatusRole, "status"},
        {ProgressRole, "progress"}, {RateDownRole, "rateDown"}, {RateUpRole, "rateUp"},
        {EtaRole, "eta"}, {SizeRole, "size"},
        {RatioRole, "ratio"}, {PeersRole, "peers"},
        {ErrorRole, "error"}, {ErrorStringRole, "errorString"},
        {CategoryRole, "category"},
        {DownloadDirRole, "downloadDir"}, {QueuePositionRole, "queuePosition"}
    };
}

// ---------------------------------------------------------------------------

TorrentFilter::TorrentFilter(QObject *parent) : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    setSortRole(TorrentModel::QueuePositionRole);
    sort(0, Qt::AscendingOrder);
}

int TorrentFilter::queuePositionAt(int row) const
{
    if (row < 0 || row >= rowCount()) return -1;
    return data(index(row, 0), TorrentModel::QueuePositionRole).toInt();
}

bool TorrentFilter::lessThan(const QModelIndex &l, const QModelIndex &r) const
{
    const int a = l.data(TorrentModel::QueuePositionRole).toInt();
    const int b = r.data(TorrentModel::QueuePositionRole).toInt();
    if (a != b) return a < b;
    return l.data(TorrentModel::IdRole).toInt() < r.data(TorrentModel::IdRole).toInt();
}

void TorrentFilter::beginFilterUpdate()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
#endif
}

void TorrentFilter::endFilterUpdate()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
}

void TorrentFilter::setCategory(const QString &c)
{
    if (c == m_category) return;
    beginFilterUpdate();
    m_category = c;
    endFilterUpdate();
    emit categoryChanged();
}

void TorrentFilter::setSearch(const QString &s)
{
    if (s == m_search) return;
    beginFilterUpdate();
    m_search = s;
    endFilterUpdate();
    emit searchChanged();
}

bool TorrentFilter::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    const QModelIndex idx = sourceModel()->index(row, 0, parent);
    if (!m_category.isEmpty() && m_category != QLatin1String("all")
        && idx.data(TorrentModel::CategoryRole).toString() != m_category)
        return false;
    if (!m_search.isEmpty()
        && !idx.data(TorrentModel::NameRole).toString().contains(m_search, Qt::CaseInsensitive))
        return false;
    return true;
}
