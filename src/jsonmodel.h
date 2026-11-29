// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "jsonlistmodel.h"

#include <QStringList>

// Liste générique d'objets JSON : un rôle QML par champ déclaré (fichiers, pairs, trackers du panneau de détails).
// Les nouveaux arrivent en fin de liste, dans l'ordre reçu.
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
