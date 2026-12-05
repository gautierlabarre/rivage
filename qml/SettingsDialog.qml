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
    width: Math.min(460, parent.width - 48)
    // Scrolls if the window is too short to show everything
    height: Math.min(form.implicitHeight + topPadding + bottomPadding, parent.height - 48)
    padding: 20

    Overlay.modal: Rectangle { color: "#99000000" }
    background: Rectangle { radius: Theme.radius; color: Theme.window; border.color: Theme.border }

    onOpened: {
        hostField.text = transmission.host
        portField.text = transmission.port
        httpsCheck.checked = transmission.https
        userField.text = transmission.username
        passField.text = transmission.password
        ignoreCheck.checked = transmission.ignoreEnabled
        ignoreField.text = transmission.ignorePatterns
        languagePick.value = appLanguage.language
        loadSession()
    }

    // Daemon session settings (the ones that live on the Transmission side)
    function loadSession() {
        dirField.text = transmission.downloadDir
        parallelField.text = transmission.queueEnabled ? transmission.queueSize : 0
        slowCheck.checked = transmission.altSpeedEnabled
        slowDownField.text = transmission.altSpeedDown
        slowUpField.text = transmission.altSpeedUp
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Download folder")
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
    component Check: CheckBox {
        id: cb
        leftPadding: 0
        indicator: Rectangle {
            implicitWidth: 18; implicitHeight: 18
            x: cb.leftPadding
            y: (cb.height - height) / 2
            radius: 4
            color: cb.checked ? Theme.accent : Theme.surface
            border.color: cb.checked ? Theme.accent : Theme.border
            Text { anchors.centerIn: parent; visible: cb.checked; text: "✓"; color: Theme.accentText; font.pixelSize: 13; font.bold: true }
        }
        contentItem: Text {
            text: cb.text
            color: Theme.text
            leftPadding: cb.indicator.width + 10
            verticalAlignment: Text.AlignVCenter
            font { family: Theme.fontFamily; pixelSize: Theme.fontSize }
        }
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
                text: qsTr("Settings")
                color: Theme.text
                font { family: Theme.fontFamily; pixelSize: 17; weight: Font.DemiBold }
                Layout.bottomMargin: 2
            }

            // ─── Connection ───
            SectionTitle { text: qsTr("Connection to Transmission") }

            GridLayout {
                columns: 2
                columnSpacing: 12
                rowSpacing: 10
                Layout.fillWidth: true

                Label { text: qsTr("Host") }
                Field { id: hostField; placeholderText: "localhost" }
                Label { text: qsTr("Port") }
                Field { id: portField; placeholderText: "9091"; validator: IntValidator { bottom: 1; top: 65535 } }
                Label { text: qsTr("Username") }
                Field { id: userField; placeholderText: qsTr("(none)") }
                Label { text: qsTr("Password") }
                Field { id: passField; echoMode: TextInput.Password }
            }
            Check { id: httpsCheck; text: qsTr("Encrypted connection (HTTPS)") }
            Hint { text: qsTr("Transmission itself only speaks HTTP: HTTPS requires a reverse proxy (nginx, Caddy…) in front of the daemon, with a certificate this computer trusts. Without HTTPS, the password travels in clear text over the network.") }

            Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; height: 1; color: Theme.border }

            // ─── Downloads (daemon settings) ───
            SectionTitle { text: qsTr("Downloads") }
            Hint {
                visible: !transmission.connected
                text: qsTr("Connect to Transmission to change these settings.")
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                enabled: transmission.connected
                opacity: enabled ? 1 : 0.5

                Label { text: qsTr("Download folder") }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Field { id: dirField; placeholderText: qsTr("/path/to/folder"); font.family: Theme.monoFamily }
                    Button {
                        text: qsTr("Browse…")
                        onClicked: {
                            if (dirField.text.length > 0) folderDialog.currentFolder = "file://" + dirField.text
                            folderDialog.open()
                        }
                        leftPadding: 12; rightPadding: 12; topPadding: 8; bottomPadding: 8
                        contentItem: Text { text: parent.text; color: Theme.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize; horizontalAlignment: Text.AlignHCenter }
                        background: Rectangle { radius: Theme.radiusSmall; color: parent.hovered ? Theme.surfaceHover : Theme.surface; border.color: Theme.border }
                    }
                }
                Hint { text: qsTr("Applies to torrents added from now on; those already in the list keep their location.") }

                Label { text: qsTr("Simultaneous downloads (max)") }
                Field {
                    id: parallelField
                    Layout.maximumWidth: 120
                    placeholderText: "0"
                    validator: IntValidator { bottom: 0; top: 999 }
                    inputMethodHints: Qt.ImhDigitsOnly
                }
                Hint { text: qsTr("Beyond that, torrents wait in the queue. 0 = no limit: they all download at once.") }

                // Slow mode
                Check {
                    id: slowCheck
                    Layout.topMargin: 4
                    text: qsTr("Slow mode")
                }
                GridLayout {
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 8
                    Layout.fillWidth: true
                    Label { text: qsTr("Max download (kB/s)") }
                    Field { id: slowDownField; placeholderText: "50"; validator: IntValidator { bottom: 1; top: 10000000 } inputMethodHints: Qt.ImhDigitsOnly }
                    Label { text: qsTr("Max upload (kB/s)") }
                    Field { id: slowUpField; placeholderText: "50"; validator: IntValidator { bottom: 1; top: 10000000 } inputMethodHints: Qt.ImhDigitsOnly }
                }
                Hint { text: qsTr("When slow mode is on, speeds are capped at these values. The turtle button at the top of the window turns it on or off.") }
            }

            Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; height: 1; color: Theme.border }

            // ─── When adding a torrent (Rivage setting, not the daemon's) ───
            SectionTitle { text: qsTr("When adding a torrent") }

            Check {
                id: ignoreCheck
                text: qsTr("Skip some files")
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                enabled: ignoreCheck.checked
                opacity: enabled ? 1 : 0.5

                Label { text: qsTr("Files to skip") }
                Field { id: ignoreField; placeholderText: "*.nfo"; font.family: Theme.monoFamily }
                Hint { text: qsTr("Names separated by spaces or commas; * matches any characters, case-insensitively (e.g. *.nfo *sample* Thumbs.db). With a /, the pattern matches the path inside the torrent, without the root folder (e.g. Sample/* for a whole subfolder).") }
                Hint { text: qsTr("Applied to torrents added from Rivage (.torrent file, magnet, drag and drop) as soon as the file list is known. A torrent whose files would all match is left as is. You can re-check a file in Details → Files.") }
            }

            Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; height: 1; color: Theme.border }

            // ─── Interface language (Rivage setting) ───
            SectionTitle { text: qsTr("Language") }
            SegmentedControl {
                id: languagePick
                property string value: ""   // "" = system language
                Layout.fillWidth: true
                // Language names stay in their own language, whatever the interface language
                model: [
                    { key: "",   label: qsTr("System language") },
                    { key: "fr", label: "Français" },
                    { key: "en", label: "English" }
                ]
                current: value
                onSelected: (key) => value = key
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Cancel")
                    onClicked: root.close()
                    contentItem: Text { text: parent.text; color: Theme.textMuted; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize }
                    background: Item {}
                }
                Button {
                    text: qsTr("Save")
                    leftPadding: 16; rightPadding: 16; topPadding: 8; bottomPadding: 8
                    onClicked: {
                        const newHost = hostField.text.trim() || "localhost"
                        const newPort = parseInt(portField.text) || 9091
                        // Session settings belong to the daemon currently connected:
                        // they are not sent if the user has just changed the host or port.
                        const sameDaemon = newHost === transmission.host && newPort === transmission.port
                                           && httpsCheck.checked === transmission.https
                        if (transmission.connected && sameDaemon) {
                            transmission.saveSessionSettings(slowCheck.checked,
                                                             parseInt(slowDownField.text) || 50,
                                                             parseInt(slowUpField.text) || 50,
                                                             parseInt(parallelField.text) || 0,
                                                             dirField.text)
                        }
                        transmission.ignoreEnabled = ignoreCheck.checked
                        transmission.ignorePatterns = ignoreField.text.trim()
                        transmission.host = newHost
                        transmission.port = newPort
                        transmission.https = httpsCheck.checked
                        transmission.username = userField.text
                        transmission.password = passField.text
                        transmission.saveSettings()
                        appLanguage.language = languagePick.value
                        root.close()
                    }
                    contentItem: Text { text: parent.text; color: Theme.accentText; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter }
                    background: Rectangle { radius: Theme.radiusSmall; color: Theme.accent }
                }
            }
        }
    }
}
