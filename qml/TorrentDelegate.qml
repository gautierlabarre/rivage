import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Ligne compacte : nom + % + pause/play + ✕, barre fine, puis débit / reste.
Rectangle {
    id: row
    required property int torrentId
    required property string name
    required property int status
    required property real progress
    required property var rateDown
    required property var rateUp
    required property var eta
    required property var size
    required property var done
    required property real ratio
    required property int peers
    required property int error
    required property string errorString
    required property string category
    required property string downloadDir

    // Suppression des fichiers du disque : demande une confirmation (traitée par la fenêtre principale)
    signal deleteFilesRequested(int id, string name)
    signal openRequested(int id)

    // Vrai pour le dernier torrent ouvert par double-clic
    property bool lastOpened: false

    readonly property color stateColor: Theme.colorFor(category)
    readonly property bool isPaused: status === 0
    // Pause / reprise : une erreur se relance avec « reprendre »
    readonly property bool showPlay: isPaused || error !== 0

    height: content.implicitHeight + 20
    color: lastOpened ? Qt.alpha(Theme.accent, 0.14)
           : (hover.hovered || menu.visible) ? Theme.surfaceHover : "transparent"
    Behavior on color { ColorAnimation { duration: 140 } }

    // Filet de séparation
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
    }
    // Repère du dernier torrent ouvert
    Rectangle {
        visible: row.lastOpened
        width: 3
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        color: Theme.accent
    }

    HoverHandler { id: hover }

    // ─── Menu contextuel (clic droit) ───────────────────────────
    component ActionItem: MenuItem {
        id: mi
        property bool danger: false
        implicitHeight: 32
        leftPadding: 12; rightPadding: 12
        contentItem: Text {
            text: mi.text
            color: !mi.enabled ? Theme.textFaint : mi.danger ? Theme.error : Theme.text
            font { family: Theme.fontFamily; pixelSize: Theme.fontSize }
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 4
            color: mi.highlighted && mi.enabled ? Qt.alpha(mi.danger ? Theme.error : Theme.accent, 0.20) : "transparent"
        }
    }
    component Separator: MenuSeparator {
        padding: 4
        contentItem: Rectangle { implicitHeight: 1; color: Theme.border }
    }

    Menu {
        id: menu
        padding: 5
        background: Rectangle {
            implicitWidth: 290
            radius: Theme.radiusSmall + 2
            color: Theme.window
            border.color: Theme.border
        }

        ActionItem {
            text: row.showPlay ? qsTr("Reprendre") : qsTr("Mettre en pause")
            onTriggered: row.showPlay ? transmission.start(row.torrentId) : transmission.stop(row.torrentId)
        }
        Separator {}
        ActionItem {
            text: qsTr("Demander plus de pairs")
            enabled: !row.isPaused
            onTriggered: transmission.reannounce(row.torrentId)
        }
        ActionItem {
            text: qsTr("Vérifier les données locales")
            onTriggered: transmission.verify(row.torrentId)
        }
        ActionItem {
            text: qsTr("Copier le lien magnet")
            onTriggered: transmission.copyMagnet(row.torrentId)
        }
        ActionItem {
            text: qsTr("Ouvrir le dossier")
            onTriggered: transmission.openFolder(row.downloadDir, row.name)
        }
        Separator {}
        ActionItem {
            text: qsTr("Retirer de la liste")
            onTriggered: transmission.remove(row.torrentId, false)
        }
        ActionItem {
            danger: true
            text: qsTr("Retirer et supprimer les fichiers…")
            onTriggered: row.deleteFilesRequested(row.torrentId, row.name)
        }
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: (eventPoint) => menu.popup(eventPoint.position)
    }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        onDoubleTapped: {
            row.openRequested(row.torrentId)
            transmission.openFolder(row.downloadDir, row.name)
        }
    }

    ColumnLayout {
        id: content
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                  leftMargin: Theme.sideMargin + 2; rightMargin: Theme.sideMargin - 4 }
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Text {
                Layout.fillWidth: true
                text: row.name
                elide: Text.ElideMiddle
                color: row.isPaused ? Theme.textMuted : Theme.text
                font { family: Theme.fontFamily; pixelSize: Theme.fontSize; weight: Font.Medium }
            }
            IconButton {
                size: 24
                glyph: row.showPlay ? "▶" : "❚❚"
                tip: row.showPlay ? qsTr("Reprendre") : qsTr("Pause")
                onClicked: row.showPlay ? transmission.start(row.torrentId)
                                        : transmission.stop(row.torrentId)
            }
            IconButton {
                size: 24
                glyph: "✕"
                tip: qsTr("Retirer de la liste (les fichiers sont conservés)")
                onClicked: transmission.remove(row.torrentId, false)
            }
        }

        // Barre de progression fine
        Rectangle {
            Layout.fillWidth: true
            Layout.rightMargin: 6
            Layout.topMargin: 2
            height: 3
            radius: 1.5
            color: Theme.mix(Theme.surface, Theme.text, 0.16)
            Rectangle {
                width: parent.width * Math.max(0, Math.min(1, row.progress))
                height: parent.height
                radius: parent.radius
                color: row.stateColor
                opacity: row.isPaused ? 0.7 : 1
                Behavior on width { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: 6
            spacing: 12

            Text {
                visible: row.error !== 0
                Layout.fillWidth: true
                text: row.errorString
                color: Theme.error
                elide: Text.ElideRight
                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
            }
            Text {
                visible: row.error === 0 && row.rateDown <= 0 && row.rateUp <= 0
                text: row.statusText()
                color: Theme.textMuted
                elide: Text.ElideRight
                Layout.maximumWidth: row.width * 0.6
                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
            }
            Text {
                visible: row.error === 0 && row.rateDown > 0
                text: "↓ " + transmission.formatSpeed(row.rateDown)
                color: Theme.accentLegible
                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
            }
            Text {
                visible: row.error === 0 && row.rateUp > 0
                text: "↑ " + transmission.formatSpeed(row.rateUp)
                color: Theme.seed
                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
            }
            Item { Layout.fillWidth: true; visible: row.error === 0 }
            // À droite : temps restant (ou ratio) · % · taille totale
            Row {
                spacing: 10
                Text {
                    visible: row.error === 0 && text.length > 0
                    text: row.timeText()
                    color: Theme.textMuted
                    font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                }
                Text {
                    text: Math.floor(row.progress * 100) + " %"
                    color: row.error !== 0 ? Theme.error : Theme.textColorFor(row.category)
                    font { family: Theme.monoFamily; pixelSize: Theme.fontSmall; weight: Font.DemiBold }
                }
                Text {
                    visible: row.error === 0
                    text: row.sizeText()
                    color: Theme.textMuted
                    font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                }
            }
        }
    }

    // Temps restant en téléchargement, ratio en partage, rien sinon
    function timeText() {
        if (row.category === "downloading" && row.eta >= 0) return transmission.formatEta(row.eta)
        if (row.category === "seeding") return qsTr("ratio %1").arg(row.ratio < 0 ? "—" : row.ratio.toFixed(2))
        return ""
    }
    function sizeText() {
        return row.size <= 0 ? qsTr("Métadonnées…") : transmission.formatBytes(row.size)
    }

    function statusText() {
        switch (row.status) {
        case 0: return row.progress >= 1 ? qsTr("Terminé") : qsTr("En pause")
        case 1: return qsTr("Vérification en attente")
        case 2: return qsTr("Vérification")
        case 3: return qsTr("En file")
        case 4: return row.peers > 0 ? qsTr("Téléchargement · %n pair(s)", "", row.peers)
                                     : qsTr("Recherche de pairs")
        case 5: return qsTr("Partage en file")
        default: return row.peers > 0 ? qsTr("Partage · %n pair(s)", "", row.peers) : qsTr("Partage")
        }
    }
}
