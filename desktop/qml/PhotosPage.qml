import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: qsTr("Photos")
    property string shownUid: ""   // foto aberta
    readonly property int shown: {
        var l = backend.photos
        for (var i = 0; i < l.length; ++i)
            if (l[i].uid === shownUid) return i
        return -1
    }
    function show(i) {
        var l = backend.photos
        if (i < 0 || i >= l.length) return
        shownUid = l[i].uid
        backend.previewPhoto(l[i].devId, l[i].id)
        viewer.open()
    }
    onVisibleChanged: if (visible && backend.photos.length === 0 && targets.length) backend.requestPhotos(false)
    Connections {
        target: backend
        function onScopeChanged() { viewer.close(); if (root.visible && root.targets.length) backend.requestPhotos(false) }
    }
    actions: [
        Btn { text: qsTr("Load more"); enabled: root.targets.length > 0; onClicked: backend.requestPhotos(true) },
        Btn { text: qsTr("Refresh"); enabled: root.targets.length > 0; onClicked: backend.requestPhotos(false) }
    ]
    Text { text: qsTr("Click a photo to view it."); color: LinkStyle.muted }
    GridView {
        id: grid
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true
        readonly property int columns: Math.max(2, Math.floor(width / 160))
        cellWidth: Math.floor(width / columns); cellHeight: cellWidth
        model: SyncModel { source: backend.photos }
        delegate: Item {
            id: cell
            required property var model
            required property int index
            width: grid.cellWidth; height: grid.cellHeight
            Image {
                anchors.fill: parent; anchors.margins: 4
                source: "data:image/jpeg;base64," + cell.model.thumb
                fillMode: Image.PreserveAspectCrop; asynchronous: true; clip: true
                opacity: area.containsMouse ? 0.75 : 1
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: root.show(cell.index) }
                Rectangle {
                    visible: root.showDevice
                    anchors { left: parent.left; bottom: parent.bottom; margins: 6 }
                    width: Math.min(tag.implicitWidth + 12, parent.width - 12); height: 20; radius: 10; color: "#b0000000"
                    Text { id: tag; anchors.centerIn: parent; width: parent.width - 12; elide: Text.ElideRight; textFormat: Text.PlainText
                        text: cell.model.device; color: "white"; font.pixelSize: 10 }
                }
            }
        }
    }

    Popup {
        id: viewer
        parent: Overlay.overlay
        x: 24; y: 24; width: parent.width - 48; height: parent.height - 48
        modal: true; focus: true; padding: 16
        background: Card {}
        readonly property bool ready: !!backend.preview.data && backend.preview.uid === root.shownUid
        contentItem: ColumnLayout {
            spacing: 12
            focus: true
            Keys.onLeftPressed: root.show(root.shown - 1)
            Keys.onRightPressed: root.show(root.shown + 1)
            RowLayout {
                Text { Layout.fillWidth: true; color: LinkStyle.text; font.weight: Font.DemiBold; textFormat: Text.PlainText; elide: Text.ElideMiddle
                    text: viewer.ready ? backend.preview.name : qsTr("Loading…") }
                Text { color: LinkStyle.muted; visible: viewer.ready; text: (backend.preview.size / 1048576).toFixed(1) + " MB" }
            }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                Image {   // enquanto a versão grande não chega, mostra a miniatura
                    anchors.fill: parent; fillMode: Image.PreserveAspectFit; asynchronous: true
                    opacity: viewer.ready ? 1 : 0.45
                    source: viewer.ready ? "data:image/jpeg;base64," + backend.preview.data
                        : root.shown >= 0 ? "data:image/jpeg;base64," + backend.photos[root.shown].thumb : ""
                }
                BusyIndicator { anchors.centerIn: parent; running: viewer.opened && !viewer.ready }
            }
            RowLayout {
                spacing: 8
                Btn { text: qsTr("‹ Previous"); enabled: root.shown > 0; onClicked: root.show(root.shown - 1) }
                Btn { text: qsTr("Next ›"); enabled: root.shown >= 0 && root.shown < backend.photos.length - 1; onClicked: root.show(root.shown + 1) }
                Item { Layout.fillWidth: true }
                Btn { text: qsTr("Close"); onClicked: viewer.close() }
                Btn { text: qsTr("Download original"); primary: true; enabled: root.shown >= 0
                    onClicked: backend.fetchPhoto(backend.photos[root.shown].devId, backend.photos[root.shown].id) }
            }
        }
    }
}
