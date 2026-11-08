#include "torrentmodel.h"

#include <QHash>
#include <QSet>

TorrentModel::TorrentModel(QObject *parent) : QAbstractListModel(parent) {}

int TorrentModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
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

QVariant TorrentModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const QJsonObject &t = m_items.at(index.row());
    const qint64 sizeWhenDone = t.value("sizeWhenDone").toInteger();

    switch (role) {
    case IdRole: return t.value("id").toInt();
    case NameRole: return t.value("name").toString();
    case StatusRole: return t.value("status").toInt();
    case ProgressRole:
        // Pendant la récupération des métadonnées d'un magnet, percentDone reste à 0
        return t.value("metadataPercentComplete").toDouble(1.0) < 1.0
                   ? t.value("metadataPercentComplete").toDouble()
                   : t.value("percentDone").toDouble();
    case RateDownRole: return t.value("rateDownload").toInteger();
    case RateUpRole: return t.value("rateUpload").toInteger();
    case EtaRole: return t.value("eta").toInteger();
    case SizeRole: return sizeWhenDone;
    case DoneRole: return sizeWhenDone - t.value("leftUntilDone").toInteger();
    case UploadedRole: return t.value("uploadedEver").toInteger();
    case RatioRole: return t.value("uploadRatio").toDouble();
    case PeersRole: return t.value("peersConnected").toInt();
    case ErrorRole: return t.value("error").toInt();
    case ErrorStringRole: return t.value("errorString").toString();
    case AddedRole: return t.value("addedDate").toInteger();
    case CategoryRole: return category(t);
    case DownloadDirRole: return t.value("downloadDir").toString();
    }
    return {};
}

QHash<int, QByteArray> TorrentModel::roleNames() const
{
    return {
        {IdRole, "torrentId"}, {NameRole, "name"}, {StatusRole, "status"},
        {ProgressRole, "progress"}, {RateDownRole, "rateDown"}, {RateUpRole, "rateUp"},
        {EtaRole, "eta"}, {SizeRole, "size"}, {DoneRole, "done"},
        {UploadedRole, "uploaded"}, {RatioRole, "ratio"}, {PeersRole, "peers"},
        {ErrorRole, "error"}, {ErrorStringRole, "errorString"},
        {AddedRole, "added"}, {CategoryRole, "category"},
        {DownloadDirRole, "downloadDir"}
    };
}

void TorrentModel::update(const QJsonArray &torrents)
{
    QHash<int, QJsonObject> incoming;
    for (const auto &v : torrents) {
        const QJsonObject o = v.toObject();
        incoming.insert(o.value("id").toInt(), o);
    }

    const int before = m_items.size();

    // 1. Retirer ceux qui ont disparu
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (!incoming.contains(m_items.at(i).value("id").toInt())) {
            beginRemoveRows({}, i, i);
            m_items.removeAt(i);
            endRemoveRows();
        }
    }

    // 2. Mettre à jour ceux qui existent
    QSet<int> known;
    for (int i = 0; i < m_items.size(); ++i) {
        const int id = m_items.at(i).value("id").toInt();
        known.insert(id);
        const QJsonObject &n = incoming.value(id);
        if (n != m_items.at(i)) {
            m_items[i] = n;
            emit dataChanged(index(i), index(i));
        }
    }

    // 3. Ajouter les nouveaux en tête (les plus récents d'abord)
    QVector<QJsonObject> fresh;
    for (auto it = incoming.cbegin(); it != incoming.cend(); ++it)
        if (!known.contains(it.key())) fresh.append(it.value());
    std::sort(fresh.begin(), fresh.end(), [](const QJsonObject &a, const QJsonObject &b) {
        const qint64 da = a.value("addedDate").toInteger(), db = b.value("addedDate").toInteger();
        return da != db ? da > db : a.value("id").toInt() > b.value("id").toInt();
    });
    if (!fresh.isEmpty()) {
        beginInsertRows({}, 0, fresh.size() - 1);
        for (int i = fresh.size() - 1; i >= 0; --i) m_items.prepend(fresh.at(i));
        endInsertRows();
    }

    Q_UNUSED(before)
    // Les compteurs par statut peuvent bouger même sans changement de taille
    emit countChanged();
}

void TorrentModel::clear()
{
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

int TorrentModel::downloadingCount() const
{
    int n = 0;
    for (const auto &t : m_items) if (category(t) == QLatin1String("downloading")) ++n;
    return n;
}

int TorrentModel::seedingCount() const
{
    int n = 0;
    for (const auto &t : m_items) if (category(t) == QLatin1String("seeding")) ++n;
    return n;
}

int TorrentModel::pausedCount() const
{
    int n = 0;
    for (const auto &t : m_items) if (category(t) == QLatin1String("paused")) ++n;
    return n;
}

int TorrentModel::errorCount() const
{
    int n = 0;
    for (const auto &t : m_items) if (category(t) == QLatin1String("error")) ++n;
    return n;
}

// ---------------------------------------------------------------------------

TorrentFilter::TorrentFilter(QObject *parent) : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
}

void TorrentFilter::setCategory(const QString &c)
{
    if (c == m_category) return;
    m_category = c;
    invalidateFilter();
    emit categoryChanged();
}

void TorrentFilter::setSearch(const QString &s)
{
    if (s == m_search) return;
    m_search = s;
    invalidateFilter();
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
