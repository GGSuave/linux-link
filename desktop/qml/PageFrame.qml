import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    property string title
    property alias actions: actionRow.data
    default property alias body: content.data
    // aparelhos conectados que o seletor abrange
    readonly property var targets: backend.devices.filter(d => d.online && (backend.scope === "" || d.id === backend.scope))
    // só vale a pena dizer de qual aparelho veio quando há mais de um na lista
    readonly property bool showDevice: backend.scope === "" && backend.devices.length > 1
    spacing: 14
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 28; Layout.rightMargin: 28; Layout.topMargin: 24
        Text { text: page.title; color: LinkStyle.text; font.pixelSize: 26; font.weight: Font.Bold; Layout.fillWidth: true }
        RowLayout { id: actionRow; spacing: 8 }
    }
    DeviceBar { Layout.fillWidth: true; Layout.leftMargin: 28; Layout.rightMargin: 28 }
    ColumnLayout {
        id: content
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.leftMargin: 28; Layout.rightMargin: 28; Layout.bottomMargin: 24
        spacing: 12
    }
}
