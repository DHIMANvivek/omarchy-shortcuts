import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// One action on the Controls page: its name, two shortcut slots and a
// gesture slot. Click a slot to set it, like a game's controls screen.
Rectangle {
    id: row
    property var action
    signal recordKey(string id, int slot, string description, string current)
    signal pickGesture(string id, string description, bool builtin, var current)
    signal editAction(string id)

    readonly property var keys: action.keys
    // A narrow window shows one shortcut slot (a second one shows as "+1").
    readonly property bool narrow: width < 860
    readonly property int slotWidth: narrow ? 160 : 200
    readonly property bool clash: action.keyClash.length > 0 || action.gestureClash.length > 0

    height: 52
    color: hover.hovered ? Style.cardHover : "transparent"
    HoverHandler { id: hover }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 8
        spacing: 10

        Rectangle {
            width: 6; height: 6; radius: 3
            color: theme.accent
            opacity: row.action.edited ? 1 : 0
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 160
            spacing: 8
            Text {
                id: name
                text: row.action.description
                color: Style.text
                font.pixelSize: 14
                elide: Text.ElideRight
                Layout.fillWidth: true
                // The whole name when the column is too narrow for it.
                ToolTip.visible: nameHover.hovered && truncated
                ToolTip.text: text
                HoverHandler { id: nameHover }
            }
            Text {
                visible: row.narrow && row.keys.length > 1
                text: "+" + (row.keys.length - 1)
                color: Style.dim
                font.pixelSize: 11
                ToolTip.visible: moreHover.hovered
                ToolTip.text: qsTr("Also: %1").arg(row.keys.slice(1).join(", "))
                HoverHandler { id: moreHover }
            }
            Glyph {
                visible: row.clash
                glyph: ""
                color: Style.warn
                ToolTip.visible: clashHover.hovered
                ToolTip.delay: 200
                ToolTip.text: row.action.keyClash.length
                              ? qsTr("Same shortcut as: %1. Both run when you press it.").arg(row.action.keyClash.join(", "))
                              : qsTr("This gesture clashes with: %1").arg(row.action.gestureClash.join(", "))
                HoverHandler { id: clashHover }
            }
        }

        // Two shortcut slots.
        Repeater {
            model: row.narrow ? 1 : 2
            delegate: Button {
                id: slot
                required property int index
                readonly property string combo: row.keys.length > index ? row.keys[index] : ""
                Layout.preferredWidth: row.slotWidth
                Layout.preferredHeight: 40
                enabled: row.action.canKeys && (index === 0 || row.keys.length >= 1)
                flat: true
                Material.roundedScale: Math.min(6, theme.radius)
                background: Rectangle {
                    radius: Math.min(6, theme.radius)
                    color: slot.hovered ? "#38383d" : Style.field
                    border.color: slot.activeFocus ? theme.accent : Style.line
                    opacity: slot.enabled ? 1 : 0.4
                }
                contentItem: Item {
                    KeyCaps {
                        anchors.centerIn: parent
                        keys: slot.combo
                        visible: slot.combo.length > 0
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: slot.combo.length === 0
                        text: !row.action.canKeys ? (row.action.builtin ? qsTr("Gesture only") : "—")
                                                  : slot.index === 0 ? qsTr("Click to set") : qsTr("+ Add another")
                        color: Style.faint
                        font.pixelSize: 12
                    }
                }
                ToolTip.visible: hovered && !row.action.canKeys && !row.action.builtin
                ToolTip.text: qsTr("Omarchy runs this with its own code, so Tweaks can't move its key.")
                onClicked: row.recordKey(row.action.id, slot.index, row.action.description, slot.combo)
            }
        }

        // The gesture slot.
        Button {
            id: gesture
            readonly property var current: row.action.gestures.length ? row.action.gestures[0] : null
            Layout.preferredWidth: row.narrow ? 160 : 190
            Layout.preferredHeight: 40
            enabled: row.action.canGesture
            flat: true
            background: Rectangle {
                radius: Math.min(6, theme.radius)
                color: gesture.hovered ? "#38383d" : Style.field
                border.color: gesture.current ? Qt.darker(theme.accent, 1.6) : Style.line
                opacity: gesture.enabled ? 1 : 0.4
            }
            contentItem: RowLayout {
                spacing: 6
                Glyph {
                    visible: gesture.current !== null
                    glyph: ""
                    color: theme.accent
                    Layout.leftMargin: 6
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: gesture.current ? Text.AlignLeft : Text.AlignHCenter
                    text: gesture.current ? gesture.current.label : (gesture.enabled ? qsTr("Add gesture") : "—")
                    color: gesture.current ? Style.text : Style.faint
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
            onClicked: row.pickGesture(row.action.id, row.action.description, row.action.builtin, gesture.current)
        }

        // Try it, reset it, or edit your own.
        ToolButton {
            Layout.preferredWidth: 40
            font.family: Style.icons
            text: ""
            enabled: row.action.canKeys
            opacity: hover.hovered && enabled ? 1 : 0
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Try it now")
            onClicked: backend.runAction(row.action.id)
        }
        ToolButton {
            Layout.preferredWidth: 40
            font.family: Style.icons
            text: row.action.custom ? "" : ""
            opacity: row.action.custom || row.action.changed ? 1 : 0
            enabled: row.action.custom || row.action.changed
            ToolTip.visible: hovered
            ToolTip.text: row.action.custom ? qsTr("Edit or delete") : qsTr("Back to Omarchy's default")
            onClicked: row.action.custom ? row.editAction(row.action.id) : backend.resetAction(row.action.id)
        }
    }

    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 16
        height: 1
        color: Style.line
    }
}
