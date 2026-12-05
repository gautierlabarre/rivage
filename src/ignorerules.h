// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

// Files to uncheck automatically when a torrent is added. Patterns come from the user
// ("*" and "?", separated by spaces, commas or semicolons, case-insensitive).
// A pattern without "/" targets the file name only; with "/", the path inside the torrent, root folder excluded
// (Transmission prefixes it with the torrent name: "Film/Sample/a.mkv" -> "Sample/a.mkv").
class IgnoreRules
{
public:
    explicit IgnoreRules(const QString &patterns);

    bool isEmpty() const { return m_rules.isEmpty(); }

    // Indices of the files to uncheck, among the paths as Transmission gives them.
    // Empty if none matches, or if all of them would (e.g. a torrent that only holds a .nfo):
    // in that case nothing is touched.
    QList<int> unwanted(const QStringList &paths) const;

private:
    struct Rule {
        QRegularExpression re;
        bool onPath;   // the pattern contains "/": it targets the path inside the torrent rather than the file name
    };
    QList<Rule> m_rules;
};
