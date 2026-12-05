// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>

// List of JSON objects identified by a key. update() only does what is needed (remove what is gone,
// change in place what changed, insert what is new): the view thus keeps its scroll position and its
// animations across periodic refreshes. Subclasses say how to read the key and where
// new items go.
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
    // By default new items are appended, in the order received
    virtual bool newItemsFirst() const { return false; }
    virtual void orderNewItems(QVector<QJsonObject> &) const {}
    virtual void changed() {}   // after each update() or clear()

    QVector<QJsonObject> m_items;
};
