import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// What's marked to install or remove, ready to run as one transaction.
Rectangle {
    id: bar
    color: ui.raised
    radius: theme.radius
    border.color: Qt.alpha(theme.accent, 0.4)
    implicitHeight: 52

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 10
        spacing: 10

        Text {
            text: qsTr("%n changes", "", backend.queue.length)
            color: ui.text
            font.bold: true
            font.pixelSize: 13
        }

        ListView {
            id: items
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            model: backend.queue
            interactive: contentWidth > width
            delegate: Item {
                required property var modelData
                height: items.height
                width: chip.width
                Rectangle {
                    id: chip
                    anchors.verticalCenter: parent.verticalCenter
                    height: 28
                    width: chipRow.implicitWidth + 16
                    radius: Math.min(6, theme.radius)
                    color: Qt.rgba(1, 1, 1, 0.05)
                    border.color: ui.line
                    Row {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: 6
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.action === "remove" ? "−" : "+"
                            color: modelData.action === "remove" ? ui.danger : theme.accent
                            font.bold: true
                            font.pixelSize: 14
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.name
                            color: ui.text
                            font.pixelSize: 12
                        }
                        SourceBadge { source: modelData.source; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: modelData.reviewed === false
                            text: qsTr("needs review")
                            color: ui.warn
                            font.pixelSize: 11
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "✕"
                            color: ui.faint
                            font.pixelSize: 11
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -4
                                onClicked: backend.unqueue(modelData.name, modelData.source)
                            }
                        }
                    }
                }
            }
        }

        HintButton {
            text: qsTr("Undo")
            key: "Ctrl+Z"
            enabled: backend.canUndo && !backend.runner.running
            onClicked: backend.undo()
        }
        HintButton {
            text: qsTr("Clear")
            key: "Ctrl+⌫"
            enabled: !backend.runner.running
            onClicked: backend.clearQueue()
        }
        HintButton {
            primary: true
            text: qsTr("Review and run")
            key: "Enter"
            enabled: !backend.runner.running
            onClicked: win.openPlan("queue")
        }
    }
}
