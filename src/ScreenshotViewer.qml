import QtQuick
import QtQuick.Controls

// The selected app's screenshots, large.
Rectangle {
    id: viewer
    color: Qt.rgba(0, 0, 0, 0.88)
    property var images: []
    property int index: 0
    property bool open: false
    visible: open
    onOpenChanged: if (open) keys.forceActiveFocus(); else win.focusSurface()

    function show(list, at) {
        if (!list || !list.length) return
        images = list
        index = Math.max(0, Math.min(at, list.length - 1))
        open = true
    }
    function step(delta) { index = (index + delta + images.length) % images.length }

    MouseArea { anchors.fill: parent; onClicked: viewer.open = false }
    Item {
        id: keys
        focus: viewer.open
        Keys.onPressed: (event) => {
            const k = event.key
            const mirrored = Qt.application.layoutDirection === Qt.RightToLeft
            if (k === Qt.Key_Escape || k === Qt.Key_P) viewer.open = false
            else if (k === Qt.Key_Right || k === Qt.Key_L) viewer.step(mirrored ? -1 : 1)
            else if (k === Qt.Key_Left || k === Qt.Key_H) viewer.step(mirrored ? 1 : -1)
            else return
            event.accepted = true
        }
    }

    Image {
        id: image
        anchors.fill: parent
        anchors.margins: 48
        source: viewer.open ? viewer.images[viewer.index] : ""
        fillMode: Image.PreserveAspectFit
        asynchronous: true
    }
    BusyIndicator { anchors.centerIn: parent; running: image.status === Image.Loading }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        text: image.status === Image.Error ? qsTr("This screenshot couldn't be loaded.")
              : qsTr("%1 of %2").arg(viewer.index + 1).arg(viewer.images.length) + "    ←  →    Esc"
        color: ui.dim
        font.pixelSize: 13
    }
}
