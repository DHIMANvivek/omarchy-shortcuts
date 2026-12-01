import QtQuick
import "."

// One icon from the Nerd Font Omarchy ships.
Text {
    property string glyph
    text: glyph
    font.family: Style.icons
    font.pixelSize: 14
    color: Style.dim
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
}
