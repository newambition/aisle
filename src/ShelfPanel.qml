import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The collapsible terminal shelf where every step runs in view: the exact
// command, its live output and any password prompt.
Rectangle {
    id: shelf
    color: ui.terminal
    property int shown: -1
    property bool terminalMissing: false
    readonly property var steps: backend.runner.steps
    readonly property Item body: stack

    signal finishedFocus()

    function focusTerminal() {
        const item = terminals.itemAt(shown)
        if (item && item.item)
            item.item.forceActiveFocus()
    }
    function interrupt() {
        const item = terminals.itemAt(backend.runner.current)
        if (item && item.item) {
            backend.runner.requestCancel()
            item.item.interrupt()
        }
    }
    function statusIcon(status) {
        return status === "succeeded" ? "✓" : status === "running" ? "●" : status === "pending" ? "○"
             : status === "skipped" ? "–" : "✗"
    }
    function statusColor(status) {
        return status === "succeeded" ? ui.ok : status === "running" ? theme.accent
             : status === "pending" || status === "skipped" ? ui.faint : ui.danger
    }

    ListModel { id: sessions }

    Connections {
        target: backend.runner
        function onStepLaunch(index, program, args, title) {
            // ListModel would turn an array into a nested model; carry it as JSON.
            sessions.append({ stepIndex: index, program: program, argsJson: JSON.stringify(args) })
            shelf.shown = index
            Qt.callLater(shelf.focusTerminal)
        }
        function onCleared() {
            sessions.clear()
            shelf.shown = -1
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            color: ui.panel
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: ui.line }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 10
                spacing: 10

                Text {
                    text: qsTr("Shelf")
                    color: ui.text
                    font.bold: true
                    font.pixelSize: 13
                }

                ListView {
                    id: stepStrip
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    orientation: ListView.Horizontal
                    spacing: 6
                    clip: true
                    model: shelf.steps
                    interactive: contentWidth > width
                    delegate: Item {
                        required property var modelData
                        height: stepStrip.height
                        width: chip.width
                        Rectangle {
                            id: chip
                            anchors.verticalCenter: parent.verticalCenter
                            height: 26
                            width: Math.min(360, chipRow.implicitWidth + 16)
                            radius: Math.min(4, theme.radius)
                            color: shelf.shown === modelData.index ? Qt.rgba(1, 1, 1, 0.1) : "transparent"
                            border.color: shelf.shown === modelData.index ? Qt.rgba(1, 1, 1, 0.16) : "transparent"
                            Row {
                                id: chipRow
                                anchors.verticalCenter: parent.verticalCenter
                                x: 8
                                spacing: 6
                                Text {
                                    text: shelf.statusIcon(modelData.status)
                                    color: shelf.statusColor(modelData.status)
                                    font.pixelSize: 12
                                }
                                Text {
                                    width: Math.min(implicitWidth, 300)
                                    text: modelData.command
                                    elide: Text.ElideRight
                                    color: ui.dim
                                    font.family: ui.mono
                                    font.pixelSize: 12
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: modelData.index < sessions.count
                                onClicked: { shelf.shown = modelData.index; shelf.focusTerminal() }
                            }
                        }
                    }
                }

                Text {
                    visible: backend.runner.running
                    text: qsTr("Type your password here if asked. It isn't stored.")
                    color: ui.faint
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.maximumWidth: 320
                }
                HintButton {
                    visible: backend.runner.running
                    text: qsTr("Cancel")
                    key: "X"
                    onClicked: shelf.interrupt()
                }
                HintButton {
                    visible: !backend.runner.running && shelf.steps.length > 0
                    text: qsTr("Clear")
                    onClicked: backend.runner.clear()
                }
                HintButton {
                    text: qsTr("Hide")
                    key: "Ctrl+`"
                    onClicked: win.shelfOpen = false
                }
            }
        }

        StackLayout {
            id: stack
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 6
            currentIndex: shelf.shown >= 0 ? shelf.shown : -1

            Repeater {
                id: terminals
                model: sessions
                delegate: Loader {
                    id: loader
                    required property int stepIndex
                    required property string program
                    required property string argsJson
                    // Loaded by URL so a missing qmltermwidget shows up as a
                    // message here instead of breaking the whole window.
                    Component.onCompleted: setSource("qrc:/ShelfTerminal.qml",
                                                     { stepIndex: stepIndex, program: program, arguments: JSON.parse(argsJson) })
                    onStatusChanged: if (status === Loader.Error) {
                        shelf.terminalMissing = true
                        backend.runner.stepSessionFinished(stepIndex)
                    }
                }
            }
        }
    }

    Text {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: 19
        width: Math.min(parent.width - 48, 560)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        visible: sessions.count === 0 || shelf.terminalMissing
        color: shelf.terminalMissing ? ui.danger : ui.faint
        font.pixelSize: 13
        text: shelf.terminalMissing
              ? qsTr("The shelf needs qmltermwidget to run commands. Install it with: omarchy-pkg-add qmltermwidget")
              : qsTr("Every command Aisle runs appears here, with its output and any password prompt.")
    }
}
