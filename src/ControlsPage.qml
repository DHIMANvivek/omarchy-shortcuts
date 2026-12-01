import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// Every action on the desktop with its shortcuts and gesture, set up the way
// a game sets up its controls: find the action, click a slot, press the keys.
ColumnLayout {
    id: page
    signal recordKey(string id, int slot, string description, string current)
    signal pickGesture(string id, string description, bool builtin, var current)
    signal editAction(string id)
    signal newAction()
    property alias searchField: search

    property string category: ""
    // Matches ActionRow.narrow, measured on the list's width.
    readonly property bool narrow: width - 2 < 860
    property bool onlyChanged: false
    readonly property var matching: backend.actions.filter(a => {
        if (page.category.length && a.category !== page.category)
            return false
        if (page.onlyChanged && !a.changed)
            return false
        const q = search.text.trim().toLowerCase()
        if (!q.length)
            return true
        return a.description.toLowerCase().includes(q) || a.keys.join(" ").toLowerCase().includes(q)
            || a.category.toLowerCase().includes(q)
    })
    // The rows with a heading before each category.
    readonly property var shown: {
        const out = []
        let last = null
        for (const a of matching) {
            if (a.category !== last) {
                out.push({ header: true, title: a.category })
                last = a.category
            }
            out.push(a)
        }
        return out
    }
    spacing: 14

    // The list keeps its rows and only updates the ones that changed, so
    // setting a key halfway down doesn't throw you back to the top. A new
    // filter or search starts the list over.
    ListModel { id: rows }
    function keyOf(r) { return r.header ? "header:" + r.title : r.id }
    function sync() {
        const next = page.shown
        let same = rows.count === next.length
        for (let i = 0; same && i < next.length; ++i)
            same = rows.get(i).key === keyOf(next[i])
        if (same) {
            for (let i = 0; i < next.length; ++i) {
                const json = JSON.stringify(next[i])
                if (rows.get(i).json !== json)
                    rows.setProperty(i, "json", json)
            }
            return
        }
        rows.clear()
        for (const r of next)
            rows.append({ key: keyOf(r), json: JSON.stringify(r) })
        list.positionViewAtBeginning()
    }
    onShownChanged: sync()
    Component.onCompleted: sync()

    Text {
        text: qsTr("Click a shortcut or gesture to change it, then press the keys or pick a swipe. Changes go live when you save.")
        color: Style.dim
        font.pixelSize: 13
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        TextField {
            id: search
            Layout.fillWidth: true
            placeholderText: qsTr("Search actions, keys or categories, like “minimize” or “print”")
            selectByMouse: true
            Keys.onEscapePressed: text = ""
        }
        CheckBox {
            text: qsTr("Only changed")
            checked: page.onlyChanged
            onToggled: page.onlyChanged = checked
        }
        Pill {
            text: qsTr("New action")
            primary: true
            implicitHeight: 44
            onClicked: page.newAction()
        }
    }

    // Categories, as chips.
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: [""].concat(backend.categories)
            delegate: Pill {
                required property string modelData
                text: modelData.length ? modelData : qsTr("All")
                selected: page.category === modelData
                outlined: true
                font.pixelSize: 12
                implicitHeight: 30
                onClicked: page.category = modelData
            }
        }
    }

    // Column titles.
    RowLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        // Lined up with the rows: margin, dot and spacing on the left; the two
        // 40px buttons, their spacing and the margin on the right.
        Layout.leftMargin: 1 + 16 + 6 + 10
        Layout.rightMargin: 1 + 8 + 2 * 40 + 2 * 10
        spacing: 10
        Text { text: qsTr("Action"); color: Style.faint; font.pixelSize: 12; Layout.fillWidth: true; Layout.minimumWidth: 160 }
        Text { text: qsTr("Shortcut"); color: Style.faint; font.pixelSize: 12; Layout.preferredWidth: page.narrow ? 160 : 200 }
        Text { visible: !page.narrow; text: qsTr("Second shortcut"); color: Style.faint; font.pixelSize: 12; Layout.preferredWidth: 200 }
        Text { text: qsTr("Trackpad gesture"); color: Style.faint; font.pixelSize: 12; Layout.preferredWidth: page.narrow ? 160 : 190 }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Style.card
        radius: theme.radius
        border.color: Style.line
        clip: true

        ListView {
            id: list
            anchors.fill: parent
            anchors.margins: 1
            model: rows
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            delegate: Loader {
                required property string json
                readonly property var modelData: JSON.parse(json)
                width: ListView.view.width
                sourceComponent: modelData.header ? heading : actionRow
                Component {
                    id: heading
                    Rectangle {
                        height: 34
                        color: "#202023"
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: 16
                            text: modelData.title
                            color: Style.dim
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                    }
                }
                Component {
                    id: actionRow
                    ActionRow {
                        action: modelData
                        onRecordKey: (id, slot, description, current) => page.recordKey(id, slot, description, current)
                        onPickGesture: (id, description, builtin, current) => page.pickGesture(id, description, builtin, current)
                        onEditAction: id => page.editAction(id)
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: page.matching.length === 0
                text: backend.loading ? qsTr("Reading your shortcuts…") : qsTr("Nothing matches. Try another word, or make a new action.")
                color: Style.faint
            }
        }
    }
}
