import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1200
    height: 800
    minimumWidth: 760
    minimumHeight: 520
    visible: true
    title: "Aisle"
    color: ui.window

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    AisleColors { id: ui }

    property bool shelfOpen: false
    property bool menuOpen: false
    readonly property bool overlayOpen: help.open || plan.visible || review.open || viewer.open || quitSheet.visible || menuOpen
    // Single keys belong to whatever is being typed into: the search box, or
    // a password prompt in the shelf.
    readonly property bool typing: searchInput.activeFocus || inside(activeFocusItem, shelf)
    readonly property bool keysFree: !overlayOpen && !typing
    readonly property bool onUpdates: backend.tab === "updates"

    // Omarchy can change the theme while Aisle is in the background.
    onActiveChanged: if (active) theme.refresh()

    Component.onCompleted: {
        handOff(initialTab, initialSearch)
        focusSurface()
    }

    // Another `aisle open` (the launcher, the bar badge) asked for this window.
    function handOff(tab, search) {
        if (tab === "browse" || tab === "installed" || tab === "updates")
            backend.tab = tab
        if (search && search.length) {
            backend.tab = "browse"
            backend.query = search
        }
    }
    function focusSurface() { surface.forceActiveFocus() }
    function inside(item, ancestor) {
        for (let i = item; i; i = i.parent)
            if (i === ancestor) return true
        return false
    }
    function openPlan(kind) { plan.open(kind) }
    function requestQuit() {
        if (backend.runner.running || backend.queue.length) quitSheet.visible = true
        else Qt.quit()
    }
    function move(delta) {
        if (onUpdates) backend.updateRow = Math.max(0, backend.updateRow + delta)
        else if (backend.listings.count) backend.currentRow = Math.max(0, Math.min(backend.listings.count - 1, backend.currentRow + delta))
    }
    function pageSize() { return Math.max(1, Math.floor(list.height / 62) - 1) }
    function cycleTab(delta) {
        const tabs = ["browse", "installed", "updates"]
        backend.tab = tabs[(tabs.indexOf(backend.tab) + delta + tabs.length) % tabs.length]
    }
    function cycleCategory(delta) {
        const all = backend.categories
        backend.category = all[(all.indexOf(backend.category) + delta + all.length) % all.length]
    }
    function toggleShelf() {
        shelfOpen = !shelfOpen
        if (shelfOpen) Qt.callLater(shelf.focusTerminal)
        else focusSurface()
    }

    // Labels for the ids the backend hands over, in the user's language.
    function sourceLabel(source) {
        return source === "aur" ? qsTr("AUR") : source === "omarchy" ? qsTr("Omarchy") : qsTr("Arch")
    }
    function categoryLabel(id) {
        switch (id) {
        case "apps": return qsTr("Apps")
        case "omarchy": return qsTr("Omarchy")
        case "media": return qsTr("Audio & Video")
        case "development": return qsTr("Development")
        case "education": return qsTr("Education")
        case "games": return qsTr("Games")
        case "graphics": return qsTr("Graphics")
        case "internet": return qsTr("Internet")
        case "office": return qsTr("Office")
        case "science": return qsTr("Science")
        case "system": return qsTr("System")
        case "utilities": return qsTr("Utilities")
        case "all": return qsTr("All packages")
        }
        return id
    }
    function sourceFilterLabel(id) {
        return id === "" ? qsTr("All sources") : sourceLabel(id)
    }
    function stateFilterLabel(id) {
        switch (id) {
        case "installed": return qsTr("Installed")
        case "available": return qsTr("Not installed")
        case "updates": return qsTr("Has an update")
        case "queued": return qsTr("Marked")
        }
        return qsTr("Any status")
    }
    readonly property bool filtered: backend.sourceFilter.length > 0 || backend.stateFilter.length > 0 || backend.includePackages
    function channelLabel(channel) {
        switch (channel) {
        case "stable": return qsTr("Stable channel")
        case "rc": return qsTr("RC channel")
        case "edge": return qsTr("Edge channel")
        case "dev": return qsTr("Dev channel")
        }
        return channel.length ? qsTr("%1 channel").arg(channel) : ""
    }
    function formatSize(bytes) {
        translator.language // re-format on a language switch
        return Qt.locale().formattedDataSize(bytes, 1)
    }
    function formatDate(seconds) {
        translator.language
        return seconds > 0 ? new Date(seconds * 1000).toLocaleDateString(Qt.locale(), Locale.ShortFormat) : qsTr("unknown")
    }
    function signalText(s) {
        switch (s.kind) {
        case "out-of-date": return qsTr("Flagged out of date on %1").arg(formatDate(s.value))
        case "orphaned": return qsTr("Orphaned: nobody maintains it")
        case "stale": return qsTr("Unchanged since %1").arg(formatDate(s.value))
        case "low-votes": return qsTr("Only %n votes", "", s.value)
        }
        return s.kind
    }
    function signalShort(s) {
        switch (s.kind) {
        case "out-of-date": return qsTr("Out of date")
        case "orphaned": return qsTr("Orphaned")
        case "stale": return qsTr("Stale")
        case "low-votes": return qsTr("Few votes")
        }
        return s.kind
    }
    function problemText(p) {
        switch (p.kind) {
        case "expac-missing": return qsTr("Aisle needs expac to read your packages. Install it with: omarchy-pkg-add expac")
        case "helper-missing": return qsTr("These Omarchy commands are missing, so Aisle can't make changes: %1").arg(p.detail)
        case "appstream-missing": return qsTr("Descriptions and screenshots need Arch's app data (archlinux-appstream-data), which isn't installed. Apps show their package details only.")
        case "jxl-missing": return qsTr("App icons need JPEG XL support, which comes with kimageformats. Install it with: omarchy-pkg-add kimageformats")
        case "appstream-error": return qsTr("Couldn't read Arch's app data: %1").arg(p.detail)
        case "database-ahead": return qsTr("Your package lists are newer than your installed system (%n packages behind). Update everything before installing anything; installing now would be a partial upgrade.", "", p.detail)
        case "pacman-locked": return qsTr("pacman's database is locked. Another package operation may be running.")
        }
        return p.kind
    }
    function blockerText(b) {
        switch (b.kind) {
        case "empty": return qsTr("Nothing is marked yet. Press Space on an app.")
        case "running": return qsTr("Another change is still running in the shelf.")
        case "locked": return qsTr("pacman's database is locked. Another package operation may be running.")
        case "database-ahead": return qsTr("Your package lists are newer than your installed system. Update everything first; installing now would be a partial upgrade.")
        case "helper-missing": return qsTr("%1 isn't installed.").arg(b.detail)
        case "resolving": return qsTr("Still checking which AUR packages %1 needs…").arg(b.detail)
        case "review": return qsTr("Review the AUR build files first: %1").arg(b.detail)
        }
        return b.kind
    }
    function findingText(f) {
        switch (f.rule) {
        case "pipe-to-shell": return qsTr("Downloads and runs a script directly in a shell")
        case "reverse-shell": return qsTr("Opens a network shell or redirects commands over a socket")
        case "encoded-exec": return qsTr("Decodes obfuscated data and executes it")
        case "base64-decode": return qsTr("Decodes base64 or hex data during build")
        case "eval-obfuscation": return qsTr("Runs dynamically built code combined with network or encoded data")
        case "eval-dynamic": return qsTr("Uses eval to execute dynamically constructed shell commands")
        case "sensitive-path": return qsTr("References sensitive credentials, keys or browser data")
        case "sudo-in-pkgbuild": return qsTr("Invokes sudo/doas/pkexec inside a PKGBUILD")
        case "raw-ip-url": return qsTr("Downloads from a raw IP address instead of a domain")
        case "untrusted-host": return qsTr("Downloads from a pastebin or URL shortener")
        case "dangerous-rm": return qsTr("Deletes broad system or home directories")
        case "chmod-suid": return qsTr("Sets SUID/SGID, world-writable permissions or Linux capabilities")
        case "persistence": return qsTr("Modifies startup files, cron or system services outside the package")
        case "install-script": return qsTr("Includes an install hook that runs as root on install or upgrade")
        case "install-script-command": return qsTr("Install hook runs network, account or service commands as root")
        case "network-in-build": return qsTr("Makes network requests inside build functions instead of source=")
        case "skip-checksum": return qsTr("Skips checksum verification for a source entry")
        case "missing-checksum": return qsTr("Remote sources without any checksum array")
        case "insecure-http": return qsTr("Uses unencrypted HTTP for a source URL")
        case "binary-in-repo": return qsTr("Contains a binary file directly in the AUR repo (%1 bytes)").arg(f.detail)
        case "srcinfo-mismatch": return qsTr("PKGBUILD and .SRCINFO disagree (%1)").arg(f.detail)
        case "fetch-incomplete": return qsTr("Couldn't fetch all build files to scan")
        }
        return f.rule
    }
    function noteText(n) {
        switch (n.kind) {
        case "no-snapshot": return qsTr("Installs and removals aren't snapshotted. To undo an install, remove the app.")
        case "snapshot": return qsTr("Omarchy takes a snapshot before it updates anything. You can boot into it from the Limine menu.")
        case "aur-rebuild": return qsTr("%n AUR packages will be rebuilt from their reviewed build files.", "", n.detail)
        case "skipped": return qsTr("You skipped the review for: %1").arg(n.detail)
        case "dependency-missing": return qsTr("%1 needs %2, which Aisle couldn't find in the repos or the AUR. The build may fail.").arg(n.detail).arg(n.names)
        }
        return n.kind
    }

    Connections {
        target: backend
        function onReopenPlan(kind) { win.openPlan(kind) }
        function onNotify(kind, message) {
            let text = message
            if (message === "queue")
                text = kind === "done" ? qsTr("Done. Your changes are in.")
                     : kind === "cancelled" ? qsTr("Cancelled. Anything that finished before stays done.")
                     : kind === "unexpected" ? qsTr("A step ended unexpectedly. Its output is in the shelf.")
                     : qsTr("A step failed. Its output is in the shelf.")
            else if (message === "update")
                text = kind === "done" ? qsTr("Update finished.")
                     : kind === "cancelled" ? qsTr("Update cancelled.")
                     : kind === "unexpected" ? qsTr("The update ended unexpectedly. Its output is in the shelf.")
                     : qsTr("The update failed. Its output is in the shelf.")
            else if (message === "nothing-to-review")
                text = qsTr("Nothing is waiting for review.")
            else if (message === "nothing-to-review-update")
                text = qsTr("No AUR update is waiting for review.")
            toast.show(text, kind === "done" ? ui.ok : kind === "info" ? ui.dim : ui.danger)
        }
    }
    Connections {
        target: backend.runner
        function onStepLaunch() { win.shelfOpen = true }
        function onRunningChanged() { if (!backend.runner.running) Qt.callLater(win.focusSurface) }
    }

    // Always available, even from the shelf's terminal.
    Shortcut { sequences: ["Ctrl+`"]; context: Qt.ApplicationShortcut; onActivated: win.toggleShelf() }

    // The main surface's keys.
    Shortcut { sequence: "/"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: { backend.tab = backend.tab === "updates" ? "browse" : backend.tab; searchInput.forceActiveFocus() } }
    Shortcut { sequence: "?"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: help.open = true }
    Shortcut { sequence: "Q"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; enabled: win.keysFree && !win.onUpdates; context: Qt.ApplicationShortcut; onActivated: backend.toggleSelected() }
    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: win.keysFree
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.onUpdates) win.openPlan("update")
            else if (backend.queue.length) win.openPlan("queue")
            else toast.show(qsTr("Nothing is marked yet. Press Space on an app."), ui.dim)
        }
    }
    Shortcut { sequences: ["Down", "J"]; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.move(1) }
    Shortcut { sequences: ["Up", "K"]; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.move(-1) }
    Shortcut { sequence: "PgDown"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.move(win.pageSize()) }
    Shortcut { sequence: "PgUp"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.move(-win.pageSize()) }
    Shortcut { sequence: "Home"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.move(-1000000) }
    Shortcut { sequence: "End"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.move(1000000) }
    Shortcut { sequence: "Ctrl+Down"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: detail.scroll(160) }
    Shortcut { sequence: "Ctrl+Up"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: detail.scroll(-160) }
    Shortcut { sequence: "1"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.tab = "browse" }
    Shortcut { sequence: "2"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.tab = "installed" }
    Shortcut { sequence: "3"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.tab = "updates" }
    Shortcut { sequence: "Ctrl+Tab"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.cycleTab(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.cycleTab(-1) }
    Shortcut { sequence: "["; enabled: win.keysFree && backend.tab === "browse"; context: Qt.ApplicationShortcut; onActivated: win.cycleCategory(-1) }
    Shortcut { sequence: "]"; enabled: win.keysFree && backend.tab === "browse"; context: Qt.ApplicationShortcut; onActivated: win.cycleCategory(1) }
    Shortcut { sequence: "A"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.aurEnabled = !backend.aurEnabled }
    Shortcut { sequence: "S"; enabled: win.keysFree && !win.onUpdates; context: Qt.ApplicationShortcut; onActivated: backend.cycleSource(1) }
    Shortcut { sequence: "R"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.openReview(win.onUpdates ? "update" : "selected") }
    Shortcut { sequence: "Shift+R"; enabled: win.keysFree && win.onUpdates; context: Qt.ApplicationShortcut; onActivated: backend.openReview("update-one") }
    Shortcut { sequence: "P"; enabled: win.keysFree && !win.onUpdates; context: Qt.ApplicationShortcut; onActivated: viewer.show(backend.selected.screenshots, 0) }
    Shortcut {
        sequence: "O"
        enabled: win.keysFree && !win.onUpdates
        context: Qt.ApplicationShortcut
        onActivated: if (backend.selected.homepage && backend.selected.homepage.length) Qt.openUrlExternally(backend.selected.homepage)
    }
    Shortcut { sequence: "T"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: win.toggleShelf() }
    Shortcut { sequence: "X"; enabled: win.keysFree && backend.runner.running; context: Qt.ApplicationShortcut; onActivated: shelf.interrupt() }
    Shortcut { sequence: "U"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: { backend.tab = "updates"; backend.checkUpdates() } }
    Shortcut { sequences: [StandardKey.Undo]; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.undo() }
    Shortcut { sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.redo() }
    Shortcut { sequence: "Ctrl+Backspace"; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.clearQueue() }
    Shortcut { sequences: ["Ctrl+R", "F5"]; enabled: win.keysFree; context: Qt.ApplicationShortcut; onActivated: backend.reload() }
    Shortcut { sequence: "F"; enabled: win.keysFree && !win.onUpdates; context: Qt.ApplicationShortcut; onActivated: backend.cycleSourceFilter(1) }
    Shortcut { sequence: "Shift+F"; enabled: win.keysFree && !win.onUpdates; context: Qt.ApplicationShortcut; onActivated: backend.cycleStateFilter(1) }
    // Esc unwinds: the search first, then the filters.
    Shortcut {
        sequence: "Esc"
        enabled: win.keysFree && !win.onUpdates && (backend.query.length > 0 || win.filtered)
        context: Qt.ApplicationShortcut
        onActivated: if (backend.query.length) backend.query = ""; else backend.clearFilters()
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Holds focus when nothing is being typed, so Shortcuts are live.
        Item { id: surface; focus: true }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Header: name, tabs, search, AUR
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 64

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 18

                    Row {
                        spacing: 10
                        AisleMark { anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: "Aisle"
                            color: ui.text
                            font.pixelSize: 18
                            font.bold: true
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    Row {
                        spacing: 4
                        Repeater {
                            model: [
                                { id: "browse", label: qsTr("Browse"), key: "1" },
                                { id: "installed", label: qsTr("Installed"), key: "2" },
                                { id: "updates", label: qsTr("Updates"), key: "3" }
                            ]
                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool active: backend.tab === modelData.id
                                height: 34
                                width: tabRow.implicitWidth + 22
                                radius: Math.min(8, theme.radius)
                                color: active ? Qt.rgba(1, 1, 1, 0.08) : tabHover.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent"
                                HoverHandler { id: tabHover }
                                TapHandler { onTapped: { backend.tab = modelData.id; win.focusSurface() } }
                                Row {
                                    id: tabRow
                                    anchors.centerIn: parent
                                    spacing: 8
                                    Text {
                                        text: modelData.label
                                        color: active ? ui.text : ui.dim
                                        font.pixelSize: 14
                                        font.bold: active
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Rectangle {
                                        visible: modelData.id === "updates" && backend.updateCount > 0
                                        anchors.verticalCenter: parent.verticalCenter
                                        height: 18
                                        width: Math.max(18, countLabel.implicitWidth + 10)
                                        radius: 9
                                        color: theme.accent
                                        Text {
                                            id: countLabel
                                            anchors.centerIn: parent
                                            text: backend.updateCount.toLocaleString(Qt.locale(), 'f', 0)
                                            color: theme.accentForeground
                                            font.pixelSize: 11
                                            font.bold: true
                                        }
                                    }
                                    Text {
                                        visible: modelData.id === "installed" && (backend.counts["@installed"] || 0) > 0
                                        text: (backend.counts["@installed"] || 0).toLocaleString(Qt.locale(), 'f', 0)
                                        color: ui.faint
                                        font.pixelSize: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    KeyCap { key: modelData.key; anchors.verticalCenter: parent.verticalCenter }
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        Layout.preferredWidth: Math.min(380, win.width * 0.3)
                        Layout.preferredHeight: 36
                        radius: Math.min(8, theme.radius)
                        color: ui.panel
                        border.color: searchInput.activeFocus ? theme.accent : ui.line

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 8
                            spacing: 8
                            Text { text: "⌕"; color: ui.faint; font.pixelSize: 16 }
                            TextInput {
                                id: searchInput
                                Layout.fillWidth: true
                                clip: true
                                color: ui.text
                                selectionColor: Qt.alpha(theme.accent, 0.4)
                                font.pixelSize: 14
                                text: backend.query
                                onTextEdited: backend.query = text
                                Keys.onPressed: (event) => {
                                    if (event.key === Qt.Key_Down) win.move(1)
                                    else if (event.key === Qt.Key_Up) win.move(-1)
                                    else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Tab) win.focusSurface()
                                    else if (event.key === Qt.Key_Escape) {
                                        if (text.length) backend.query = ""
                                        else win.focusSurface()
                                    } else return
                                    event.accepted = true
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: !parent.text.length
                                    text: backend.aurEnabled ? qsTr("Search apps and the AUR") : qsTr("Search apps")
                                    color: ui.faint
                                    font.pixelSize: 14
                                }
                            }
                            BusyIndicator {
                                visible: backend.aurBusy
                                running: visible
                                Layout.preferredWidth: 20
                                Layout.preferredHeight: 20
                            }
                            KeyCap { key: "/"; visible: !searchInput.activeFocus }
                        }
                        TapHandler { onTapped: searchInput.forceActiveFocus() }
                    }

                    Row {
                        spacing: 6
                        Switch {
                            id: aurSwitch
                            checked: backend.aurEnabled
                            focusPolicy: Qt.NoFocus
                            onToggled: backend.aurEnabled = checked
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: qsTr("AUR")
                            color: backend.aurEnabled ? ui.warn : ui.dim
                            font.pixelSize: 13
                            font.bold: true
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        KeyCap { key: "A"; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: ui.line }
            }

            // Categories
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 48 : 0
                visible: backend.tab === "browse" && backend.query.length === 0
                ListView {
                    id: categoryStrip
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    orientation: ListView.Horizontal
                    spacing: 6
                    clip: true
                    model: backend.categories
                    currentIndex: backend.categories.indexOf(backend.category)
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                    header: Item {
                        width: 30
                        height: categoryStrip.height
                        KeyCap { key: "["; anchors.verticalCenter: parent.verticalCenter }
                    }
                    footer: Item {
                        width: 30
                        height: categoryStrip.height
                        KeyCap { key: "]"; anchors.verticalCenter: parent.verticalCenter; x: 6 }
                    }
                    delegate: Item {
                        required property string modelData
                        height: categoryStrip.height
                        width: chip.width
                        Rectangle {
                            id: chip
                            readonly property bool active: backend.category === modelData
                            anchors.verticalCenter: parent.verticalCenter
                            height: 30
                            width: chipRow.implicitWidth + 24
                            radius: Math.min(15, Math.max(Math.min(4, theme.radius), theme.radius))
                            color: active ? Qt.alpha(theme.accent, 0.18) : Qt.rgba(1, 1, 1, 0.04)
                            border.color: active ? theme.accent : ui.line
                            Row {
                                id: chipRow
                                anchors.centerIn: parent
                                spacing: 6
                                Text {
                                    text: win.categoryLabel(modelData)
                                    color: chip.active ? ui.text : ui.dim
                                    font.pixelSize: 13
                                }
                                Text {
                                    readonly property int count: backend.counts[modelData] || 0
                                    visible: !backend.loading || count > 0
                                    text: count.toLocaleString(Qt.locale(), 'f', 0)
                                    color: count === 0 ? Qt.darker(ui.faint, 1.3) : ui.faint
                                    font.pixelSize: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                            TapHandler { onTapped: { backend.category = modelData; win.focusSurface() } }
                        }
                    }
                }
            }

            // Problems, said plainly.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.topMargin: backend.problems.length ? 8 : 0
                spacing: 6
                visible: backend.problems.length > 0
                Repeater {
                    model: backend.problems
                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: problemText.implicitHeight + 16
                        radius: Math.min(6, theme.radius)
                        readonly property bool severe: modelData.kind !== "appstream-missing" && modelData.kind !== "jxl-missing"
                        color: severe ? Qt.rgba(0.94, 0.44, 0.42, 0.1) : Qt.rgba(1, 1, 1, 0.04)
                        border.color: severe ? Qt.rgba(0.94, 0.44, 0.42, 0.35) : ui.line
                        Text {
                            id: problemText
                            x: 12
                            y: 8
                            width: parent.width - 24
                            text: win.problemText(modelData)
                            color: parent.severe ? ui.danger : ui.dim
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }

            // Browse and Installed: the list and the details.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 12
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 12
                visible: !win.onUpdates

                Rectangle {
                    Layout.fillHeight: true
                    Layout.preferredWidth: Math.max(340, win.width * 0.38)
                    color: ui.panel
                    radius: theme.radius
                    border.color: ui.line

                    id: listPanel
                    readonly property bool packagesContext: backend.query.length > 0 || backend.tab === "installed" || backend.category === "omarchy"
                    readonly property bool showPackagesFooter: backend.listings.count > 0 && packagesContext &&
                        ((!backend.includePackages && backend.listings.hiddenPackageCount > 0) || backend.includePackages)
                    function showPackagesLabel() {
                        translator.language
                        const hidden = backend.listings.hiddenPackageCount
                        if (backend.query.length)
                            return qsTr("Show %Ln matching packages", "", hidden)
                        if (backend.tab === "installed")
                            return qsTr("Show %Ln CLI & system packages", "", hidden)
                        return qsTr("Show %Ln non-GUI packages", "", hidden)
                    }

                    ListHeader {
                        id: listHeader
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                    }

                    ListView {
                        id: list
                        anchors.fill: parent
                        anchors.topMargin: listHeader.height + 4
                        anchors.bottomMargin: (listPanel.showPackagesFooter ? packagesFooter.height : 0) + 4
                        clip: true
                        model: backend.listings
                        currentIndex: backend.currentRow
                        reuseItems: true
                        cacheBuffer: 600
                        boundsBehavior: Flickable.StopAtBounds
                        highlightMoveDuration: 0
                        onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                        ScrollBar.vertical: ScrollBar {}
                        delegate: ListingRow {
                            width: list.width
                            current: index === backend.currentRow
                            onClicked: { backend.currentRow = index; win.focusSurface() }
                        }
                    }

                    Rectangle {
                        id: packagesFooter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 44
                        visible: listPanel.showPackagesFooter
                        color: ui.panel
                        Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: ui.line }
                        HintButton {
                            anchors.centerIn: parent
                            height: 30
                            text: backend.includePackages ? qsTr("Show GUI apps only") : listPanel.showPackagesLabel()
                            onClicked: { backend.includePackages = !backend.includePackages; win.focusSurface() }
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 48
                        spacing: 10
                        visible: backend.listings.count === 0
                        BusyIndicator {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: backend.loading
                            running: visible
                        }
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            color: ui.faint
                            font.pixelSize: 14
                            text: {
                                translator.language
                                if (backend.loading) return qsTr("Reading your packages…")
                                if (!backend.includePackages && backend.listings.hiddenPackageCount > 0)
                                    return backend.query.length ? qsTr("No GUI apps match “%1”.").arg(backend.query)
                                                                : qsTr("No GUI apps here.")
                                if (backend.query.length && win.filtered) return qsTr("Nothing matches “%1” with these filters. Press Esc twice to clear the search and the filters.").arg(backend.query)
                                if (backend.query.length) return backend.aurEnabled ? qsTr("Nothing matches “%1”.").arg(backend.query)
                                                                                    : qsTr("Nothing matches “%1”. Press A to search the AUR too.").arg(backend.query)
                                if (win.filtered) return qsTr("Nothing here matches your filters. Press Esc to clear them.")
                                if (backend.tab === "installed") return qsTr("Nothing installed here yet.")
                                return qsTr("Nothing in this category.")
                            }
                        }
                        HintButton {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: !backend.loading && !backend.includePackages && backend.listings.hiddenPackageCount > 0
                            text: listPanel.showPackagesLabel()
                            onClicked: { backend.includePackages = true; win.focusSurface() }
                        }
                    }
                }

                DetailPane {
                    id: detail
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    onOpenScreenshot: (index) => viewer.show(backend.selected.screenshots, index)
                }
            }

            UpdatesPane {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 12
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                visible: win.onUpdates
            }

            QueueBar {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.bottomMargin: 12
                visible: backend.queue.length > 0
            }

            ShelfPanel {
                id: shelf
                Layout.fillWidth: true
                Layout.preferredHeight: win.shelfOpen ? Math.max(220, win.height * 0.38) : 0
                visible: Layout.preferredHeight > 0
                Behavior on Layout.preferredHeight { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            }

            // Status line
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                color: ui.panel
                Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: ui.line }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 16
                    spacing: 14
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        color: ui.faint
                        font.pixelSize: 12
                        text: {
                            translator.language
                            const parts = []
                            if (backend.channel.length) parts.push(win.channelLabel(backend.channel))
                            if (backend.mirror.length) parts.push(backend.mirror)
                            if (backend.databaseTime && !isNaN(backend.databaseTime.getTime()))
                                parts.push(qsTr("Package lists from %1").arg(backend.databaseTime.toLocaleDateString(Qt.locale(), Locale.ShortFormat)))
                            if (backend.richLoading) parts.push(qsTr("Loading app details…"))
                            if (backend.aurListLoading) parts.push(qsTr("Loading the AUR's package list…"))
                            else if (backend.aurEnabled && backend.aurListSize > 0)
                                parts.push(qsTr("AUR list: %Ln packages", "", backend.aurListSize))
                            if (backend.verifying) parts.push(qsTr("Checking the AUR for changes since your review…"))
                            if (backend.aurError.length) parts.push(qsTr("AUR: %1").arg(backend.aurError))
                            return parts.join("   ·   ")
                        }
                    }
                    Text {
                        visible: backend.runner.running && !win.shelfOpen
                        text: qsTr("Running in the shelf")
                        color: theme.accent
                        font.pixelSize: 12
                    }
                    Row {
                        spacing: 6
                        KeyCap { key: "Ctrl+`" }
                        Text { text: qsTr("Shelf"); color: ui.faint; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                    Row {
                        spacing: 6
                        KeyCap { key: "?" }
                        Text { text: qsTr("Shortcuts"); color: ui.faint; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
            }
        }

        PlanSheet { id: plan; anchors.fill: parent }
        ReviewOverlay { id: review; anchors.fill: parent }
        HelpOverlay { id: help; anchors.fill: parent }
        ScreenshotViewer { id: viewer; anchors.fill: parent }

        // Quitting with work in flight asks first.
        Rectangle {
            id: quitSheet
            anchors.fill: parent
            visible: false
            color: Qt.rgba(0, 0, 0, 0.6)
            onVisibleChanged: if (visible) quitKeys.forceActiveFocus(); else win.focusSurface()
            MouseArea { anchors.fill: parent; onClicked: quitSheet.visible = false }
            Item {
                id: quitKeys
                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Escape) quitSheet.visible = false
                    else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Q) Qt.quit()
                    else return
                    event.accepted = true
                }
            }
            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 480)
                height: quitColumn.implicitHeight + 48
                color: ui.raised
                radius: theme.radius
                border.color: ui.line
                MouseArea { anchors.fill: parent }
                ColumnLayout {
                    id: quitColumn
                    x: 24
                    y: 24
                    width: parent.width - 48
                    spacing: 14
                    Text {
                        text: qsTr("Quit Aisle?")
                        color: ui.text
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: ui.dim
                        font.pixelSize: 14
                        text: backend.runner.running
                              ? qsTr("A change is still running in the shelf. Quitting stops it partway, which can leave packages half-installed.")
                              : qsTr("Your queue has %n changes that haven't run. They'll be forgotten.", "", backend.queue.length)
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignRight
                        spacing: 10
                        HintButton { text: qsTr("Stay"); key: "Esc"; onClicked: quitSheet.visible = false }
                        HintButton { primary: true; text: qsTr("Quit"); key: "Enter"; onClicked: Qt.quit() }
                    }
                }
            }
        }

        // Short messages: a transaction finished, nothing to review.
        Rectangle {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 48
            width: Math.min(parent.width - 48, toastText.implicitWidth + 32)
            height: toastText.implicitHeight + 20
            radius: theme.radius
            color: ui.raised
            border.color: toastColor
            opacity: 0
            visible: opacity > 0
            property color toastColor: ui.line
            function show(text, color) {
                toastText.text = text
                toastColor = color
                opacity = 1
                toastTimer.restart()
            }
            Behavior on opacity { NumberAnimation { duration: 160 } }
            Timer { id: toastTimer; interval: 4500; onTriggered: toast.opacity = 0 }
            Text {
                id: toastText
                anchors.centerIn: parent
                width: Math.min(implicitWidth, toast.width - 32)
                wrapMode: Text.WordWrap
                color: ui.text
                font.pixelSize: 14
            }
        }
    }
}
