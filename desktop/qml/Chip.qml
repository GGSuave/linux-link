import QtQuick
import LinuxLink
import QtQuick.Controls.Basic

AbstractButton {
    id: chip
    property bool selected: false
    property bool dot: false
    property color dotColor: LinkStyle.ok
    implicitHeight: 32
    leftPadding: 14; rightPadding: 14
    contentItem: Row {
        spacing: 8
        Rectangle { visible: chip.dot; width: 8; height: 8; radius: 4; color: chip.dotColor; anchors.verticalCenter: parent.verticalCenter }
        Text { text: chip.text; textFormat: Text.PlainText; color: LinkStyle.text; anchors.verticalCenter: parent.verticalCenter
            font.weight: chip.selected ? Font.DemiBold : Font.Normal }
    }
    background: Rectangle {
        radius: height / 2
        color: chip.selected ? LinkStyle.soft : chip.hovered ? LinkStyle.line : "transparent"
        border.color: chip.selected ? LinkStyle.accent : LinkStyle.fade(LinkStyle.text, 0.18)
    }
}
