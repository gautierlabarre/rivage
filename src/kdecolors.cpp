// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kdecolors.h"

#include <QFileInfo>
#include <QMetaType>
#include <QSettings>
#include <QStandardPaths>

// QSettings renvoie "r,g,b" sous forme de QStringList (la virgule sépare les valeurs).
static QColor parseRgb(const QVariant &v)
{
    const QString s = v.metaType().id() == QMetaType::QStringList ? v.toStringList().join(QLatin1Char(','))
                                                                  : v.toString();
    const QStringList p = s.split(QLatin1Char(','));
    if (p.size() < 3) return {};
    bool okR, okG, okB;
    const int r = p[0].trimmed().toInt(&okR), g = p[1].trimmed().toInt(&okG), b = p[2].trimmed().toInt(&okB);
    return (okR && okG && okB) ? QColor(r, g, b) : QColor();
}

KdeColors::KdeColors(QObject *parent) : QObject(parent)
{
    m_path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals");

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(200);
    connect(&m_debounce, &QTimer::timeout, this, &KdeColors::reload);

    // KConfig remplace le fichier (écriture + rename) : on surveille aussi le dossier
    // et on ré-arme la surveillance du fichier à chaque événement.
    auto kick = [this] { rewatch(); m_debounce.start(); };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, kick);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, kick);
    m_watcher.addPath(QFileInfo(m_path).absolutePath());
    rewatch();
    reload();
}

void KdeColors::rewatch()
{
    if (QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path))
        m_watcher.addPath(m_path);
}

void KdeColors::reload()
{
    QSettings s(m_path, QSettings::IniFormat);
    const QColor accent   = parseRgb(s.value(QStringLiteral("General/AccentColor")));
    const QColor positive = parseRgb(s.value(QStringLiteral("Colors:View/ForegroundPositive")));
    const QColor negative = parseRgb(s.value(QStringLiteral("Colors:View/ForegroundNegative")));
    const QColor neutral  = parseRgb(s.value(QStringLiteral("Colors:View/ForegroundNeutral")));
    const QColor link     = parseRgb(s.value(QStringLiteral("Colors:View/ForegroundLink")));

    if (accent == m_accent && positive == m_positive && negative == m_negative
        && neutral == m_neutral && link == m_link)
        return;
    m_accent = accent; m_positive = positive; m_negative = negative; m_neutral = neutral; m_link = link;
    emit changed();
}
