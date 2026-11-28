import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A button that shows its keyboard shortcut beside its label. Buttons never
// take focus: the keyboard always drives the window's shortcuts.
AbstractButton {
    id: root
    property string key: ""
    property bool primary: false
    focusPolicy: Qt.NoFocus
    implicitHeight: 34
    implicitWidth: row.implicitWidth + 24
    opacity: enabled ? 1 : 0.45

    background: Rectangle {
        radius: Math.min(8, theme.radius)
        color: root.primary ? (root.down ? Qt.darker(theme.accent, 1.15) : root.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
                            : (root.down ? Qt.rgba(1, 1, 1, 0.14) : root.hovered ? Qt.rgba(1, 1, 1, 0.1) : Qt.rgba(1, 1, 1, 0.06))
        border.color: root.primary ? "transparent" : Qt.rgba(1, 1, 1, 0.08)
    }

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        RowLayout {
            id: row
            anchors.centerIn: parent
            spacing: 8
            Text {
                text: root.text
                color: root.primary ? theme.accentForeground : ui.text
                font.pixelSize: 13
                font.bold: root.primary
            }
            Rectangle {
                visible: root.key.length > 0
                implicitWidth: Math.max(18, keyLabel.implicitWidth + 8)
                implicitHeight: 18
                radius: Math.min(4, theme.radius)
                color: root.primary ? Qt.rgba(0, 0, 0, 0.14) : Qt.rgba(1, 1, 1, 0.07)
                Text {
                    id: keyLabel
                    anchors.centerIn: parent
                    text: root.key
                    color: root.primary ? theme.accentForeground : ui.dim
                    opacity: root.primary ? 0.75 : 1
                    font.pixelSize: 10
                    font.family: ui.mono
                }
            }
        }
    }
}
