// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Détails d'un torrent : fichiers (avec case « télécharger »), pairs, trackers, infos.
// Glisse par-dessus la liste (l'en-tête avec le débit reste visible) ; Échap ou ← pour revenir.
// Les données viennent de transmission.detailsId / fileModel / peerModel / trackerModel / details.
Item {
    id: root

    property string torrentName
    readonly property bool shown: transmission.detailsId >= 0
    readonly property var d: transmission.details

    clip: true
    visible: sheet.x < width
    // Onglet visible (0 fichiers, 1 pairs, 2 trackers, 3 infos) : seul lui est rafraîchi par le client
    property int currentTab: 0
    onCurrentTabChanged: transmission.setDetailsTab(currentTab)
    onShownChanged: if (shown) currentTab = 0

    // Nombre affiché sur chaque onglet (-1 : aucun). Les listes des onglets masqués ne sont pas rafraîchies :
    // les compteurs viennent des infos, toujours à jour.
    function tabCount(key) {
        switch (key) {
        case 0: return d.fileCount !== undefined ? d.fileCount : -1
        case 1: return d.peersConnected !== undefined ? d.peersConnected : -1
        case 2: return trackersList.count
        default: return -1
        }
    }

    function close() { transmission.closeDetails() }

    // Horloge (en secondes) du compte à rebours « prochaine annonce » : sans elle le texte ne se recalcule que
    // quand les données changent. Elle ne tourne que sur l'onglet Trackers.
    property real now: Date.now() / 1000
    Timer {
        interval: 1000; repeat: true
        running: root.shown && root.currentTab === 2
        onRunningChanged: if (running) root.now = Date.now() / 1000
        onTriggered: root.now = Date.now() / 1000
    }

    Rectangle {
        id: sheet
        width: root.width
        height: root.height
        x: root.shown ? 0 : root.width
        color: Theme.surface
        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

        // Le panneau recouvre la liste : il absorbe les clics (sinon ils traverseraient jusqu'aux lignes)
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ─── En-tête : retour + nom ───
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 52
                color: Theme.window
                Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.border }

                RowLayout {
                    anchors { fill: parent; leftMargin: 8; rightMargin: Theme.sideMargin }
                    spacing: 6
                    IconButton { glyph: "←"; size: 34; tip: qsTr("Retour (Échap)"); onClicked: root.close() }
                    Text {
                        Layout.fillWidth: true
                        text: root.torrentName
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        color: Theme.text
                        font { family: Theme.fontFamily; pixelSize: Theme.fontSize + 1; weight: Font.DemiBold }
                    }
                }
            }

            // ─── Onglets ───
            SegmentedControl {
                id: tabs
                Layout.fillWidth: true
                Layout.leftMargin: Theme.sideMargin
                Layout.rightMargin: Theme.sideMargin
                Layout.topMargin: 12
                Layout.bottomMargin: 8
                Layout.preferredHeight: 32
                fill: Theme.window
                equalWidths: true
                model: [
                    { key: 0, label: qsTr("Fichiers") },
                    { key: 1, label: qsTr("Pairs") },
                    { key: 2, label: qsTr("Trackers") },
                    { key: 3, label: qsTr("Infos") }
                ]
                current: root.currentTab
                countFor: root.tabCount
                onSelected: (key) => root.currentTab = key
            }

            // Filet entre les onglets et le contenu
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.separator }

            // ─── Contenu ───
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: root.currentTab

                // Fichiers
                ListView {
                    id: filesList
                    clip: true
                    model: transmission.fileModel
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: fr
                        required property int fileIndex
                        required property string path
                        required property var size
                        required property var done
                        required property bool wanted
                        width: ListView.view.width
                        height: 46
                        color: frHover.hovered ? Theme.surfaceHover : "transparent"
                        HoverHandler { id: frHover }
                        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }

                        readonly property real ratio: size > 0 ? Math.min(1, done / size) : 0

                        RowLayout {
                            anchors { fill: parent; leftMargin: Theme.sideMargin; rightMargin: Theme.sideMargin }
                            spacing: 10

                            // Case « télécharger ce fichier »
                            AbstractButton {
                                id: box
                                implicitWidth: 18; implicitHeight: 18
                                hoverEnabled: true
                                ToolTip.visible: hovered
                                ToolTip.delay: 600
                                ToolTip.text: fr.wanted ? qsTr("Ne pas télécharger ce fichier") : qsTr("Télécharger ce fichier")
                                onClicked: transmission.setFileWanted(transmission.detailsId, fr.fileIndex, !fr.wanted)
                                background: Rectangle {
                                    radius: 4
                                    color: fr.wanted ? Theme.accent : "transparent"
                                    border.color: fr.wanted ? Theme.accent : box.hovered ? Theme.textMuted : Theme.textFaint
                                }
                                contentItem: Text {
                                    visible: fr.wanted
                                    text: "✓"
                                    color: Theme.accentText
                                    font { pixelSize: 12; weight: Font.Bold }
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Text {
                                    Layout.fillWidth: true
                                    text: fr.path
                                    textFormat: Text.PlainText
                                    elide: Text.ElideMiddle
                                    color: fr.wanted ? Theme.text : Theme.textFaint
                                    font { family: Theme.fontFamily; pixelSize: Theme.fontSize - 1 }
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    height: 3
                                    radius: 1.5
                                    color: Theme.mix(Theme.surface, Theme.text, 0.16)
                                    Rectangle {
                                        width: parent.width * fr.ratio
                                        height: parent.height
                                        radius: parent.radius
                                        color: fr.ratio >= 1 ? Theme.seed : Theme.download
                                        opacity: fr.wanted ? 1 : 0.4
                                    }
                                }
                            }

                            Column {
                                Layout.preferredWidth: 68
                                Text {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignRight
                                    text: Math.floor(fr.ratio * 100) + " %"
                                    color: fr.wanted ? Theme.textColorFor(fr.ratio >= 1 ? "seeding" : "downloading") : Theme.textFaint
                                    font { family: Theme.monoFamily; pixelSize: Theme.fontSmall; weight: Font.DemiBold }
                                }
                                Text {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignRight
                                    text: transmission.format.bytes(fr.size)
                                    color: Theme.textMuted
                                    font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                                }
                            }
                        }
                    }
                }

                // Pairs
                ListView {
                    id: peersList
                    clip: true
                    model: transmission.peerModel
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    Text {
                        anchors.centerIn: parent
                        visible: peersList.count === 0
                        text: qsTr("Aucun pair connecté")
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSize
                    }

                    delegate: Rectangle {
                        id: pr
                        required property string address
                        required property string client
                        required property string peerFlags
                        required property var progress
                        required property var rateDown
                        required property var rateUp
                        width: ListView.view.width
                        height: 36
                        color: prHover.hovered ? Theme.surfaceHover : "transparent"
                        HoverHandler { id: prHover }
                        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }

                        RowLayout {
                            anchors { fill: parent; leftMargin: Theme.sideMargin; rightMargin: Theme.sideMargin }
                            spacing: 10
                            Text {
                                Layout.preferredWidth: 112
                                text: pr.address
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: Theme.text
                                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: pr.client
                                textFormat: Text.PlainText   // envoyé par le pair lui-même
                                elide: Text.ElideRight
                                color: Theme.textMuted
                                font { family: Theme.fontFamily; pixelSize: Theme.fontSmall + 1 }
                                // Les drapeaux (D, U, E, I…) en infobulle
                                HoverHandler { id: clientHover }
                                ToolTip.visible: clientHover.hovered && pr.peerFlags.length > 0
                                ToolTip.delay: 600
                                ToolTip.text: qsTr("Drapeaux : %1").arg(pr.peerFlags)
                            }
                            Text {
                                Layout.preferredWidth: 36
                                horizontalAlignment: Text.AlignRight
                                text: Math.floor(pr.progress * 100) + " %"
                                color: Theme.textFaint
                                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                            }
                            Text {
                                Layout.preferredWidth: 86
                                horizontalAlignment: Text.AlignRight
                                text: "↓ " + transmission.format.speed(pr.rateDown)
                                color: pr.rateDown > 0 ? Theme.accentLegible : Theme.textFaint
                                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                            }
                            Text {
                                Layout.preferredWidth: 86
                                horizontalAlignment: Text.AlignRight
                                text: "↑ " + transmission.format.speed(pr.rateUp)
                                color: pr.rateUp > 0 ? Theme.seed : Theme.textFaint
                                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                            }
                        }
                    }
                }

                // Trackers
                ListView {
                    id: trackersList
                    clip: true
                    model: transmission.trackerModel
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    Text {
                        anchors.centerIn: parent
                        visible: trackersList.count === 0
                        text: qsTr("Aucun tracker")
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSize
                    }

                    delegate: Rectangle {
                        id: kr
                        required property string host
                        required property bool ok
                        required property string result
                        required property var seeders
                        required property var leechers
                        required property var next
                        required property int announceState
                        required property bool hasAnnounced
                        required property bool backup
                        width: ListView.view.width
                        height: krCol.implicitHeight + 20
                        color: krHover.hovered ? Theme.surfaceHover : "transparent"
                        HoverHandler { id: krHover }
                        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }

                        // Dernière annonce : en cours / jamais faite / échec (message du tracker) / OK
                        readonly property bool failed: hasAnnounced && !ok
                        function statusText() {
                            if (announceState === 3) return qsTr("Annonce en cours…")
                            if (!hasAnnounced) return qsTr("Pas encore annoncé")
                            if (!ok) return result.length > 0 ? result : qsTr("Échec de l'annonce")
                            return qsTr("OK")
                        }
                        function nextText() {
                            const left = next - root.now
                            return next > 0 && left > 0 && announceState !== 3
                                   ? qsTr("prochaine annonce dans %1").arg(transmission.format.eta(Math.round(left))) : ""
                        }

                        ColumnLayout {
                            id: krCol
                            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                                      leftMargin: Theme.sideMargin; rightMargin: Theme.sideMargin }
                            spacing: 3
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: kr.host
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: kr.backup ? Theme.textMuted : Theme.text
                                    font { family: Theme.fontFamily; pixelSize: Theme.fontSize; weight: Font.Medium }
                                }
                                Text {
                                    visible: kr.backup
                                    text: qsTr("secours")
                                    color: Theme.textFaint
                                    font.pixelSize: Theme.fontSmall
                                }
                                Text {
                                    visible: kr.hasAnnounced && kr.ok
                                    text: qsTr("%1 sources · %2 en cours").arg(kr.seeders < 0 ? "?" : kr.seeders).arg(kr.leechers < 0 ? "?" : kr.leechers)
                                    color: Theme.textMuted
                                    font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: kr.statusText() + (kr.nextText().length > 0 ? " · " + kr.nextText() : "")
                                textFormat: Text.PlainText   // message renvoyé par le tracker
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                color: kr.failed ? Theme.error : Theme.textMuted
                                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall }
                            }
                        }
                    }
                }

                // Infos
                Flickable {
                    id: infoFlick
                    clip: true
                    contentHeight: infoCol.implicitHeight + 24
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    function date(t) { return t > 0 ? new Date(t * 1000).toLocaleString(Qt.locale(), Locale.ShortFormat) : "—" }

                    // Ligne « libellé / valeur » ; la valeur est sélectionnable (hash, dossier…)
                    component KV: RowLayout {
                        property string label
                        property string value
                        visible: value.length > 0
                        Layout.fillWidth: true
                        spacing: 14
                        Text {
                            Layout.preferredWidth: 96
                            Layout.alignment: Qt.AlignTop
                            text: parent.label
                            color: Theme.textFaint
                            font.pixelSize: Theme.fontSmall + 1
                        }
                        TextEdit {
                            Layout.fillWidth: true
                            text: parent.value
                            readOnly: true
                            textFormat: TextEdit.PlainText
                            selectByMouse: true
                            wrapMode: TextEdit.WrapAnywhere
                            color: Theme.text
                            selectionColor: Theme.accent
                            selectedTextColor: Theme.accentText
                            font { family: Theme.monoFamily; pixelSize: Theme.fontSmall + 1 }
                        }
                    }

                    ColumnLayout {
                        id: infoCol
                        x: Theme.sideMargin; y: 12
                        width: parent.width - 2 * Theme.sideMargin
                        spacing: 9

                        KV { label: qsTr("Dossier");    value: root.d.downloadDir || "" }
                        KV { label: qsTr("Taille");     value: root.d.totalSize > 0 ? transmission.format.bytes(root.d.totalSize) : "" }
                        KV { label: qsTr("Reçu");       value: root.d.downloadedEver !== undefined ? transmission.format.bytes(root.d.downloadedEver) : "" }
                        KV { label: qsTr("Envoyé");     value: root.d.uploadedEver !== undefined ? transmission.format.bytes(root.d.uploadedEver) : "" }
                        KV { label: qsTr("Ratio");      value: root.d.uploadRatio === undefined ? "" : root.d.uploadRatio < 0 ? "—" : root.d.uploadRatio.toLocaleString(Qt.locale(), "f", 2) }
                        KV { label: qsTr("Corrompu");   value: root.d.corruptEver > 0 ? transmission.format.bytes(root.d.corruptEver) : "" }
                        KV { label: qsTr("Pièces");     value: root.d.pieceCount > 0 ? root.d.pieceCount + " × " + transmission.format.bytesBinary(root.d.pieceSize) : "" }
                        KV { label: qsTr("Ajouté");     value: root.d.addedDate > 0 ? infoFlick.date(root.d.addedDate) : "" }
                        KV { label: qsTr("Créé");       value: root.d.dateCreated > 0 ? infoFlick.date(root.d.dateCreated) + (root.d.creator ? " · " + root.d.creator : "") : (root.d.creator || "") }
                        KV { label: qsTr("Privé");      value: root.d.isPrivate === undefined ? "" : root.d.isPrivate ? qsTr("Oui") : qsTr("Non") }
                        KV { label: qsTr("Hash");       value: root.d.hashString || "" }
                        KV { label: qsTr("Commentaire"); value: root.d.comment || "" }
                    }
                }
            }
        }
    }
}
