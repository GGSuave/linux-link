import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: "Início"
    signal pairRequested()
    signal navigate(int index)
    actions: Btn { text: "Adicionar aparelho"; primary: true; onClicked: root.pairRequested() }

    Card {
        visible: backend.devices.length === 0
        Layout.fillWidth: true; Layout.preferredHeight: 110
        Column {
            anchors.centerIn: parent; spacing: 6
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "Nenhum aparelho pareado"; color: LinkStyle.text; font.pixelSize: 18; font.weight: Font.DemiBold }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "Clique em “Adicionar aparelho” e leia o QR code pelo app."; color: LinkStyle.muted }
        }
    }

    RowLayout {
        Layout.fillWidth: true; spacing: 12
        visible: backend.devices.length > 0
        Repeater {
            model: [
                { t: "Enviar arquivos", s: "Ou arraste para a janela", page: 4 },
                { t: "Ver fotos", s: "As mais recentes", page: 3 },
                { t: "Mensagens", s: "Ler e enviar SMS", page: 2 },
                { t: "Tela", s: "Espelhar ou usar como monitor", page: 5 }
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

    Text { text: "Aparelhos pareados"; color: LinkStyle.muted; font.weight: Font.DemiBold; visible: backend.devices.length > 0; Layout.topMargin: 8 }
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
                            text: (modelData.online ? (modelData.usb ? "Conectado por USB" : "Conectado por Wi-Fi") : "Offline")
                                + (modelData.online && modelData.battery >= 0 ? "  ·  Bateria " + modelData.battery + "%" + (modelData.charging ? " ⚡" : "") : "") }
                    }
                }
                Btn { text: "Esquecer"; onClicked: { confirm.devId = modelData.id; confirm.name = modelData.name; confirm.open() } }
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
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: "Esquecer " + confirm.name + "?"; color: LinkStyle.text; font.pixelSize: 18; font.weight: Font.Bold }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "Para conectar de novo será preciso ler um QR code novo."; color: LinkStyle.muted }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Btn { text: "Cancelar"; onClicked: confirm.close() }
                Btn { text: "Esquecer"; primary: true; tint: "#d0443c"; onClicked: { backend.forgetDevice(confirm.devId); confirm.close() } }
            }
        }
    }
}
