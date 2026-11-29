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
            Kirigami.FormData.label: "Hôte :"
            placeholderText: "localhost"
        }
        QQC2.SpinBox {
            id: portField
            Kirigami.FormData.label: "Port :"
            from: 1
            to: 65535
            editable: true
        }
        QQC2.CheckBox {
            id: httpsCheck
            text: "HTTPS (reverse proxy)"
        }
        QQC2.TextField {
            id: userField
            Kirigami.FormData.label: "Utilisateur :"
            placeholderText: "(aucun)"
        }
        QQC2.TextField {
            id: passField
            Kirigami.FormData.label: "Mot de passe :"
            echoMode: TextInput.Password
        }
        QQC2.SpinBox {
            id: pollField
            Kirigami.FormData.label: "Rafraîchir toutes les (s) :"
            from: 1
            to: 60
            editable: true
        }
    }
}
