import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: qsTr("Screen")
    readonly property bool casting: backend.castIds.some(id => backend.scope === "" || id === backend.scope)
    readonly property var monitorName: backend.devices.filter(d => d.id === backend.monitorDevice).map(d => d.name)

    Card {
        Layout.fillWidth: true; Layout.preferredHeight: col.implicitHeight + 48
        ColumnLayout {
            id: col
            anchors.fill: parent; anchors.margins: 24; spacing: 14
            Text { text: qsTr("Device screen on the PC"); color: LinkStyle.text; font.pixelSize: 17; font.weight: Font.DemiBold }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.text
                text: qsTr("Over Wi-Fi, no debugging. Confirm the broadcast on the device when asked. With “All devices”, each one opens in its own window.") }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.muted
                text: qsTr("Click = tap · drag = swipe · wheel = scroll · right button = back · the keyboard types in the selected field.") }
            RowLayout {
                spacing: 10
                Btn { text: qsTr("Mirror screen"); primary: true; enabled: root.targets.some(d => backend.castIds.indexOf(d.id) < 0); onClicked: backend.startCast() }
                Btn { text: qsTr("Stop"); visible: root.casting; onClicked: backend.stopAllCasts() }
            }
        }
    }
    Card {
        Layout.fillWidth: true; Layout.preferredHeight: mon.implicitHeight + 48
        ColumnLayout {
            id: mon
            anchors.fill: parent; anchors.margins: 24; spacing: 14
            Text { text: qsTr("Second screen"); color: LinkStyle.text; font.pixelSize: 17; font.weight: Font.DemiBold }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.text
                text: qsTr("The phone or tablet becomes an extra monitor, with touch and pen (with pressure, if the device supports it). One device at a time.") }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: LinkStyle.muted
                text: qsTr("Position the new monitor in System Settings › Display. To leave, use the back gesture on the device.") }
            Flow {
                Layout.fillWidth: true; spacing: 10
                Repeater {
                    model: root.targets.filter(d => d.id !== backend.monitorDevice)
                    delegate: Btn { required property var modelData; primary: backend.monitorDevice === ""
                        text: qsTr("Use %1").arg(modelData.name); onClicked: backend.openMonitor(modelData.id) }
                }
                Btn { visible: backend.monitorDevice !== ""; text: qsTr("Stop on %1").arg(root.monitorName[0] || ""); onClicked: backend.closeMonitor() }
                Text { visible: root.targets.length === 0 && backend.monitorDevice === ""; text: qsTr("No device connected."); color: LinkStyle.muted }
            }
        }
    }
    Item { Layout.fillHeight: true }
}
