// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "jsonmodel.h"

JsonModel::JsonModel(const QStringList &fields, const QString &keyField, QObject *parent)
    : JsonListModel(parent), m_fields(fields), m_keyField(keyField)
{
}

QVariant JsonModel::data(const QModelIndex &index, int role) const
{
    const int f = role - Qt::UserRole - 1;
    if (!index.isValid() || index.row() >= m_items.size() || f < 0 || f >= m_fields.size())
        return {};
    return m_items.at(index.row()).value(m_fields.at(f)).toVariant();
}

QHash<int, QByteArray> JsonModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    for (int i = 0; i < m_fields.size(); ++i)
        roles.insert(Qt::UserRole + 1 + i, m_fields.at(i).toUtf8());
    return roles;
}

QString JsonModel::keyOf(const QJsonObject &item) const
{
    return item.value(m_keyField).toVariant().toString();
}
