import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: "Mensagens"
    property string thread: ""
    property string address: ""
    property string who: ""
    onVisibleChanged: if (visible) backend.requestThreads()
    Connections { target: backend; function onCurrentChanged() { root.thread = ""; root.address = ""; root.who = "" } }
    function sendNow() { backend.sendSms(address, input.text); input.text = "" }

    actions: [
        Btn { text: "Nova"; onClicked: { root.thread = ""; root.address = ""; root.who = ""; number.forceActiveFocus() } },
        Btn { text: "Atualizar"; onClicked: backend.requestThreads() }
    ]

    RowLayout {
        Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
        Card {
            Layout.preferredWidth: 250; Layout.fillHeight: true
            ListView {
                anchors.fill: parent; anchors.margins: 6; clip: true
                model: backend.threads
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width; height: 56; radius: 10
                    color: modelData.thread === root.thread ? LinkStyle.soft : "transparent"
                    Column {
                        anchors.fill: parent; anchors.margins: 9; spacing: 3
                        Text { text: modelData.name || modelData.address; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; width: parent.width; elide: Text.ElideRight }
                        Text { text: modelData.body.replace(/\n/g, " "); textFormat: Text.PlainText; color: LinkStyle.muted; font.pixelSize: 12; width: parent.width; elide: Text.ElideRight }
                    }
                    MouseArea { anchors.fill: parent; onClicked: {
                        root.thread = modelData.thread; root.address = modelData.address
                        root.who = modelData.name || modelData.address; backend.openThread(modelData.thread) } }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            RowLayout {
                Text { visible: root.thread !== ""; text: root.who; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; Layout.fillWidth: true }
                TextField { id: number; visible: root.thread === ""; placeholderText: "Número do destinatário"; Layout.fillWidth: true
                    color: LinkStyle.text; placeholderTextColor: LinkStyle.muted; implicitHeight: 38; leftPadding: 14
                    background: Rectangle { radius: 19; color: LinkStyle.card; border.color: number.activeFocus ? LinkStyle.accent : LinkStyle.line }
                    onTextEdited: root.address = text }
                Btn { text: "Ligar"; enabled: root.address !== ""; onClicked: backend.dial(root.address) }
            }
            ListView {
                id: list
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
                model: backend.messages
                onCountChanged: Qt.callLater(positionViewAtEnd)
                delegate: Item {
                    required property var modelData
                    width: ListView.view.width; height: bubble.height
                    Rectangle {
                        id: bubble
                        width: Math.min(msg.implicitWidth + 28, parent.width * 0.75); height: msg.height + 18; radius: 16
                        anchors.right: modelData.mine ? parent.right : undefined
                        color: modelData.mine ? LinkStyle.accent : LinkStyle.card
                        TextEdit { id: msg; x: 14; y: 9; width: bubble.width - 28; text: modelData.body; textFormat: TextEdit.PlainText
                            readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap; color: modelData.mine ? LinkStyle.accentText : LinkStyle.text }
                    }
                }
            }
            RowLayout {
                TextField { id: input; Layout.fillWidth: true; placeholderText: "Escreva um SMS…"; color: LinkStyle.text; placeholderTextColor: LinkStyle.muted
                    implicitHeight: 40; leftPadding: 16
                    background: Rectangle { radius: 20; color: LinkStyle.card; border.color: input.activeFocus ? LinkStyle.accent : LinkStyle.line }
                    onAccepted: root.sendNow() }
                Btn { text: "Enviar"; primary: true; enabled: root.address !== "" && input.text !== ""; onClicked: root.sendNow() }
            }
        }
    }
}
