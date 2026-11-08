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
        const s = transmission.formatSpeed(bps)
        if (bps <= 0) return { value: "0", unit: "Ko/s" }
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
                     ? qsTr("Mode lent activé (%1 Ko/s en réception, %2 Ko/s en envoi) — cliquer pour désactiver").arg(transmission.altSpeedDown).arg(transmission.altSpeedUp)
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
            Info { text: "↑ " + transmission.formatSpeed(transmission.uploadSpeed); color: transmission.uploadSpeed > 0 ? Theme.seed : Theme.textFaint }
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
                Text { Layout.fillWidth: true; text: transmission.lastError; color: Theme.error; elide: Text.ElideRight; font.pixelSize: Theme.fontSmall + 1 }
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

        // Filtres : sélecteur segmenté
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.sideMargin
            Layout.rightMargin: Theme.sideMargin
            Layout.topMargin: 12
            Layout.preferredHeight: Theme.controlHeight
            radius: 8
            color: Theme.surface
            border.color: Theme.border

            RowLayout {
                anchors { fill: parent; margins: 2 }
                spacing: 0

                Repeater {
                    model: [
                        { key: "all",         label: qsTr("Tous") },
                        { key: "downloading", label: qsTr("En cours") },
                        { key: "seeding",     label: qsTr("Partage") },
                        { key: "paused",      label: qsTr("Pause") },
                        { key: "error",       label: qsTr("Erreurs") }
                    ]
                    delegate: AbstractButton {
                        id: seg
                        required property var modelData
                        readonly property bool active: filter.category === modelData.key
                        // « Erreurs » n'apparaît que s'il y en a
                        visible: modelData.key !== "error" || transmission.model.errorCount > 0 || active
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        hoverEnabled: true
                        onClicked: filter.category = modelData.key
                        background: Rectangle {
                            radius: 6
                            color: seg.active ? Theme.segment : seg.hovered ? Qt.alpha(Theme.text, 0.06) : "transparent"
                            border.color: seg.active ? Theme.border : "transparent"
                        }
                        contentItem: Text {
                            // Libellé + nombre de torrents dans cet état (le nombre en plus discret)
                            textFormat: Text.StyledText
                            text: seg.modelData.label + "  <font color=\"" + Theme.textFaint + "\">"
                                  + win.countFor(seg.modelData.key) + "</font>"
                            color: seg.modelData.key === "error" ? Theme.error
                                   : seg.active ? Theme.text : Theme.textMuted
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
                    onDeleteFilesRequested: (id, name) => deleteDialog.ask(id, name)
                    onOpenRequested: (id) => win.lastOpenedId = id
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

    AddDialog { id: addDialog }
    SettingsDialog { id: settingsDialog }

    // Confirmation avant de supprimer les fichiers du disque (seule suppression irréversible)
    Popup {
        id: deleteDialog
        property int torrentId
        property string torrentName
        function ask(id, name) { torrentId = id; torrentName = name; open() }

        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(440, win.width - 48)
        padding: 20
        Overlay.modal: Rectangle { color: "#99000000" }
        background: Rectangle { radius: Theme.radius; color: Theme.window; border.color: Theme.border }

        contentItem: ColumnLayout {
            spacing: 12
            Text { text: qsTr("Supprimer les fichiers ?"); color: Theme.text; font { pixelSize: 17; weight: Font.DemiBold } }
            Text { Layout.fillWidth: true; text: deleteDialog.torrentName; color: Theme.textMuted; elide: Text.ElideMiddle; font.pixelSize: Theme.fontSmall + 1 }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Le torrent est retiré de la liste et ses fichiers téléchargés sont supprimés du disque. Cette action est irréversible.")
                color: Theme.error
                font.pixelSize: Theme.fontSize
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Annuler"); onClicked: deleteDialog.close()
                    contentItem: Text { text: parent.text; color: Theme.textMuted; font.pixelSize: Theme.fontSize }
                    background: Item {}
                }
                Button {
                    text: qsTr("Supprimer")
                    onClicked: { transmission.remove(deleteDialog.torrentId, true); deleteDialog.close() }
                    contentItem: Text { text: parent.text; color: Theme.contrast(Theme.error); font { pixelSize: Theme.fontSize; weight: Font.DemiBold } horizontalAlignment: Text.AlignHCenter }
                    leftPadding: 14; rightPadding: 14; topPadding: 6; bottomPadding: 6
                    background: Rectangle { radius: Theme.radiusSmall; color: Theme.error }
                }
            }
        }
    }

    // Notifications discrètes en bas
    Rectangle {
        id: toast
        property alias text: toastText.text
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 20 }
        width: toastText.implicitWidth + 32
        height: 36
        radius: 18
        color: Theme.surfaceHover
        border.color: Theme.border
        opacity: 0
        Text { id: toastText; anchors.centerIn: parent; color: Theme.text; font.pixelSize: Theme.fontSize }
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Timer { id: toastTimer; interval: 2600; onTriggered: toast.opacity = 0 }
        function show(msg) { text = msg; opacity = 1; toastTimer.restart() }
    }

    Connections {
        target: transmission
        function onNotify(message) { toast.show(message) }
    }
}
