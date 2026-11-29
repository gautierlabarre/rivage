// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

// Fichiers à décocher automatiquement à l'ajout d'un torrent. Les motifs viennent de l'utilisateur
// (« * » et « ? », séparés par des espaces, virgules ou points-virgules, sans tenir compte de la casse).
// Un motif sans « / » vise le nom du fichier seul ; avec « / », le chemin dans le torrent, dossier racine exclu
// (Transmission le donne préfixé du nom du torrent : « Film/Sample/a.mkv » -> « Sample/a.mkv »).
class IgnoreRules
{
public:
    explicit IgnoreRules(const QString &patterns);

    bool isEmpty() const { return m_rules.isEmpty(); }

    // Indices des fichiers à décocher, parmi les chemins tels que Transmission les donne.
    // Vide si aucun ne correspond, ou si tous correspondraient (ex. un torrent qui ne contient qu'un .nfo) :
    // dans ce cas on n'y touche pas.
    QList<int> unwanted(const QStringList &paths) const;

private:
    struct Rule {
        QRegularExpression re;
        bool onPath;   // le motif contient « / » : il vise le chemin dans le torrent plutôt que le nom du fichier
    };
    QList<Rule> m_rules;
};
