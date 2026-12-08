import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: "Notificações"
    property var drafts: ({})   // respostas ainda não enviadas

    Flow {
        Layout.fillWidth: true; spacing: 8
        visible: backend.mutedApps.length > 0
        Text { text: "Silenciados no PC:"; color: LinkStyle.muted; height: 32; verticalAlignment: Text.AlignVCenter }
        Repeater {
            model: backend.mutedApps
            delegate: Chip { required property string modelData; text: modelData + "  ✕"; onClicked: backend.unmuteApp(modelData) }
        }
    }
    Text { visible: list.count === 0; color: LinkStyle.muted; text: "Nada por aqui." }
    ListView {
        id: list
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 10
        model: SyncModel { source: backend.notifications }
        delegate: Card {
            id: card
            required property var model
            width: ListView.view.width; height: col.implicitHeight + 28
            function sendReply() {
                if (!backend.replyNotification(card.model.full, reply.text)) return
                delete root.drafts[card.model.uid]
                reply.text = ""
            }
            ColumnLayout {
                id: col
                anchors.fill: parent; anchors.margins: 14; spacing: 4
                RowLayout {
                    Text { text: card.model.app; textFormat: Text.PlainText; color: LinkStyle.accent; font.weight: Font.DemiBold; font.pixelSize: 12; Layout.fillWidth: true }
                    Text { text: card.model.time + (root.showDevice ? " · " + card.model.device : ""); textFormat: Text.PlainText; color: LinkStyle.muted; font.pixelSize: 11 }
                    ToolButton { text: "Silenciar"; font.pixelSize: 11; palette.buttonText: LinkStyle.muted; background: null; onClicked: backend.muteApp(card.model.app) }
                    ToolButton { text: "✕"; palette.buttonText: LinkStyle.muted; background: null; onClicked: backend.dismissNotification(card.model.full) }
                }
                Text { text: card.model.title; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.Wrap }
                Text { text: card.model.text; textFormat: Text.PlainText; color: LinkStyle.text; Layout.fillWidth: true; wrapMode: Text.Wrap }
                RowLayout {
                    visible: card.model.replyable; Layout.fillWidth: true; Layout.topMargin: 6
                    TextField {
                        id: reply; Layout.fillWidth: true; placeholderText: "Responder…"; color: LinkStyle.text; placeholderTextColor: LinkStyle.muted
                        background: Rectangle { radius: 19; color: LinkStyle.bg; border.color: reply.activeFocus ? LinkStyle.accent : LinkStyle.line }
                        leftPadding: 14; implicitHeight: 38
                        Component.onCompleted: text = root.drafts[card.model.uid] || ""
                        onTextEdited: root.drafts[card.model.uid] = text
                        onAccepted: card.sendReply()
                    }
                    Btn { text: "Enviar"; primary: true; onClicked: card.sendReply() }
                }
            }
        }
    }
}
