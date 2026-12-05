// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

// Semantic colours of the active KDE scheme (kdeglobals) that QPalette does not expose:
// accent, positive (green), negative (red), neutral (orange), link.
// Reloaded automatically when the colour scheme changes.
// Outside KDE (file missing) the colours are invalid: Theme.qml then uses its default values.
class KdeColors : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QColor accent   READ accent   NOTIFY changed)
    Q_PROPERTY(QColor positive READ positive NOTIFY changed)
    Q_PROPERTY(QColor negative READ negative NOTIFY changed)
    Q_PROPERTY(QColor neutral  READ neutral  NOTIFY changed)
    Q_PROPERTY(QColor link     READ link     NOTIFY changed)

public:
    explicit KdeColors(QObject *parent = nullptr);

    QColor accent() const { return m_accent; }
    QColor positive() const { return m_positive; }
    QColor negative() const { return m_negative; }
    QColor neutral() const { return m_neutral; }
    QColor link() const { return m_link; }

signals:
    void changed();

private:
    void rewatch();
    void reload();

    QString m_path;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QColor m_accent, m_positive, m_negative, m_neutral, m_link;
};
