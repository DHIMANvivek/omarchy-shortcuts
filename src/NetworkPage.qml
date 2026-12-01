import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// Wi-Fi on and off, joining networks, and the personal hotspot.
ColumnLayout {
    id: page
    spacing: 22

    readonly property var net: backend.network
    readonly property bool busy: net.busy === true
    readonly property var hotspot: net.hotspot || ({})
    property bool hotspotEdited: false

    // Fresh whenever the page shows, and every few seconds while it's open.
    onVisibleChanged: if (visible) backend.refreshNetwork(false)
    Timer {
        running: page.visible && !page.busy
        interval: 8000
        repeat: true
        onTriggered: backend.refreshNetwork(false)
    }
    Connections {
        target: backend
        function onNetworkChanged() {
            if (!page.hotspotEdited) {
                hotspotName.text = page.hotspot.ssid || ""
                hotspotPassword.text = page.hotspot.password || ""
                page.band = page.hotspot.band || ""
            }
        }
    }
    property string band: ""

    function bars(signal) {
        return signal >= 75 ? "▂▄▆█" : signal >= 50 ? "▂▄▆" : signal >= 25 ? "▂▄" : "▂"
    }

    // Wi-Fi.
    Card {
        Layout.fillWidth: true
        title: qsTr("Wi-Fi")

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            spacing: 12
            Glyph { glyph: ""; color: page.net.wifi ? theme.accent : Style.faint; font.pixelSize: 18 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text { text: qsTr("Wi-Fi"); color: Style.text; font.pixelSize: 15 }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Style.faint
                    font.pixelSize: 12
                    text: !page.net.available ? qsTr("No Wi-Fi card found.")
                        : !page.net.wifi ? qsTr("Off")
                        : page.net.hotspotOn ? qsTr("Busy sharing your hotspot. Turn the hotspot off to join a network.")
                        : page.net.ssid ? qsTr("Connected to %1").arg(page.net.ssid)
                        : qsTr("On, not connected")
                }
            }
            BusyIndicator { running: page.busy; visible: running; Layout.preferredWidth: 28; Layout.preferredHeight: 28 }
            Pill {
                visible: !!page.net.ssid && !page.net.hotspotOn
                outlined: true
                text: qsTr("Disconnect")
                enabled: !page.busy
                onClicked: backend.disconnectWifi()
            }
            Switch {
                checked: page.net.wifi === true
                enabled: !page.busy && page.net.available === true
                onToggled: backend.setWifi(checked)
            }
        }

        // Nearby networks.
        Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; height: 1; color: Style.line; visible: list.count > 0 }
        Repeater {
            id: list
            model: page.net.wifi && !page.net.hotspotOn ? (page.net.networks || []) : []
            delegate: ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                height: 48
                enabled: !page.busy
                onClicked: {
                    if (modelData.inUse)
                        return
                    if (modelData.known || !modelData.secure)
                        backend.joinNetwork(modelData.ssid, "")
                    else
                        passwordDialog.ask(modelData.ssid)
                }
                contentItem: RowLayout {
                    spacing: 12
                    Text {
                        text: page.bars(modelData.signal)
                        color: modelData.inUse ? theme.accent : Style.dim
                        font.pixelSize: 13
                        Layout.preferredWidth: 40
                    }
                    Text {
                        text: modelData.ssid
                        color: Style.text
                        font.pixelSize: 14
                        font.weight: modelData.inUse ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: modelData.inUse || modelData.known
                        text: modelData.inUse ? qsTr("Connected") : qsTr("Saved")
                        color: modelData.inUse ? Style.ok : Style.faint
                        font.pixelSize: 12
                    }
                    Glyph { visible: modelData.secure; glyph: ""; color: Style.faint; font.pixelSize: 12 }
                    ToolButton {
                        visible: modelData.known
                        font.family: Style.icons
                        text: ""
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Forget this network")
                        onClicked: backend.forgetNetwork(modelData.ssid)
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 8
            visible: page.net.wifi === true && !page.net.hotspotOn
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                visible: list.count === 0
                text: page.busy ? qsTr("Looking for networks…") : qsTr("No networks found.")
                color: Style.faint
            }
            Item { Layout.fillWidth: list.count > 0 }
            Pill {
                outlined: true
                enabled: !page.busy
                text: qsTr("Scan again")
                onClicked: backend.refreshNetwork(true)
            }
        }
    }

    // Personal hotspot.
    Card {
        Layout.fillWidth: true
        title: qsTr("Personal hotspot")
        note: page.net.wired ? qsTr("Shares this laptop's wired connection. While it's on, the Wi-Fi card can't join another network.")
                             : qsTr("Shares this laptop's connection. While it's on, the Wi-Fi card can't join another network, so share a wired or phone connection.")

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            spacing: 12
            Glyph { glyph: ""; color: page.net.hotspotOn ? Style.ok : Style.faint; font.pixelSize: 18 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text { text: qsTr("Hotspot"); color: Style.text; font.pixelSize: 15 }
                Text {
                    color: Style.faint
                    font.pixelSize: 12
                    text: page.net.hotspotOn ? qsTr("On: others can join “%1”").arg(page.net.hotspotSsid)
                        : page.hotspot.saved ? qsTr("Off") : qsTr("Set a name and password below to start it")
                }
            }
            Item { Layout.fillWidth: true }
            Switch {
                checked: page.net.hotspotOn === true
                enabled: !page.busy && page.net.available === true && (page.hotspot.saved === true || checked)
                onToggled: backend.setHotspot(checked)
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; height: 1; color: Style.line }

        GridLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            columns: 2
            columnSpacing: 16
            rowSpacing: 10
            Text { text: qsTr("Name"); color: Style.text }
            TextField {
                id: hotspotName
                Layout.fillWidth: true
                placeholderText: qsTr("What others see")
                onTextEdited: page.hotspotEdited = true
            }
            Text { text: qsTr("Password"); color: Style.text }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: hotspotPassword
                    Layout.fillWidth: true
                    echoMode: showPassword.checked ? TextInput.Normal : TextInput.Password
                    placeholderText: qsTr("At least 8 characters")
                    onTextEdited: page.hotspotEdited = true
                }
                ToolButton {
                    id: showPassword
                    checkable: true
                    font.family: Style.icons
                    text: checked ? "" : ""
                    ToolTip.visible: hovered
                    ToolTip.text: checked ? qsTr("Hide password") : qsTr("Show password")
                }
            }
            Text { text: qsTr("Band"); color: Style.text }
            Row {
                spacing: 4
                Repeater {
                    model: [{ v: "", t: qsTr("Auto") }, { v: "bg", t: qsTr("2.4 GHz (reaches further)") }, { v: "a", t: qsTr("5 GHz (faster)") }]
                    delegate: Pill {
                        required property var modelData
                        text: modelData.t
                        selected: page.band === modelData.v
                        outlined: true
                        onClicked: { page.band = modelData.v; page.hotspotEdited = true }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.topMargin: 0
            Text {
                Layout.fillWidth: true
                visible: hotspotPassword.text.length > 0 && hotspotPassword.text.length < 8
                text: qsTr("The password needs at least 8 characters.")
                color: Style.warn
                font.pixelSize: 12
            }
            Item { Layout.fillWidth: true }
            Pill {
                outlined: true
                visible: page.hotspot.saved === true
                enabled: !page.busy
                text: qsTr("Show QR code")
                onClicked: qrDialog.show(page.hotspot.ssid || "", page.hotspot.password || "")
            }
            Pill {
                primary: true
                enabled: !page.busy && hotspotName.text.trim().length > 0 && hotspotPassword.text.length >= 8
                text: page.net.hotspotOn ? qsTr("Save and restart hotspot") : qsTr("Save and start hotspot")
                onClicked: {
                    backend.saveHotspot(hotspotName.text, hotspotPassword.text, page.band)
                    page.hotspotEdited = false
                }
            }
        }
    }

    Notice {
        visible: (page.net.message || "").length > 0
        Layout.fillWidth: true
        glyph: ""
        color: Style.ok
        text: page.net.message || ""
    }
    Notice {
        visible: (page.net.error || "").length > 0
        Layout.fillWidth: true
        color: Style.danger
        text: page.net.error || ""
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Switch quickly")
        Text {
            Layout.fillWidth: true
            Layout.margins: 16
            wrapMode: Text.WordWrap
            color: Style.dim
            text: qsTr("“Toggle Wi-Fi” and “Toggle hotspot” are on the Controls page: give them a shortcut or a trackpad gesture.")
        }
    }

    // A code phones scan with their camera to join the hotspot.
    Dialog {
        id: qrDialog
        objectName: "qrDialog"
        property string ssid
        property string password
        property string image
        modal: true
        parent: Overlay.overlay
        anchors.centerIn: parent
        padding: 24
        Material.roundedScale: Math.min(16, theme.radius)
        background: Rectangle { color: "#232326"; radius: Math.min(16, theme.radius); border.color: Style.line }

        function show(name, pass) {
            ssid = name
            password = pass
            image = backend.wifiQr(name, pass)
            if (image.length)
                open()
        }

        contentItem: ColumnLayout {
            spacing: 14
            Text {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Join “%1”").arg(qrDialog.ssid)
                color: Style.text
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }
            // A white frame, so the code scans whatever the theme.
            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 300
                Layout.preferredHeight: 300
                color: "white"
                radius: Math.min(12, theme.radius)
                Image {
                    anchors.fill: parent
                    anchors.margins: 12
                    source: qrDialog.image
                    fillMode: Image.PreserveAspectFit
                    smooth: false
                }
            }
            Text {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 300
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Point your phone's camera at the code, then tap to join. No typing.")
                color: Style.dim
            }
            Notice {
                visible: page.hotspotEdited
                Layout.preferredWidth: 300
                color: Style.warn
                text: qsTr("This is the saved hotspot. Save your changes to get a code for them.")
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Pill { text: qsTr("Done"); primary: true; onClicked: qrDialog.close() }
            }
        }
    }

    // Asks for the password of a network you haven't joined before.
    Dialog {
        id: passwordDialog
        property string ssid
        modal: true
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(440, (parent ? parent.width : 440) - 48)
        padding: 24
        Material.roundedScale: Math.min(16, theme.radius)
        background: Rectangle { color: "#232326"; radius: Math.min(16, theme.radius); border.color: Style.line }

        function ask(name) {
            ssid = name
            joinPassword.text = ""
            open()
            joinPassword.forceActiveFocus()
        }

        contentItem: ColumnLayout {
            spacing: 14
            Text { text: qsTr("Join “%1”").arg(passwordDialog.ssid); color: Style.text; font.pixelSize: 18; font.weight: Font.DemiBold }
            TextField {
                id: joinPassword
                Layout.fillWidth: true
                echoMode: TextInput.Password
                placeholderText: qsTr("Wi-Fi password")
                onAccepted: join.clicked()
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Pill { text: qsTr("Cancel"); onClicked: passwordDialog.close() }
                Pill {
                    id: join
                    primary: true
                    enabled: joinPassword.text.length > 0
                    text: qsTr("Join")
                    onClicked: { backend.joinNetwork(passwordDialog.ssid, joinPassword.text); passwordDialog.close() }
                }
            }
        }
    }
}
