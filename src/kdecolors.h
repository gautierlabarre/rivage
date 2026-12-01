// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

// Couleurs sémantiques du schéma KDE actif (kdeglobals) que QPalette n'expose pas :
// accent, positif (vert), négatif (rouge), neutre (orange), lien.
// Rechargées automatiquement quand le schéma de couleurs change.
// Hors KDE (fichier absent) les couleurs sont invalides : Theme.qml prend alors ses valeurs par défaut.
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
