import QtQuick
import QtQuick.Layouts
import "."

// A line with an icon in front: a warning, an error or an all-clear.
RowLayout {
    id: notice
    property string glyph: "\uf071"
    property alias text: label.text
    property color color: Style.warn
    spacing: 8
    Glyph { glyph: notice.glyph; color: notice.color; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
    Text {
        id: label
        color: notice.color
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }
}
