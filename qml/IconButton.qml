// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// Small round button with a glyph. On KDE you can replace `glyph`
// with a Breeze icon: icon.name: "media-playback-start" for example.
AbstractButton {
    id: root
    property string glyph
    property color tint: Theme.textMuted
    property string tip
    property int size: 30
    property bool active: false   // toggle button: lit when active

    implicitWidth: size
    implicitHeight: size
    hoverEnabled: true

    ToolTip.visible: hovered && tip.length > 0
    ToolTip.text: tip
    ToolTip.delay: 600

    background: Rectangle {
        radius: width / 2
        color: root.down ? Theme.border
               : root.active ? Qt.alpha(Theme.accent, root.hovered ? 0.40 : 0.30)
               : root.hovered ? Qt.alpha(Theme.text, 0.10) : "transparent"
        Behavior on color { ColorAnimation { duration: 120 } }
    }
    contentItem: Text {
        text: root.glyph
        color: root.active ? Theme.accentLegible : root.hovered ? Theme.text : root.tint
        font.pixelSize: Math.round(root.size * 0.45)
        font.family: Theme.fontFamily
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
