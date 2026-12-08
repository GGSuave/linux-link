import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    title: "Tela"
    Card {
        Layout.fillWidth: true; Layout.preferredHeight: col.implicitHeight + 48
        ColumnLayout {
            id: col
            anchors.fill: parent; anchors.margins: 24; spacing: 14
            Text { text: "Tela do celular no PC"; color: LinkStyle.text; font.pixelSize: 17; font.weight: Font.DemiBold }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.text
                text: "Pelo Wi-Fi, sem modo desenvolvedor. Confirme a transmissão no celular quando ele perguntar." }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.muted
                text: "Clique = toque · arrastar = deslizar · roda = rolar · botão direito = voltar · o teclado digita no campo selecionado." }
            RowLayout {
                spacing: 10
                Btn { text: backend.cast.active ? "Encerrar" : "Espelhar tela"; primary: !backend.cast.active
                    enabled: backend.current.online || !!backend.cast.active
                    onClicked: backend.cast.active ? backend.stopCast() : backend.startCast() }
                Btn { text: "Com cabo e depuração (scrcpy)"; enabled: backend.current.online; onClicked: backend.mirror(false) }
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
                text: "O celular ou tablet vira um monitor extra do PC, com toque e caneta (com pressão, se o aparelho tiver)." }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.muted
                text: "Posicione o monitor novo em Configurações do sistema › Monitor. Para sair, use o gesto de voltar no aparelho." }
            Btn {
                primary: backend.monitorDevice === ""
                text: backend.monitorDevice === "" ? "Usar como segunda tela" : "Encerrar segunda tela"
                enabled: backend.current.online || backend.monitorDevice !== ""
                onClicked: backend.monitorDevice === "" ? backend.openMonitor() : backend.closeMonitor()
            }
        }
    }
    Item { Layout.fillHeight: true }
}
