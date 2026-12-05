// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "jsonlistmodel.h"

#include <QStringList>

// Generic list of JSON objects: one QML role per declared field (files, peers, trackers of the details panel).
// New items are appended, in the order received.
class JsonModel : public JsonListModel
{
    Q_OBJECT

public:
    JsonModel(const QStringList &fields, const QString &keyField, QObject *parent = nullptr);

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

protected:
    QString keyOf(const QJsonObject &item) const override;

private:
    QStringList m_fields;
    QString m_keyField;
};
