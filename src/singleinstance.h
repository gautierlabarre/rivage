// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QStringList>

class QLocalServer;

// A single Rivage instance per session: a second launch (click on a magnet link, opening a
// .torrent, menu launcher) passes its arguments to the first one, which adds them and comes to the front.
// No desktop dependency: local socket in $XDG_RUNTIME_DIR, accessible to the user only.
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);

    // true: we are the first instance, we listen for the next ones.
    // false: an instance was already running and received `items`; we must quit.
    // `items`: magnet links / URLs, or files as absolute URLs (the caller's working directory no longer matters).
    bool claim(const QStringList &items);

signals:
    void received(const QStringList &items);   // another launch passed these items (may be empty)

private:
    QString socketPath() const;
    bool forward(const QStringList &items);
    void onNewConnection();

    QLocalServer *m_server = nullptr;
};
