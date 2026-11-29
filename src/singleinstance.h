// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QStringList>

class QLocalServer;

// Une seule instance de Rivage par session : un second lancement (clic sur un lien magnet, ouverture d'un
// .torrent, lanceur du menu) transmet ses arguments à la première, qui les ajoute et revient au premier plan.
// Sans dépendance au bureau : socket locale dans $XDG_RUNTIME_DIR, accessible à l'utilisateur seul.
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);

    // true : on est la première instance, on écoute les suivantes.
    // false : une instance tournait déjà et a reçu `items` ; il faut quitter.
    // `items` : liens magnet / URL, ou fichiers en URL absolue (le dossier courant de l'appelant ne compte plus).
    bool claim(const QStringList &items);

signals:
    void received(const QStringList &items);   // un autre lancement a transmis ces éléments (peut être vide)

private:
    QString socketPath() const;
    bool forward(const QStringList &items);
    void onNewConnection();

    QLocalServer *m_server = nullptr;
};
