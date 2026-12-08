import QtQuick
import LinuxLink

// De qual aparelho ver e para qual enviar.
Flow {
    spacing: 8
    visible: backend.devices.length > 0
    Chip {
        text: "Todos os aparelhos"
        selected: backend.scope === ""
        onClicked: backend.scope = ""
    }
    Repeater {
        model: backend.devices
        delegate: Chip {
            required property var modelData
            text: modelData.name
            dot: true; dotColor: modelData.online ? LinkStyle.ok : LinkStyle.muted
            selected: backend.scope === modelData.id
            onClicked: backend.scope = modelData.id
        }
    }
}
