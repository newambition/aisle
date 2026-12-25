import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Everything about the selected app: where it comes from, the action Space
// takes, AUR trust signals, screenshots, description and package facts.
Rectangle {
    id: pane
    color: ui.panel
    radius: theme.radius
    border.color: ui.line

    readonly property var app: backend.selected && backend.selected.id ? backend.selected : null
    readonly property var packages: app && app.packages ? app.packages : []
    readonly property var pkg: packages.length ? packages[Math.min(app.chosen, packages.length - 1)] : null
    readonly property var aur: pkg && pkg.aur ? pkg.aur : null
    signal openScreenshot(int index)

    function scroll(delta) {
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY + delta))
    }

    Text {
        anchors.centerIn: parent
        visible: !pane.pkg
        text: backend.loading ? qsTr("Reading your packages…") : qsTr("Nothing selected")
        color: ui.faint
        font.pixelSize: 14
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: 1
        visible: !!pane.pkg
        clip: true
        contentWidth: width
        contentHeight: column.implicitHeight + 48
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Connections {
            target: backend
            function onSelectedChanged() {
                if (flick.lastId !== (pane.app ? pane.app.id : "")) {
                    flick.contentY = 0
                    flick.lastId = pane.app ? pane.app.id : ""
                }
            }
        }
        property string lastId: ""

        ColumnLayout {
            id: column
            x: 24
            y: 24
            width: flick.width - 48
            spacing: 18

            // Header
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                AppIcon {
                    size: 64
                    source: pane.app ? pane.app.icon : ""
                    name: pane.app ? pane.app.name : ""
                    Layout.alignment: Qt.AlignTop
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: pane.app ? pane.app.name : ""
                        color: ui.text
                        font.pixelSize: 24
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        Layout.fillWidth: true
                        text: pane.app ? pane.app.summary : ""
                        color: ui.dim
                        font.pixelSize: 14
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        visible: !!pane.app && pane.app.developer.length > 0
                        text: pane.app ? qsTr("By %1").arg(pane.app.developer) : ""
                        color: ui.faint
                        font.pixelSize: 12
                    }
                }
            }

            // Sources and the main action
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: pane.packages.length > 1
                    Text {
                        text: qsTr("Install from")
                        color: ui.dim
                        font.pixelSize: 12
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: pane.packages
                            delegate: Rectangle {
                                required property var modelData
                                required property int index
                                readonly property bool chosen: index === pane.app.chosen
                                height: 28
                                width: optionRow.implicitWidth + 16
                                radius: Math.min(6, theme.radius)
                                color: chosen ? Qt.alpha(theme.accent, 0.16) : Qt.rgba(1, 1, 1, 0.04)
                                border.color: chosen ? theme.accent : ui.line
                                Row {
                                    id: optionRow
                                    anchors.centerIn: parent
                                    spacing: 6
                                    SourceBadge { source: modelData.source; anchors.verticalCenter: parent.verticalCenter }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.name + "  " + modelData.version
                                        color: chosen ? ui.text : ui.dim
                                        font.pixelSize: 12
                                    }
                                }
                                MouseArea { anchors.fill: parent; onClicked: backend.choosePackage(index) }
                            }
                        }
                    }
                    KeyCap { key: "S" }
                }

                RowLayout {
                    spacing: 12
                    HintButton {
                        id: action
                        primary: !pane.pkg || !pane.pkg.queued
                        enabled: !backend.runner.running && !backend.scanning && !!pane.pkg
                                 && (pane.pkg.installed || pane.pkg.source !== "aur" || backend.aurEnabled)
                        key: "Space"
                        text: backend.scanning ? qsTr("Scanning…") :
                              !pane.pkg ? "" :
                              pane.pkg.queued === "install" ? qsTr("Don't install") :
                              pane.pkg.queued === "remove" ? qsTr("Keep installed") :
                              pane.pkg.installed ? qsTr("Remove") : qsTr("Install")
                        onClicked: {
                            if (pane.pkg && !pane.pkg.installed && !pane.pkg.queued && pane.pkg.source === "aur" && pane.aur && pane.aur.known)
                                backend.installSelectedNow()
                            else
                                backend.toggleSelected()
                        }
                    }
                    HintButton {
                        visible: !!pane.aur && pane.aur.known
                        text: qsTr("Read build files")
                        key: "R"
                        onClicked: backend.openReview("selected")
                    }
                    HintButton {
                        visible: !!pane.app && pane.app.homepage.length > 0
                        text: qsTr("Website")
                        key: "O"
                        onClicked: Qt.openUrlExternally(pane.app.homepage)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: !!pane.pkg
                    wrapMode: Text.WordWrap
                    color: ui.dim
                    font.pixelSize: 13
                    text: {
                        if (!pane.pkg) return ""
                        if (backend.scanning) return qsTr("Scanning AUR build files before installing…")
                        if (pane.pkg.queued === "install" && pane.pkg.source === "aur")
                            return qsTr("Marked to install. Press Enter to scan and run, or R to read the build files.")
                        if (pane.pkg.queued === "install") return qsTr("Marked to install. Press Enter to review and run the queue.")
                        if (pane.pkg.queued === "remove") return qsTr("Marked to remove. Press Enter to review and run the queue.")
                        if (pane.pkg.installed && pane.pkg.update.length)
                            return qsTr("Installed %1. Version %2 is waiting in Updates.").arg(pane.pkg.installedVersion).arg(pane.pkg.update)
                        if (pane.pkg.installed) return qsTr("Installed %1.").arg(pane.pkg.installedVersion)
                        if (pane.pkg.source === "aur" && !backend.aurEnabled) return qsTr("Turn on the AUR (A) to install this.")
                        if (pane.pkg.source === "aur" && pane.aur && pane.aur.known)
                            return qsTr("Click Install to scan the build files and install automatically when no red flags are found. Press Space to queue.")
                        return ""
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!pane.pkg && pane.pkg.shadows.length > 0
                    wrapMode: Text.WordWrap
                    color: ui.faint
                    font.pixelSize: 12
                    text: pane.pkg ? qsTr("The %1 repo's version comes first in pacman, so it's the one installed (instead of %2).")
                                     .arg(win.sourceLabel(pane.pkg.source)).arg(pane.pkg.shadows) : ""
                }
            }

            // AUR trust signals
            Rectangle {
                Layout.fillWidth: true
                visible: !!pane.aur
                implicitHeight: aurColumn.implicitHeight + 28
                radius: theme.radius
                color: Qt.rgba(0.91, 0.71, 0.35, 0.06)
                border.color: Qt.rgba(0.91, 0.71, 0.35, 0.3)

                ColumnLayout {
                    id: aurColumn
                    x: 16
                    y: 14
                    width: parent.width - 32
                    spacing: 8

                    Text {
                        text: qsTr("From the AUR: built on your machine from a script anyone can submit")
                        color: ui.warn
                        font.bold: true
                        font.pixelSize: 13
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!pane.aur && !pane.aur.known
                        wrapMode: Text.WordWrap
                        color: ui.dim
                        font.pixelSize: 13
                        text: qsTr("This installed package isn't on the AUR. It was built locally or has been removed from the AUR, so Aisle can't check it for updates.")
                    }
                    GridLayout {
                        visible: !!pane.aur && pane.aur.known
                        columns: 2
                        columnSpacing: 16
                        rowSpacing: 4
                        Text { text: qsTr("Maintainer"); color: ui.faint; font.pixelSize: 12 }
                        Text {
                            text: pane.aur && pane.aur.maintainer.length ? pane.aur.maintainer : qsTr("None (orphaned)")
                            color: pane.aur && pane.aur.maintainer.length ? ui.text : ui.danger
                            font.pixelSize: 12
                        }
                        Text { text: qsTr("Votes"); color: ui.faint; font.pixelSize: 12 }
                        Text {
                            text: pane.aur ? pane.aur.votes.toLocaleString(Qt.locale(), 'f', 0) + "  ·  "
                                  + qsTr("popularity %1").arg(pane.aur.popularity.toLocaleString(Qt.locale(), 'f', 2)) : ""
                            color: ui.text
                            font.pixelSize: 12
                        }
                        Text { text: qsTr("Last updated"); color: ui.faint; font.pixelSize: 12 }
                        Text { text: pane.aur ? win.formatDate(pane.aur.lastModified) : ""; color: ui.text; font.pixelSize: 12 }
                        Text { text: qsTr("First submitted"); color: ui.faint; font.pixelSize: 12 }
                        Text { text: pane.aur ? win.formatDate(pane.aur.firstSubmitted) : ""; color: ui.text; font.pixelSize: 12 }
                        Text { text: qsTr("Your review"); color: ui.faint; font.pixelSize: 12 }
                        Text {
                            color: pane.aur && (pane.aur.approved || pane.aur.reviewedCommit.length) ? ui.ok : ui.dim
                            font.pixelSize: 12
                            text: !pane.aur ? "" : pane.aur.approved ? qsTr("Reviewed in this session")
                                : pane.aur.reviewedCommit.length ? qsTr("Reviewed commit %1").arg(pane.aur.reviewedCommit.substring(0, 10))
                                : qsTr("Not reviewed yet")
                        }
                    }
                    Repeater {
                        model: pane.aur ? pane.aur.signals : []
                        delegate: Text {
                            required property var modelData
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: "⚠  " + win.signalText(modelData)
                            color: ui.warn
                            font.pixelSize: 12
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!pane.aur && pane.aur.resolving
                        text: qsTr("Checking which AUR packages it needs…")
                        color: ui.dim
                        font.pixelSize: 12
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!pane.aur && pane.aur.dependencyBases.length > 0
                        wrapMode: Text.WordWrap
                        text: pane.aur ? qsTr("Also builds from the AUR, so you'll review these too: %1").arg(pane.aur.dependencyBases.join(", ")) : ""
                        color: ui.dim
                        font.pixelSize: 12
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!pane.aur && pane.aur.missingDependencies.length > 0
                        wrapMode: Text.WordWrap
                        text: pane.aur ? qsTr("Needs %1, which Aisle couldn't find in the repos or the AUR. The build may fail.").arg(pane.aur.missingDependencies.join(", ")) : ""
                        color: ui.danger
                        font.pixelSize: 12
                    }
                }
            }

            // Screenshots
            ListView {
                id: shots
                Layout.fillWidth: true
                Layout.preferredHeight: 200
                visible: !!pane.app && pane.app.thumbnails.length > 0
                orientation: ListView.Horizontal
                spacing: 10
                clip: true
                model: pane.app ? pane.app.thumbnails : []
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    height: shots.height
                    width: shot.status === Image.Ready ? Math.min(shots.height * shot.implicitWidth / Math.max(1, shot.implicitHeight), 420) : 300
                    radius: Math.min(6, theme.radius)
                    color: Qt.rgba(1, 1, 1, 0.04)
                    clip: true
                    Image {
                        id: shot
                        anchors.fill: parent
                        source: modelData
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        sourceSize.height: 400
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: shot.status !== Image.Ready
                        text: shot.status === Image.Error ? qsTr("Screenshot unavailable") : qsTr("Loading screenshot…")
                        color: ui.faint
                        font.pixelSize: 12
                    }
                    MouseArea { anchors.fill: parent; onClicked: pane.openScreenshot(index) }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: shots.visible
                wrapMode: Text.WordWrap
                text: pane.app && pane.app.borrowedFrom === "flathub"
                      ? qsTr("Icon, screenshots and description from Flathub, matched to this AUR package. The AUR build may look or work differently. Press P to view them larger.")
                      : qsTr("Screenshots come from the app's developers. Press P to view them larger.")
                color: pane.app && pane.app.borrowedFrom === "flathub" ? ui.warn : ui.faint
                font.pixelSize: 11
            }
            Text {
                Layout.fillWidth: true
                visible: !!pane.app && pane.app.borrowedFrom === "flathub" && !shots.visible
                wrapMode: Text.WordWrap
                text: qsTr("Icon and description from Flathub, matched to this AUR package. The AUR build may look or work differently.")
                color: ui.warn
                font.pixelSize: 11
            }
            Text {
                Layout.fillWidth: true
                visible: !!pane.pkg && pane.pkg.development && !!pane.app && pane.app.borrowedFrom === "flathub"
                wrapMode: Text.WordWrap
                text: qsTr("This is a development build, so it can differ from the release these pictures show.")
                color: ui.warn
                font.pixelSize: 11
            }

            // Description
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                text: pane.app && pane.app.description.length ? pane.app.description : (pane.pkg ? pane.pkg.description : "")
                textFormat: pane.app && pane.app.description.length ? Text.RichText : Text.PlainText
                wrapMode: Text.WordWrap
                color: ui.text
                font.pixelSize: 14
                lineHeight: 1.2
                onLinkActivated: (link) => Qt.openUrlExternally(link)
            }
            Text {
                Layout.fillWidth: true
                visible: !!pane.app && !pane.app.rich && !!pane.pkg
                wrapMode: Text.WordWrap
                color: ui.faint
                font.pixelSize: 12
                text: qsTr("No screenshots or long description for this one; it's shown from its package details.")
            }

            // Facts
            GridLayout {
                Layout.fillWidth: true
                visible: !!pane.pkg
                columns: 2
                columnSpacing: 20
                rowSpacing: 6

                Text { text: qsTr("Package"); color: ui.faint; font.pixelSize: 12 }
                Text { text: pane.pkg ? pane.pkg.name : ""; color: ui.text; font.pixelSize: 12; font.family: ui.mono }
                Text { text: qsTr("Version"); color: ui.faint; font.pixelSize: 12 }
                Text { text: pane.pkg ? pane.pkg.version : ""; color: ui.text; font.pixelSize: 12 }
                Text { text: qsTr("Source"); color: ui.faint; font.pixelSize: 12 }
                Text {
                    text: !pane.pkg ? "" : pane.pkg.source === "aur" ? qsTr("AUR") : pane.pkg.source === "omarchy"
                          ? qsTr("Omarchy repo") : qsTr("Arch %1 repo").arg(pane.pkg.repo)
                    color: ui.text
                    font.pixelSize: 12
                }
                Text { text: qsTr("Download"); color: ui.faint; font.pixelSize: 12; visible: !!pane.pkg && pane.pkg.downloadSize > 0 }
                Text {
                    visible: !!pane.pkg && pane.pkg.downloadSize > 0
                    text: pane.pkg ? win.formatSize(pane.pkg.downloadSize) : ""
                    color: ui.text
                    font.pixelSize: 12
                }
                Text { text: qsTr("Installed size"); color: ui.faint; font.pixelSize: 12; visible: !!pane.pkg && pane.pkg.installedSize > 0 }
                Text {
                    visible: !!pane.pkg && pane.pkg.installedSize > 0
                    text: pane.pkg ? win.formatSize(pane.pkg.installedSize) : ""
                    color: ui.text
                    font.pixelSize: 12
                }
                Text { text: qsTr("License"); color: ui.faint; font.pixelSize: 12 }
                Text {
                    Layout.fillWidth: true
                    text: pane.app && pane.app.license.length ? pane.app.license : pane.pkg ? pane.pkg.licenses.join(", ") : ""
                    color: ui.text
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Text { text: qsTr("Needs"); color: ui.faint; font.pixelSize: 12; Layout.alignment: Qt.AlignTop }
                Text {
                    Layout.fillWidth: true
                    text: pane.pkg && pane.pkg.depends.length ? pane.pkg.depends.join("  ") : qsTr("Nothing else")
                    color: ui.dim
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Text {
                    text: qsTr("Optional")
                    color: ui.faint
                    font.pixelSize: 12
                    Layout.alignment: Qt.AlignTop
                    visible: !!pane.pkg && pane.pkg.optDepends.length > 0
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!pane.pkg && pane.pkg.optDepends.length > 0
                    text: pane.pkg ? pane.pkg.optDepends.join("\n") : ""
                    color: ui.dim
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
