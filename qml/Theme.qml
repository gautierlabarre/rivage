// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

pragma Singleton
import QtQuick
import Rivage.Backend

// ─────────────────────────────────────────────────────────────
//  Plus aucune couleur en dur : tout vient du thème du bureau.
//  - fonds / textes / sélection : palette Qt (SystemPalette), suit le schéma KDE en direct
//  - accent, positif, négatif, lien : kdeglobals via KdeColors (si KDE), sinon valeurs par défaut
//  Ce fichier ne garde que la typo, les formes et les calculs dérivés.
// ─────────────────────────────────────────────────────────────
QtObject {
    id: root

    readonly property SystemPalette pal: SystemPalette { colorGroup: SystemPalette.Active }

    function mix(a, b, t) {
        return Qt.rgba(a.r * (1 - t) + b.r * t, a.g * (1 - t) + b.g * t, a.b * (1 - t) + b.b * t, 1)
    }
    // Texte lisible (noir ou blanc) posé sur la couleur c
    function contrast(c) {
        return (0.299 * c.r + 0.587 * c.g + 0.114 * c.b) > 0.6 ? "#1a1a1a" : "#ffffff"
    }

    readonly property bool dark: (0.299 * pal.window.r + 0.587 * pal.window.g + 0.114 * pal.window.b) < 0.5

    // Fonds (comme Dolphin : barre sur « Window », liste sur « View »)
    readonly property color window:       pal.window
    readonly property color surface:      pal.base
    readonly property color surfaceHover: mix(pal.base, pal.text, 0.07)
    readonly property color border:       mix(pal.window, pal.windowText, 0.16)
    readonly property color separator:    mix(pal.base, pal.text, 0.10)
    readonly property color segment:      pal.button

    // Texte
    readonly property color text:      pal.windowText
    readonly property color textMuted: mix(pal.window, pal.windowText, 0.66)
    readonly property color textFaint: mix(pal.window, pal.windowText, 0.46)

    // Accent et états
    readonly property color accent: KdeColors.accent.valid ? KdeColors.accent : pal.highlight
    readonly property color accentText: contrast(accent)
    // Accent éclairci (fond sombre) ou assombri (fond clair) pour rester lisible comme texte
    readonly property color accentLegible: mix(accent, dark ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(0, 0, 0, 1), 0.28)
    readonly property color download: accent
    readonly property color seed:     KdeColors.positive.valid ? KdeColors.positive : (dark ? "#50aa5f" : "#1d9a50")
    readonly property color error:    KdeColors.negative.valid ? KdeColors.negative : (dark ? "#d64b52" : "#da4453")
    readonly property color checking: KdeColors.link.valid     ? KdeColors.link     : (dark ? "#5aaaf0" : "#1d99f3")
    readonly property color paused:   textMuted

    // Typo : police du bureau, mono pour les chiffres
    readonly property string fontFamily: Qt.application.font.family || "sans-serif"
    // Première police à chasse fixe installée (Qt ne lit pas « A, B, C » comme une liste de repli : il retombait
    // sur la police par défaut même quand Hack était là)
    readonly property string monoFamily: {
        const installed = Qt.fontFamilies()
        for (const family of ["JetBrains Mono", "Hack", "DejaVu Sans Mono"])
            if (installed.indexOf(family) >= 0) return family
        return "monospace"
    }
    readonly property int    fontSize:   13
    readonly property int    fontSmall:  11
    readonly property int    fontBig:    38

    // Formes
    readonly property int radius:      10
    readonly property int radiusSmall: 6
    readonly property int spacing:     12
    readonly property int controlHeight: 36
    readonly property int sideMargin:  14

    // Couleur d'un état quand elle sert à écrire du texte
    function textColorFor(category) {
        return category === "downloading" ? accentLegible : colorFor(category)
    }

    function colorFor(category) {
        switch (category) {
        case "downloading": return download
        case "seeding":     return seed
        case "checking":    return checking
        case "error":       return error
        default:            return paused
        }
    }
}
