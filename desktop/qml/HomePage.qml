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

    // um cartão por aparelho, com as ações dele
    ListView {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 306)   // dois à vista; o resto rola
        visible: count > 0; clip: true; spacing: 10
        boundsBehavior: Flickable.StopAtBounds
        model: backend.devices
        delegate: Card {
            id: dev
            required property var modelData
            readonly property bool online: modelData.online
            width: ListView.view.width; height: 148
            border.color: modelData.id === backend.scope ? LinkStyle.accent : LinkStyle.line
            RowLayout {
                anchors.fill: parent; anchors.margins: 16; spacing: 18
                ColumnLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true; spacing: 6
                    RowLayout {
                        Text { text: dev.modelData.name; textFormat: Text.PlainText; color: LinkStyle.text; font.pixelSize: 19; font.weight: Font.Bold; Layout.fillWidth: true; elide: Text.ElideRight }
                        ToolButton { text: qsTr("Forget"); font.pixelSize: 11; palette.buttonText: LinkStyle.muted; background: null
                            onClicked: { confirm.devId = dev.modelData.id; confirm.name = dev.modelData.name; confirm.open() } }
                    }
                    RowLayout {
                        spacing: 8
                        Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4; color: dev.online ? LinkStyle.ok : LinkStyle.muted }
                        Text { color: LinkStyle.muted
                            text: dev.online ? (dev.modelData.usb ? qsTr("Connected over USB") : qsTr("Connected over Wi-Fi")) : qsTr("Offline") }
                        Rectangle {   // bateria
                            visible: dev.online && dev.modelData.battery >= 0
                            Layout.leftMargin: 10; Layout.preferredWidth: 90; Layout.preferredHeight: 6; radius: 3; color: LinkStyle.line
                            Rectangle { height: parent.height; radius: 3; width: parent.width * Math.max(0, dev.modelData.battery) / 100
                                color: dev.modelData.battery <= 20 && !dev.modelData.charging ? "#e5534b" : LinkStyle.ok }
                        }
                        Text { visible: dev.online && dev.modelData.battery >= 0; color: LinkStyle.muted
                            text: dev.modelData.battery + "%" + (dev.modelData.charging ? " ⚡" : "") }
                    }
                    Item { Layout.fillHeight: true }
                    RowLayout {
                        spacing: 8
                        Btn { text: qsTr("Send files"); primary: true; enabled: dev.online
                            onClicked: { backend.scope = dev.modelData.id; root.navigate(4) } }
                        Btn { text: qsTr("Mirror screen"); enabled: dev.online && backend.castIds.indexOf(dev.modelData.id) < 0
                            onClicked: { backend.scope = dev.modelData.id; backend.startCast() } }
                        Btn { enabled: dev.online
                            text: backend.monitorDevice === dev.modelData.id ? qsTr("Stop second screen") : qsTr("Second screen")
                            onClicked: backend.monitorDevice === dev.modelData.id ? backend.closeMonitor() : backend.openMonitor(dev.modelData.id) }
                    }
                }
            }
        }
    }

    RowLayout {
        visible: backend.devices.length > 0
        Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
        RecentList {
            title: qsTr("Recent notifications")
            empty: qsTr("No notifications.")
            items: backend.notifications.slice(0, 20).map(n => ({ top: n.app + "  ·  " + n.time, bottom: [n.title, n.text].filter(s => s).join(": "), path: "" }))
            onOpen: root.navigate(1)
        }
        RecentList {
            title: qsTr("Recent files")
            empty: qsTr("No files yet.")
            items: backend.transfers.slice(0, 20).map(t => ({ top: (t.incoming ? "↓  " : "↑  ") + t.state, bottom: t.name, path: t.path }))
            onOpen: (path) => path ? backend.openPath(path) : root.navigate(4)
        }
    }
    Item { visible: backend.devices.length === 0; Layout.fillHeight: true }

    component RecentList: Card {
        id: box
        property string title
        property string empty
        property var items: []
        signal open(string path)
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 14; spacing: 8
            Text { text: box.title; color: LinkStyle.text; font.weight: Font.DemiBold }
            Text { visible: box.items.length === 0; text: box.empty; color: LinkStyle.muted }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 2
                model: box.items
                delegate: ItemDelegate {
                    id: line
                    required property var modelData
                    width: ListView.view.width; height: 46; padding: 6
                    onClicked: box.open(line.modelData.path)
                    background: Rectangle { radius: 8; color: line.hovered ? LinkStyle.soft : "transparent" }
                    contentItem: Column {
                        spacing: 2
                        Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: line.modelData.top; color: LinkStyle.muted; font.pixelSize: 11 }
                        Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: line.modelData.bottom.replace(/\n/g, " "); color: LinkStyle.text }
                    }
                }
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
