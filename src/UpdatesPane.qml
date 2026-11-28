import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Pending repo and AUR updates, applied together through `omarchy update`.
RowLayout {
    id: pane
    spacing: 12
    readonly property var items: backend.updates
    readonly property var current: items.length ? items[Math.min(backend.updateRow, items.length - 1)] : null
    readonly property int aurNeeded: items.filter(i => i.review === "needed").length
    readonly property int aurCount: items.filter(i => i.source === "aur").length

    function reviewLabel(review) {
        return review === "approved" ? qsTr("Reviewed") : review === "skipped" ? qsTr("Review skipped")
             : review === "needed" ? qsTr("Needs review") : ""
    }

    Rectangle {
        Layout.fillHeight: true
        Layout.preferredWidth: Math.max(340, pane.width * 0.42)
        color: ui.panel
        radius: theme.radius
        border.color: ui.line

        ListView {
            id: list
            anchors.fill: parent
            anchors.margins: 4
            clip: true
            model: pane.items
            currentIndex: backend.updateRow
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                required property var modelData
                required property int index
                width: list.width
                height: 52
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: Math.min(6, theme.radius)
                    color: index === backend.updateRow ? Qt.rgba(1, 1, 1, 0.075) : "transparent"
                    border.color: index === backend.updateRow ? Qt.alpha(theme.accent, 0.55) : "transparent"
                    TapHandler { onTapped: backend.updateRow = index }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                text: modelData.name
                                color: ui.text
                                font.bold: true
                                font.pixelSize: 13
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: modelData.from + "  →  " + modelData.to
                                color: ui.dim
                                font.pixelSize: 12
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }
                        Text {
                            visible: modelData.source === "aur"
                            text: pane.reviewLabel(modelData.review)
                            color: modelData.review === "needed" ? ui.warn : modelData.review === "approved" ? ui.ok : ui.dim
                            font.pixelSize: 11
                        }
                        SourceBadge { source: modelData.source }
                    }
                }
            }
        }

        Text {
            anchors.centerIn: parent
            width: parent.width - 48
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: pane.items.length === 0
            color: ui.faint
            font.pixelSize: 14
            text: backend.updatesChecking ? qsTr("Checking for updates…")
                : backend.updatesCheckedAt.getTime && !isNaN(backend.updatesCheckedAt.getTime()) && backend.updatesErrors.length === 0
                  ? qsTr("Everything is up to date.")
                  : qsTr("Press U to check for updates.")
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: ui.panel
        radius: theme.radius
        border.color: ui.line

        ColumnLayout {
            x: 24
            y: 24
            width: parent.width - 48
            spacing: 14

            Text {
                text: pane.items.length ? qsTr("%n updates", "", pane.items.length) : qsTr("Updates")
                color: ui.text
                font.pixelSize: 24
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: ui.dim
                font.pixelSize: 13
                text: backend.updatesChecking ? qsTr("Checking the repos and the AUR…")
                    : backend.updatesCheckedAt.getTime && !isNaN(backend.updatesCheckedAt.getTime())
                      ? qsTr("Checked at %1, without touching your package database.")
                          .arg(backend.updatesCheckedAt.toLocaleTimeString(Qt.locale(), Locale.ShortFormat))
                      : ""
            }
            Repeater {
                model: backend.updatesErrors
                delegate: Text {
                    required property string modelData
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: "✗  " + modelData
                    color: ui.danger
                    font.pixelSize: 13
                }
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: ui.text
                font.pixelSize: 14
                text: qsTr("Aisle updates everything at once with Omarchy's own update, which takes a snapshot first, so you can roll back from the boot menu.")
            }
            Text {
                Layout.fillWidth: true
                visible: pane.aurCount > 0
                wrapMode: Text.WordWrap
                color: pane.aurNeeded > 0 ? ui.warn : ui.dim
                font.pixelSize: 13
                text: pane.aurNeeded > 0
                      ? qsTr("Omarchy's update rebuilds AUR packages without asking, so review what changed in each first (or skip a review for this update).")
                      : qsTr("You've dealt with every AUR change.")
            }

            RowLayout {
                spacing: 10
                HintButton {
                    primary: true
                    text: qsTr("Update everything")
                    key: "Enter"
                    enabled: !backend.runner.running
                    onClicked: win.openPlan("update")
                }
                HintButton {
                    visible: pane.aurNeeded > 0
                    text: qsTr("Review AUR changes")
                    key: "R"
                    onClicked: backend.openReview("update")
                }
                HintButton {
                    text: qsTr("Check again")
                    key: "U"
                    enabled: !backend.updatesChecking
                    onClicked: backend.checkUpdates()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 8
                height: 1
                color: ui.line
                visible: !!pane.current
            }
            Text {
                visible: !!pane.current
                text: pane.current ? pane.current.name : ""
                color: ui.text
                font.pixelSize: 16
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                visible: !!pane.current
                wrapMode: Text.WordWrap
                color: ui.dim
                font.pixelSize: 13
                text: !pane.current ? "" : pane.current.source === "aur"
                      ? (pane.current.hasBaseline ? qsTr("You'll see what changed in its build files since you last reviewed them.")
                                                  : qsTr("Aisle hasn't seen you review this package before, so you'll read its full build files."))
                      : qsTr("From the %1 repo. Updated by Omarchy's update along with everything else.").arg(win.sourceLabel(pane.current.source))
            }
            HintButton {
                visible: !!pane.current && pane.current.source === "aur"
                text: qsTr("Review this one")
                key: "Shift+R"
                onClicked: backend.openReview("update-one")
            }
        }
    }
}
