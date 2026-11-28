import QtQuick

// Aisle's mark: two shelves with an aisle between them, in the accent.
Rectangle {
    id: mark
    property int size: 26
    width: size
    height: size
    radius: Math.min(size * 0.27, theme.radius)
    color: theme.accent
    Repeater {
        model: 2
        delegate: Item {
            required property int index
            x: index === 0 ? mark.size * 0.2 : mark.size * 0.58
            y: mark.size * 0.2
            width: mark.size * 0.22
            height: mark.size * 0.6
            Repeater {
                model: 3
                delegate: Rectangle {
                    required property int index
                    y: index * mark.size * 0.21
                    width: parent.width
                    height: Math.max(2, mark.size * 0.13)
                    radius: 1
                    color: theme.accentForeground
                    opacity: 0.88
                }
            }
        }
    }
}
