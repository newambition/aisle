import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// Aisle in the bar. It does no package work itself: it opens Aisle, shows
// the number of pending updates Aisle reports, and when Aisle isn't
// installed, offers to install it through Omarchy's own app installer.
BarWidget {
  id: root
  moduleName: "tomgreen.aisle"

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  property bool checked: false
  property bool installed: false
  property int updates: 0

  function refresh() {
    if (!probe.running) probe.running = true
  }

  function open() {
    if (!root.installed) {
      // Omarchy's installer for named apps, in its floating terminal.
      Quickshell.execDetached(["omarchy-install-app", "Aisle", "aisle"])
      recheck.restart()
      return
    }
    const command = ["aisle", "open", "--from-plugin"]
    if (root.updates > 0) command.push("--tab", "updates")
    Quickshell.execDetached(command)
  }

  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  // Aisle calls `omarchy-shell tomgreen.aisle refresh` after it installs,
  // removes or updates anything, so the badge never lags behind.
  ShellIpc {
    target: "tomgreen.aisle"
    function refresh(): void { root.broadcast("refresh") }
    function open(): void { root.open() }
  }

  Process {
    id: probe
    command: ["sh", "-c", "command -v aisle >/dev/null"]
    onExited: function(code) {
      root.installed = code === 0
      root.checked = true
      if (root.installed && !counter.running) counter.running = true
      if (!root.installed) root.updates = 0
    }
  }

  Process {
    id: counter
    command: ["aisle", "updates", "--json"]
    stdout: StdioCollector {
      waitForEnd: true
      onStreamFinished: {
        try {
          const result = JSON.parse(text)
          root.updates = Number(result.count) || 0
        } catch (e) {
          root.updates = 0
        }
      }
    }
  }

  // Checking for updates fetches package lists, so not too often.
  Timer {
    interval: 7200000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: root.refresh()
  }

  // After offering the install, look again until Aisle shows up.
  Timer {
    id: recheck
    interval: 15000
    repeat: true
    property int tries: 0
    onTriggered: {
      root.refresh()
      if (root.installed || ++tries > 40) { stop(); tries = 0 }
    }
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: ""
    labelText: root.updates > 0 ? String(root.updates) : ""
    useActiveColor: false
    tooltipText: !root.checked ? strings.t("name")
      : !root.installed ? strings.t("install")
      : root.updates > 0 ? strings.t("updates").replace("{count}", root.updates)
      : strings.t("open")
    onPressed: function(b) {
      if (b === Qt.RightButton) root.refresh()
      else root.open()
    }
  }
}
