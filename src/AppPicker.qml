import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// Choose an app from the launcher, for the dock or startup.
Dialog {
    id: dialog
    property string purpose
    signal picked(string desktopId, string name)

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(480, parent.width - 48)
    height: Math.min(560, parent.height - 48)
    padding: 20
    title: purpose
    Material.roundedScale: Math.min(16, theme.radius)
    background: Rectangle {
        color: "#232326"
        radius: Math.min(16, theme.radius)
        border.color: Style.line
    }

    function start(title) {
        purpose = title
        filter.text = ""
        open()
        filter.forceActiveFocus()
    }

    contentItem: ColumnLayout {
        TextField {
            id: filter
            Layout.fillWidth: true
            placeholderText: qsTr("Search apps")
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: backend.desktopApps.filter(a => a.name.toLowerCase().includes(filter.text.toLowerCase()))
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                required property var modelData
                width: ListView.view.width
                contentItem: RowLayout {
                    spacing: 10
                    Image {
                        source: modelData.icon.length ? "image://icon/" + modelData.icon : ""
                        sourceSize: Qt.size(24, 24)
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                    }
                    Text { text: modelData.name; color: Style.text; Layout.fillWidth: true; elide: Text.ElideRight }
                }
                onClicked: { dialog.picked(modelData.id, modelData.name); dialog.close() }
            }
        }
    }
}
