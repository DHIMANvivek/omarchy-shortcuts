import QtQuick
import QtQuick.Layouts
import "."

// A group of rows on one rounded panel, the way macOS settings groups them.
ColumnLayout {
    id: card
    property string title
    property string note
    default property alias rows: body.data
    spacing: 6

    Text {
        visible: card.title.length > 0
        text: card.title
        color: Style.dim
        font.pixelSize: 12
        font.weight: Font.DemiBold
        Layout.leftMargin: 4
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: body.implicitHeight
        color: Style.card
        radius: theme.radius
        border.color: Style.line
        border.width: 1
        clip: true
        ColumnLayout {
            id: body
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 0
        }
    }
    Text {
        visible: card.note.length > 0
        text: card.note
        color: Style.faint
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
        Layout.leftMargin: 4
    }
}
