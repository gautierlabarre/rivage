// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Segmented selector: the active segment is raised, the others light up on hover.
// Used for the list filters and the details panel tabs.
//
//   SegmentedControl {
//       model: [ { key: "all", label: "All" }, { key: "error", label: "Errors", danger: true, hidden: !hasErrors } ]
//       current: filter.category
//       countFor: (key) => ...      // number shown after the label (< 0: none)
//       onSelected: (key) => ...
//   }
Rectangle {
    id: root

    // [{ key, label, danger (error text), hidden (segment hidden unless active) }]
    property var model: []
    property var current
    // Called per segment: its value is tracked by the binding, so the number updates by itself
    property var countFor: function (key) { return -1 }
    property color fill: Theme.surface
    property bool equalWidths: false   // segments of equal width, whatever the label length
    signal selected(var key)

    implicitHeight: Theme.controlHeight
    radius: 8
    color: fill
    border.color: Theme.border

    RowLayout {
        anchors { fill: parent; margins: 2 }
        spacing: 0

        Repeater {
            model: root.model
            delegate: AbstractButton {
                id: seg
                required property var modelData
                readonly property bool active: root.current === modelData.key
                visible: !modelData.hidden || active
                Layout.fillWidth: true
                Layout.preferredWidth: root.equalWidths ? 1 : implicitWidth
                Layout.fillHeight: true
                hoverEnabled: true
                onClicked: root.selected(modelData.key)
                background: Rectangle {
                    radius: 6
                    color: seg.active ? Theme.segment : seg.hovered ? Qt.alpha(Theme.text, 0.06) : "transparent"
                    border.color: seg.active ? Theme.border : "transparent"
                }
                contentItem: Text {
                    readonly property int count: root.countFor(seg.modelData.key)
                    // Label + number (more discreet). Labels come from the code, never from the network.
                    textFormat: Text.StyledText
                    text: seg.modelData.label + (count >= 0 ? "  <font color=\"" + Theme.textFaint + "\">" + count + "</font>" : "")
                    color: seg.modelData.danger ? Theme.error : seg.active ? Theme.text : Theme.textMuted
                    font.pixelSize: Theme.fontSize - 1
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 9
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
