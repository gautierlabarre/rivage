// SPDX-FileCopyrightText: 2026 Gautier LABARRE
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

KCM.SimpleKCM {
    property alias cfg_host: hostField.text
    property alias cfg_port: portField.value
    property alias cfg_https: httpsCheck.checked
    property alias cfg_username: userField.text
    property alias cfg_password: passField.text
    property alias cfg_pollSeconds: pollField.value

    Kirigami.FormLayout {
        QQC2.TextField {
            id: hostField
            Kirigami.FormData.label: i18n("Host:")
            placeholderText: "localhost"
        }
        QQC2.SpinBox {
            id: portField
            Kirigami.FormData.label: i18n("Port:")
            from: 1
            to: 65535
            editable: true
        }
        QQC2.CheckBox {
            id: httpsCheck
            Kirigami.FormData.label: i18n("Encryption:")
            text: i18n("Use HTTPS (reverse proxy)")
        }
        QQC2.TextField {
            id: userField
            Kirigami.FormData.label: i18n("Username:")
            placeholderText: i18n("(none)")
        }
        QQC2.TextField {
            id: passField
            Kirigami.FormData.label: i18n("Password:")
            echoMode: TextInput.Password
        }
        QQC2.SpinBox {
            id: pollField
            Kirigami.FormData.label: i18n("Refresh every (s):")
            from: 1
            to: 60
            editable: true
        }
    }
}
