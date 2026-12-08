import QtQuick
import LinuxLink
import QtQuick.Controls.Basic
import QtQuick.Layouts

PageFrame {
    id: root
    title: "Fotos"
    property int shown: -1   // índice da foto aberta
    function show(i) {
        if (i < 0 || i >= backend.photos.length) return
        shown = i
        backend.previewPhoto(backend.photos[i].id)
        viewer.open()
    }
    onVisibleChanged: if (visible && backend.photos.length === 0) backend.requestPhotos(false)
    actions: [
        Btn { text: "Carregar mais"; onClicked: backend.requestPhotos(true) },
        Btn { text: "Atualizar"; onClicked: backend.requestPhotos(false) }
    ]
    Text { text: "Clique em uma foto para visualizar."; color: LinkStyle.muted }
    GridView {
        id: grid
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true
        readonly property int columns: Math.max(2, Math.floor(width / 160))
        cellWidth: Math.floor(width / columns); cellHeight: cellWidth
        model: backend.photos
        // mantém a rolagem quando chegam mais fotos
        property real keepY: 0
        onContentYChanged: if (contentY > 0) keepY = contentY
        onModelChanged: if (count > 40) contentY = keepY
        delegate: Item {
            required property var modelData
            required property int index
            width: grid.cellWidth; height: grid.cellHeight
            Image {
                anchors.fill: parent; anchors.margins: 4
                source: "data:image/jpeg;base64," + modelData.thumb
                fillMode: Image.PreserveAspectCrop; asynchronous: true; clip: true
                opacity: area.containsMouse ? 0.75 : 1
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: root.show(index) }
            }
        }
    }

    Popup {
        id: viewer
        parent: Overlay.overlay
        x: 24; y: 24; width: parent.width - 48; height: parent.height - 48
        modal: true; focus: true; padding: 16
        background: Card {}
        readonly property bool ready: !!backend.preview.data && root.shown >= 0
            && backend.photos.length > root.shown && backend.preview.id === backend.photos[root.shown].id
        contentItem: ColumnLayout {
            spacing: 12
            focus: true
            Keys.onLeftPressed: root.show(root.shown - 1)
            Keys.onRightPressed: root.show(root.shown + 1)
            RowLayout {
                Text { Layout.fillWidth: true; color: LinkStyle.text; font.weight: Font.DemiBold; textFormat: Text.PlainText; elide: Text.ElideMiddle
                    text: viewer.ready ? backend.preview.name : "Carregando…" }
                Text { color: LinkStyle.muted; visible: viewer.ready; text: (backend.preview.size / 1048576).toFixed(1) + " MB" }
            }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                Image {   // enquanto a versão grande não chega, mostra a miniatura
                    anchors.fill: parent; fillMode: Image.PreserveAspectFit; asynchronous: true
                    opacity: viewer.ready ? 1 : 0.45
                    source: viewer.ready ? "data:image/jpeg;base64," + backend.preview.data
                        : root.shown >= 0 && root.shown < backend.photos.length ? "data:image/jpeg;base64," + backend.photos[root.shown].thumb : ""
                }
                BusyIndicator { anchors.centerIn: parent; running: viewer.opened && !viewer.ready }
            }
            RowLayout {
                spacing: 8
                Btn { text: "‹ Anterior"; enabled: root.shown > 0; onClicked: root.show(root.shown - 1) }
                Btn { text: "Próxima ›"; enabled: root.shown < backend.photos.length - 1; onClicked: root.show(root.shown + 1) }
                Item { Layout.fillWidth: true }
                Btn { text: "Fechar"; onClicked: viewer.close() }
                Btn { text: "Baixar original"; primary: true; onClicked: backend.fetchPhoto(backend.photos[root.shown].id) }
            }
        }
    }
}
