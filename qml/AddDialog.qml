// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Popup {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(520, parent.width - 48)
    padding: 20
    onOpened: magnetField.forceActiveFocus()

    Overlay.modal: Rectangle { color: "#99000000" }
    background: Rectangle { radius: Theme.radius; color: Theme.window; border.color: Theme.border }

    FileDialog {
        id: fileDialog
        title: qsTr("Choisir un fichier .torrent")
        nameFilters: [qsTr("Fichiers torrent (*.torrent)")]
        fileMode: FileDialog.OpenFiles
        onAccepted: {
            for (let i = 0; i < selectedFiles.length; ++i)
                transmission.addTorrentFile(selectedFiles[i])
            root.close()
        }
    }

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            text: qsTr("Ajouter un torrent")
            color: Theme.text
            font { family: Theme.fontFamily; pixelSize: 17; weight: Font.DemiBold }
        }

        TextField {
            id: magnetField
            Layout.fillWidth: true
            placeholderText: qsTr("Lien magnet ou URL d'un .torrent")
            placeholderTextColor: Theme.textFaint
            color: Theme.text
            font { family: Theme.monoFamily; pixelSize: Theme.fontSmall + 1 }
            selectByMouse: true
            padding: 10
            background: Rectangle {
                radius: Theme.radiusSmall
                color: Theme.surface
                border.color: magnetField.activeFocus ? Theme.accent : Theme.border
            }
            onAccepted: addBtn.clicked()
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Button {
                text: qsTr("Fichier .torrent…")
                onClicked: fileDialog.open()
                leftPadding: 14; rightPadding: 14; topPadding: 8; bottomPadding: 8
                contentItem: Text { text: parent.text; color: Theme.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize; horizontalAlignment: Text.AlignHCenter }
                background: Rectangle { radius: Theme.radiusSmall; color: parent.hovered ? Theme.surfaceHover : Theme.surface; border.color: Theme.border }
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Annuler")
                onClicked: root.close()
                flat: true
                contentItem: Text { text: parent.text; color: Theme.textMuted; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize }
                background: Item {}
            }
            Button {
                id: addBtn
                text: qsTr("Ajouter")
                enabled: magnetField.text.trim().length > 0
                leftPadding: 16; rightPadding: 16; topPadding: 8; bottomPadding: 8
                onClicked: { transmission.addMagnet(magnetField.text); magnetField.clear(); root.close() }
                contentItem: Text { text: parent.text; color: Theme.accentText; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter }
                background: Rectangle { radius: Theme.radiusSmall; color: Theme.accent; opacity: addBtn.enabled ? 1 : 0.4 }
            }
        }
    }
}
