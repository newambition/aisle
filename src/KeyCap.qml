import QtQuick

// A keyboard key, as shortcut hints show it. Keys stay as they are in every
// language.
Rectangle {
    id: root
    property string key: ""
    implicitWidth: Math.max(20, label.implicitWidth + 10)
    implicitHeight: 20
    radius: Math.min(4, theme.radius)
    color: Qt.rgba(1, 1, 1, 0.06)
    border.color: Qt.rgba(1, 1, 1, 0.14)
    Text {
        id: label
        anchors.centerIn: parent
        text: root.key
        color: ui.dim
        font.pixelSize: 11
        font.family: ui.mono
    }
}
