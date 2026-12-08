import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

PageFrame {
    title: "Arquivos"
    actions: [
        Btn { text: "Abrir pasta"; onClicked: backend.openPath(backend.downloadDir) },
        Btn { text: "Enviar arquivos"; primary: true; enabled: backend.current.online; onClicked: dialog.open() }
    ]
    FileDialog { id: dialog; fileMode: FileDialog.OpenFiles; onAccepted: backend.sendFiles(selectedFiles) }

    Card {
        Layout.fillWidth: true; Layout.preferredHeight: 110
        Column {
            anchors.centerIn: parent; spacing: 6
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "Arraste arquivos para cá"; color: LinkStyle.text; font.pixelSize: 16; font.weight: Font.DemiBold }
            Text { anchors.horizontalCenter: parent.horizontalCenter; color: LinkStyle.muted; font.pixelSize: 12
                text: "No celular: Compartilhar › Enviar para o PC. Recebidos vão para " + backend.downloadDir }
        }
    }
    ListView {
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 8
        model: backend.transfers
        delegate: Card {
            required property var modelData
            width: ListView.view.width; height: 62
            MouseArea { anchors.fill: parent; onClicked: backend.openPath(modelData.path) }
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 12; spacing: 6
                RowLayout {
                    Text { text: (modelData.incoming ? "↓  " : "↑  ") + modelData.name; textFormat: Text.PlainText; color: LinkStyle.text; Layout.fillWidth: true; elide: Text.ElideMiddle }
                    Text { text: modelData.state; color: modelData.state === "Falhou" ? "#e5534b" : LinkStyle.muted; font.pixelSize: 12 }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 4; radius: 2; color: LinkStyle.line
                    Rectangle { width: parent.width * modelData.progress; height: parent.height; radius: 2; color: LinkStyle.accent }
                }
            }
        }
    }
}
