import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A filter as a chip: shows the current choice, opens a menu of the others
// on click, and names the key that steps through them.
AbstractButton {
    id: root
    property var options: [] // ids
    property string current: ""
    property var labelFor: (id) => id
    property string key: ""
    signal chosen(string id)

    focusPolicy: Qt.NoFocus
    implicitHeight: 28
    implicitWidth: row.implicitWidth + 18
    readonly property bool narrowed: current.length > 0

    background: Rectangle {
        radius: Math.min(6, theme.radius)
        color: root.narrowed ? Qt.alpha(theme.accent, 0.16) : root.hovered ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.04)
        border.color: root.narrowed ? theme.accent : ui.line
    }
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        RowLayout {
            id: row
            anchors.centerIn: parent
            spacing: 6
            Text {
                text: root.labelFor(root.current)
                color: root.narrowed ? ui.text : ui.dim
                font.pixelSize: 12
            }
            // A small chevron, drawn: not every font has a down-pointing glyph.
            Item {
                implicitWidth: 8
                implicitHeight: 8
                Rectangle {
                    width: 5
                    height: 5
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -1
                    rotation: 45
                    color: "transparent"
                    border.width: 0
                    Rectangle { anchors.right: parent.right; anchors.bottom: parent.bottom; width: parent.width; height: 1.5; color: ui.faint }
                    Rectangle { anchors.right: parent.right; anchors.bottom: parent.bottom; width: 1.5; height: parent.height; color: ui.faint }
                }
            }
            KeyCap { key: root.key; visible: root.key.length > 0 }
        }
    }

    onClicked: menu.popup(root, 0, root.height + 4)

    // Drawn by hand: Material's popup background doesn't always render.
    Menu {
        id: menu
        padding: 4
        onOpened: win.menuOpen = true
        onClosed: { win.menuOpen = false; win.focusSurface() }
        background: Rectangle {
            implicitWidth: 200
            color: ui.raised
            radius: Math.min(8, theme.radius)
            border.color: ui.line
        }
        Repeater {
            model: root.options
            delegate: MenuItem {
                id: item
                required property string modelData
                readonly property bool selected: modelData === root.current
                implicitHeight: 32
                implicitWidth: 200
                onTriggered: root.chosen(modelData)
                indicator: Item {}
                background: Rectangle {
                    radius: Math.min(6, theme.radius)
                    color: item.highlighted ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                }
                contentItem: Row {
                    leftPadding: 4
                    spacing: 10
                    Text {
                        width: 12
                        text: item.selected ? "✓" : ""
                        color: theme.accent
                        font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: root.labelFor(item.modelData)
                        color: item.selected ? ui.text : ui.dim
                        font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }
        }
    }
}
