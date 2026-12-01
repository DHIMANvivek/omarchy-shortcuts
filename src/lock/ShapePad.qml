import QtQuick

// Added to the lock screen by Tweaks. Nothing shows: the lock looks like any
// other, so someone who doesn't know there's a shape has nothing to go on.
// Gliding a finger on the touchpad draws, no click needed; each movement
// between two pauses (finger down, draw, finger up) is one shape. A click
// still puts the cursor in the password field.
Item {
    id: pad
    signal drawn(var points)
    signal tapped()
    signal moved()

    // A shape takes a moment to draw; a hand wandering for longer isn't one.
    readonly property int pauseMs: 250
    readonly property int longestMs: 3000
    property var points: []
    property double startedAt: 0

    function add(x, y) {
        const now = Date.now()
        if (pad.points.length === 0)
            pad.startedAt = now
        pad.points.push({ x: x, y: y })
        if (pad.points.length > 600)
            pad.points.shift()
        pause.restart()
    }

    function finish() {
        const drawn = pad.points
        const took = Date.now() - pad.startedAt - pad.pauseMs
        pad.points = []
        let length = 0
        for (let i = 1; i < drawn.length; ++i)
            length += Math.hypot(drawn[i].x - drawn[i - 1].x, drawn[i].y - drawn[i - 1].y)
        if (length >= 60 && took <= pad.longestMs)
            pad.drawn(drawn)
    }

    Timer {
        id: pause
        interval: pad.pauseMs
        onTriggered: pad.finish()
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onPositionChanged: function(mouse) {
            pad.moved()
            pad.add(mouse.x, mouse.y)
        }
        onClicked: pad.tapped()
    }
}
