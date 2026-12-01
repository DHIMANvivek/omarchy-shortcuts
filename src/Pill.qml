import QtQuick
import QtQuick.Controls
import "."

// A button that draws its own state: filled with the accent when it's the
// main action or the selected choice, so "which one is on" is never in doubt.
Button {
    id: pill
    property bool selected: false
    property bool primary: false
    property bool outlined: false
    readonly property bool filled: primary || selected

    flat: true
    implicitHeight: 36
    leftPadding: 14
    rightPadding: 14
    topInset: 0
    bottomInset: 0

    background: Rectangle {
        radius: Math.min(8, theme.radius)
        color: pill.filled ? (pill.hovered ? Qt.lighter(theme.accent, 1.12) : theme.accent)
                           : (pill.hovered ? "#3a3a3f" : "transparent")
        border.color: pill.filled ? theme.accent : (pill.outlined ? Style.line : "transparent")
        opacity: pill.enabled ? 1 : 0.4
    }
    contentItem: Text {
        text: pill.text
        color: pill.filled ? theme.accentForeground : Style.text
        font.pixelSize: pill.font.pixelSize > 0 ? pill.font.pixelSize : 13
        font.weight: pill.primary ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        opacity: pill.enabled ? 1 : 0.5
    }
}
