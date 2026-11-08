import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Popup {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(460, parent.width - 48)
    // Défile si la fenêtre est trop basse pour tout afficher
    height: Math.min(form.implicitHeight + topPadding + bottomPadding, parent.height - 48)
    padding: 20

    Overlay.modal: Rectangle { color: "#99000000" }
    background: Rectangle { radius: Theme.radius; color: Theme.window; border.color: Theme.border }

    onOpened: {
        hostField.text = transmission.host
        portField.text = transmission.port
        userField.text = transmission.username
        passField.text = transmission.password
        loadSession()
    }

    // Réglages de session du démon (ceux qui vivent côté Transmission)
    function loadSession() {
        dirField.text = transmission.downloadDir
        parallelField.text = transmission.queueEnabled ? transmission.queueSize : 0
        slowCheck.checked = transmission.altSpeedEnabled
        slowDownField.text = transmission.altSpeedDown
        slowUpField.text = transmission.altSpeedUp
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Dossier de sauvegarde des téléchargements")
        onAccepted: dirField.text = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""))
    }

    component Field: TextField {
        Layout.fillWidth: true
        color: Theme.text
        font { family: Theme.fontFamily; pixelSize: Theme.fontSize }
        selectByMouse: true
        padding: 9
        placeholderTextColor: Theme.textFaint
        background: Rectangle {
            radius: Theme.radiusSmall
            color: Theme.surface
            border.color: parent.activeFocus ? Theme.accent : Theme.border
        }
    }
    component Label: Text {
        color: Theme.textMuted
        font { family: Theme.fontFamily; pixelSize: Theme.fontSmall }
    }
    component Hint: Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textFaint
        font { family: Theme.fontFamily; pixelSize: Theme.fontSmall - 1 }
    }
    component SectionTitle: Text {
        color: Theme.text
        font { family: Theme.fontFamily; pixelSize: 15; weight: Font.DemiBold }
    }

    contentItem: ScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            id: form
            width: scroll.availableWidth
            spacing: 10

            Text {
                text: qsTr("Réglages")
                color: Theme.text
                font { family: Theme.fontFamily; pixelSize: 17; weight: Font.DemiBold }
                Layout.bottomMargin: 2
            }

            // ─── Connexion ───
            SectionTitle { text: qsTr("Connexion à Transmission") }

            GridLayout {
                columns: 2
                columnSpacing: 12
                rowSpacing: 10
                Layout.fillWidth: true

                Label { text: qsTr("Hôte") }
                Field { id: hostField; placeholderText: "localhost" }
                Label { text: qsTr("Port") }
                Field { id: portField; placeholderText: "9091"; validator: IntValidator { bottom: 1; top: 65535 } }
                Label { text: qsTr("Utilisateur") }
                Field { id: userField; placeholderText: qsTr("(aucun)") }
                Label { text: qsTr("Mot de passe") }
                Field { id: passField; echoMode: TextInput.Password }
            }

            Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; height: 1; color: Theme.border }

            // ─── Téléchargements (réglages du démon) ───
            SectionTitle { text: qsTr("Téléchargements") }
            Hint {
                visible: !transmission.connected
                text: qsTr("Connecte-toi à Transmission pour modifier ces réglages.")
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                enabled: transmission.connected
                opacity: enabled ? 1 : 0.5

                Label { text: qsTr("Dossier de sauvegarde") }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Field { id: dirField; placeholderText: "/chemin/vers/le/dossier"; font.family: Theme.monoFamily }
                    Button {
                        text: qsTr("Parcourir…")
                        onClicked: {
                            if (dirField.text.length > 0) folderDialog.currentFolder = "file://" + dirField.text
                            folderDialog.open()
                        }
                        leftPadding: 12; rightPadding: 12; topPadding: 8; bottomPadding: 8
                        contentItem: Text { text: parent.text; color: Theme.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize; horizontalAlignment: Text.AlignHCenter }
                        background: Rectangle { radius: Theme.radiusSmall; color: parent.hovered ? Theme.surfaceHover : Theme.surface; border.color: Theme.border }
                    }
                }
                Hint { text: qsTr("S'applique aux prochains torrents ajoutés ; ceux déjà dans la liste gardent leur emplacement.") }

                Label { text: qsTr("Téléchargements en parallèle (max)") }
                Field {
                    id: parallelField
                    Layout.maximumWidth: 120
                    placeholderText: "0"
                    validator: IntValidator { bottom: 0; top: 999 }
                    inputMethodHints: Qt.ImhDigitsOnly
                }
                Hint { text: qsTr("Au-delà, les torrents attendent leur tour. 0 = pas de limite : tous téléchargent en même temps.") }

                // Mode lent
                CheckBox {
                    id: slowCheck
                    Layout.topMargin: 4
                    text: qsTr("Mode lent")
                    leftPadding: 0
                    indicator: Rectangle {
                        implicitWidth: 18; implicitHeight: 18
                        x: slowCheck.leftPadding
                        y: (slowCheck.height - height) / 2
                        radius: 4
                        color: slowCheck.checked ? Theme.accent : Theme.surface
                        border.color: slowCheck.checked ? Theme.accent : Theme.border
                        Text { anchors.centerIn: parent; visible: slowCheck.checked; text: "✓"; color: Theme.accentText; font.pixelSize: 13; font.bold: true }
                    }
                    contentItem: Text {
                        text: slowCheck.text
                        color: Theme.text
                        leftPadding: slowCheck.indicator.width + 10
                        verticalAlignment: Text.AlignVCenter
                        font { family: Theme.fontFamily; pixelSize: Theme.fontSize }
                    }
                }
                GridLayout {
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 8
                    Layout.fillWidth: true
                    Label { text: qsTr("Réception max (Ko/s)") }
                    Field { id: slowDownField; placeholderText: "50"; validator: IntValidator { bottom: 1; top: 10000000 } inputMethodHints: Qt.ImhDigitsOnly }
                    Label { text: qsTr("Envoi max (Ko/s)") }
                    Field { id: slowUpField; placeholderText: "50"; validator: IntValidator { bottom: 1; top: 10000000 } inputMethodHints: Qt.ImhDigitsOnly }
                }
                Hint { text: qsTr("Quand le mode lent est actif, le débit est plafonné à ces valeurs. Le bouton tortue en haut de la fenêtre l'active ou le désactive d'un clic.") }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Annuler")
                    onClicked: root.close()
                    contentItem: Text { text: parent.text; color: Theme.textMuted; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize }
                    background: Item {}
                }
                Button {
                    text: qsTr("Enregistrer")
                    leftPadding: 16; rightPadding: 16; topPadding: 8; bottomPadding: 8
                    onClicked: {
                        const newHost = hostField.text.trim() || "localhost"
                        const newPort = parseInt(portField.text) || 9091
                        // Les réglages de session appartiennent au démon actuellement connecté :
                        // on ne les envoie pas si l'utilisateur vient de changer d'hôte ou de port.
                        const sameDaemon = newHost === transmission.host && newPort === transmission.port
                        if (transmission.connected && sameDaemon) {
                            transmission.saveSessionSettings(slowCheck.checked,
                                                             parseInt(slowDownField.text) || 50,
                                                             parseInt(slowUpField.text) || 50,
                                                             parseInt(parallelField.text) || 0,
                                                             dirField.text)
                        }
                        transmission.host = newHost
                        transmission.port = newPort
                        transmission.username = userField.text
                        transmission.password = passField.text
                        transmission.saveSettings()
                        root.close()
                    }
                    contentItem: Text { text: parent.text; color: Theme.accentText; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter }
                    background: Rectangle { radius: Theme.radiusSmall; color: Theme.accent }
                }
            }
        }
    }
}
