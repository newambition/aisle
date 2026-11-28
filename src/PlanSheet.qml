import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// What a transaction will run, before it runs: each exact command, whether
// it asks for a password, what Omarchy does about snapshots, and anything
// that blocks it.
Rectangle {
    id: sheet
    color: Qt.rgba(0, 0, 0, 0.6)
    visible: kind.length > 0
    property string kind: "" // "queue" or "update"
    property var plan: ({})
    readonly property var blockers: plan.blockers || []
    readonly property bool hasReviewBlocker: blockers.some(b => b.kind === "review")

    function open(which) {
        kind = which
        plan = which === "update" ? backend.updatePlan() : backend.queuePlan()
        keys.forceActiveFocus()
    }
    function close() { kind = ""; win.focusSurface() }
    function run() {
        if (blockers.length) return
        // Aisle first confirms reviewed AUR packages haven't changed, then the
        // shelf opens when the first step starts.
        kind === "update" ? backend.runUpdate() : backend.runQueue()
        kind = ""
        win.focusSurface()
    }
    function review() {
        const which = kind
        kind = ""
        backend.openReview(which === "update" ? "update" : "install")
    }

    // Plans change while the sheet is open (an AUR dependency check finishes).
    Connections {
        target: backend
        function onQueueChanged() { if (sheet.kind === "queue") sheet.plan = backend.queuePlan() }
        function onUpdatesChanged() { if (sheet.kind === "update") sheet.plan = backend.updatePlan() }
    }

    MouseArea { anchors.fill: parent; onClicked: sheet.close() }

    Item {
        id: keys
        focus: true
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape) sheet.close()
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) sheet.run()
            else if (event.key === Qt.Key_R && sheet.hasReviewBlocker) sheet.review()
            else return
            event.accepted = true
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 640)
        height: Math.min(parent.height - 48, content.implicitHeight + 48)
        color: ui.raised
        radius: theme.radius
        border.color: ui.line
        MouseArea { anchors.fill: parent }

        Flickable {
            anchors.fill: parent
            anchors.margins: 24
            contentHeight: content.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: content
                width: parent.width
                spacing: 14

                Text {
                    text: sheet.kind === "update" ? qsTr("Update everything?") : qsTr("Run these changes?")
                    color: ui.text
                    font.pixelSize: 20
                    font.bold: true
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: ui.dim
                    font.pixelSize: 13
                    text: qsTr("Aisle runs these commands in the shelf, where you can watch them and answer any prompt.")
                }

                Repeater {
                    model: sheet.plan.steps || []
                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 40
                        radius: Math.min(6, theme.radius)
                        color: ui.terminal
                        border.color: ui.line
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            Text {
                                Layout.fillWidth: true
                                text: "$ " + modelData.command
                                color: ui.text
                                font.family: ui.mono
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }
                            Text {
                                visible: modelData.requiresSudo
                                text: qsTr("asks for your password")
                                color: ui.faint
                                font.pixelSize: 11
                            }
                        }
                    }
                }

                Repeater {
                    model: sheet.plan.notes || []
                    delegate: Text {
                        required property var modelData
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: win.noteText(modelData)
                        color: modelData.kind === "dependency-missing" ? ui.warn : ui.dim
                        font.pixelSize: 13
                    }
                }

                Repeater {
                    model: sheet.blockers
                    delegate: Text {
                        required property var modelData
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: "✗  " + win.blockerText(modelData)
                        color: ui.danger
                        font.pixelSize: 13
                    }
                }

                RowLayout {
                    Layout.topMargin: 6
                    Layout.alignment: Qt.AlignRight
                    spacing: 10
                    HintButton { text: qsTr("Cancel"); key: "Esc"; onClicked: sheet.close() }
                    HintButton {
                        visible: sheet.hasReviewBlocker
                        text: qsTr("Review now")
                        key: "R"
                        onClicked: sheet.review()
                    }
                    HintButton {
                        primary: true
                        enabled: sheet.blockers.length === 0
                        text: qsTr("Run")
                        key: "Enter"
                        onClicked: sheet.run()
                    }
                }
            }
        }
    }
}
