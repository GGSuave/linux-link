import QtQuick
import LinuxLink
import QtQuick.Controls.Basic

Button {
    id: b
    property bool primary: false
    property color tint: LinkStyle.accent
    implicitHeight: 38
    leftPadding: 18; rightPadding: 18
    opacity: enabled ? 1 : 0.4
    contentItem: Text {
        text: b.text; font.weight: Font.DemiBold
        color: b.primary ? LinkStyle.accentText : LinkStyle.text
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: height / 2
        color: b.primary ? (b.hovered ? Qt.lighter(b.tint, 1.12) : b.tint)
                         : (b.hovered ? LinkStyle.soft : "transparent")
        border.color: b.primary ? "transparent" : LinkStyle.fade(LinkStyle.text, 0.18)
    }
}
