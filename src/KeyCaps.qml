import QtQuick
import "."

// A shortcut drawn as keys: SUPER + SHIFT + S becomes [Super] [Shift] [S].
Row {
    id: caps
    property string keys
    property bool large: false
    spacing: large ? 8 : 4

    function label(part) {
        const names = {
            "SUPER": "Super", "CTRL": "Ctrl", "ALT": "Alt", "SHIFT": "Shift",
            "RETURN": "Enter", "SPACE": "Space", "TAB": "Tab", "ESCAPE": "Esc", "BACKSPACE": "⌫",
            "DELETE": "Del", "LEFT": "←", "RIGHT": "→", "UP": "↑", "DOWN": "↓", "PRINT": "PrtSc",
            "COMMA": ",", "PERIOD": ".", "SLASH": "/", "BACKSLASH": "\\", "MINUS": "-", "EQUAL": "=",
            "GRAVE": "`", "SEMICOLON": ";", "APOSTROPHE": "'", "BRACKETLEFT": "[", "BRACKETRIGHT": "]",
            "HOME": "Home", "END": "End", "PRIOR": "PgUp", "NEXT": "PgDn", "PAGE_UP": "PgUp", "PAGE_DOWN": "PgDn",
            "CODE:20": "-", "CODE:21": "=", "CODE:34": "[", "CODE:35": "]", "CODE:201": "Copilot"
        }
        const upper = part.toUpperCase()
        if (names[upper] !== undefined)
            return names[upper]
        if (upper.startsWith("XF86"))
            return part.substring(4).replace(/([a-z])([A-Z])/g, "$1 $2")
        if (upper.startsWith("CODE:"))
            return qsTr("Key %1").arg(part.substring(5))
        return part
    }

    Repeater {
        model: caps.keys.length ? caps.keys.split(" + ") : []
        delegate: Rectangle {
            required property string modelData
            width: Math.max(cap.implicitWidth + (caps.large ? 24 : 12), caps.large ? 44 : 22)
            height: caps.large ? 44 : 22
            radius: Math.min(caps.large ? 8 : 4, theme.radius)
            color: "#3a3a3f"
            border.color: "#4a4a50"
            border.width: 1
            Rectangle {
                // The key's lower lip, so it reads as something to press.
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 2
                radius: parent.radius
                color: "#2a2a2e"
            }
            Text {
                id: cap
                anchors.centerIn: parent
                text: caps.label(modelData)
                color: Style.text
                font.pixelSize: caps.large ? 17 : 12
                font.weight: Font.Medium
            }
        }
    }
}
