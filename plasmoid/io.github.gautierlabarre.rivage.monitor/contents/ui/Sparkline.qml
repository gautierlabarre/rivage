// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Full-width speed graph (gradient area + line), auto-scaled.
// No dependency on the theme: this file is copied verbatim into the Plasma widget
// (plasmoid/io.github.gautierlabarre.rivage.monitor/contents/ui/Sparkline.qml, checked by the tests); the colour is a parameter.
Canvas {
    id: root
    property var values: []                 // bytes/s, oldest first
    property color lineColor: "#3daee9"
    property real minScale: 1e6             // the axis never goes below 1 MB/s
    property real topInset: 0               // top area the graph never reaches (e.g. under some text)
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

        // Smoothed curve (midpoints + quadratic segments)
        ctx.beginPath()
        ctx.moveTo(pts[0].x, pts[0].y)
        for (let i = 1; i < n - 1; ++i)
            ctx.quadraticCurveTo(pts[i].x, pts[i].y, (pts[i].x + pts[i + 1].x) / 2, (pts[i].y + pts[i + 1].y) / 2)
        ctx.lineTo(pts[n - 1].x, pts[n - 1].y)

        ctx.lineWidth = 1.6
        ctx.lineJoin = "round"
        ctx.strokeStyle = css(lineColor, lineAlpha)
        ctx.stroke()

        // Area under the curve, from the left edge to the right edge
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
