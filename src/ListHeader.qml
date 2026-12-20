import QtQuick
import QtQuick.Layouts

// Above the list: how many listings it shows, and the source and status
// filters.
Item {
    id: header
    implicitHeight: 44

    readonly property var model: backend.listings
    readonly property bool appCategory: backend.category !== "all" && (backend.category !== "omarchy" || !backend.includePackages)

    function countText() {
        translator.language // re-format on a language switch
        if (backend.loading && model.count === 0) return ""
        const total = model.total
        let text
        if (backend.query.length && total > model.count)
            text = qsTr("Best %1 of %Ln results", "", total).arg(model.count.toLocaleString(Qt.locale(), 'f', 0))
        else if (backend.query.length)
            text = qsTr("%Ln results", "", total)
        else if (backend.tab === "installed")
            text = qsTr("%Ln installed", "", total)
        else if (appCategory)
            text = qsTr("%Ln apps", "", total)
        else
            text = qsTr("%Ln packages", "", total)
        if (backend.tab === "browse" && model.installedCount > 0 && backend.stateFilter !== "installed")
            text += "  ·  " + qsTr("%Ln installed", "", model.installedCount)
        return text
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 10
        spacing: 6

        Text {
            Layout.fillWidth: true
            text: header.countText()
            color: ui.dim
            font.pixelSize: 12
            elide: Text.ElideRight
        }
        FilterButton {
            options: backend.sourceFilters
            current: backend.sourceFilter
            labelFor: (id) => win.sourceFilterLabel(id)
            key: "F"
            onChosen: (id) => backend.sourceFilter = id
        }
        FilterButton {
            options: backend.stateFilters
            current: backend.stateFilter
            labelFor: (id) => win.stateFilterLabel(id)
            key: "⇧F"
            onChosen: (id) => backend.stateFilter = id
        }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: ui.line }
}
