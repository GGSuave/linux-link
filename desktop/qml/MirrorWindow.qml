import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtMultimedia

// Tela do celular numa janela: clique = toque, arrastar = deslizar, roda = rolar, teclado digita.
Window {
    id: mirror
    property string devId
    readonly property var cast: backend.casts[devId] || ({})
    readonly property real ratio: cast.width > 0 ? cast.width / cast.height : 0.46
    transientParent: null
    visible: true
    title: "LinuxLink · " + (cast.name || "")
    color: "black"
    function fit() {
        var h = ratio < 1 ? Math.min(860, Screen.desktopAvailableHeight - 80) : 560
        height = h + bar.height
        width = Math.round(h * ratio)
    }
    Component.onCompleted: { fit(); keys.forceActiveFocus() }
    onRatioChanged: fit()
    // a janela é destruída ao encerrar: deixa o fechamento terminar antes
    onClosing: Qt.callLater(backend.stopCast, devId)

    VideoOutput {
        id: video
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: bar.top }
        Component.onCompleted: backend.setCastSink(mirror.devId, video.videoSink)
    }

    MouseArea {
        id: area
        anchors.fill: video
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property var path: []
        property double since: 0
        function point(x, y) {
            var r = video.contentRect
            return [Math.max(0, Math.min(1, (x - r.x) / r.width)), Math.max(0, Math.min(1, (y - r.y) / r.height))]
        }
        onPressed: (m) => {
            keys.forceActiveFocus()
            if (m.button === Qt.RightButton) { backend.castAction(mirror.devId, "back"); return }
            since = Date.now(); path = [point(m.x, m.y)]
        }
        onPositionChanged: (m) => { if (pressedButtons & Qt.LeftButton && path.length < 200) path.push(point(m.x, m.y)) }
        onReleased: (m) => {
            if (m.button !== Qt.LeftButton || path.length === 0) return
            path.push(point(m.x, m.y))
            backend.castGesture(mirror.devId, path, Date.now() - since)
            path = []
        }
        onWheel: (w) => {
            var p = point(w.x, w.y)
            var to = Math.max(0, Math.min(1, p[1] + (w.angleDelta.y > 0 ? 0.22 : -0.22)))
            backend.castGesture(mirror.devId, [p, [p[0], to]], 140)
        }
    }

    Item {
        id: keys
        focus: true
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Backspace) backend.castAction(mirror.devId, "backspace")
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) backend.castAction(mirror.devId, "enter")
            else if (e.key === Qt.Key_Escape) backend.castAction(mirror.devId, "back")
            else if (e.text.length > 0 && e.text.charCodeAt(0) >= 32) backend.castText(mirror.devId, e.text)
            else return
            e.accepted = true
        }
    }

    Rectangle {
        id: bar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 52; color: "#1c1c20"
        RowLayout {
            anchors.centerIn: parent; spacing: 6
            visible: mirror.cast.control === true
            Repeater {
                model: [ { t: qsTr("‹ Back"), a: "back" }, { t: qsTr("○ Home"), a: "home" }, { t: qsTr("▢ Recents"), a: "recents" } ]
                delegate: ToolButton {
                    required property var modelData
                    text: modelData.t; palette.buttonText: "white"; background: null
                    onClicked: backend.castAction(mirror.devId, modelData.a)
                }
            }
        }
        Text { anchors.centerIn: parent; visible: mirror.cast.control !== true; color: "#bbb"; font.pixelSize: 12
            text: qsTr("View only: control is not enabled on the phone") }
    }
}
