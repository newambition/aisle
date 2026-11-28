import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Every shortcut, grouped. Kept in step with the README's table.
Rectangle {
    id: help
    color: Qt.rgba(0, 0, 0, 0.65)
    property bool open: false
    visible: open
    onOpenChanged: if (open) keys.forceActiveFocus(); else win.focusSurface()

    readonly property var groups: [
        { title: qsTr("Find"), keys: [
            ["/", qsTr("Search")],
            ["Esc", qsTr("Leave search, or clear the search, then the filters")],
            ["↑ ↓  J K", qsTr("Move through the list")],
            ["PgUp PgDn  Home End", qsTr("Move a page, or to either end")],
            ["1  2  3", qsTr("Browse, Installed, Updates")],
            ["Ctrl+Tab", qsTr("Next tab")],
            ["[  ]", qsTr("Previous or next category")],
            ["A", qsTr("Turn the AUR on or off")],
            ["F", qsTr("Filter by source: Arch, Omarchy or AUR")],
            ["Shift+F", qsTr("Filter by status: installed, not installed, has an update, marked")] ] },
        { title: qsTr("Choose"), keys: [
            ["Space", qsTr("Mark to install or remove")],
            ["S", qsTr("Pick another source")],
            ["Enter", qsTr("Review and run the queue (Updates: update everything)")],
            ["Ctrl+Z", qsTr("Undo a queue change")],
            ["Ctrl+Shift+Z", qsTr("Redo a queue change")],
            ["Ctrl+Backspace", qsTr("Clear the queue")] ] },
        { title: qsTr("Look closer"), keys: [
            ["R", qsTr("Read an AUR package's build files (Updates: review AUR changes)")],
            ["Shift+R", qsTr("Review the selected AUR update")],
            ["P", qsTr("View screenshots")],
            ["O", qsTr("Open the app's website")],
            ["Ctrl+↑ ↓", qsTr("Scroll the details")] ] },
        { title: qsTr("Run"), keys: [
            ["Ctrl+`  T", qsTr("Show or hide the shelf")],
            ["X", qsTr("Cancel the running step (Ctrl+C in the shelf)")],
            ["U", qsTr("Check for updates")],
            ["Ctrl+R  F5", qsTr("Re-read installed packages")],
            ["?", qsTr("Show or hide these shortcuts")],
            ["Q", qsTr("Quit")] ] }
    ]

    MouseArea { anchors.fill: parent; onClicked: help.open = false }
    Item {
        id: keys
        focus: help.open
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Question || event.key === Qt.Key_Q) {
                help.open = false
                event.accepted = true
            }
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 920)
        height: Math.min(parent.height - 48, grid.implicitHeight + 108)
        color: ui.raised
        radius: theme.radius
        border.color: ui.line

        Text {
            x: 24
            y: 20
            text: qsTr("Keyboard shortcuts")
            color: ui.text
            font.pixelSize: 20
            font.bold: true
        }

        Flickable {
            anchors.fill: parent
            anchors.topMargin: 60
            anchors.margins: 24
            contentHeight: grid.implicitHeight
            clip: true
            GridLayout {
                id: grid
                width: parent.width
                columns: width > 640 ? 2 : 1
                columnSpacing: 32
                rowSpacing: 18
                Repeater {
                    model: help.groups
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 6
                        Text { text: modelData.title; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Repeater {
                            model: modelData.keys
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 12
                                Text {
                                    Layout.preferredWidth: 150
                                    text: modelData[0]
                                    color: ui.text
                                    font.family: ui.mono
                                    font.pixelSize: 12
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData[1]
                                    color: ui.dim
                                    font.pixelSize: 13
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
