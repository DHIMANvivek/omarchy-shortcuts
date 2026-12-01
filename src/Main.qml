import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

ApplicationWindow {
    id: win
    width: 1180
    height: 800
    minimumWidth: 900
    minimumHeight: 580
    visible: true
    title: "Tweaks"
    color: Style.bg

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property string page: "controls"
    property bool helpVisible: false
    property bool quitting: false
    readonly property var currentPage: backend.pages.find(p => p.id === win.page)
    property string searchText: ""
    readonly property string query: searchText.trim().toLowerCase()
    // Words starting with what's typed, so "lock" finds Lock Screen and Num
    // Lock but not "Clock format".
    readonly property var queryPattern: {
        const words = query.split(/\s+/).filter(w => w.length)
        return words.map(w => new RegExp("(^|[^\\p{L}\\p{N}])" + w.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"), "iu"))
    }
    function matchesQuery(text) {
        return queryPattern.length > 0 && queryPattern.every(re => re.test(text))
    }
    // What each page is about beyond its settings, for search.
    readonly property var pageWords: ({
        "controls": qsTr("shortcuts keys keyboard shortcuts gestures actions bindings minimize screenshot"),
        "trackpad": qsTr("touchpad mouse scrolling click tap pointer gestures"),
        "dock": qsTr("dock pinned apps menu bar top bar clock"),
        "lock": qsTr("lock screen unlock shape draw gesture pattern password security"),
        "network": qsTr("wifi wi-fi wireless internet network hotspot tethering share connect password"),
        "startup": qsTr("startup login autostart apps open at login"),
        "advanced": qsTr("advanced hyprland options lua file restore defaults reset")
    })
    // Omarchy tiles new windows, often at half a screen: below this width the
    // sidebar shows only icons and the page margins shrink.
    readonly property bool compact: width < 1080
    readonly property int sidebarWidth: compact ? 64 : 256
    readonly property int gutter: compact ? 20 : 32

    function quit() {
        if (backend.dirty) {
            quitDialog.open()
            return
        }
        quitting = true
        Qt.quit()
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: win.quit() }
    Shortcut { sequences: [StandardKey.Quit]; context: Qt.ApplicationShortcut; onActivated: win.quit() }
    Shortcut { sequences: [StandardKey.Save]; context: Qt.ApplicationShortcut; onActivated: if (backend.dirty) backend.save() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Shift+Z"]; context: Qt.ApplicationShortcut; onActivated: backend.redo() }
    Shortcut { sequences: [StandardKey.Find]; context: Qt.ApplicationShortcut; onActivated: { const f = win.compact ? compactSearch : sidebarSearch; f.forceActiveFocus(); f.selectAll() } }
    Shortcut { sequence: "Ctrl+N"; context: Qt.ApplicationShortcut; onActivated: { win.page = "controls"; actionDialog.startNew() } }
    Shortcut { sequence: "Ctrl+R"; context: Qt.ApplicationShortcut; onActivated: backend.reload() }

    onClosing: close => {
        if (!quitting && backend.dirty) {
            close.accepted = false
            quitDialog.open()
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Sidebar.
            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: win.sidebarWidth
                color: Style.sidebar

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: win.compact ? 8 : 14
                    spacing: 10

                    RowLayout {
                        Layout.topMargin: 6
                        Layout.leftMargin: 4
                        spacing: 10
                        Image {
                            source: "qrc:/tweaks.svg"
                            sourceSize: Qt.size(34, 34)
                        }
                        ColumnLayout {
                            visible: !win.compact
                            spacing: 0
                            Text { text: "Tweaks"; color: Style.text; font.pixelSize: 17; font.weight: Font.DemiBold }
                            Text { text: qsTr("Your desktop, your way"); color: Style.faint; font.pixelSize: 11 }
                        }
                    }

                    TextField {
                        id: sidebarSearch
                        visible: !win.compact
                        Layout.fillWidth: true
                        placeholderText: qsTr("Search all settings")
                        selectByMouse: true
                        text: win.searchText
                        onTextChanged: win.searchText = text
                        Keys.onEscapePressed: text = ""
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        model: backend.pages
                        delegate: ItemDelegate {
                            required property var modelData
                            width: ListView.view.width
                            height: 40
                            highlighted: win.page === modelData.id && !win.query.length
                            Material.roundedScale: Math.min(8, theme.radius)
                            onClicked: { win.page = modelData.id; win.searchText = "" }
                            ToolTip.visible: win.compact && hovered
                            ToolTip.text: modelData.title
                            contentItem: RowLayout {
                                spacing: 10
                                Rectangle {
                                    Layout.preferredWidth: 26
                                    Layout.preferredHeight: 26
                                    radius: Math.min(7, theme.radius)
                                    color: modelData.color
                                    Glyph {
                                        anchors.centerIn: parent
                                        glyph: modelData.icon
                                        color: "white"
                                        font.pixelSize: 13
                                    }
                                }
                                Text {
                                    visible: !win.compact
                                    text: modelData.title
                                    color: Style.text
                                    font.pixelSize: 14
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }

                    // Whether Hyprland can be reached, and the help.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        spacing: 6
                        Rectangle { width: 8; height: 8; radius: 4; color: backend.inHyprland ? Style.ok : Style.warn }
                        Text {
                            visible: !win.compact
                            Layout.fillWidth: true
                            text: backend.inHyprland ? qsTr("Connected to Hyprland") : qsTr("Hyprland isn't running: changes apply at next login")
                            color: Style.faint
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                        ToolButton {
                            visible: !win.compact
                            font.family: Style.icons
                            text: ""
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Keyboard shortcuts (?)")
                            onClicked: win.helpVisible = true
                        }
                    }
                }
            }

            // Content.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: win.gutter
                    Layout.rightMargin: win.gutter
                    Layout.topMargin: win.compact ? 14 : 24
                    Layout.bottomMargin: 12
                    spacing: 16
                    Text {
                        Layout.fillWidth: true
                        text: win.query.length ? qsTr("Results for “%1”").arg(win.searchText.trim())
                                               : (win.currentPage ? win.currentPage.title : "")
                        color: Style.text
                        font.pixelSize: win.compact ? 22 : 26
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    TextField {
                        id: compactSearch
                        visible: win.compact
                        Layout.preferredWidth: 220
                        placeholderText: qsTr("Search all settings")
                        selectByMouse: true
                        text: win.searchText
                        onTextChanged: win.searchText = text
                        Keys.onEscapePressed: text = ""
                    }
                }

                // Updated while open: this window is the old version.
                Rectangle {
                    visible: backend.outdated
                    Layout.fillWidth: true
                    Layout.leftMargin: win.gutter
                    Layout.rightMargin: win.gutter
                    Layout.bottomMargin: 12
                    implicitHeight: 52
                    radius: Math.min(8, theme.radius)
                    color: Qt.rgba(1, 0.62, 0.04, 0.12)
                    border.color: Qt.rgba(1, 0.62, 0.04, 0.5)
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        Notice {
                            Layout.fillWidth: true
                            glyph: "\uf021"
                            color: Style.warn
                            text: backend.dirty ? qsTr("A new version of Tweaks is installed. Save or revert, then reopen it.")
                                                : qsTr("A new version of Tweaks is installed. Reopen it to use the new version.")
                        }
                        Pill {
                            visible: !backend.dirty
                            text: qsTr("Reopen")
                            primary: true
                            onClicked: { backend.restart(); win.quitting = true; Qt.quit() }
                        }
                    }
                }

                // First save: say what will change on disk.
                Rectangle {
                    visible: backend.firstSave && backend.dirty
                    Layout.fillWidth: true
                    Layout.leftMargin: win.gutter
                    Layout.rightMargin: win.gutter
                    Layout.bottomMargin: 12
                    implicitHeight: firstNote.implicitHeight + 20
                    radius: Math.min(8, theme.radius)
                    color: Qt.rgba(0.04, 0.52, 1, 0.12)
                    border.color: Qt.rgba(0.04, 0.52, 1, 0.4)
                    Text {
                        id: firstNote
                        anchors.fill: parent
                        anchors.margins: 10
                        text: qsTr("Your first save adds one line to ~/.config/hypr/hyprland.lua so it loads ~/.config/hypr/tweaks.lua. A backup is kept, and nothing else you wrote is touched.")
                        color: Style.text
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                }

                // The Controls page scrolls its own list.
                ControlsPage {
                    id: controls
                    visible: win.page === "controls" && !win.query.length
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // Its rows decide their layout from the width they get, so
                    // their widest layout mustn't set the page's minimum.
                    Layout.minimumWidth: 0
                    Layout.leftMargin: win.gutter
                    Layout.rightMargin: win.gutter
                    Layout.bottomMargin: saveBar.visible ? 92 : 24
                    onRecordKey: (id, slot, description, current) => recorder.start(id, slot, description, current)
                    onPickGesture: (id, description, builtin, current) => gestureDialog.start(id, description, builtin, current)
                    onEditAction: id => actionDialog.startEdit(id, backend.actions.find(a => a.id === id).description)
                    onNewAction: actionDialog.startNew()
                }

                // Every other page, and search results.
                ScrollView {
                    id: scroller
                    visible: win.page !== "controls" || win.query.length > 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true

                    ColumnLayout {
                        width: scroller.availableWidth - 2 * win.gutter
                        x: win.gutter
                        spacing: 22

                        SettingsPage {
                            visible: !win.query.length && win.currentPage !== undefined && !win.currentPage.custom
                            Layout.fillWidth: true
                            pageData: win.currentPage
                        }
                        LockScreenPage {
                            visible: !win.query.length && win.page === "lock"
                            Layout.fillWidth: true
                        }
                        NetworkPage {
                            visible: !win.query.length && win.page === "network"
                            Layout.fillWidth: true
                        }
                        ExtrasPage {
                            visible: !win.query.length && ["dock", "startup", "advanced"].includes(win.page)
                            Layout.fillWidth: true
                            which: win.page
                            onPickApp: purpose => {
                                appPicker.purposeId = purpose
                                appPicker.start(purpose === "dock" ? qsTr("Add to the dock") : qsTr("Open at login"))
                            }
                        }

                        // Search: pages first, then settings from every page, then actions.
                        Card {
                            id: pageMatches
                            readonly property var matches: win.query.length
                                ? backend.pages.filter(p => win.matchesQuery(p.title + " " + (win.pageWords[p.id] || "")))
                                : []
                            visible: matches.length > 0
                            Layout.fillWidth: true
                            title: qsTr("Pages")
                            Repeater {
                                model: pageMatches.matches
                                delegate: ItemDelegate {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    height: 52
                                    onClicked: { win.page = modelData.id; win.searchText = "" }
                                    contentItem: RowLayout {
                                        spacing: 12
                                        Rectangle {
                                            Layout.preferredWidth: 26
                                            Layout.preferredHeight: 26
                                            radius: Math.min(7, theme.radius)
                                            color: modelData.color
                                            Glyph { anchors.centerIn: parent; glyph: modelData.icon; color: "white"; font.pixelSize: 13 }
                                        }
                                        Text { text: modelData.title; color: Style.text; font.pixelSize: 14; Layout.fillWidth: true }
                                        Glyph { glyph: "\uf054"; color: Style.faint }
                                    }
                                }
                            }
                        }
                        Card {
                            id: settingMatches
                            readonly property var matches: {
                                const out = []
                                if (!win.query.length)
                                    return out
                                for (const p of backend.pages)
                                    for (const s of p.sections)
                                        for (const r of s.settings)
                                            if (win.matchesQuery(r.label + " " + r.help + " " + r.id))
                                                out.push(r)
                                return out
                            }
                            visible: matches.length > 0
                            Layout.fillWidth: true
                            title: qsTr("Settings")
                            Repeater {
                                model: settingMatches.matches
                                delegate: SettingRow {
                                    required property var modelData
                                    required property int index
                                    setting: modelData
                                    last: index === settingMatches.matches.length - 1
                                }
                            }
                        }
                        Card {
                            id: actionMatches
                            readonly property var matches: win.query.length
                                ? backend.actions.filter(a => win.matchesQuery(a.description + " " + a.keys.join(" "))).slice(0, 40)
                                : []
                            visible: matches.length > 0
                            Layout.fillWidth: true
                            title: qsTr("Shortcuts and gestures")
                            Repeater {
                                model: actionMatches.matches
                                delegate: ActionRow {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    action: modelData
                                    onRecordKey: (id, slot, description, current) => recorder.start(id, slot, description, current)
                                    onPickGesture: (id, description, builtin, current) => gestureDialog.start(id, description, builtin, current)
                                    onEditAction: id => actionDialog.startEdit(id, modelData.description)
                                }
                            }
                        }
                        Text {
                            visible: win.query.length > 0 && !actionMatches.visible && !settingMatches.visible && !pageMatches.visible
                            text: qsTr("Nothing matches “%1”.").arg(win.searchText.trim())
                            color: Style.faint
                        }
                        Item { Layout.preferredHeight: saveBar.visible ? 96 : 24 }
                    }
                }
            }
        }

        // The save bar: shows up with the first change, like a game's
        // "apply" prompt, and says what happened after saving.
        Rectangle {
            id: saveBar
            visible: backend.dirty || backend.busy || backend.status.length > 0 || backend.error.length > 0
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.bottomMargin: 16
            anchors.rightMargin: win.gutter
            width: parent.width - win.sidebarWidth - 2 * win.gutter
            height: 64
            radius: Math.min(14, theme.radius)
            color: "#2c2c30"
            border.color: backend.error.length ? Style.danger : Style.line

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 10
                spacing: 8

                BusyIndicator { running: backend.busy; visible: backend.busy; Layout.preferredWidth: 32; Layout.preferredHeight: 32 }
                Glyph {
                    visible: !backend.busy && (backend.error.length > 0 || backend.status.length > 0)
                    glyph: backend.error.length ? "" : ""
                    color: backend.error.length ? Style.danger : Style.ok
                    font.pixelSize: 16
                }
                Text {
                    Layout.fillWidth: true
                    text: backend.error.length ? backend.error
                        : backend.status.length ? backend.status
                        : qsTr("You have changes that aren't live yet.")
                    color: backend.error.length ? Style.danger : Style.text
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                Button {
                    flat: true
                    visible: backend.canUndo && backend.dirty
                    text: qsTr("Undo")
                    onClicked: backend.undo()
                }
                Button {
                    flat: true
                    visible: backend.dirty
                    text: qsTr("Revert")
                    onClicked: backend.revert()
                }
                Button {
                    flat: true
                    visible: !backend.dirty && (backend.status.length > 0 || backend.error.length > 0)
                    text: qsTr("Dismiss")
                    onClicked: backend.clearStatus()
                }
                Pill {
                    visible: backend.dirty
                    enabled: !backend.busy
                    primary: true
                    text: qsTr("Save and apply")
                    onClicked: backend.save()
                }
            }
        }

        // Saying it worked, then getting out of the way.
        Timer {
            running: backend.status.length > 0 && !backend.error.length && !backend.dirty && !backend.busy
            interval: 4000
            onTriggered: backend.clearStatus()
        }
    }

    KeyRecorder { id: recorder }
    GestureDialog { id: gestureDialog }
    ActionDialog {
        id: actionDialog
        onCreated: (id, description) => recorder.start(id, 0, description, "")
    }
    AppPicker {
        id: appPicker
        property string purposeId
        onPicked: (desktopId, name) => {
            if (purposeId === "dock")
                backend.pin(desktopId)
            else
                backend.addStartup(backend.launchCommand(desktopId))
        }
    }

    Dialog {
        id: quitDialog
        modal: true
        anchors.centerIn: Overlay.overlay
        title: qsTr("Save your changes?")
        Material.roundedScale: Math.min(16, theme.radius)
        background: Rectangle {
            color: "#232326"
            radius: Math.min(16, theme.radius)
            border.color: Style.line
        }
        Label {
            text: qsTr("Some changes aren't live yet.")
            color: Style.dim
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Don't save"); flat: true; DialogButtonBox.buttonRole: DialogButtonBox.DestructiveRole }
            Button { text: qsTr("Cancel"); flat: true; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Save"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
            onAccepted: {
                backend.save()
                quitDialog.close()
                quitAfterSave.start()
            }
            onRejected: quitDialog.close()
            onClicked: button => {
                if (button.DialogButtonBox.buttonRole === DialogButtonBox.DestructiveRole) {
                    win.quitting = true
                    Qt.quit()
                }
            }
        }
    }
    // Quits once the save is done, unless it failed and there's something to read.
    Timer {
        id: quitAfterSave
        interval: 100
        repeat: true
        onTriggered: {
            if (backend.busy)
                return
            stop()
            if (!backend.error.length) {
                win.quitting = true
                Qt.quit()
            }
        }
    }

    // Every shortcut in the app.
    Popup {
        visible: win.helpVisible
        onClosed: win.helpVisible = false
        modal: true
        anchors.centerIn: Overlay.overlay
        padding: 24
        Material.roundedScale: Math.min(16, theme.radius)
        background: Rectangle {
            color: "#232326"
            radius: Math.min(16, theme.radius)
            border.color: Style.line
        }
        ColumnLayout {
            spacing: 10
            Text { text: qsTr("Shortcuts in Tweaks"); color: Style.text; font.pixelSize: 18; font.weight: Font.DemiBold }
            Repeater {
                model: [
                    ["CTRL + S", qsTr("Save and apply")],
                    ["CTRL + Z", qsTr("Undo")],
                    ["CTRL + SHIFT + Z", qsTr("Redo")],
                    ["CTRL + F", qsTr("Search all settings")],
                    ["CTRL + N", qsTr("New action")],
                    ["CTRL + R", qsTr("Read the desktop again")],
                    ["?", qsTr("Show this")],
                    ["Q", qsTr("Quit (asks if anything isn't saved)")]
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24
                    Item {
                        Layout.preferredWidth: 190
                        Layout.preferredHeight: 24
                        KeyCaps { keys: modelData[0] }
                    }
                    Text { text: modelData[1]; color: Style.dim }
                }
            }
        }
    }
}
