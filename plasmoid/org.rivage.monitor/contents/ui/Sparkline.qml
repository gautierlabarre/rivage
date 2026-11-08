import QtQuick
import org.kde.kirigami as Kirigami

// Courbe de débit : aire dégradée + trait, échelle automatique, couleurs du thème.
Canvas {
    id: root
    property var values: []
    property color lineColor: Kirigami.Theme.highlightColor
    property real minScale: 1024 * 1024   // l'axe ne descend jamais sous 1 Mo/s

    onValuesChanged: requestPaint()
    onLineColorChanged: requestPaint()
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
            pts.push({ x: i * width / (n - 1), y: height - pad - (values[i] / max) * (height - 2 * pad - 4) })

        ctx.beginPath()
        ctx.moveTo(pts[0].x, pts[0].y)
        for (let i = 1; i < n - 1; ++i)
            ctx.quadraticCurveTo(pts[i].x, pts[i].y, (pts[i].x + pts[i + 1].x) / 2, (pts[i].y + pts[i + 1].y) / 2)
        ctx.lineTo(pts[n - 1].x, pts[n - 1].y)
        ctx.lineWidth = 1.6
        ctx.lineJoin = "round"
        ctx.strokeStyle = css(lineColor, 1)
        ctx.stroke()

        ctx.lineTo(width, height)
        ctx.lineTo(0, height)
        ctx.closePath()
        const g = ctx.createLinearGradient(0, 0, 0, height)
        g.addColorStop(0, css(lineColor, 0.38))
        g.addColorStop(1, css(lineColor, 0))
        ctx.fillStyle = g
        ctx.fill()
    }
}
