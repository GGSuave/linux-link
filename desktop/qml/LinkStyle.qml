pragma Singleton
import QtQuick

// Cores derivadas do tema do sistema: segue claro/escuro e a cor de destaque do Plasma.
QtObject {
    readonly property SystemPalette sys: SystemPalette {}
    function fade(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    readonly property bool dark: sys.window.hslLightness < 0.5
    readonly property color accent: sys.highlight
    readonly property color accentText: sys.highlightedText
    readonly property color text: sys.windowText
    readonly property color muted: fade(sys.windowText, 0.6)
    readonly property color bg: sys.window
    readonly property color side: dark ? Qt.darker(sys.window, 1.25) : Qt.darker(sys.window, 1.04)
    readonly property color card: dark ? Qt.lighter(sys.window, 1.35) : "#ffffff"
    readonly property color line: fade(sys.windowText, 0.09)
    readonly property color soft: fade(sys.highlight, 0.16)
    readonly property color ok: "#3ecf6e"
}
