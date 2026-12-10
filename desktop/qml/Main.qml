import QtQuick
import QtQml.Models
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1040; height: 700; minimumWidth: 860; minimumHeight: 600
    visible: false
    title: "LinuxLink"
    color: LinkStyle.bg
    onClosing: (c) => { c.accepted = false; win.hide() }

    property int page: 0

    Connections {
        target: backend
        function onPairingSucceeded(name) { pairPopup.close(); toast.show(qsTr("Paired with %1").arg(name)) }
        function onInfo(text) { toast.show(text) }
    }

    RowLayout {
        anchors.fill: parent; spacing: 0

        Rectangle {
            Layout.fillHeight: true; Layout.preferredWidth: 240
            color: LinkStyle.side
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 12; spacing: 4
                Text { text: "LinuxLink"; color: LinkStyle.text; font.pixelSize: 20; font.weight: Font.Bold; Layout.margins: 10; Layout.topMargin: 6; Layout.bottomMargin: 8 }
                DevicePanel { Layout.fillWidth: true }
                Repeater {
                    model: [
                        { t: qsTr("Home"), i: "go-home" }, { t: qsTr("Notifications"), i: "notifications" },
                        { t: qsTr("Messages"), i: "mail-message" }, { t: qsTr("Photos"), i: "folder-pictures" },
                        { t: qsTr("Files"), i: "folder-download" }, { t: qsTr("Screen"), i: "video-display" }
                    ]
                    delegate: ItemDelegate {
                        id: nav
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true; implicitHeight: 40; leftPadding: 14
                        text: modelData.t + (index === 1 && backend.notifications.length ? "  " + backend.notifications.length : "")
                        icon.name: modelData.i; icon.color: LinkStyle.text; spacing: 12
                        palette.text: LinkStyle.text
                        font.weight: win.page === index ? Font.DemiBold : Font.Normal
                        background: Rectangle { radius: 20; color: win.page === nav.index ? LinkStyle.soft : nav.hovered ? LinkStyle.line : "transparent" }
                        onClicked: win.page = index
                    }
                }
                Item { Layout.fillHeight: true }
                Text { Layout.margins: 10; color: LinkStyle.muted; font.pixelSize: 11
                    text: backend.listening ? qsTr("Port %1").arg(backend.port) : qsTr("Server stopped") }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0

            Repeater {   // chamadas em andamento
                model: backend.calls
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true; Layout.preferredHeight: 64; color: LinkStyle.soft
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 28; anchors.rightMargin: 28
                        Text { Layout.fillWidth: true; color: LinkStyle.text; font.weight: Font.DemiBold; textFormat: Text.PlainText; elide: Text.ElideRight
                            text: (modelData.state === "ringing" ? qsTr("Call from %1") : qsTr("On call: %1")).arg(modelData.who) + "  ·  " + modelData.deviceName }
                        Btn { visible: modelData.state === "ringing"; text: qsTr("Answer"); primary: true; tint: "#2e9e52"; onClicked: backend.callAction(modelData.device, "answer") }
                        Btn { text: modelData.state === "ringing" ? qsTr("Decline") : qsTr("Hang up"); primary: true; tint: "#d0443c"; onClicked: backend.callAction(modelData.device, "reject") }
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                // abas ocultas não podem ditar a altura mínima (empurrariam o rodapé para fora)
                Layout.minimumHeight: 0; Layout.preferredHeight: 0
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

    // uma janela por aparelho espelhando
    Instantiator {
        model: SyncModel { source: backend.castIds.map(id => ({ uid: id })) }
        delegate: MirrorWindow {
            required property string uid
            devId: uid
        }
    }

    DropArea {
        id: drop
        anchors.fill: parent
        onDropped: (d) => { if (d.hasUrls) { backend.sendFiles(d.urls); win.page = 4 } }
        Rectangle {
            anchors.fill: parent; visible: drop.containsDrag; color: LinkStyle.fade(LinkStyle.accent, 0.25)
            border.color: LinkStyle.accent; border.width: 3
            Text { anchors.centerIn: parent; text: backend.scope === "" ? qsTr("Drop to send to all devices") : qsTr("Drop to send to the selected device")
                color: LinkStyle.text; font.pixelSize: 22; font.weight: Font.Bold }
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
            Text { text: qsTr("Pair a phone or tablet"); color: LinkStyle.text; font.pixelSize: 19; font.weight: Font.Bold }
            Text { text: qsTr("In the LinuxLink app, tap “Scan the PC's QR code”. Both must be on the same network.")
                color: LinkStyle.muted; wrapMode: Text.Wrap; Layout.fillWidth: true }
            Image {
                Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 300; Layout.preferredHeight: 300
                sourceSize: Qt.size(300, 300); smooth: false; cache: false
                source: backend.pairingUri ? "image://qr/" + encodeURIComponent(backend.pairingUri) : ""
            }
            Text { text: backend.pairingUri ? qsTr("The code expires in 5 minutes.") : qsTr("The code has expired."); color: LinkStyle.muted; font.pixelSize: 11; Layout.alignment: Qt.AlignHCenter }
            ColumnLayout {
                visible: backend.firewallPending
                Layout.fillWidth: true; spacing: 8
                Text { text: qsTr("A firewall is active on this PC and may block the connection.")
                    color: LinkStyle.muted; wrapMode: Text.Wrap; Layout.fillWidth: true }
                Btn { text: qsTr("Allow in firewall"); enabled: !backend.firewallBusy; Layout.alignment: Qt.AlignHCenter
                    onClicked: backend.allowFirewall() }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Btn { text: qsTr("Generate another"); visible: !backend.pairingUri; primary: true; onClicked: backend.startPairing() }
                Btn { text: qsTr("Cancel"); onClicked: pairPopup.close() }
            }
        }
    }

    Rectangle {
        id: toast
        parent: Overlay.overlay
        z: 1000
        function show(t) { label.text = t; opacity = 1; hide.restart() }
        anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 24
        width: Math.min(label.implicitWidth + 36, win.width - 48); height: 40; radius: 20; color: "#2b2b2f"; opacity: 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Text { id: label; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 36); elide: Text.ElideRight; color: "white"; textFormat: Text.PlainText }
        Timer { id: hide; interval: 3500; onTriggered: toast.opacity = 0 }
    }
}
