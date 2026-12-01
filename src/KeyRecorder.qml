import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// "Press the new shortcut": while this is open Hyprland's own shortcuts are
// paused, so even a combination that's already taken arrives here.
Dialog {
    id: dialog
    property string actionId
    property int slot: 0
    property string description
    property string current
    property string captured
    property string held           // Modifiers held right now, shown as they're pressed.
    property var preview: ({})
    property bool typing: false

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(560, parent.width - 48)
    padding: 24
    Material.roundedScale: Math.min(16, theme.radius)
    closePolicy: Popup.NoAutoClose
    background: Rectangle {
        color: "#232326"
        radius: Math.min(16, theme.radius)
        border.color: Style.line
    }

    function start(id, slotIndex, name, existing) {
        actionId = id
        slot = slotIndex
        description = name
        current = existing
        captured = ""
        held = ""
        preview = ({})
        typing = false
        typed.text = ""
        open()
    }

    function accept_() {
        if (captured.length && backend.setKey(actionId, slot, captured))
            close()
    }

    function modifierText(mods) {
        const parts = []
        if (mods & Qt.MetaModifier) parts.push("SUPER")
        if (mods & Qt.ControlModifier) parts.push("CTRL")
        if (mods & Qt.AltModifier) parts.push("ALT")
        if (mods & Qt.ShiftModifier) parts.push("SHIFT")
        return parts.join(" + ")
    }

    function capture(combo) {
        captured = backend.normalizeKeys(combo)
        preview = backend.previewKey(actionId, slot, captured)
        // Got it: the desktop's shortcuts come back right away.
        backend.endRecording()
    }

    onOpened: {
        backend.beginRecording()
        catcher.forceActiveFocus()
        listening.restart()
    }
    onClosed: {
        backend.endRecording()
        listening.stop()
    }

    // Hyprland leaves the paused state on its own after 15 seconds; stop
    // listening a little before, and say so.
    Timer {
        id: listening
        interval: 14000
        onTriggered: if (!dialog.captured.length) { backend.endRecording(); dialog.held = "" }
    }

    contentItem: ColumnLayout {
        spacing: 16

        Text {
            text: qsTr("New shortcut for “%1”").arg(dialog.description)
            color: Style.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        // The keys, big, as they're pressed.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 110
            radius: Math.min(12, theme.radius)
            color: Style.field
            border.color: catcher.activeFocus ? theme.accent : Style.line
            border.width: 2

            Item {
                id: catcher
                anchors.fill: parent
                focus: !dialog.typing
                Keys.onPressed: event => {
                    event.accepted = true
                    // Escape alone cancels; Backspace alone clears this slot.
                    if (event.key === Qt.Key_Escape && !event.modifiers) { dialog.close(); return }
                    // Once a shortcut is caught, Enter confirms it.
                    if (dialog.captured.length && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !event.modifiers) {
                        dialog.accept_()
                        return
                    }
                    if ((event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) && !event.modifiers) {
                        if (backend.setKey(dialog.actionId, dialog.slot, ""))
                            dialog.close()
                        return
                    }
                    const combo = backend.keyFromEvent(event.nativeScanCode, event.modifiers)
                    if (!combo.length) {
                        dialog.held = dialog.modifierText(event.modifiers | modifierOf(event.key))
                        return
                    }
                    dialog.held = ""
                    dialog.capture(combo)
                }
                Keys.onReleased: event => {
                    event.accepted = true
                    if (!dialog.captured.length)
                        dialog.held = dialog.modifierText(event.modifiers & ~modifierOf(event.key))
                }
                function modifierOf(key) {
                    if (key === Qt.Key_Meta || key === Qt.Key_Super_L || key === Qt.Key_Super_R) return Qt.MetaModifier
                    if (key === Qt.Key_Control) return Qt.ControlModifier
                    if (key === Qt.Key_Alt) return Qt.AltModifier
                    if (key === Qt.Key_Shift) return Qt.ShiftModifier
                    return 0
                }
                TapHandler { onTapped: catcher.forceActiveFocus() }
            }

            KeyCaps {
                anchors.centerIn: parent
                large: true
                keys: dialog.captured.length ? dialog.captured : dialog.held
                visible: keys.length > 0
            }
            Text {
                anchors.centerIn: parent
                visible: !dialog.captured.length && !dialog.held.length
                text: listening.running ? qsTr("Press the keys now…") : qsTr("Stopped listening. Click here to try again.")
                color: Style.dim
                font.pixelSize: 16
                MouseArea {
                    anchors.fill: parent
                    enabled: !listening.running
                    onClicked: { backend.beginRecording(); listening.restart(); catcher.forceActiveFocus() }
                }
            }
        }

        Text {
            visible: !dialog.captured.length
            text: qsTr("Hold Super, Ctrl, Alt or Shift, then press a key. Your other shortcuts are paused while this is open. Esc cancels, Backspace removes this shortcut.")
            color: Style.faint
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        // What happens if this key is used.
        ColumnLayout {
            visible: dialog.captured.length > 0
            Layout.fillWidth: true
            spacing: 6
            Notice {
                visible: (dialog.preview.takenFrom || []).length > 0
                Layout.fillWidth: true
                glyph: "\uf071"
                color: Style.warn
                text: qsTr("Already used by %1. It will lose this shortcut.").arg((dialog.preview.takenFrom || []).join(", "))
            }
            Notice {
                visible: (dialog.preview.lost || []).length > 0
                Layout.fillWidth: true
                glyph: "\uf071"
                color: Style.danger
                text: qsTr("%1 shares a key with this and can't be moved, so it will stop working.").arg((dialog.preview.lost || []).join(", "))
            }
            Notice {
                visible: (dialog.preview.takenFrom || []).length === 0 && (dialog.preview.lost || []).length === 0
                Layout.fillWidth: true
                glyph: "\uf00c"
                color: Style.ok
                text: qsTr("Free to use.")
            }
        }

        // Typing it is there for keys a keyboard doesn't have, or a remote session.
        RowLayout {
            visible: dialog.typing
            Layout.fillWidth: true
            TextField {
                id: typed
                Layout.fillWidth: true
                placeholderText: qsTr("Like SUPER + SHIFT + S, or XF86AudioMute")
                onAccepted: dialog.capture(text)
            }
            Button { text: qsTr("Use"); onClicked: dialog.capture(typed.text) }
        }

        // Less common choices, then the main ones.
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Pill {
                text: dialog.typing ? qsTr("Press instead") : qsTr("Type it instead")
                font.pixelSize: 12
                onClicked: {
                    dialog.typing = !dialog.typing
                    if (dialog.typing) { backend.endRecording(); typed.forceActiveFocus() }
                    else { backend.beginRecording(); listening.restart(); catcher.forceActiveFocus() }
                }
            }
            Pill {
                visible: dialog.current.length > 0
                text: qsTr("Remove this shortcut")
                font.pixelSize: 12
                onClicked: if (backend.setKey(dialog.actionId, dialog.slot, "")) dialog.close()
            }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Item { Layout.fillWidth: true }
            Pill {
                visible: dialog.captured.length > 0
                text: qsTr("Try again")
                onClicked: {
                    dialog.captured = ""
                    dialog.preview = ({})
                    backend.beginRecording()
                    listening.restart()
                    catcher.forceActiveFocus()
                }
            }
            Pill { text: qsTr("Cancel"); onClicked: dialog.close() }
            Pill {
                text: (dialog.preview.takenFrom || []).length ? qsTr("Take it over") : qsTr("Set")
                primary: true
                enabled: dialog.captured.length > 0
                onClicked: dialog.accept_()
            }
        }
    }
}
