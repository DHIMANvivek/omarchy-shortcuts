import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."
import "ShapeUnlock.js" as ShapeUnlock

// Unlock by drawing a shape on the trackpad: record it three times, test it,
// switch it on. The password keeps working.
ColumnLayout {
    id: page
    objectName: "lockPage"
    spacing: 22

    readonly property var shape: backend.lockShape
    property var samples: []
    property string hint: qsTr("Click the box, then glide one finger to draw your shape (no need to hold the click) and lift to finish. On the lock screen you just glide, no click.")
    property color hintColor: Style.dim
    // Recording while there are fewer than three samples, or after "Record a new shape".
    property bool recording: !shape.recorded || samples.length > 0 && samples.length < 3
    readonly property bool ready: samples.length >= 3

    function drawn(points) {
        const stroke = ShapeUnlock.normalize(points)
        if (!stroke) {
            hint = qsTr("That was too small to be a shape. Draw it bigger.")
            hintColor = Style.warn
            return
        }
        // Testing a shape that's already saved, or the one being recorded.
        const templates = page.recording || page.ready ? page.samples : backend.savedShape()
        if (!page.recording) {
            const ok = templates.length && ShapeUnlock.nearest(stroke, templates) <= ShapeUnlock.thresholdFor(templates)
            hint = ok ? qsTr("✓ That would unlock your screen.") : qsTr("✗ That wouldn't unlock. Try your shape again.")
            hintColor = ok ? Style.ok : Style.danger
            return
        }
        if (samples.length > 0 && ShapeUnlock.distance(stroke, samples[0]) > 0.3) {
            hint = qsTr("That didn't look like your first one. Draw the same shape again.")
            hintColor = Style.warn
            return
        }
        samples = samples.concat([stroke])
        if (samples.length < 3) {
            hint = qsTr("Good. Draw it again (%1 of 3).").arg(samples.length + 1)
            hintColor = Style.dim
        } else {
            hint = qsTr("Recorded. Draw it once more to test it, then turn it on.")
            hintColor = Style.ok
            recording = false
        }
    }

    function startOver() {
        samples = []
        recording = true
        hint = qsTr("Click the box, then glide one finger to draw your shape (no need to hold the click) and lift to finish. On the lock screen you just glide, no click.")
        hintColor = Style.dim
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Unlock by drawing a shape")

        // Where things stand.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            spacing: 12
            Rectangle {
                width: 10; height: 10; radius: 5
                color: page.shape.on ? Style.ok : Style.faint
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Style.text
                font.pixelSize: 14
                text: page.shape.foreign ? qsTr("You already have your own copy of the lock screen, so Tweaks won't change it.")
                    : page.shape.on ? qsTr("On. Glide your shape on the touchpad at the lock screen to unlock; your password works too.")
                    : qsTr("Off. Your lock screen asks for your password, as Omarchy ships it.")
            }
            BusyIndicator { running: backend.lockBusy; visible: running; Layout.preferredWidth: 28; Layout.preferredHeight: 28 }
        }

        Notice {
            visible: page.shape.outdated === true
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            color: Style.warn
            text: qsTr("Omarchy updated its lock screen. Update your copy so you get its fixes.")
        }

        // The drawing area.
        Rectangle {
            id: padFrame
            objectName: "shapePad"
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.preferredHeight: 220
            radius: Math.min(12, theme.radius)
            color: Style.field
            enabled: !page.shape.foreign && !backend.lockBusy

            property var points: []

            Canvas {
                id: trail
                anchors.fill: parent
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    const pts = padFrame.points
                    if (pts.length < 2)
                        return
                    ctx.strokeStyle = theme.accent
                    ctx.lineWidth = 6
                    ctx.lineCap = "round"
                    ctx.lineJoin = "round"
                    ctx.beginPath()
                    ctx.moveTo(pts[0].x, pts[0].y)
                    for (let i = 1; i < pts.length; ++i)
                        ctx.lineTo(pts[i].x, pts[i].y)
                    ctx.stroke()
                }
            }
            // Nothing records until the box is clicked, so passing over it on the
            // way to a button, or scrolling, never counts as a shape. After the
            // click it draws like the lock screen: glide (no need to hold the
            // click), and a short pause ends the shape.
            property bool armed: false
            property bool finished: false
            border.color: armed ? theme.accent : Style.line
            border.width: armed ? 2 : 1

            function arm() {
                padFrame.armed = true
                padFrame.finished = false
                padFrame.points = []
                trail.requestPaint()
                idle.restart()
            }
            MouseArea {
                anchors.fill: parent
                hoverEnabled: padFrame.armed
                cursorShape: padFrame.armed ? Qt.CrossCursor : Qt.PointingHandCursor
                onPressed: if (!padFrame.armed) padFrame.arm()
                onPositionChanged: mouse => {
                    if (!padFrame.armed)
                        return
                    padFrame.points.push({ x: mouse.x, y: mouse.y })
                    trail.requestPaint()
                    pause.restart()
                    idle.stop()
                }
                onExited: if (padFrame.armed && padFrame.points.length > 1) pause.restart()
                // Scrolling over the box scrolls the page.
                onWheel: wheel => wheel.accepted = false
            }
            Timer {
                id: pause
                interval: 250
                onTriggered: {
                    if (!padFrame.armed)
                        return
                    // Resting before you start (right after the click) isn't a
                    // shape yet: keep waiting for one.
                    let length = 0
                    const pts = padFrame.points
                    for (let i = 1; i < pts.length; ++i)
                        length += Math.hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y)
                    if (length < 30) {
                        padFrame.points = []
                        trail.requestPaint()
                        idle.restart()
                        return
                    }
                    padFrame.armed = false
                    padFrame.finished = true
                    if (padFrame.points.length > 1)
                        page.drawn(padFrame.points)
                    fade.restart()
                }
            }
            // Clicked but never drawn: stop waiting after a while.
            Timer { id: idle; interval: 10000; onTriggered: padFrame.armed = false }
            Timer { id: fade; interval: 900; onTriggered: if (padFrame.finished) { padFrame.points = []; trail.requestPaint() } }

            // Dots where each recording starts, a quiet "you're on 2 of 3".
            Row {
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 12
                spacing: 6
                visible: page.recording || page.ready
                Repeater {
                    model: 3
                    delegate: Rectangle {
                        required property int index
                        width: 10; height: 10; radius: 5
                        color: index < page.samples.length ? theme.accent : Style.line
                    }
                }
            }
            Text {
                anchors.centerIn: parent
                visible: padFrame.points.length === 0
                text: padFrame.armed ? qsTr("Now glide your shape…")
                    : page.recording ? qsTr("Click here, then glide your shape") : qsTr("Click here, then glide to test")
                color: Style.faint
                font.pixelSize: 18
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            text: page.hint
            color: page.hintColor
            wrapMode: Text.WordWrap
        }

        // What to do next.
        Flow {
            Layout.fillWidth: true
            Layout.margins: 16
            spacing: 8
            Pill {
                visible: page.ready
                primary: true
                enabled: !backend.lockBusy && !page.shape.foreign
                text: page.shape.on ? qsTr("Save this new shape") : qsTr("Turn on shape unlock")
                onClicked: { backend.saveShape(page.samples, ShapeUnlock.thresholdFor(page.samples)); page.samples = [] }
            }
            Pill {
                visible: page.shape.on && page.samples.length === 0
                primary: true
                enabled: !backend.lockBusy
                text: qsTr("Lock now and try it")
                onClicked: backend.lockNow()
            }
            Pill {
                visible: page.shape.outdated === true
                outlined: true
                enabled: !backend.lockBusy
                text: qsTr("Update lock screen copy")
                onClicked: backend.refreshShape()
            }
            Pill {
                visible: page.shape.recorded || page.samples.length > 0
                outlined: true
                enabled: !backend.lockBusy
                text: qsTr("Record a new shape")
                onClicked: page.startOver()
            }
            Pill {
                visible: page.shape.installed === true
                outlined: true
                enabled: !backend.lockBusy
                text: qsTr("Turn off")
                onClicked: { backend.turnOffShape(); page.startOver() }
            }
        }

        Notice {
            visible: (backend.lockShape.message || "").length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 12
            glyph: ""
            color: Style.ok
            text: backend.lockShape.message || ""
        }
        Notice {
            visible: (backend.lockShape.error || "").length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 12
            color: Style.danger
            text: backend.lockShape.error || ""
        }
    }

    Card {
        Layout.fillWidth: true
        title: qsTr("Good to know")
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            spacing: 10
            Notice {
                Layout.fillWidth: true
                glyph: ""
                color: Style.dim
                text: qsTr("Your password always unlocks too. After 15 wrong shapes, only your password works until you use it.")
            }
            Notice {
                Layout.fillWidth: true
                glyph: "\uf070"
                color: Style.dim
                text: qsTr("Nothing on the lock screen shows there's a shape: no trail, no hint, no message when one is wrong. It looks like Omarchy's usual lock.")
            }
            Notice {
                Layout.fillWidth: true
                glyph: ""
                color: Style.dim
                text: qsTr("Anyone who sees you draw it can copy it. Draw it where others can't watch, or pick a shape that's hard to guess, like a letter with a twist.")
            }
            Notice {
                Layout.fillWidth: true
                glyph: ""
                color: Style.dim
                text: qsTr("Tweaks uses your own copy of Omarchy's lock screen. When Omarchy updates its lock screen, this page offers to update your copy.")
            }
            Notice {
                Layout.fillWidth: true
                glyph: ""
                color: Style.dim
                text: qsTr("If the lock screen ever misbehaves: press Ctrl+Alt+F2, log in, and run “omarchy plugin remove %1 --yes” to get Omarchy's own lock back.")
                      .arg((page.shape.copyDir || "").split("/").pop() || "your-name.lock")
            }
        }
    }
}
