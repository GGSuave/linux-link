import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    title: "Notificações"
    Text { visible: backend.notifications.length === 0; color: LinkStyle.muted; text: "Nada por aqui." }
    ListView {
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 10
        model: backend.notifications
        delegate: Card {
            required property var modelData
            width: ListView.view.width; height: col.implicitHeight + 28
            ColumnLayout {
                id: col
                anchors.fill: parent; anchors.margins: 14; spacing: 4
                RowLayout {
                    Text { text: modelData.app; color: LinkStyle.accent; font.weight: Font.DemiBold; font.pixelSize: 12; Layout.fillWidth: true }
                    Text { text: modelData.time + " · " + modelData.device; color: LinkStyle.muted; font.pixelSize: 11 }
                    ToolButton { text: "✕"; palette.buttonText: LinkStyle.muted; background: null; onClicked: backend.dismissNotification(modelData.full) }
                }
                Text { text: modelData.title; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.Wrap }
                Text { text: modelData.text; textFormat: Text.PlainText; color: LinkStyle.text; Layout.fillWidth: true; wrapMode: Text.Wrap }
                RowLayout {
                    visible: modelData.replyable; Layout.fillWidth: true; Layout.topMargin: 6
                    TextField {
                        id: reply; Layout.fillWidth: true; placeholderText: "Responder…"; color: LinkStyle.text; placeholderTextColor: LinkStyle.muted
                        background: Rectangle { radius: 19; color: LinkStyle.bg; border.color: reply.activeFocus ? LinkStyle.accent : LinkStyle.line }
                        leftPadding: 14; implicitHeight: 38
                        onAccepted: { backend.replyNotification(modelData.full, text); text = "" }
                    }
                    Btn { text: "Enviar"; primary: true; onClicked: { backend.replyNotification(modelData.full, reply.text); reply.text = "" } }
                }
            }
        }
    }
}
