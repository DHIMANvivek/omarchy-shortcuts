import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// One setting: what it is on the left, its control on the right. A dot marks
// an unsaved change; the arrow puts the default back.
Rectangle {
    id: row
    property var setting
    property bool last: false
    readonly property var value: backend.values[setting.id]
    readonly property bool edited: backend.edited[setting.id] === true
    readonly property bool overridden: backend.overridden[setting.id] === true

    Layout.fillWidth: true
    implicitHeight: Math.max(52, content.implicitHeight + 20)
    color: hover.hovered ? Style.cardHover : "transparent"
    Material.roundedScale: theme.radius

    HoverHandler { id: hover }

    function unitText(v) {
        const step = row.setting.step
        const digits = step >= 1 ? 0 : step >= 0.1 ? 1 : 2
        const n = Number(v).toLocaleString(Qt.locale(), 'f', digits)
        return row.setting.unit ? n + " " + row.setting.unit : n
    }

    RowLayout {
        id: content
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 12
        spacing: 12

        Rectangle {
            width: 6; height: 6; radius: 3
            color: theme.accent
            opacity: row.edited ? 1 : 0
            ToolTip.visible: dotHover.hovered && row.edited
            ToolTip.text: qsTr("Not saved yet")
            HoverHandler { id: dotHover }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                text: row.setting.label
                color: Style.text
                font.pixelSize: 14
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                visible: row.setting.help.length > 0
                text: row.setting.help
                color: Style.faint
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        // Bool
        Switch {
            visible: row.setting.kind === "bool"
            checked: row.value === true
            onToggled: backend.setValue(row.setting.id, checked)
        }

        // Numbers
        RowLayout {
            visible: row.setting.kind === "int" || row.setting.kind === "float"
            spacing: 8
            Slider {
                id: slider
                Layout.preferredWidth: row.width < 640 ? 130 : 200
                from: row.setting.min
                to: row.setting.max
                stepSize: row.setting.step
                snapMode: Slider.SnapAlways
                value: Number(row.value)
                onMoved: backend.setValue(row.setting.id, value)
            }
            TextField {
                // Type an exact number; Enter or leaving the field applies it.
                Layout.preferredWidth: 84
                horizontalAlignment: Text.AlignRight
                text: activeFocus ? text : row.unitText(row.value)
                onActiveFocusChanged: if (activeFocus) { text = String(Number(row.value)); selectAll() }
                onEditingFinished: { backend.setValue(row.setting.id, text.replace(",", ".")); focus = false }
                selectByMouse: true
            }
        }

        // Few choices: buttons side by side. More: a menu.
        Row {
            visible: row.setting.kind === "choice" && row.setting.choices.length <= 3
                     && row.setting.choices.every(c => c.label.length <= 18)
            spacing: 4
            Repeater {
                model: row.setting.choices
                delegate: Pill {
                    required property var modelData
                    text: modelData.label
                    selected: String(row.value) === modelData.value
                    outlined: true
                    onClicked: backend.setValue(row.setting.id, modelData.value)
                }
            }
        }
        ComboBox {
            visible: row.setting.kind === "choice" && !(row.setting.choices.length <= 3
                     && row.setting.choices.every(c => c.label.length <= 18))
            Layout.preferredWidth: row.width < 640 ? 220 : 300
            model: row.setting.choices
            textRole: "label"
            valueRole: "value"
            currentIndex: row.setting.choices.findIndex(c => c.value === String(row.value))
            onActivated: backend.setValue(row.setting.id, currentValue)
        }

        // Text
        TextField {
            visible: row.setting.kind === "text"
            Layout.preferredWidth: row.width < 640 ? 200 : 280
            text: row.value === undefined ? "" : String(row.value)
            selectByMouse: true
            onEditingFinished: if (text !== String(row.value)) backend.setValue(row.setting.id, text)
        }

        ToolButton {
            opacity: row.overridden ? 1 : 0
            enabled: row.overridden
            font.family: Style.icons
            text: ""
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Back to the default")
            onClicked: backend.resetValue(row.setting.id)
        }
    }

    Rectangle {
        visible: !row.last
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 16
        height: 1
        color: Style.line
    }
}
