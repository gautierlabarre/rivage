// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents3
import org.kde.plasma.plasma5support as P5Support

// Widget Rivage : débit de réception, courbe, envoi, pause/reprise globales.
// Parle directement au RPC de Transmission (même protocole que l'application Rivage).
PlasmoidItem {
    id: root

    // ─── Réglages (voir config/main.xml) ───
    readonly property string host: Plasmoid.configuration.host
    readonly property int port: Plasmoid.configuration.port
    readonly property bool https: Plasmoid.configuration.https
    readonly property string username: Plasmoid.configuration.username
    readonly property string password: Plasmoid.configuration.password
    readonly property int pollSeconds: Math.max(1, Plasmoid.configuration.pollSeconds)

    // ─── État ───
    property real downSpeed: 0
    property real upSpeed: 0
    property int activeCount: 0
    property int pausedCount: 0
    property int totalCount: 0
    property bool connected: false
    property string errorText: ""
    property string sessionId: ""
    property var history: new Array(60).fill(0)

    // Au moins un torrent actif (téléchargement ou partage) : l'action utile est « pause »
    readonly property bool canPause: activeCount > 0

    readonly property bool inPanel: Plasmoid.formFactor === PlasmaCore.Types.Horizontal
                                    || Plasmoid.formFactor === PlasmaCore.Types.Vertical

    // 1000 comme Transmission et l'application Rivage (kB/MB/GB, ko/Mo/Go en français)
    function fmt(bps) {
        const units = [i18nc("unit", "B"), i18nc("unit", "kB"), i18nc("unit", "MB"), i18nc("unit", "GB"), i18nc("unit", "TB")]
        if (!(bps > 0)) return { value: "0", unit: units[1] + "/s" }
        let u = 0, v = bps
        while (v >= 1000 && u < units.length - 1) { v /= 1000; ++u }
        return { value: v.toLocaleString(Qt.locale(), "f", u === 0 ? 0 : 1), unit: units[u] + "/s" }
    }
    readonly property var down: fmt(downSpeed)
    readonly property var up: fmt(upSpeed)

    // ─── RPC Transmission (poignée de main X-Transmission-Session-Id) ───
    function rpc(method, args, callback, isRetry) {
        const xhr = new XMLHttpRequest()
        xhr.open("POST", (https ? "https://" : "http://") + host + ":" + port + "/transmission/rpc")
        xhr.setRequestHeader("Content-Type", "application/json")
        if (sessionId.length > 0)
            xhr.setRequestHeader("X-Transmission-Session-Id", sessionId)
        if (username.length > 0)
            xhr.setRequestHeader("Authorization", "Basic " + Qt.btoa(username + ":" + password))
        xhr.onreadystatechange = function () {
            if (xhr.readyState !== XMLHttpRequest.DONE) return
            if (xhr.status === 409 && !isRetry) {
                // Qt n'expose pas les en-têtes d'une réponse 409 : on lit l'identifiant de session
                // dans l'en-tête s'il est là, sinon dans la page d'erreur de Transmission
                // (« <code>X-Transmission-Session-Id: … </code> »).
                let sid = xhr.getResponseHeader("X-Transmission-Session-Id") || ""
                if (sid.length === 0) {
                    const m = /X-Transmission-Session-Id:\s*([^<\s]+)/i.exec(xhr.responseText || "")
                    if (m) sid = m[1]
                }
                if (sid.length > 0) {
                    sessionId = sid
                    rpc(method, args, callback, true)
                    return
                }
            }
            if (xhr.status === 200) {
                let res
                try { res = JSON.parse(xhr.responseText) } catch (e) { res = null }
                connected = true
                errorText = ""
                if (res && callback) callback(res.arguments || {})
            } else {
                connected = false
                // Nombres passés en texte : i18n les formaterait (« 9 091 »)
                errorText = xhr.status === 401 ? i18n("Credentials rejected")
                          : xhr.status === 0   ? i18n("Daemon unreachable (%1:%2)", host, String(port))
                          : i18n("HTTP error %1", String(xhr.status))
                downSpeed = 0
                upSpeed = 0
                pushHistory(0)
            }
        }
        xhr.send(JSON.stringify({ method: method, arguments: args || {} }))
    }

    function pushHistory(v) {
        const h = history.slice(1)
        h.push(v)
        history = h
    }

    function refresh() {
        rpc("session-stats", {}, function (a) {
            downSpeed = a.downloadSpeed || 0
            upSpeed = a.uploadSpeed || 0
            activeCount = a.activeTorrentCount || 0
            pausedCount = a.pausedTorrentCount || 0
            totalCount = a.torrentCount || 0
            pushHistory(downSpeed)
        })
    }
    function resumeAll() { rpc("torrent-start", {}, refresh) }
    function pauseAll()  { rpc("torrent-stop", {}, refresh) }

    // ─── Ouvrir l'application Rivage (ou la ramener au premier plan si elle tourne déjà) ───
    P5Support.DataSource {
        id: launcher
        engine: "executable"
        connectedSources: []
        onNewData: (sourceName, data) => disconnectSource(sourceName)
    }
    function openRivage() {
        const script = Qt.resolvedUrl("../code/open-rivage.sh").toString().replace(/^file:\/\//, "")
        launcher.connectSource("sh '" + decodeURIComponent(script) + "'")
    }

    Timer {
        interval: root.pollSeconds * 1000
        running: true
        repeat: true
        triggeredOnStart: true
        onTriggered: root.refresh()
    }
    // Nouveau réglage : repartir d'une session propre
    onHostChanged: { sessionId = ""; refresh() }
    onPortChanged: { sessionId = ""; refresh() }
    onHttpsChanged: { sessionId = ""; refresh() }
    onUsernameChanged: refresh()
    onPasswordChanged: refresh()

    // ─── Intégration Plasma ───
    Plasmoid.icon: "folder-download"
    preferredRepresentation: inPanel ? compactRepresentation : fullRepresentation
    toolTipMainText: "Rivage"
    toolTipSubText: connected ? "↓ " + down.value + " " + down.unit + "   ↑ " + up.value + " " + up.unit : errorText

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: i18n("Open Rivage")
            icon.name: "folder-download"
            onTriggered: root.openRivage()
        },
        PlasmaCore.Action {
            text: i18n("Resume all")
            icon.name: "media-playback-start"
            visible: root.connected && root.totalCount > 0 && !root.canPause
            onTriggered: root.resumeAll()
        },
        PlasmaCore.Action {
            text: i18n("Pause all")
            icon.name: "media-playback-pause"
            visible: root.connected && root.canPause
            onTriggered: root.pauseAll()
        }
    ]

    // Dans un panneau : icône + débit, un clic ouvre la fenêtre complète
    compactRepresentation: MouseArea {
        id: compact
        hoverEnabled: true
        onClicked: root.expanded = !root.expanded
        Layout.minimumWidth: row.implicitWidth + Kirigami.Units.smallSpacing * 2

        RowLayout {
            id: row
            anchors.centerIn: parent
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                source: "folder-download"
                implicitWidth: Kirigami.Units.iconSizes.smallMedium
                implicitHeight: implicitWidth
                active: compact.containsMouse
            }
            PlasmaComponents3.Label {
                text: root.connected ? root.down.value + " " + root.down.unit : "—"
                color: root.connected && root.downSpeed > 0 ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                font.family: "monospace"
            }
        }
    }

    // Sur le bureau (ou déplié depuis le panneau)
    fullRepresentation: Item {
        id: full
        Layout.minimumWidth: Kirigami.Units.gridUnit * 14
        Layout.minimumHeight: Kirigami.Units.gridUnit * 8
        Layout.preferredWidth: Kirigami.Units.gridUnit * 20
        Layout.preferredHeight: Kirigami.Units.gridUnit * 11

        // Un clic sur le fond (hors boutons) ouvre l'application
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.openRivage()
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing

                ColumnLayout {
                    spacing: 0
                    PlasmaComponents3.Label {
                        text: i18n("Download")
                        font.capitalization: Font.AllUppercase
                        font.pixelSize: Kirigami.Theme.smallFont.pixelSize
                        font.letterSpacing: 1.2
                        opacity: 0.6
                    }
                    RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        PlasmaComponents3.Label {
                            id: bigSpeed
                            text: root.down.value
                            font.family: "monospace"
                            font.weight: Font.Light
                            font.pixelSize: Kirigami.Units.gridUnit * 2.4
                            color: root.connected && root.downSpeed > 0 ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        }
                        PlasmaComponents3.Label {
                            Layout.alignment: Qt.AlignBaseline
                            text: root.down.unit
                            font.family: "monospace"
                            opacity: 0.6
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Un seul bouton, celui qui sert : pause si quelque chose est actif, reprise sinon
                PlasmaComponents3.ToolButton {
                    visible: root.connected && root.totalCount > 0
                    icon.name: root.canPause ? "media-playback-pause" : "media-playback-start"
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: root.canPause ? root.pauseAll() : root.resumeAll()
                    PlasmaComponents3.ToolTip { text: root.canPause ? i18n("Pause all") : i18n("Resume all") }
                }
            }

            // Envoi + compteurs, ou message d'erreur
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                Layout.rightMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.largeSpacing
                visible: root.connected
                PlasmaComponents3.Label {
                    text: "↑ " + root.up.value + " " + root.up.unit
                    font.family: "monospace"
                    color: root.upSpeed > 0 ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.disabledTextColor
                }
                PlasmaComponents3.Label {
                    text: i18np("%1 active", "%1 active", root.activeCount) + " · " + i18n("%1 paused", root.pausedCount)
                    opacity: 0.6
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
            PlasmaComponents3.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                Layout.rightMargin: Kirigami.Units.smallSpacing
                visible: !root.connected
                text: root.errorText.length > 0 ? root.errorText : i18n("Connecting…")
                color: Kirigami.Theme.negativeTextColor
                wrapMode: Text.WordWrap
            }

            // Courbe pleine largeur
            Sparkline {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                values: root.history
                lineColor: Kirigami.Theme.highlightColor
            }
        }
    }
}
