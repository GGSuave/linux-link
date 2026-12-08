import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: "Início"
    signal pairRequested()
    signal navigate(int index)
    actions: Btn { text: "Adicionar celular"; primary: true; onClicked: root.pairRequested() }

    Card {
        Layout.fillWidth: true; Layout.preferredHeight: 140
        RowLayout {
            anchors.fill: parent; anchors.margins: 24; spacing: 20
            Rectangle {
                Layout.preferredWidth: 76; Layout.preferredHeight: 76; radius: 38
                color: backend.current.online ? LinkStyle.soft : LinkStyle.line
                ToolButton { anchors.centerIn: parent; enabled: false; icon.name: "smartphone"; icon.width: 38; icon.height: 38
                    icon.color: LinkStyle.text; background: null }
            }
            ColumnLayout {
                Layout.fillWidth: false; spacing: 4
                Text { text: backend.current.name || "Nenhum celular pareado"; color: LinkStyle.text; font.pixelSize: 22; font.weight: Font.DemiBold }
                RowLayout {
                    visible: backend.current.id !== ""
                    Rectangle { Layout.preferredWidth: 9; Layout.preferredHeight: 9; radius: 5; color: backend.current.online ? LinkStyle.ok : LinkStyle.muted }
                    Text { color: LinkStyle.muted
                        text: (backend.current.online ? (backend.current.usb ? "Conectado por USB" : "Conectado por Wi-Fi") : "Offline")
                            + (backend.current.battery >= 0 ? "  ·  Bateria " + backend.current.battery + "%" + (backend.current.charging ? " ⚡" : "") : "") }
                }
            }
            Item { Layout.fillWidth: true }
        }
    }

    RowLayout {
        Layout.fillWidth: true; spacing: 12
        visible: backend.current.id !== ""
        Repeater {
            model: [
                { t: "Enviar arquivos", s: "Ou arraste para a janela", page: 4 },
                { t: "Ver fotos", s: "As mais recentes do celular", page: 3 },
                { t: "Mensagens", s: "Ler e enviar SMS", page: 2 },
                { t: "Tela do celular", s: "Espelhar e controlar", page: 5 }
            ]
            delegate: Card {
                required property var modelData
                Layout.fillWidth: true; Layout.preferredHeight: 92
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
            width: ListView.view.width; height: 58
            border.color: modelData.id === backend.currentDevice ? LinkStyle.accent : LinkStyle.line
            MouseArea { anchors.fill: parent; onClicked: backend.currentDevice = modelData.id }
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 12; spacing: 12
                Rectangle { Layout.preferredWidth: 9; Layout.preferredHeight: 9; radius: 5; color: modelData.online ? LinkStyle.ok : LinkStyle.muted }
                Text { text: modelData.name; color: LinkStyle.text; Layout.fillWidth: true }
                Btn { text: "Esquecer"; onClicked: backend.forgetDevice(modelData.id) }
            }
        }
    }
}
