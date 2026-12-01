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

    // Dernier torrent ouvert par double-clic (mis en évidence dans la liste)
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
    // Échap referme le panneau de détails
    Shortcut { sequence: "Escape"; enabled: transmission.detailsId >= 0; onActivated: detailsPanel.close() }
    // Ctrl+Z annule la dernière mise à la corbeille (proposé quelques secondes dans le toast)
    Shortcut { sequence: StandardKey.Undo; enabled: transmission.undoAvailable; onActivated: transmission.undoTrash() }

    // Historique du débit de réception pour la courbe (1 point / seconde)
    property var speedHistory: new Array(90).fill(0)
    Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: {
            const h = win.speedHistory.slice(1)
            h.push(transmission.downloadSpeed)
            win.speedHistory = h
        }
    }

    // Retour sur « Tous » si le dernier torrent en erreur disparaît
    Connections {
        target: transmission.model
        function onCountChanged() {
            if (filter.category === "error" && transmission.model.errorCount === 0)
                filter.category = "all"
        }
    }

    // Nombre de torrents dans l'état d'un filtre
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

    // Vitesse découpée en valeur + unité pour l'affichage en grand
    function speedParts(bps) {
        const s = transmission.format.speed(bps)
        if (bps <= 0) return { value: "0", unit: qsTr("ko/s") }
        const i = s.indexOf(" ")
        return { value: s.substring(0, i), unit: s.substring(i + 1) }
    }
    readonly property var down: speedParts(transmission.downloadSpeed)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ─── En-tête : débit + boutons, avec la courbe en arrière-plan (bord à bord) ───
        Item {
            id: hero
            Layout.fillWidth: true
            implicitHeight: heroContent.implicitHeight + 12

            Sparkline {
                anchors.fill: parent
                topInset: 34          // la courbe reste sous « RÉCEPTION » ; le texte passe devant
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
                    text: qsTr("Réception")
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

            IconButton { glyph: "▶"; tip: qsTr("Tout reprendre"); onClicked: transmission.startAll() }
            IconButton { glyph: "❚❚"; tip: qsTr("Tout mettre en pause"); onClicked: transmission.stopAll() }
            IconButton {
                glyph: "🐢"
                enabled: transmission.connected
                active: transmission.altSpeedEnabled
                tip: transmission.altSpeedEnabled
                     ? qsTr("Mode lent activé (%1 ko/s en réception, %2 ko/s en envoi) — cliquer pour désactiver").arg(transmission.altSpeedDown).arg(transmission.altSpeedUp)
                     : qsTr("Activer le mode lent")
                onClicked: transmission.setAltSpeed(!transmission.altSpeedEnabled)
            }
            IconButton { glyph: "⚙"; tip: qsTr("Réglages (Ctrl+,)"); onClicked: settingsDialog.open() }

            Button {
                id: addButton
                Layout.leftMargin: 4
                text: qsTr("+  Ajouter")
                onClicked: addDialog.open()
                hoverEnabled: true
                contentItem: Text { text: addButton.text; color: Theme.accentText; font { pixelSize: Theme.fontSize; weight: Font.DemiBold } horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                background: Rectangle { implicitHeight: 30; implicitWidth: 96; radius: 15; color: Theme.accent; opacity: addButton.hovered ? 0.85 : 1 }
            }
        }

        // Envoi, nombre de torrents, espace libre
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
            Info { visible: transmission.freeSpace.length > 0; text: qsTr("%1 libres").arg(transmission.freeSpace); Layout.fillWidth: true }
            Item { Layout.fillWidth: true; visible: transmission.freeSpace.length === 0 }
        }

            }
        }

        // Bandeau d'erreur de connexion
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
                    text: qsTr("Réglages")
                    onClicked: settingsDialog.open()
                    contentItem: Text { text: parent.text; color: Theme.error; font { pixelSize: Theme.fontSmall + 1; underline: true } }
                    background: Item {}
                }
            }
        }

        // Recherche (même hauteur que le sélecteur)
        TextField {
            id: search
            Layout.fillWidth: true
            Layout.leftMargin: Theme.sideMargin
            Layout.rightMargin: Theme.sideMargin
            Layout.topMargin: 16
            Layout.preferredHeight: Theme.controlHeight
            placeholderText: qsTr("Rechercher…")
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

        // Filtres
        SegmentedControl {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.sideMargin
            Layout.rightMargin: Theme.sideMargin
            Layout.topMargin: 12
            Layout.preferredHeight: Theme.controlHeight
            model: [
                { key: "all",         label: qsTr("Tous") },
                { key: "downloading", label: qsTr("En cours") },
                { key: "seeding",     label: qsTr("Partage") },
                { key: "paused",      label: qsTr("Pause") },
                // « Erreurs » n'apparaît que s'il y en a
                { key: "error",       label: qsTr("Erreurs"), danger: true, hidden: transmission.model.errorCount === 0 }
            ]
            current: filter.category
            countFor: win.countFor
            onSelected: (key) => filter.category = key
        }

        // Liste (fond « View », pleine largeur)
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

                // Réorganisation de la file (voir TorrentDelegate) : désactivée pendant une recherche,
                // l'ordre affiché ne serait alors pas celui de la file
                property int dragFrom: -1
                property int dropIndex: -1
                readonly property bool canReorder: search.text.length === 0 && transmission.connected
                // Pendant le glissement, tous les délégués restent instanciés : celui qu'on tire ne doit pas
                // être détruit quand le défilement automatique l'éloigne de la zone visible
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

                // État vide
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
                        text: !transmission.connected ? qsTr("Pas connecté à Transmission")
                              : transmission.model.count === 0 ? qsTr("Aucun torrent — glisse un fichier .torrent ici")
                              : qsTr("Rien dans ce filtre")
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSize
                    }
                }
            }
        }
    }

    // Glisser-déposer : fichiers .torrent (depuis Dolphin, le navigateur…) ou liens magnet
    DropArea {
        anchors.fill: parent
        onDropped: (drop) => {
            drop.accept(Qt.CopyAction)
            // Dolphin & co. fournissent des URLs ; certaines sources ne donnent que du texte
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
                toast.show(qsTr("Rien à ajouter : dépose un fichier .torrent ou un lien magnet"))
        }
        Rectangle {
            anchors { fill: parent; margins: 10 }
            visible: parent.containsDrag
            radius: Theme.radius
            color: Qt.alpha(Theme.accent, 0.08)
            border { color: Theme.accent; width: 2 }
            Text { anchors.centerIn: parent; text: qsTr("Dépose pour ajouter"); color: Theme.accent; font.pixelSize: 18 }
        }
    }

    // Détails : recouvre la liste, l'en-tête (débit) reste visible
    DetailsPanel {
        id: detailsPanel
        y: hero.height
        width: parent.width
        height: parent.height - hero.height
    }

    AddDialog { id: addDialog }
    SettingsDialog { id: settingsDialog }

    // Notifications discrètes en bas ; avec un bouton « Annuler » après un retrait
    Rectangle {
        id: toast
        property alias text: toastText.text
        property bool undoMode: false
        property var pending: []   // messages arrivés pendant qu'« Annuler » est affiché : ils passent ensuite
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 20 }
        // La largeur du message, sans dépasser la fenêtre : un nom de torrent peut être très long, il est alors tronqué.
        // Mesurée à part : l'implicitWidth d'un Text qui élide suit sa largeur déjà tronquée et le toast resterait trop étroit.
        TextMetrics { id: toastMetrics; font: toastText.font; text: toastText.text }
        width: Math.min(toastMetrics.advanceWidth + (undoMode ? undoButton.implicitWidth + toastRow.spacing : 0) + 34,
                        win.width - 24)
        height: 36
        radius: 18
        color: Theme.surfaceHover
        border.color: Theme.border
        opacity: 0
        visible: opacity > 0   // masqué = ni visible ni cliquable

        RowLayout {
            id: toastRow
            anchors { fill: parent; leftMargin: 16; rightMargin: 16 }
            spacing: 12
            Text {
                id: toastText
                Layout.fillWidth: true
                textFormat: Text.PlainText   // contient des noms de torrents
                elide: Text.ElideRight
                color: Theme.text
                font.pixelSize: Theme.fontSize
            }
            AbstractButton {
                id: undoButton
                visible: toast.undoMode
                hoverEnabled: true
                text: qsTr("Annuler")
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
            // Tant qu'une annulation est proposée on ne l'écrase pas (le bouton disparaîtrait alors que Ctrl+Z marche
            // encore) : le message attend son tour
            if (undoMode && transmission.undoAvailable) {
                if (pending.length < 3) pending = pending.concat([msg])
                return
            }
            present(msg, false)
        }
        function showUndo(msg) { present(msg, true) }
        // Fin d'un toast : le message suivant en attente, sinon on masque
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

    // L'annulation n'est proposée que 8 secondes (le toast et Ctrl+Z disparaissent ensemble)
    Timer { id: undoExpiry; interval: 8000; onTriggered: transmission.discardUndo() }

    Connections {
        target: transmission
        function onNotify(message) { toast.show(message) }
        function onUndoOffered(message) { toast.showUndo(message); undoExpiry.restart() }
        function onUndoAvailableChanged() {
            // Annulé ou expiré : plus de bouton ; on passe au message en attente, ou on masque le toast
            if (!transmission.undoAvailable) {
                undoExpiry.stop()
                if (toast.undoMode) toast.next()
            }
        }
    }
}
