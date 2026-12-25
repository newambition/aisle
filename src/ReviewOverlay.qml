import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The AUR review: an AUR package's build files, or what changed in them
// since the user last reviewed it, read before anything is built. Omarchy's
// AUR helpers run yay with --noconfirm, which skips yay's own diff menu.
Rectangle {
    id: overlay
    color: Qt.rgba(0, 0, 0, 0.65)
    readonly property var review: backend.review
    readonly property bool open: !!review.open
    visible: open
    property int tab: 0
    readonly property var files: review.files || []
    readonly property var scan: review.scan || ({})
    readonly property var findings: scan.findings || []
    readonly property var tabs: (review.diffMode ? [qsTr("Changes")] : []).concat(files.map(f => f.path))
    readonly property string activeFilePath: {
        const index = tab - (review.diffMode ? 1 : 0)
        return index >= 0 && index < files.length ? files[index].path : ""
    }
    readonly property var lineSeverities: {
        const map = ({})
        if (showingDiff || !activeFilePath.length) return map
        for (let i = 0; i < findings.length; ++i) {
            const f = findings[i]
            if (f.file === activeFilePath && f.line > 0) {
                const prev = map[f.line]
                if (!prev || f.severity === "high" || (prev === "info" && f.severity === "warn"))
                    map[f.line] = f.severity
            }
        }
        return map
    }
    readonly property string body: {
        if (!open || review.loading) return ""
        if (review.diffMode && tab === 0) return review.diff
        const index = tab - (review.diffMode ? 1 : 0)
        return index >= 0 && index < files.length ? files[index].text : ""
    }
    readonly property bool showingDiff: !!review.diffMode && tab === 0

    function jumpToFinding(f) {
        if (!f || !f.file) return
        const idx = files.findIndex(item => item.path === f.file)
        if (idx < 0) return
        overlay.tab = idx + (review.diffMode ? 1 : 0)
        if (f.line > 0) {
            Qt.callLater(() => {
                code.positionViewAtIndex(Math.max(0, f.line - 1), ListView.Center)
            })
        }
    }
    function severityColor(sev) {
        return sev === "high" ? ui.danger : sev === "warn" ? ui.warn : ui.dim
    }
    function severityLabel(sev) {
        return sev === "high" ? qsTr("HIGH") : sev === "warn" ? qsTr("WARN") : qsTr("INFO")
    }

    onOpenChanged: if (open) { tab = 0; keys.forceActiveFocus() } else win.focusSurface()
    Connections {
        target: backend
        function onReviewChanged() { if (overlay.review.loading) overlay.tab = 0 }
    }

    function lineColor(line) {
        if (!showingDiff) return /^\s*#/.test(line) ? ui.faint : ui.text
        if (line.startsWith("+++") || line.startsWith("---") || line.startsWith("diff --git") || line.startsWith("index ")) return ui.dim
        if (line.startsWith("+")) return ui.ok
        if (line.startsWith("-")) return ui.danger
        if (line.startsWith("@@")) return theme.accent
        return ui.text
    }
    function scroll(lines) {
        code.contentY = Math.max(0, Math.min(code.contentHeight - code.height, code.contentY + lines * 18))
    }

    MouseArea { anchors.fill: parent }

    Item {
        id: keys
        focus: overlay.open
        Keys.onPressed: (event) => {
            const k = event.key
            if (k === Qt.Key_Escape) backend.closeReview()
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_A) backend.approveReview()
            else if (k === Qt.Key_S && overlay.review.context === "update") backend.skipReview()
            else if (k === Qt.Key_Tab || k === Qt.Key_BracketRight) overlay.tab = (overlay.tab + 1) % Math.max(1, overlay.tabs.length)
            else if (k === Qt.Key_Backtab || k === Qt.Key_BracketLeft) overlay.tab = (overlay.tab - 1 + overlay.tabs.length) % Math.max(1, overlay.tabs.length)
            else if (k === Qt.Key_Down || k === Qt.Key_J) overlay.scroll(3)
            else if (k === Qt.Key_Up || k === Qt.Key_K) overlay.scroll(-3)
            else if (k === Qt.Key_PageDown || k === Qt.Key_Space) overlay.scroll(Math.floor(code.height / 18) - 2)
            else if (k === Qt.Key_PageUp) overlay.scroll(-(Math.floor(code.height / 18) - 2))
            else if (k === Qt.Key_Home) code.contentY = 0
            else if (k === Qt.Key_End) code.contentY = Math.max(0, code.contentHeight - code.height)
            else return
            event.accepted = true
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: Math.min(40, parent.width * 0.04)
        color: ui.raised
        radius: theme.radius
        border.color: ui.line

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        text: overlay.review.flaggedMode ? qsTr("Check %1 before installing").arg(overlay.review.pkgbase || "")
                              : overlay.review.diffMode ? qsTr("What changed in %1").arg(overlay.review.pkgbase || "")
                                                        : qsTr("Build files for %1").arg(overlay.review.pkgbase || "")
                        color: ui.text
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: ui.dim
                        font.pixelSize: 13
                        text: {
                            const r = overlay.review
                            const parts = []
                            if (r.total > 1) parts.push(qsTr("%1 of %2").arg(r.position + 1).arg(r.total))
                            if (r.dependencyOf && r.dependencyOf.length) parts.push(qsTr("needed by %1").arg(r.dependencyOf))
                            if (r.commit && r.commit.length) parts.push(qsTr("commit %1").arg(r.commit.substring(0, 10)))
                            if (r.diffMode && r.baseline) parts.push(qsTr("since %1, which you reviewed").arg(r.baseline.substring(0, 10)))
                            return parts.join("  ·  ")
                        }
                    }
                }
                Repeater {
                    model: overlay.review.signals || []
                    delegate: Rectangle {
                        required property var modelData
                        implicitWidth: sig.implicitWidth + 14
                        implicitHeight: 24
                        radius: Math.min(4, theme.radius)
                        color: Qt.rgba(0.91, 0.71, 0.35, 0.15)
                        Text { id: sig; anchors.centerIn: parent; text: win.signalShort(modelData); color: ui.warn; font.pixelSize: 11; font.bold: true }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: !!overlay.review.baselineMissing
                color: ui.warn
                font.pixelSize: 13
                text: qsTr("The version you last reviewed is no longer in the AUR's history, so these are the full current files.")
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: !overlay.review.loading && !(overlay.review.error || "").length && overlay.findings.length === 0
                color: ui.faint
                font.pixelSize: 12
                text: qsTr("No obvious red flags found in these build files. Upstream tarballs and compiled binaries aren't scanned.")
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: !!overlay.review.loading || overlay.findings.length > 0
                color: ui.faint
                font.pixelSize: 12
                text: qsTr("These scripts run on your machine when the package builds. Look for downloads from unexpected places, and commands that don't belong in a build.")
            }

            // Static-scan findings banner (click a finding to jump to its line)
            Rectangle {
                Layout.fillWidth: true
                visible: !overlay.review.loading && overlay.findings.length > 0
                implicitHeight: Math.min(170, findingsList.contentHeight + 16)
                color: overlay.scan.risk === "high" ? Qt.rgba(0.92, 0.34, 0.34, 0.08) : Qt.rgba(0.91, 0.71, 0.35, 0.08)
                radius: Math.min(6, theme.radius)
                border.color: overlay.scan.risk === "high" ? Qt.rgba(0.92, 0.34, 0.34, 0.35) : Qt.rgba(0.91, 0.71, 0.35, 0.35)

                ListView {
                    id: findingsList
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    spacing: 4
                    model: overlay.findings
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        required property var modelData
                        width: findingsList.width - 8
                        implicitHeight: findingRow.implicitHeight + 8
                        radius: Math.min(4, theme.radius)
                        color: findingMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.06) : "transparent"

                        RowLayout {
                            id: findingRow
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            spacing: 8
                            Rectangle {
                                implicitWidth: sevText.implicitWidth + 10
                                implicitHeight: 18
                                radius: 3
                                color: Qt.alpha(overlay.severityColor(modelData.severity), 0.18)
                                Text {
                                    id: sevText
                                    anchors.centerIn: parent
                                    text: overlay.severityLabel(modelData.severity)
                                    color: overlay.severityColor(modelData.severity)
                                    font.pixelSize: 10
                                    font.bold: true
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: win.findingText(modelData)
                                color: ui.text
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                text: modelData.line > 0 ? modelData.file + ":" + modelData.line : modelData.file
                                color: ui.dim
                                font.family: ui.mono
                                font.pixelSize: 11
                            }
                        }
                        MouseArea {
                            id: findingMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: overlay.jumpToFinding(modelData)
                        }
                    }
                }
            }

            // Opt-in read-only AI explanation output
            Rectangle {
                Layout.fillWidth: true
                visible: backend.explainer.busy || backend.explainer.text.length > 0 || backend.explainer.error.length > 0
                implicitHeight: Math.min(180, aiColumn.implicitHeight + 20)
                color: Qt.rgba(1, 1, 1, 0.03)
                radius: Math.min(6, theme.radius)
                border.color: ui.line

                Flickable {
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    contentHeight: aiColumn.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    ColumnLayout {
                        id: aiColumn
                        width: parent.width
                        spacing: 6
                        Text {
                            text: backend.explainer.busy
                                  ? qsTr("Asking %1 for a read-only explanation…").arg(backend.explainer.backendName)
                                  : qsTr("AI explanation via %1 (advisory only — read-only, no tool access). Never treat this as approval.").arg(backend.explainer.backendName)
                            color: ui.dim
                            font.pixelSize: 11
                            font.bold: true
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: backend.explainer.text.length > 0
                            text: backend.explainer.text
                            textFormat: Text.PlainText
                            color: ui.text
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: backend.explainer.error.length > 0
                            text: backend.explainer.error
                            textFormat: Text.PlainText
                            color: ui.danger
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: !backend.explainer.available && backend.explainer.unsupportedDefault && overlay.findings.length > 0
                color: ui.faint
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                text: qsTr("Your default agent (%1) has tool access, so Aisle won't pass untrusted build files to it. Install claude or pi for read-only explanations.").arg(backend.explainer.defaultAgent)
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: overlay.tabs
                    delegate: Rectangle {
                        required property string modelData
                        required property int index
                        height: 28
                        width: tabLabel.implicitWidth + 20
                        radius: Math.min(6, theme.radius)
                        color: index === overlay.tab ? Qt.alpha(theme.accent, 0.18) : Qt.rgba(1, 1, 1, 0.04)
                        border.color: index === overlay.tab ? theme.accent : ui.line
                        Text {
                            id: tabLabel
                            anchors.centerIn: parent
                            text: modelData
                            color: index === overlay.tab ? ui.text : ui.dim
                            font.family: index === 0 && overlay.review.diffMode ? Qt.application.font.family : ui.mono
                            font.pixelSize: 12
                        }
                        MouseArea { anchors.fill: parent; onClicked: overlay.tab = index }
                    }
                }
                KeyCap { key: "Tab" }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: ui.terminal
                radius: Math.min(6, theme.radius)
                border.color: ui.line

                ListView {
                    id: code
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    model: overlay.body.length ? overlay.body.split("\n") : []
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        required property string modelData
                        required property int index
                        readonly property string lineSev: overlay.lineSeverities[index + 1] || ""
                        width: code.width - 12
                        implicitHeight: codeLine.implicitHeight
                        color: lineSev === "high" ? Qt.rgba(0.92, 0.34, 0.34, 0.16)
                             : lineSev === "warn" ? Qt.rgba(0.91, 0.71, 0.35, 0.14)
                             : "transparent"
                        Rectangle {
                            width: 3
                            height: parent.height
                            visible: lineSev.length > 0
                            color: lineSev === "high" ? ui.danger : ui.warn
                        }
                        Text {
                            id: codeLine
                            x: 6
                            width: parent.width - 6
                            text: modelData.length ? modelData : " "
                            color: overlay.lineColor(modelData)
                            font.family: ui.mono
                            font.pixelSize: 13
                            wrapMode: Text.WrapAnywhere
                            textFormat: Text.PlainText
                        }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: !!overlay.review.loading || (overlay.review.error || "").length > 0
                    width: parent.width - 48
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: (overlay.review.error || "").length ? ui.danger : ui.faint
                    font.pixelSize: 14
                    text: (overlay.review.error || "").length ? qsTr("Couldn't load the build files: %1").arg(overlay.review.error)
                                                             : qsTr("Fetching the build files from the AUR…")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    color: ui.faint
                    font.pixelSize: 12
                    text: qsTr("J/K or arrows to scroll, Tab for the next file")
                    elide: Text.ElideRight
                }
                HintButton {
                    visible: !overlay.review.loading && !(overlay.review.error || "").length && (backend.explainer.available || backend.explainer.busy)
                    text: backend.explainer.busy ? qsTr("Stop AI") : qsTr("Explain with AI")
                    onClicked: backend.explainer.busy ? backend.cancelExplanation() : backend.explainCurrentReview()
                }
                HintButton { text: qsTr("Close"); key: "Esc"; onClicked: backend.closeReview() }
                HintButton {
                    visible: overlay.review.context === "update"
                    text: qsTr("Skip for this update")
                    key: "S"
                    onClicked: backend.skipReview()
                }
                HintButton {
                    primary: true
                    enabled: !overlay.review.loading && !(overlay.review.error || "").length
                    text: overlay.review.flaggedMode && overlay.review.returnAction === "run-queue"
                          ? qsTr("Install anyway") : qsTr("Looks good")
                    key: "Enter"
                    onClicked: backend.approveReview()
                }
            }
        }
    }
}
