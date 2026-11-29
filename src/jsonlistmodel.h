// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>

// Liste d'objets JSON identifiés par une clé. update() ne fait que le strict nécessaire (retirer ce qui a disparu,
// modifier sur place ce qui a changé, insérer le nouveau) : la vue garde ainsi sa position de défilement et ses
// animations lors des rafraîchissements périodiques. Les classes filles disent comment lire la clé et où
// arrivent les nouveaux.
class JsonListModel : public QAbstractListModel
{
    Q_OBJECT

public:
    explicit JsonListModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    int rowCount(const QModelIndex &parent = {}) const override;

    void update(const QJsonArray &items);
    void clear();

protected:
    virtual QString keyOf(const QJsonObject &item) const = 0;
    // Par défaut les nouveaux sont ajoutés en fin de liste, dans l'ordre reçu
    virtual bool newItemsFirst() const { return false; }
    virtual void orderNewItems(QVector<QJsonObject> &) const {}
    virtual void changed() {}   // après chaque update() ou clear()

    QVector<QJsonObject> m_items;
};
