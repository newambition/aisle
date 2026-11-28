import QtQuick
import QtQuick.Layouts

// One app in the list: icon, name, summary, where it comes from, and
// whether it's installed, queued or has an update.
Item {
    id: row
    required property int index
    required property string name
    required property string summary
    required property string iconSource
    required property bool installed
    required property var sources
    required property string queued
    required property bool hasUpdate
    property bool current: false
    signal clicked()

    height: 62

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 6
        anchors.rightMargin: 6
        anchors.topMargin: 2
        anchors.bottomMargin: 2
        radius: Math.min(6, theme.radius)
        color: row.current ? Qt.rgba(1, 1, 1, 0.075) : hover.hovered ? Qt.rgba(1, 1, 1, 0.035) : "transparent"
        border.color: row.current ? Qt.alpha(theme.accent, 0.55) : "transparent"

        HoverHandler { id: hover }
        TapHandler { onTapped: row.clicked() }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 12

            AppIcon {
                size: 36
                source: row.iconSource
                name: row.name
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    text: row.name
                    color: ui.text
                    font.pixelSize: 14
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: row.summary
                    color: ui.dim
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                visible: row.queued.length > 0
                implicitWidth: queuedLabel.implicitWidth + 12
                implicitHeight: 20
                radius: Math.min(4, theme.radius)
                color: row.queued === "remove" ? Qt.rgba(0.94, 0.44, 0.42, 0.2) : theme.accent
                Text {
                    id: queuedLabel
                    anchors.centerIn: parent
                    text: row.queued === "remove" ? qsTr("Remove") : qsTr("Install")
                    color: row.queued === "remove" ? ui.danger : theme.accentForeground
                    font.pixelSize: 11
                    font.bold: true
                }
            }
            Rectangle {
                visible: row.hasUpdate
                width: 8
                height: 8
                radius: 4
                color: theme.accent
            }
            Text {
                visible: row.installed && row.queued.length === 0
                text: qsTr("Installed")
                color: ui.ok
                font.pixelSize: 11
            }
            Row {
                spacing: 4
                Repeater {
                    model: row.sources
                    SourceBadge { required property string modelData; source: modelData }
                }
            }
        }
    }
}
