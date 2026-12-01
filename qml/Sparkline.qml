// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Courbe de débit pleine largeur (aire dégradée + trait), échelle automatique.
// Aucune dépendance au thème : ce fichier est copié à l'identique dans le widget Plasma
// (plasmoid/org.rivage.monitor/contents/ui/Sparkline.qml, vérifié par les tests) ; la couleur se passe en paramètre.
Canvas {
    id: root
    property var values: []                 // octets/s, du plus ancien au plus récent
    property color lineColor: "#3daee9"
    property real minScale: 1e6             // l'axe ne descend jamais sous 1 Mo/s
    property real topInset: 0               // zone du haut que la courbe n'atteint pas (ex. sous du texte)
    property real fillAlpha: 0.38
    property real lineAlpha: 1

    onValuesChanged: requestPaint()
    onLineColorChanged: requestPaint()
    onTopInsetChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    function css(c, a) {
        return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + "," + Math.round(c.b * 255) + "," + a + ")"
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const n = values.length
        if (n < 2 || width <= 0 || height <= 0) return

        let max = minScale
        for (let i = 0; i < n; ++i) max = Math.max(max, values[i])
        max *= 1.15

        const pad = 3
        const pts = []
        for (let i = 0; i < n; ++i)
            pts.push({ x: i * width / (n - 1), y: height - pad - (values[i] / max) * Math.max(1, height - topInset - 2 * pad - 4) })

        // Courbe lissée (points médians + quadratiques)
        ctx.beginPath()
        ctx.moveTo(pts[0].x, pts[0].y)
        for (let i = 1; i < n - 1; ++i)
            ctx.quadraticCurveTo(pts[i].x, pts[i].y, (pts[i].x + pts[i + 1].x) / 2, (pts[i].y + pts[i + 1].y) / 2)
        ctx.lineTo(pts[n - 1].x, pts[n - 1].y)

        ctx.lineWidth = 1.6
        ctx.lineJoin = "round"
        ctx.strokeStyle = css(lineColor, lineAlpha)
        ctx.stroke()

        // Aire sous la courbe, du bord gauche au bord droit
        ctx.lineTo(width, height)
        ctx.lineTo(0, height)
        ctx.closePath()
        const g = ctx.createLinearGradient(0, topInset, 0, height)
        g.addColorStop(0, css(lineColor, fillAlpha))
        g.addColorStop(1, css(lineColor, 0))
        ctx.fillStyle = g
        ctx.fill()
    }
}
