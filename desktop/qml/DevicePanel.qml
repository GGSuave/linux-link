import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Filtro global da janela: o aparelho escolhido em destaque e os outros logo abaixo.
ColumnLayout {
    id: panel
    spacing: 4
    visible: backend.devices.length > 0

    // com um aparelho só, "todos" é ele mesmo
    readonly property var current: backend.devices.find(d => d.id === backend.scope)
        || (backend.devices.length === 1 ? backend.devices[0] : null)
    readonly property var others: {
        var l = backend.devices.filter(d => !current || d.id !== current.id)
        if (current && backend.devices.length > 1) l.unshift({ id: "" })   // voltar a "todos"
        return l
    }
    readonly property int onlineCount: backend.devices.filter(d => d.online).length

    function battery(d) { return d.online && d.battery >= 0 ? d.battery + "%" + (d.charging ? " ⚡" : "") : "" }
    Rectangle {
        id: hero
        Layout.fillWidth: true; Layout.preferredHeight: 128; Layout.bottomMargin: 4
        radius: 18
        opacity: panel.current && !panel.current.online ? 0.55 : 1
        color: "#26262b"   // sem imagem escolhida no aparelho
        Image {
            anchors.fill: parent
            source: panel.current ? panel.current.wallpaper : ""
        }
        Rectangle {   // sombra para o texto branco ficar legível sobre imagens claras
            anchors.fill: parent; radius: parent.radius
            gradient: Gradient {
                GradientStop { position: 0.25; color: "#00000000" }
                GradientStop { position: 1; color: "#b0000000" }
            }
        }
        Column {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 14 }
            spacing: 4
            Text {
                width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText
                text: panel.current ? panel.current.name : qsTr("All devices")
                color: "white"; font.pixelSize: 16; font.weight: Font.Bold
            }
            Row {
                spacing: 6
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4
                    color: (panel.current ? panel.current.online : panel.onlineCount > 0) ? LinkStyle.ok : "#bbbbbb"
                }
                Text {
                    color: "white"; font.pixelSize: 12
                    text: {
                        var d = panel.current
                        if (!d) return qsTr("%1 of %2 connected").arg(panel.onlineCount).arg(backend.devices.length)
                        if (!d.online) return qsTr("Offline")
                        var b = panel.battery(d)
                        return (d.usb ? "USB" : "Wi-Fi") + (b ? "  ·  " + b : "")
                    }
                }
            }
        }
    }

    ListView {
        Layout.fillWidth: true
        // até três linhas à vista; o resto rola, para a navegação não sair da janela
        Layout.preferredHeight: Math.min(count, 3) * 36
        visible: count > 0; clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: panel.others
        delegate: ItemDelegate {
            id: row
            required property var modelData
            readonly property bool all: modelData.id === ""
            width: ListView.view.width; height: 36; leftPadding: 10; rightPadding: 10
            onClicked: backend.scope = modelData.id
            background: Rectangle { radius: 18; color: row.hovered ? LinkStyle.line : "transparent" }
            contentItem: RowLayout {
                spacing: 10
                opacity: row.all || row.modelData.online ? 1 : 0.5
                Rectangle {
                    Layout.preferredWidth: 18; Layout.preferredHeight: 18; radius: 9
                    border.color: LinkStyle.fade(LinkStyle.text, 0.25)
                    color: row.all ? "transparent" : "#26262b"
                    Image { anchors.fill: parent; source: row.all ? "" : row.modelData.thumb }
                }
                Text {
                    Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; color: LinkStyle.text
                    text: row.all ? qsTr("All devices") : row.modelData.name
                }
                Text {
                    color: LinkStyle.muted; font.pixelSize: 11
                    text: row.all ? "" : row.modelData.online ? panel.battery(row.modelData) : qsTr("Offline")
                }
            }
        }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; Layout.topMargin: 4; Layout.bottomMargin: 4; color: LinkStyle.line }
}
