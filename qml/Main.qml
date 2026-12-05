// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Rivage.Backend

ApplicationWindow {
    id: win
    width: 521
    height: 780
    minimumWidth: 400
    minimumHeight: 480
    visible: true
    title: "Rivage"
    color: Theme.window
    font.family: Theme.fontFamily

    // Last torrent opened by double-click (highlighted in the list)
    property int lastOpenedId: -1

    TorrentFilter {
        id: filter
        sourceModel: transmission.model
        category: "all"
    }

    Shortcut { sequence: StandardKey.New; onActivated: addDialog.open() }
    Shortcut { sequence: StandardKey.Find; onActivated: search.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+,"; onActivated: settingsDialog.open() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    // Esc closes the details panel
    Shortcut { sequence: "Escape"; enabled: transmission.detailsId >= 0; onActivated: detailsPanel.close() }
    // Ctrl+Z undoes the last removal (offered for a few seconds in the toast)
    Shortcut { sequence: StandardKey.Undo; enabled: transmission.undoAvailable; onActivated: transmission.undoTrash() }

    // Download speed history for the graph (1 point / second)
    property var speedHistory: new Array(90).fill(0)
    Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: {
            const h = win.speedHistory.slice(1)
            h.push(transmission.downloadSpeed)
            win.speedHistory = h
        }
    }

    // Back to "All" if the last torrent in error disappears
    Connections {
        target: transmission.model
        function onCountChanged() {
            if (filter.category === "error" && transmission.model.errorCount === 0)
                filter.category = "all"
        }
    }

    // Number of torrents in the state of a filter
    function countFor(key) {
        const m = transmission.model
        switch (key) {
        case "all":         return m.count
        case "downloading": return m.downloadingCount
        case "seeding":     return m.seedingCount
        case "paused":      return m.pausedCount
        case "error":       return m.errorCount
        default:            return 0
        }
    }

    // Speed split into value + unit for the large display
    function speedParts(bps) {
        const s = transmission.format.speed(bps)
        if (bps <= 0) return { value: "0", unit: qsTr("kB/s") }
        const i = s.indexOf(" ")
        return { value: s.substring(0, i), unit: s.substring(i + 1) }
    }
    readonly property var down: speedParts(transmission.downloadSpeed)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ─── Header: speed + buttons, with the graph in the background (edge to edge) ───
        Item {
            id: hero
            Layout.fillWidth: true
            implicitHeight: heroContent.implicitHeight + 12

            Sparkline {
                anchors.fill: parent
                topInset: 34          // the graph stays under "DOWNLOAD"; the text is drawn in front
                fillAlpha: 0.30
                lineAlpha: 0.9
                values: win.speedHistory
                lineColor: Theme.download
            }

            ColumnLayout {
                id: heroContent
                width: parent.width
                spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 14
            Layout.leftMargin: 18
            Layout.rightMargin: 12
            spacing: 2

            Column {
                spacing: 0
                Text {
                    text: qsTr("Download")
                    color: Theme.textFaint
                    font { pixelSize: Theme.fontSmall - 1; letterSpacing: 1.2; capitalization: Font.AllUppercase }
                }
                Row {
                    spacing: 5
                    Text {
                        id: bigSpeed
                        text: win.down.value
                        color: transmission.downloadSpeed > 0 ? Theme.accentLegible : Theme.textMuted
                        font { family: Theme.monoFamily; pixelSize: Theme.fontBig; weight: Font.Light }
                    }
                    Text {
                        anchors.baseline: bigSpeed.baseline
                        text: win.down.unit
                        color: Theme.textFaint
                        font { family: Theme.monoFamily; pixelSize: 15 }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            IconButton { glyph: "▶"; tip: qsTr("Resume all"); onClicked: transmission.startAll() }
            IconButton { glyph: "❚❚"; tip: qsTr("Pause all"); onClicked: transmission.stopAll() }
            IconButton {
                glyph: "🐢"
                enabled: transmission.connected
                active: transmission.altSpeedEnabled
                tip: transmission.altSpeedEnabled
                     ? qsTr("Slow mode on (%1 kB/s down, %2 kB/s up) — click to turn off").arg(transmission.altSpeedDown).arg(transmission.altSpeedUp)
                     : qsTr("Turn on slow mode")
                onClicked: transmission.setAltSpeed(!transmission.altSpeedEnabled)
            }
            IconButton { glyph: "⚙"; tip: qsTr("Settings (Ctrl+,)"); onClicked: settingsDialog.open() }

            Button {
                id: addButton
                Layout.leftMargin: 4
                text: qsTr("+  Add")
                onClicked: addDialog.open()
                hoverEnabled: true
                contentItem: Text { text: addButton.text; color: Theme.accentText; font { pixelSize: Theme.fontSize; weight: Font.DemiBold } horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                background: Rectangle { implicitHeight: 30; implicitWidth: 96; radius: 15; color: Theme.accent; opacity: addButton.hovered ? 0.85 : 1 }
            }
        }

        // Upload, number of torrents, free space
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            spacing: 14
            component Info: Text {
                color: Theme.textFaint
                elide: Text.ElideRight
                font { family: Theme.monoFamily; pixelSize: Theme.fontSmall + 1 }
            }
            Info { text: "↑ " + transmission.format.speed(transmission.uploadSpeed); color: transmission.uploadSpeed > 0 ? Theme.seed : Theme.textFaint }
            Info { text: qsTr("%n torrent(s)", "", transmission.model.count) }
            Info { visible: transmission.freeSpace.length > 0; text: qsTr("%1 free").arg(transmission.freeSpace); Layout.fillWidth: true }
            Item { Layout.fillWidth: true; visible: transmission.freeSpace.length === 0 }
        }

            }
        }

        // Connection error banner
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.sideMargin
            Layout.rightMargin: Theme.sideMargin
            Layout.topMargin: 12
            visible: transmission.lastError.length > 0
            height: 38
            radius: Theme.radiusSmall
            color: Qt.alpha(Theme.error, 0.12)
            border.color: Qt.alpha(Theme.error, 0.4)
            RowLayout {
                anchors { fill: parent; leftMargin: 12; rightMargin: 6 }
                Text { Layout.fillWidth: true; text: transmission.lastError; textFormat: Text.PlainText; color: Theme.error; elide: Text.ElideRight; font.pixelSize: Theme.fontSmall + 1 }
                Button {
                    text: qsTr("Settings")
                    onClicked: settingsDialog.open()
                    contentItem: Text { text: parent.text; color: Theme.error; font { pixelSize: Theme.fontSmall + 1; underline: true } }
                    background: Item {}
                }
            }
        }

        // Search (same height as the selector)
        TextField {
            id: search
            Layout.fillWidth: true
            Layout.leftMargin: Theme.sideMargin
            Layout.rightMargin: Theme.sideMargin
            Layout.topMargin: 16
            Layout.preferredHeight: Theme.controlHeight
            placeholderText: qsTr("Search…")
            placeholderTextColor: Theme.textFaint
            color: Theme.text
            font.pixelSize: Theme.fontSize
            leftPadding: 36
            rightPadding: 12
            verticalAlignment: TextInput.AlignVCenter
            selectByMouse: true
            onTextChanged: filter.search = text
            background: Rectangle {
                radius: 8
                color: Theme.surface
                border.color: search.activeFocus ? Theme.accent : Theme.border
                Text {
                    anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                    text: "⌕"
                    color: Theme.textFaint
                    font.pixelSize: 17
                }
                Text {
                    visible: search.text.length === 0 && !search.activeFocus
                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    text: "Ctrl+F"
                    color: Theme.textFaint
                    font { family: Theme.monoFamily; pixelSize: 10 }
                }
            }
        }

        // Filters
        SegmentedControl {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.sideMargin
            Layout.rightMargin: Theme.sideMargin
            Layout.topMargin: 12
            Layout.preferredHeight: Theme.controlHeight
            model: [
                { key: "all",         label: qsTr("All") },
                { key: "downloading", label: qsTr("Downloading") },
                { key: "seeding",     label: qsTr("Seeding") },
                { key: "paused",      label: qsTr("Paused") },
                // "Errors" only shows up when there are some
                { key: "error",       label: qsTr("Errors"), danger: true, hidden: transmission.model.errorCount === 0 }
            ]
            current: filter.category
            countFor: win.countFor
            onSelected: (key) => filter.category = key
        }

        // List ("View" background, full width)
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 12
            color: Theme.surface

            ListView {
                id: list
                anchors.fill: parent
                clip: true
                spacing: 0
                model: filter
                boundsBehavior: Flickable.StopAtBounds

                // Queue reordering (see TorrentDelegate): disabled during a search,
                // since the displayed order would then not be the queue order
                property int dragFrom: -1
                property int dropIndex: -1
                readonly property bool canReorder: search.text.length === 0 && transmission.connected
                // While dragging, every delegate stays instantiated: the one being dragged must not
                // be destroyed when auto-scrolling moves it out of the visible area
                cacheBuffer: dragFrom >= 0 ? contentHeight : 0
                ScrollBar.vertical: ScrollBar {
                    id: vbar
                    policy: ScrollBar.AsNeeded
                    background: Item {}
                    contentItem: Rectangle {
                        implicitWidth: 4; radius: 2
                        color: vbar.pressed ? Theme.textMuted : Theme.border
                        opacity: vbar.active ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: 200 } }
                    }
                }

                delegate: TorrentDelegate {
                    width: list.width
                    lastOpened: torrentId === win.lastOpenedId
                    onOpenRequested: (id) => win.lastOpenedId = id
                    onDetailsRequested: (id, name) => { detailsPanel.torrentName = name; transmission.showDetails(id) }
                }

                add: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 200 } }
                displaced: Transition { NumberAnimation { property: "y"; duration: 200; easing.type: Easing.OutCubic } }

                // Empty state
                Column {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    spacing: 8
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "∅"
                        color: Theme.textFaint
                        font.pixelSize: 42
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: !transmission.connected ? qsTr("Not connected to Transmission")
                              : transmission.model.count === 0 ? qsTr("No torrents — drop a .torrent file here")
                              : qsTr("Nothing in this filter")
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSize
                    }
                }
            }
        }
    }

    // Drag and drop: .torrent files (from Dolphin, the browser…) or magnet links
    DropArea {
        anchors.fill: parent
        onDropped: (drop) => {
            drop.accept(Qt.CopyAction)
            // Dolphin & co. provide URLs; some sources only provide text
            const items = drop.hasUrls ? Array.from(drop.urls)
                        : drop.hasText ? drop.text.split(/\r?\n/).map(l => l.trim()).filter(l => l.length > 0)
                        : []

            let added = 0
            for (const it of items) {
                const s = it.toString()
                if (s.startsWith("magnet:") || s.startsWith("http://") || s.startsWith("https://")) {
                    transmission.addMagnet(s); ++added
                } else if (s.startsWith("file:") || s.startsWith("/")) {
                    transmission.addTorrentFile(s.startsWith("/") ? "file://" + s : it); ++added
                }
            }
            if (added === 0)
                toast.show(qsTr("Nothing to add: drop a .torrent file or a magnet link"))
        }
        Rectangle {
            anchors { fill: parent; margins: 10 }
            visible: parent.containsDrag
            radius: Theme.radius
            color: Qt.alpha(Theme.accent, 0.08)
            border { color: Theme.accent; width: 2 }
            Text { anchors.centerIn: parent; text: qsTr("Drop to add"); color: Theme.accent; font.pixelSize: 18 }
        }
    }

    // Details: covers the list, the header (speed) stays visible
    DetailsPanel {
        id: detailsPanel
        y: hero.height
        width: parent.width
        height: parent.height - hero.height
    }

    AddDialog { id: addDialog }
    SettingsDialog { id: settingsDialog }

    // Unobtrusive notifications at the bottom; with an "Undo" button after a removal
    Rectangle {
        id: toast
        property alias text: toastText.text
        property bool undoMode: false
        property var pending: []   // messages that arrive while "Undo" is shown: they go next
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 20 }
        // Message width, without overflowing the window: a torrent name can be very long, it is then elided.
        // Measured separately: the implicitWidth of an eliding Text follows its already elided width and the toast would stay too narrow.
        TextMetrics { id: toastMetrics; font: toastText.font; text: toastText.text }
        width: Math.min(toastMetrics.advanceWidth + (undoMode ? undoButton.implicitWidth + toastRow.spacing : 0) + 34,
                        win.width - 24)
        height: 36
        radius: 18
        color: Theme.surfaceHover
        border.color: Theme.border
        opacity: 0
        visible: opacity > 0   // hidden = neither visible nor clickable

        RowLayout {
            id: toastRow
            anchors { fill: parent; leftMargin: 16; rightMargin: 16 }
            spacing: 12
            Text {
                id: toastText
                Layout.fillWidth: true
                textFormat: Text.PlainText   // contains torrent names
                elide: Text.ElideRight
                color: Theme.text
                font.pixelSize: Theme.fontSize
            }
            AbstractButton {
                id: undoButton
                visible: toast.undoMode
                hoverEnabled: true
                text: qsTr("Undo")
                onClicked: transmission.undoTrash()
                contentItem: Text {
                    text: undoButton.text
                    color: Theme.accentLegible
                    font { pixelSize: Theme.fontSize; weight: Font.DemiBold; underline: undoButton.hovered }
                }
                background: Item {}
            }
        }
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Timer { id: toastTimer; interval: toast.undoMode ? 8000 : 2600; onTriggered: toast.next() }

        function present(msg, withUndo) { undoMode = withUndo; text = msg; opacity = 1; toastTimer.restart() }
        function show(msg) {
            // While an undo is offered it is not overwritten (the button would vanish while Ctrl+Z still works):
            // the message waits for its turn
            if (undoMode && transmission.undoAvailable) {
                if (pending.length < 3) pending = pending.concat([msg])
                return
            }
            present(msg, false)
        }
        function showUndo(msg) { present(msg, true) }
        // End of a toast: the next pending message, otherwise hide
        function next() {
            if (pending.length > 0) {
                const msg = pending[0]
                pending = pending.slice(1)
                present(msg, false)
            } else {
                opacity = 0
            }
        }
    }

    // Undo is only offered for 8 seconds (the toast and Ctrl+Z go away together)
    Timer { id: undoExpiry; interval: 8000; onTriggered: transmission.discardUndo() }

    Connections {
        target: transmission
        function onNotify(message) { toast.show(message) }
        function onUndoOffered(message) { toast.showUndo(message); undoExpiry.restart() }
        function onUndoAvailableChanged() {
            // Undone or expired: no more button; show the pending message, or hide the toast
            if (!transmission.undoAvailable) {
                undoExpiry.stop()
                if (toast.undoMode) toast.next()
            }
        }
    }
}
