import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// A new action of your own: open an app, open a website, or run a command.
// Right after, it asks for the shortcut, so making one is a single flow.
Dialog {
    id: dialog
    property string editId: ""
    property string kind: "app"
    property string appId: ""
    signal created(string id, string description)

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(620, parent.width - 48)
    height: Math.min(640, parent.height - 48)
    padding: 24
    Material.roundedScale: Math.min(16, theme.radius)
    background: Rectangle {
        color: "#232326"
        radius: Math.min(16, theme.radius)
        border.color: Style.line
    }

    readonly property string command: kind === "app" ? (appId.length ? backend.launchCommand(appId) : "")
                                    : kind === "web" ? (url.text.trim().length ? "omarchy-launch-webapp " + JSON.stringify(url.text.trim()) : "")
                                    : commandField.text.trim()

    function startNew() {
        editId = ""
        kind = "app"
        appId = ""
        name.text = ""
        url.text = ""
        commandField.text = ""
        filter.text = ""
        open()
        filter.forceActiveFocus()
    }

    function startEdit(id, description) {
        editId = id
        kind = "command"
        name.text = description
        commandField.text = backend.commandFor(id)
        open()
    }

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            text: dialog.editId.length ? qsTr("Edit action") : qsTr("New action")
            color: Style.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }

        Row {
            spacing: 6
            Repeater {
                model: [{ k: "app", t: qsTr("Open an app") }, { k: "web", t: qsTr("Open a website") }, { k: "command", t: qsTr("Run a command") }]
                delegate: Pill {
                    required property var modelData
                    text: modelData.t
                    selected: dialog.kind === modelData.k
                    outlined: true
                    onClicked: dialog.kind = modelData.k
                }
            }
        }

        // An app from the launcher.
        ColumnLayout {
            visible: dialog.kind === "app"
            Layout.fillWidth: true
            Layout.fillHeight: true
            TextField {
                id: filter
                Layout.fillWidth: true
                placeholderText: qsTr("Search apps")
            }
            ListView {
                id: apps
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 160
                clip: true
                model: backend.desktopApps.filter(a => a.name.toLowerCase().includes(filter.text.toLowerCase()))
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    highlighted: dialog.appId === modelData.id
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
                    onClicked: {
                        dialog.appId = modelData.id
                        if (!name.text.length || name.text.startsWith(qsTr("Open ")))
                            name.text = qsTr("Open %1").arg(modelData.name)
                    }
                }
            }
        }

        TextField {
            id: url
            visible: dialog.kind === "web"
            Layout.fillWidth: true
            placeholderText: qsTr("https://… — opens as its own app window")
            onTextChanged: if (!name.text.length && text.includes(".")) name.text = qsTr("Open %1").arg(text.replace(/^https?:\/\//, "").split("/")[0])
        }

        ColumnLayout {
            visible: dialog.kind === "command"
            Layout.fillWidth: true
            TextField {
                id: commandField
                Layout.fillWidth: true
                font.family: "monospace"
                placeholderText: qsTr("A shell command, like: notify-send \"Hello\"")
            }
            Text {
                text: qsTr("Runs like a line in a terminal. Anything Omarchy can do has a command: see `omarchy commands`.")
                color: Style.faint
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
        Item { visible: dialog.kind !== "app"; Layout.fillHeight: true }

        TextField {
            id: name
            Layout.fillWidth: true
            placeholderText: qsTr("Name, as it shows in the list")
        }

        RowLayout {
            Layout.fillWidth: true
            Button {
                flat: true
                visible: dialog.editId.length > 0
                text: qsTr("Delete action")
                Material.foreground: Style.danger
                onClicked: { backend.removeCustomAction(dialog.editId); dialog.close() }
            }
            Item { Layout.fillWidth: true }
            Button { flat: true; text: qsTr("Cancel"); onClicked: dialog.close() }
            Pill {
                text: dialog.editId.length ? qsTr("Done") : qsTr("Next: choose a shortcut")
                primary: true
                enabled: name.text.trim().length > 0 && dialog.command.length > 0
                onClicked: {
                    if (dialog.editId.length) {
                        backend.editCustomAction(dialog.editId, name.text, dialog.command)
                        dialog.close()
                        return
                    }
                    const id = backend.addCustomAction(name.text, dialog.command)
                    if (id.length) {
                        dialog.close()
                        dialog.created(id, name.text.trim())
                    }
                }
            }
        }
    }
}
