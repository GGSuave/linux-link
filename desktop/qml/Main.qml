import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1040; height: 680; minimumWidth: 860; minimumHeight: 540
    visible: false
    title: "LinuxLink"
    color: LinkStyle.bg
    onClosing: (c) => { c.accepted = false; win.hide() }

    property int page: 0

    Connections {
        target: backend
        function onPairingSucceeded(name) { pairPopup.close(); toast.show("Pareado com " + name) }
        function onInfo(text) { toast.show(text) }
    }

    RowLayout {
        anchors.fill: parent; spacing: 0

        Rectangle {
            Layout.fillHeight: true; Layout.preferredWidth: 220
            color: LinkStyle.side
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 12; spacing: 4
                Text { text: "LinuxLink"; color: LinkStyle.text; font.pixelSize: 20; font.weight: Font.Bold; Layout.margins: 10; Layout.bottomMargin: 14 }
                Repeater {
                    model: [
                        { t: "Início", i: "go-home" }, { t: "Notificações", i: "notifications" },
                        { t: "Mensagens", i: "mail-message" }, { t: "Fotos", i: "folder-pictures" },
                        { t: "Arquivos", i: "folder-download" }, { t: "Tela", i: "video-display" }
                    ]
                    delegate: ItemDelegate {
                        id: nav
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true; implicitHeight: 42; leftPadding: 14
                        text: modelData.t + (index === 1 && backend.notifications.length ? "  " + backend.notifications.length : "")
                        icon.name: modelData.i; icon.color: LinkStyle.text; spacing: 12
                        palette.text: LinkStyle.text
                        font.weight: win.page === index ? Font.DemiBold : Font.Normal
                        background: Rectangle { radius: 21; color: win.page === nav.index ? LinkStyle.soft : nav.hovered ? LinkStyle.line : "transparent" }
                        onClicked: win.page = index
                    }
                }
                Item { Layout.fillHeight: true }
                Text { Layout.margins: 10; color: LinkStyle.muted; font.pixelSize: 11
                    text: backend.listening ? "Porta " + backend.port : "Servidor parado" }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0

            Rectangle {   // chamada em andamento
                visible: !!backend.call.state
                Layout.fillWidth: true; Layout.preferredHeight: 64; color: LinkStyle.soft
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 28; anchors.rightMargin: 28
                    Text { Layout.fillWidth: true; color: LinkStyle.text; font.weight: Font.DemiBold; textFormat: Text.PlainText
                        text: (backend.call.state === "ringing" ? "Chamada de " : "Em chamada: ") + (backend.call.who || "") }
                    Btn { visible: backend.call.state === "ringing"; text: "Atender"; primary: true; tint: "#2e9e52"; onClicked: backend.callAction("answer") }
                    Btn { text: backend.call.state === "ringing" ? "Recusar" : "Desligar"; primary: true; tint: "#d0443c"; onClicked: backend.callAction("reject") }
                }
            }

            StackLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                currentIndex: win.page
                HomePage { onPairRequested: { backend.startPairing(); pairPopup.open() } onNavigate: (i) => win.page = i }
                NotificationsPage {}
                MessagesPage {}
                PhotosPage {}
                FilesPage {}
                ScreenPage {}
            }
        }
    }

    MirrorWindow {}

    DropArea {
        id: drop
        anchors.fill: parent
        onDropped: (d) => { if (d.hasUrls) { backend.sendFiles(d.urls); win.page = 4 } }
        Rectangle {
            anchors.fill: parent; visible: drop.containsDrag; color: LinkStyle.fade(LinkStyle.accent, 0.25)
            border.color: LinkStyle.accent; border.width: 3
            Text { anchors.centerIn: parent; text: "Solte para enviar ao celular"; color: LinkStyle.text; font.pixelSize: 22; font.weight: Font.Bold }
        }
    }

    Popup {
        id: pairPopup
        anchors.centerIn: parent; modal: true; width: 420; padding: 24
        closePolicy: Popup.CloseOnEscape
        onClosed: backend.cancelPairing()
        background: Card {}
        contentItem: ColumnLayout {
            spacing: 12
            Text { text: "Parear celular"; color: LinkStyle.text; font.pixelSize: 19; font.weight: Font.Bold }
            Text { text: "No app LinuxLink, toque em “Ler QR code do PC”. Os dois precisam estar na mesma rede."
                color: LinkStyle.muted; wrapMode: Text.Wrap; Layout.fillWidth: true }
            Image {
                Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 300; Layout.preferredHeight: 300
                sourceSize: Qt.size(300, 300); smooth: false; cache: false
                source: backend.pairingUri ? "image://qr/" + encodeURIComponent(backend.pairingUri) : ""
            }
            Text { text: "O código expira em 5 minutos."; color: LinkStyle.muted; font.pixelSize: 11; Layout.alignment: Qt.AlignHCenter }
            Btn { text: "Cancelar"; Layout.alignment: Qt.AlignRight; onClicked: pairPopup.close() }
        }
    }

    Rectangle {
        id: toast
        parent: Overlay.overlay
        z: 1000
        function show(t) { label.text = t; opacity = 1; hide.restart() }
        anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 24
        width: label.implicitWidth + 36; height: 40; radius: 20; color: "#2b2b2f"; opacity: 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Text { id: label; anchors.centerIn: parent; color: "white"; textFormat: Text.PlainText }
        Timer { id: hide; interval: 3500; onTriggered: toast.opacity = 0 }
    }
}
