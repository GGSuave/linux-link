import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: qsTr("Home")
    signal pairRequested()
    signal navigate(int index)
    actions: Btn { text: qsTr("Add device"); primary: true; onClicked: root.pairRequested() }

    Card {
        visible: backend.devices.length === 0
        Layout.fillWidth: true; Layout.preferredHeight: 110
        Column {
            anchors.centerIn: parent; spacing: 6
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("No paired device"); color: LinkStyle.text; font.pixelSize: 18; font.weight: Font.DemiBold }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Click “Add device” and scan the QR code with the app."); color: LinkStyle.muted }
        }
    }

    RowLayout {
        Layout.fillWidth: true; spacing: 12
        visible: backend.devices.length > 0
        Repeater {
            model: [
                { t: qsTr("Send files"), s: qsTr("Or drag onto the window"), page: 4 },
                { t: qsTr("View photos"), s: qsTr("The most recent ones"), page: 3 },
                { t: qsTr("Messages"), s: qsTr("Read and send SMS"), page: 2 },
                { t: qsTr("Screen"), s: qsTr("Mirror or use as a monitor"), page: 5 }
            ]
            delegate: Card {
                required property var modelData
                Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.preferredHeight: 92
                color: area.containsMouse ? LinkStyle.soft : LinkStyle.card
                Column {
                    anchors.fill: parent; anchors.margins: 16; spacing: 6
                    Text { text: modelData.t; color: LinkStyle.text; font.weight: Font.DemiBold; width: parent.width; elide: Text.ElideRight }
                    Text { text: modelData.s; color: LinkStyle.muted; font.pixelSize: 12; width: parent.width; wrapMode: Text.Wrap }
                }
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: root.navigate(modelData.page) }
            }
        }
    }

    Text { text: qsTr("Paired devices"); color: LinkStyle.muted; font.weight: Font.DemiBold; visible: backend.devices.length > 0; Layout.topMargin: 8 }
    ListView {
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 8
        model: backend.devices
        delegate: Card {
            required property var modelData
            width: ListView.view.width; height: 72
            border.color: modelData.id === backend.scope ? LinkStyle.accent : LinkStyle.line
            MouseArea { anchors.fill: parent; onClicked: backend.scope = backend.scope === modelData.id ? "" : modelData.id }
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 12; spacing: 14
                Rectangle {
                    Layout.preferredWidth: 44; Layout.preferredHeight: 44; radius: 22
                    color: modelData.online ? LinkStyle.soft : LinkStyle.line
                    ToolButton { anchors.centerIn: parent; enabled: false; icon.name: "smartphone"; icon.width: 24; icon.height: 24
                        icon.color: LinkStyle.text; background: null }
                }
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 3
                    Text { text: modelData.name; textFormat: Text.PlainText; color: LinkStyle.text; font.pixelSize: 16; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                    RowLayout {
                        Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4; color: modelData.online ? LinkStyle.ok : LinkStyle.muted }
                        Text { color: LinkStyle.muted; font.pixelSize: 12
                            text: (modelData.online ? (modelData.usb ? qsTr("Connected over USB") : qsTr("Connected over Wi-Fi")) : qsTr("Offline"))
                                + (modelData.online && modelData.battery >= 0 ? "  ·  " + qsTr("Battery %1%").arg(modelData.battery) + (modelData.charging ? " ⚡" : "") : "") }
                    }
                }
                Btn { text: qsTr("Forget"); onClicked: { confirm.devId = modelData.id; confirm.name = modelData.name; confirm.open() } }
            }
        }
    }

    Popup {
        id: confirm
        property string devId
        property string name
        parent: Overlay.overlay
        anchors.centerIn: parent; modal: true; width: 380; padding: 24
        background: Card {}
        contentItem: ColumnLayout {
            spacing: 14
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: qsTr("Forget %1?").arg(confirm.name); color: LinkStyle.text; font.pixelSize: 18; font.weight: Font.Bold }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("To connect again you will need to scan a new QR code."); color: LinkStyle.muted }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Btn { text: qsTr("Cancel"); onClicked: confirm.close() }
                Btn { text: qsTr("Forget"); primary: true; tint: "#d0443c"; onClicked: { backend.forgetDevice(confirm.devId); confirm.close() } }
            }
        }
    }
}
