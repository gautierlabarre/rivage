// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "jsonlistmodel.h"

#include <QHash>
#include <QSet>
#include <QStringList>

int JsonListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

void JsonListModel::update(const QJsonArray &items)
{
    QHash<QString, QJsonObject> incoming;
    QStringList order;
    for (const auto &v : items) {
        const QJsonObject o = v.toObject();
        const QString k = keyOf(o);
        if (!incoming.contains(k)) order.append(k);
        incoming.insert(k, o);
    }

    // 1. Retirer ceux qui ont disparu
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (!incoming.contains(keyOf(m_items.at(i)))) {
            beginRemoveRows({}, i, i);
            m_items.removeAt(i);
            endRemoveRows();
        }
    }

    // 2. Mettre à jour ceux qui existent
    QSet<QString> known;
    for (int i = 0; i < m_items.size(); ++i) {
        const QString k = keyOf(m_items.at(i));
        known.insert(k);
        const QJsonObject n = incoming.value(k);
        if (n != m_items.at(i)) {
            m_items[i] = n;
            emit dataChanged(index(i), index(i));
        }
    }

    // 3. Ajouter les nouveaux
    QVector<QJsonObject> fresh;
    for (const QString &k : std::as_const(order))
        if (!known.contains(k)) fresh.append(incoming.value(k));
    orderNewItems(fresh);
    if (!fresh.isEmpty()) {
        const int first = newItemsFirst() ? 0 : m_items.size();
        beginInsertRows({}, first, first + fresh.size() - 1);
        if (first == 0) {
            fresh += m_items;
            m_items = fresh;
        } else {
            m_items += fresh;
        }
        endInsertRows();
    }

    changed();
}

void JsonListModel::clear()
{
    if (m_items.isEmpty()) return;
    beginResetModel();
    m_items.clear();
    endResetModel();
    changed();
}
