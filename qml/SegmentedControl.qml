// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Sélecteur segmenté : le segment actif est en relief, les autres s'éclairent au survol.
// Sert aux filtres de la liste et aux onglets du panneau de détails.
//
//   SegmentedControl {
//       model: [ { key: "all", label: "Tous" }, { key: "error", label: "Erreurs", danger: true, hidden: !hasErrors } ]
//       current: filter.category
//       countFor: (key) => ...      // nombre affiché après le libellé (< 0 : aucun)
//       onSelected: (key) => ...
//   }
Rectangle {
    id: root

    // [{ key, label, danger (texte d'erreur), hidden (segment masqué sauf s'il est actif) }]
    property var model: []
    property var current
    // Appelé par segment : sa valeur est suivie par la liaison, donc le nombre se met à jour tout seul
    property var countFor: function (key) { return -1 }
    property color fill: Theme.surface
    property bool equalWidths: false   // segments de même largeur, quelle que soit la longueur du libellé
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
                    // Libellé + nombre (plus discret). Les libellés viennent du code, jamais du réseau.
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
