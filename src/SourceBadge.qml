import QtQuick

// Which source a package comes from: Arch, Omarchy or AUR.
Rectangle {
    id: root
    property string source: "repo"
    property bool strong: false
    implicitWidth: label.implicitWidth + 12
    implicitHeight: 20
    radius: Math.min(4, theme.radius)
    color: source === "aur" ? Qt.rgba(0.91, 0.71, 0.35, strong ? 0.25 : 0.12)
         : source === "omarchy" ? Qt.alpha(theme.accent, strong ? 0.3 : 0.14)
         : Qt.rgba(1, 1, 1, strong ? 0.14 : 0.07)
    Text {
        id: label
        anchors.centerIn: parent
        text: win.sourceLabel(root.source)
        color: root.source === "aur" ? ui.warn : root.source === "omarchy" ? theme.accent : ui.dim
        font.pixelSize: 11
        font.bold: true
    }
}
