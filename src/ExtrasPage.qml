import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// The pages that aren't one table of settings: the dock's apps, startup apps,
// and any Hyprland option.
ColumnLayout {
    id: page
    property string which
    signal pickApp(string purpose)
    spacing: 22

    // Dock: pinned apps, in order.
    Card {
        visible: page.which === "dock"
        Layout.fillWidth: true
        title: qsTr("Apps in the dock")
        note: qsTr("The dock shows on floating workspaces. Drag order with the arrows.")
        Repeater {
            model: backend.pinned
            delegate: Rectangle {
                required property string modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: 48
                color: "transparent"
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Image {
                        source: "image://icon/" + modelData
                        sourceSize: Qt.size(24, 24)
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                    }
                    Text { text: backend.appName(modelData); color: Style.text; Layout.fillWidth: true }
                    ToolButton { font.family: Style.icons; text: ""; enabled: index > 0; onClicked: backend.movePin(index, index - 1) }
                    ToolButton { font.family: Style.icons; text: ""; enabled: index < backend.pinned.length - 1; onClicked: backend.movePin(index, index + 1) }
                    ToolButton { font.family: Style.icons; text: ""; onClicked: backend.unpin(modelData) }
                }
                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 16; height: 1; color: Style.line }
            }
        }
        Button {
            Layout.margins: 8
            flat: true
            text: qsTr("Add an app…")
            onClicked: page.pickApp("dock")
        }
    }

    // Startup apps.
    Card {
        visible: page.which === "startup"
        Layout.fillWidth: true
        title: qsTr("Open when you log in")
        note: qsTr("These start the next time you log in. Run now starts one straight away.")
        Repeater {
            model: backend.startup
            delegate: Rectangle {
                required property string modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: 48
                color: "transparent"
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Text { text: modelData; color: Style.text; font.family: "monospace"; Layout.fillWidth: true; elide: Text.ElideRight }
                    Button { flat: true; text: qsTr("Run now"); onClicked: backend.runNow(modelData) }
                    ToolButton { font.family: Style.icons; text: ""; onClicked: backend.removeStartup(index) }
                }
                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 16; height: 1; color: Style.line }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 8
            TextField {
                id: startupField
                Layout.fillWidth: true
                font.family: "monospace"
                placeholderText: qsTr("A command to run at login")
                onAccepted: { backend.addStartup(text); text = "" }
            }
            Button { text: qsTr("Add"); enabled: startupField.text.trim().length > 0; onClicked: { backend.addStartup(startupField.text); startupField.text = "" } }
            Button { flat: true; text: qsTr("Add an app…"); onClicked: page.pickApp("startup") }
        }
    }

    // Any Hyprland option.
    Card {
        visible: page.which === "advanced"
        Layout.fillWidth: true
        title: qsTr("Any Hyprland option")
        note: qsTr("Names like decoration:blur:noise or general.col.active_border. Hyprland checks each value when you save. A Lua table in { } works for gradients.")
        Repeater {
            model: backend.advanced
            delegate: Rectangle {
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: 48
                color: "transparent"
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Text { text: modelData.option; color: Style.text; font.family: "monospace"; Layout.fillWidth: true }
                    Text { text: modelData.value; color: Style.dim; font.family: "monospace" }
                    ToolButton { font.family: Style.icons; text: ""; onClicked: backend.removeAdvanced(modelData.option) }
                }
                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 16; height: 1; color: Style.line }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 8
            TextField { id: option; Layout.fillWidth: true; font.family: "monospace"; placeholderText: qsTr("Option") }
            TextField { id: optionValue; Layout.preferredWidth: 220; font.family: "monospace"; placeholderText: qsTr("Value"); onAccepted: addOption.clicked() }
            Button {
                id: addOption
                text: qsTr("Add")
                enabled: option.text.trim().length > 0 && optionValue.text.trim().length > 0
                onClicked: if (backend.setAdvanced(option.text, optionValue.text)) { option.text = ""; optionValue.text = "" }
            }
        }
        Button {
            Layout.margins: 8
            flat: true
            text: qsTr("Hyprland's list of options")
            onClicked: Qt.openUrlExternally("https://wiki.hypr.land/Configuring/Basics/Variables/")
        }
    }

    Card {
        visible: page.which === "advanced"
        Layout.fillWidth: true
        title: qsTr("The file Tweaks writes")
        note: qsTr("~/.config/hypr/tweaks.lua, loaded by hyprland.lua. A copy of every earlier version is kept in ~/.local/state/tweaks/backups.")
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(lua.implicitHeight + 24, 320)
            TextArea {
                id: lua
                readOnly: true
                text: backend.generatedLua
                font.family: "monospace"
                font.pixelSize: 12
                color: Style.dim
                wrapMode: TextEdit.NoWrap
                background: null
                selectByMouse: true
            }
        }
    }

    Card {
        visible: page.which === "advanced"
        Layout.fillWidth: true
        title: qsTr("Start over")
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            Text {
                text: qsTr("Put every shortcut, gesture and setting back to Omarchy's defaults. You can still undo before saving.")
                color: Style.dim
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Restore defaults")
                Material.foreground: Style.danger
                onClicked: backend.resetAll()
            }
        }
    }
}
