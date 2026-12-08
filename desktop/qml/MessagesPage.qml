import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: qsTr("Messages")
    property string uid: ""
    property string dev: ""       // aparelho da conversa aberta
    property string address: ""
    property string who: ""
    property string newDev: ""    // por qual aparelho sai uma mensagem nova
    // SMS e ligação saem de um aparelho só, senão o contato receberia em dobro
    readonly property string sender: uid !== "" ? dev
        : targets.some(d => d.id === newDev) ? newDev
        : ((targets.filter(d => backend.threads.some(t => t.devId === d.id))[0] || targets[0] || {}).id || "")

    function reset() { uid = ""; dev = ""; address = ""; who = ""; number.text = ""; input.text = ""; backend.closeThread() }
    function sendNow() { if (backend.sendSms(sender, address, input.text)) input.text = "" }

    onVisibleChanged: if (visible) backend.requestThreads()
    Connections {
        target: backend
        function onScopeChanged() { root.reset(); if (root.visible) backend.requestThreads() }
    }

    actions: [
        Btn { text: qsTr("New"); onClicked: { root.reset(); number.forceActiveFocus() } },
        Btn { text: qsTr("Refresh"); onClicked: backend.requestThreads() }
    ]

    RowLayout {
        Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
        Card {
            Layout.preferredWidth: 260; Layout.fillHeight: true
            ListView {
                anchors.fill: parent; anchors.margins: 6; clip: true
                model: SyncModel { source: backend.threads }
                delegate: Rectangle {
                    id: item
                    required property var model
                    width: ListView.view.width; height: root.showDevice ? 70 : 56; radius: 10
                    color: item.model.uid === root.uid ? LinkStyle.soft : "transparent"
                    Column {
                        anchors.fill: parent; anchors.margins: 9; spacing: 3
                        Text { text: item.model.name || item.model.address; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; width: parent.width; elide: Text.ElideRight }
                        Text { text: item.model.body.replace(/\n/g, " "); textFormat: Text.PlainText; color: LinkStyle.muted; font.pixelSize: 12; width: parent.width; elide: Text.ElideRight }
                        Text { visible: root.showDevice; text: item.model.device; textFormat: Text.PlainText; color: LinkStyle.accent; font.pixelSize: 11 }
                    }
                    MouseArea { anchors.fill: parent; onClicked: {
                        root.uid = item.model.uid; root.dev = item.model.devId; root.address = item.model.address
                        root.who = item.model.name || item.model.address; input.text = ""
                        backend.openThread(item.model.devId, item.model.thread) } }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            RowLayout {
                Text { visible: root.uid !== ""; text: root.who; textFormat: Text.PlainText; color: LinkStyle.text; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                TextField { id: number; visible: root.uid === ""; placeholderText: qsTr("Recipient's number"); Layout.fillWidth: true
                    color: LinkStyle.text; placeholderTextColor: LinkStyle.muted; implicitHeight: 38; leftPadding: 14
                    background: Rectangle { radius: 19; color: LinkStyle.card; border.color: number.activeFocus ? LinkStyle.accent : LinkStyle.line }
                    onTextEdited: root.address = text }
                Btn { text: qsTr("Call"); enabled: root.address !== "" && root.sender !== ""; onClicked: backend.dial(root.sender, root.address) }
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                visible: root.uid === "" && root.targets.length > 1
                Text { text: qsTr("Send via:"); color: LinkStyle.muted; height: 32; verticalAlignment: Text.AlignVCenter }
                Repeater {
                    model: root.targets
                    delegate: Chip { required property var modelData; text: modelData.name; selected: root.sender === modelData.id; onClicked: root.newDev = modelData.id }
                }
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
                TextField { id: input; Layout.fillWidth: true; placeholderText: qsTr("Write an SMS…"); color: LinkStyle.text; placeholderTextColor: LinkStyle.muted
                    implicitHeight: 40; leftPadding: 16
                    background: Rectangle { radius: 20; color: LinkStyle.card; border.color: input.activeFocus ? LinkStyle.accent : LinkStyle.line }
                    onAccepted: root.sendNow() }
                Btn { text: qsTr("Send"); primary: true; enabled: root.address !== "" && input.text !== "" && root.sender !== ""; onClicked: root.sendNow() }
            }
        }
    }
}
