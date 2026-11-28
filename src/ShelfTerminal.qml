import QtQuick
import QMLTermWidget

// One step's terminal. Aisle's own binary runs the step's command in it (the
// step runner) and records how it ended; the scrollback stays in memory and
// is never written anywhere, so nothing typed here (passwords included) is
// kept.
QMLTermWidget {
    id: terminal
    property int stepIndex: -1
    property string program: ""
    property var arguments: []

    font.family: "monospace"
    font.pointSize: 10
    colorScheme: "WhiteOnBlack"
    focus: true

    session: QMLTermSession {
        id: termSession
        shellProgram: terminal.program
        shellProgramArgs: terminal.arguments
        onFinished: backend.runner.stepSessionFinished(terminal.stepIndex)
    }

    // Ctrl+C, as if typed: the terminal turns it into SIGINT for the command.
    function interrupt() { termSession.sendText("\u0003") }

    Component.onCompleted: {
        termSession.startShellProgram()
        backend.runner.stepStarted(stepIndex, termSession.getShellPID())
    }

    QMLTermScrollbar {
        terminal: terminal
        width: 6
        Rectangle { anchors.fill: parent; radius: 3; color: Qt.rgba(1, 1, 1, 0.3) }
    }
}
