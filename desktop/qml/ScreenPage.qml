import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: "Tela"
    readonly property bool casting: backend.castIds.some(id => backend.scope === "" || id === backend.scope)
    readonly property var monitorName: backend.devices.filter(d => d.id === backend.monitorDevice).map(d => d.name)

    Card {
        Layout.fillWidth: true; Layout.preferredHeight: col.implicitHeight + 48
        ColumnLayout {
            id: col
            anchors.fill: parent; anchors.margins: 24; spacing: 14
            Text { text: "Tela do aparelho no PC"; color: LinkStyle.text; font.pixelSize: 17; font.weight: Font.DemiBold }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.text
                text: "Pelo Wi-Fi, sem depuração. Confirme a transmissão no aparelho quando ele perguntar. Com “Todos”, cada um abre em uma janela." }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.muted
                text: "Clique = toque · arrastar = deslizar · roda = rolar · botão direito = voltar · o teclado digita no campo selecionado." }
            RowLayout {
                spacing: 10
                Btn { text: "Espelhar tela"; primary: true; enabled: root.targets.some(d => backend.castIds.indexOf(d.id) < 0); onClicked: backend.startCast() }
                Btn { text: "Encerrar"; visible: root.casting; onClicked: backend.stopAllCasts() }
            }
        }
    }
    Card {
        Layout.fillWidth: true; Layout.preferredHeight: mon.implicitHeight + 48
        ColumnLayout {
            id: mon
            anchors.fill: parent; anchors.margins: 24; spacing: 14
            Text { text: "Segunda tela"; color: LinkStyle.text; font.pixelSize: 17; font.weight: Font.DemiBold }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.text
                text: "O celular ou tablet vira um monitor extra do PC, com toque e caneta (com pressão, se o aparelho tiver). Um aparelho por vez." }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.muted
                text: "Posicione o monitor novo em Configurações do sistema › Monitor. Para sair, use o gesto de voltar no aparelho." }
            Flow {
                Layout.fillWidth: true; spacing: 10
                Repeater {
                    model: root.targets.filter(d => d.id !== backend.monitorDevice)
                    delegate: Btn { required property var modelData; primary: backend.monitorDevice === ""
                        text: "Usar " + modelData.name; onClicked: backend.openMonitor(modelData.id) }
                }
                Btn { visible: backend.monitorDevice !== ""; text: "Encerrar em " + (root.monitorName[0] || ""); onClicked: backend.closeMonitor() }
                Text { visible: root.targets.length === 0 && backend.monitorDevice === ""; text: "Nenhum aparelho conectado."; color: LinkStyle.muted }
            }
        }
    }
    Item { Layout.fillHeight: true }
}
