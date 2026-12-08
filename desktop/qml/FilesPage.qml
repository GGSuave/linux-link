import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

PageFrame {
    id: root
    title: qsTr("Files")
    actions: [
        Btn { text: qsTr("Open folder"); onClicked: backend.openPath(backend.downloadDir) },
        Btn { text: qsTr("Send files"); primary: true; enabled: root.targets.length > 0; onClicked: dialog.open() }
    ]
    FileDialog { id: dialog; fileMode: FileDialog.OpenFiles; onAccepted: backend.sendFiles(selectedFiles) }

    Card {
        Layout.fillWidth: true; Layout.preferredHeight: 110
        Column {
            anchors.centerIn: parent; spacing: 6; width: parent.width - 32
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; color: LinkStyle.text; font.pixelSize: 16; font.weight: Font.DemiBold; textFormat: Text.PlainText
                text: root.targets.length === 0 ? qsTr("No device connected")
                    : qsTr("Drag files to send to %1").arg(root.targets.map(d => d.name).join(qsTr(" and "))) }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: LinkStyle.muted; font.pixelSize: 12
                text: qsTr("On the phone: Share › Send to PC. Received files go to %1").arg(backend.downloadDir) }
        }
    }
    ListView {
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 8
        model: SyncModel { source: backend.transfers }
        delegate: Card {
            id: row
            required property var model
            width: ListView.view.width; height: 62
            MouseArea { anchors.fill: parent; onClicked: backend.openPath(row.model.path) }
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 12; spacing: 6
                RowLayout {
                    Text { text: (row.model.incoming ? "↓  " : "↑  ") + row.model.name + (root.showDevice ? "  ·  " + row.model.device : "")
                        textFormat: Text.PlainText; color: LinkStyle.text; Layout.fillWidth: true; elide: Text.ElideMiddle }
                    Text { text: row.model.state; color: row.model.failed ? "#e5534b" : LinkStyle.muted; font.pixelSize: 12 }
                    ToolButton { visible: row.model.active; text: qsTr("Cancel"); font.pixelSize: 11; implicitHeight: 18; padding: 0
                        palette.buttonText: LinkStyle.accent; background: null; onClicked: backend.cancelTransfer(row.model.uid) }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 4; radius: 2; color: LinkStyle.line
                    Rectangle { width: parent.width * row.model.progress; height: parent.height; radius: 2; color: LinkStyle.accent }
                }
            }
        }
    }
}
