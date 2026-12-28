import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: qsTr("Notifications")
    property var drafts: ({})   // respostas ainda não enviadas
    // juntas por app, na ordem da mais nova de cada um
    readonly property var grouped: {
        var apps = [], by = {}
        for (const n of backend.notifications) {
            if (!by[n.app]) { by[n.app] = []; apps.push(n.app) }
            by[n.app].push(n)
        }
        return apps.reduce((all, a) => all.concat(by[a]), [])
    }
    // cor fixa por app, para o círculo com a inicial
    function appColor(name) {
        var h = 0
        for (var i = 0; i < name.length; ++i) h = (h * 31 + name.charCodeAt(i)) % 360
        return Qt.hsla(h / 360, 0.45, 0.45, 1)
    }

    Flow {
        Layout.fillWidth: true; spacing: 8
        visible: backend.mutedApps.length > 0
        Text { text: qsTr("Muted on this PC:"); color: LinkStyle.muted; height: 32; verticalAlignment: Text.AlignVCenter }
        Repeater {
            model: backend.mutedApps
            delegate: Chip { required property string modelData; text: modelData + "  ✕"; onClicked: backend.unmuteApp(modelData) }
        }
    }
    Text { visible: list.count === 0; color: LinkStyle.muted; text: qsTr("Nothing here.") }
    ListView {
        id: list
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 10
        model: SyncModel { source: root.grouped }
        section.property: "app"
        section.delegate: Item {
            id: head
            required property string section
            width: ListView.view.width; height: 40
            RowLayout {
                anchors.fill: parent; anchors.topMargin: 6; spacing: 10
                Rectangle {
                    Layout.preferredWidth: 26; Layout.preferredHeight: 26; radius: 13; color: root.appColor(head.section)
                    Text { anchors.centerIn: parent; text: head.section.charAt(0).toUpperCase(); textFormat: Text.PlainText; color: "white"; font.weight: Font.Bold }
                }
                Text { text: head.section; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                ToolButton { text: qsTr("Mute"); font.pixelSize: 11; palette.buttonText: LinkStyle.muted; background: null; onClicked: backend.muteApp(head.section) }
            }
        }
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
                    Text { text: card.model.title; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                    Text { text: card.model.time + (root.showDevice ? " · " + card.model.device : ""); textFormat: Text.PlainText; color: LinkStyle.muted; font.pixelSize: 11 }
                    ToolButton { text: "✕"; palette.buttonText: LinkStyle.muted; background: null; onClicked: backend.dismissNotification(card.model.full) }
                }
                Text { text: card.model.text; textFormat: Text.PlainText; color: LinkStyle.text; Layout.fillWidth: true; wrapMode: Text.Wrap }
                RowLayout {
                    visible: card.model.replyable; Layout.fillWidth: true; Layout.topMargin: 6
                    TextField {
                        id: reply; Layout.fillWidth: true; placeholderText: qsTr("Reply…"); color: LinkStyle.text; placeholderTextColor: LinkStyle.muted
                        background: Rectangle { radius: 19; color: LinkStyle.bg; border.color: reply.activeFocus ? LinkStyle.accent : LinkStyle.line }
                        leftPadding: 14; implicitHeight: 38
                        Component.onCompleted: text = root.drafts[card.model.uid] || ""
                        onTextEdited: root.drafts[card.model.uid] = text
                        onAccepted: card.sendReply()
                    }
                    Btn { text: qsTr("Send"); primary: true; onClicked: card.sendReply() }
                }
            }
        }
    }
}
