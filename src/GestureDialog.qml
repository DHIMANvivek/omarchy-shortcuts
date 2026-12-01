import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// Pick a gesture by its picture: how many fingers, then which way.
Dialog {
    id: dialog
    property string actionId
    property string description
    property bool builtin: false
    property int fingers: 3
    property string direction: ""
    property bool hadGesture: false
    readonly property var users: direction.length ? backend.gestureUsers(fingers, direction, actionId) : []
    readonly property int drag: Number(backend.values["input:touchpad:drag_3fg"])
    readonly property bool dragClash: (drag === 1 && fingers === 3) || (drag === 2 && fingers === 4)

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(600, parent.width - 48)
    padding: 24
    Material.roundedScale: Math.min(16, theme.radius)
    background: Rectangle {
        color: "#232326"
        radius: Math.min(16, theme.radius)
        border.color: Style.line
    }

    function start(id, name, isBuiltin, current) {
        actionId = id
        description = name
        builtin = isBuiltin
        hadGesture = current !== null && current !== undefined
        fingers = hadGesture ? current.fingers : (isBuiltin && id === "gesture:workspace" ? 3 : 4)
        direction = hadGesture ? current.direction : (isBuiltin && id === "gesture:workspace" ? "horizontal" : "")
        open()
    }

    function glyphFor(d) {
        return ({ left: "", right: "", up: "", down: "", horizontal: "",
                  vertical: "", swipe: "", pinchin: "", pinchout: "", pinch: "" })[d] || ""
    }

    contentItem: ColumnLayout {
        spacing: 18

        Text {
            text: qsTr("Gesture for “%1”").arg(dialog.description)
            color: Style.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Text { text: qsTr("Fingers"); color: Style.dim; font.pixelSize: 12 }
        Row {
            spacing: 10
            Repeater {
                model: [3, 4, 5]
                delegate: Button {
                    required property int modelData
                    width: 110
                    height: 64
                    flat: true
                    background: Rectangle {
                        radius: Math.min(10, theme.radius)
                        color: dialog.fingers === modelData ? theme.accent : (parent.hovered ? "#3a3a3f" : Style.field)
                        border.color: dialog.fingers === modelData ? theme.accent : Style.line
                    }
                    contentItem: ColumnLayout {
                        spacing: 2
                        Row {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 4
                            Repeater {
                                model: modelData
                                delegate: Rectangle { width: 7; height: 14; radius: 3.5; color: dialog.fingers === modelData ? theme.accentForeground : Style.dim }
                            }
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("%n fingers", "", modelData)
                            color: dialog.fingers === modelData ? theme.accentForeground : Style.text
                            font.pixelSize: 12
                        }
                    }
                    onClicked: dialog.fingers = modelData
                }
            }
        }

        Text { text: qsTr("Movement"); color: Style.dim; font.pixelSize: 12 }
        GridLayout {
            columns: 4
            rowSpacing: 10
            columnSpacing: 10
            Repeater {
                model: backend.gestureDirections(dialog.builtin)
                delegate: Button {
                    required property var modelData
                    Layout.preferredWidth: 126
                    Layout.preferredHeight: 76
                    flat: true
                    background: Rectangle {
                        radius: Math.min(10, theme.radius)
                        color: dialog.direction === modelData.value ? theme.accent : (parent.hovered ? "#3a3a3f" : Style.field)
                        border.color: dialog.direction === modelData.value ? theme.accent : Style.line
                    }
                    contentItem: ColumnLayout {
                        spacing: 4
                        Glyph {
                            Layout.alignment: Qt.AlignHCenter
                            glyph: dialog.glyphFor(modelData.value)
                            font.pixelSize: 22
                            color: dialog.direction === modelData.value ? theme.accentForeground : Style.text
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: modelData.label
                            font.pixelSize: 12
                            color: dialog.direction === modelData.value ? theme.accentForeground : Style.dim
                        }
                    }
                    onClicked: dialog.direction = modelData.value
                }
            }
        }

        Text {
            visible: dialog.builtin
            text: qsTr("This one follows your fingers as they move, so it can use a whole axis.")
            color: Style.faint
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Notice {
            visible: dialog.users.length > 0
            Layout.fillWidth: true
            glyph: "\uf071"
            color: Style.warn
            text: qsTr("Used by %1. It will move to this action.").arg(dialog.users.join(", "))
        }
        Notice {
            visible: dialog.fingers === 5 && !dialog.dragClash
            Layout.fillWidth: true
            glyph: "\uf05a"
            color: Style.dim
            text: qsTr("Many touchpads lose track of a fifth finger, so 5-finger gestures can miss or fire twice. If it doesn't feel reliable, use 3 or 4 fingers.")
        }
        Notice {
            visible: dialog.dragClash
            Layout.fillWidth: true
            glyph: "\uf071"
            color: Style.danger
            text: qsTr("%n-finger drag is on in Trackpad settings, so this gesture would never fire. Turn the drag off or pick other fingers.", "", dialog.fingers)
        }

        RowLayout {
            Layout.fillWidth: true
            Button {
                flat: true
                visible: dialog.hadGesture
                text: qsTr("Remove gesture")
                onClicked: { backend.clearGesture(dialog.actionId); dialog.close() }
            }
            Item { Layout.fillWidth: true }
            Button { flat: true; text: qsTr("Cancel"); onClicked: dialog.close() }
            Pill {
                text: dialog.users.length ? qsTr("Move it here") : qsTr("Set")
                primary: true
                enabled: dialog.direction.length > 0
                onClicked: if (backend.setGesture(dialog.actionId, dialog.fingers, dialog.direction)) dialog.close()
            }
        }
    }
}
