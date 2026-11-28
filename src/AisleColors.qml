import QtQuick

// The window's neutral colors, around the theme accent. Omarchy apps take
// only the accent and rounding from the theme; the rest stays dark and quiet.
QtObject {
    readonly property color window: "#0e0e10"
    readonly property color panel: "#151518"
    readonly property color raised: "#1c1c21"
    readonly property color line: "#26262d"
    readonly property color text: "#ececf0"
    readonly property color dim: "#9a9aa6"
    readonly property color faint: "#6b6b76"
    readonly property color danger: "#ef6f6c"
    readonly property color warn: "#e8b45a"
    readonly property color ok: "#7cc48a"
    readonly property color terminal: "#0a0a0c"
    readonly property string mono: "monospace"
}
