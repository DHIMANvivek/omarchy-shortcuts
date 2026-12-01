pragma Singleton
import QtQuick

// The window's colors, in the spirit of macOS System Settings in dark mode.
// The accent follows the Omarchy theme; corners follow Hyprland's rounding.
QtObject {
    readonly property color bg: "#1c1c1e"
    readonly property color sidebar: "#161618"
    readonly property color card: "#262629"
    readonly property color cardHover: "#2f2f33"
    readonly property color line: "#38383c"
    readonly property color field: "#1f1f22"
    readonly property color text: "#f2f2f7"
    readonly property color dim: "#a1a1a8"
    readonly property color faint: "#6e6e75"
    readonly property color danger: "#ff453a"
    readonly property color warn: "#ff9f0a"
    readonly property color ok: "#30d158"
    readonly property string icons: "JetBrainsMono Nerd Font"
}
