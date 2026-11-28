import QtQuick

// An app's icon, or a tile with its initial when it has none.
Item {
    id: root
    property string source: ""
    property string name: ""
    property int size: 40
    width: size
    height: size

    Image {
        id: image
        anchors.fill: parent
        source: root.source
        sourceSize: Qt.size(root.size * 2, root.size * 2)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        smooth: true
        visible: status === Image.Ready
    }

    Rectangle {
        anchors.fill: parent
        visible: image.status !== Image.Ready
        radius: Math.min(root.size / 4, Math.max(2, theme.radius))
        color: Qt.rgba(1, 1, 1, 0.06)
        border.color: Qt.rgba(1, 1, 1, 0.08)
        Text {
            anchors.centerIn: parent
            text: root.name.length ? root.name.charAt(0).toUpperCase() : "?"
            color: ui.dim
            font.pixelSize: Math.round(root.size * 0.45)
            font.bold: true
        }
    }
}
