// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ignorerules.h"

IgnoreRules::IgnoreRules(const QString &patterns)
{
    const QStringList parts = patterns.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    for (const QString &p : parts)
        // NonPath : « * » traverse aussi les « / » (« Sample/* » couvre les sous-dossiers)
        m_rules.append({QRegularExpression(QRegularExpression::wildcardToRegularExpression(
                                               p, QRegularExpression::NonPathWildcardConversion),
                                           QRegularExpression::CaseInsensitiveOption),
                        p.contains(QLatin1Char('/'))});
}

QList<int> IgnoreRules::unwanted(const QStringList &paths) const
{
    QList<int> out;
    for (int i = 0; i < paths.size(); ++i) {
        const QString &path = paths.at(i);
        const QString base = path.section(QLatin1Char('/'), -1);
        const QString rel = path.contains(QLatin1Char('/')) ? path.section(QLatin1Char('/'), 1) : path;
        for (const Rule &r : m_rules) {
            if (r.re.match(r.onPath ? rel : base).hasMatch()) { out.append(i); break; }
        }
    }
    if (out.size() == paths.size())
        return {};
    return out;
}
