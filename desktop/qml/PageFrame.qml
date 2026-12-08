import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    property string title
    property alias actions: actionRow.data
    default property alias body: content.data
    spacing: 18
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 28; Layout.rightMargin: 28; Layout.topMargin: 24
        Text { text: page.title; color: LinkStyle.text; font.pixelSize: 26; font.weight: Font.Bold; Layout.fillWidth: true }
        RowLayout { id: actionRow; spacing: 8 }
    }
    ColumnLayout {
        id: content
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.leftMargin: 28; Layout.rightMargin: 28; Layout.bottomMargin: 24
        spacing: 12
    }
}
