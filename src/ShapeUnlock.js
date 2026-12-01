.pragma library

// Shape unlock: compares a shape drawn on the trackpad with the ones recorded
// in Tweaks. Shared by Tweaks (recording and testing) and the lock screen copy
// Tweaks installs (unlocking), so both judge a shape the same way.
//
// A stroke is resampled to evenly spaced points, scaled by its larger side so
// it keeps its proportions, and centered. Two strokes compare by the average
// distance between their points. Direction counts: a V drawn right to left,
// or upside down, is a different shape.

var POINTS = 48
// Shorter than this, in pixels, is a click, not a shape.
var MIN_LENGTH = 60

function pathLength(points) {
    var length = 0
    for (var i = 1; i < points.length; ++i)
        length += Math.hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y)
    return length
}

function resample(points, count) {
    var interval = pathLength(points) / (count - 1)
    var out = [{ x: points[0].x, y: points[0].y }]
    var carried = 0
    var pts = points.map(function(p) { return { x: p.x, y: p.y } })
    for (var i = 1; i < pts.length; ++i) {
        var d = Math.hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y)
        if (carried + d >= interval && d > 0) {
            var t = (interval - carried) / d
            var q = { x: pts[i - 1].x + t * (pts[i].x - pts[i - 1].x), y: pts[i - 1].y + t * (pts[i].y - pts[i - 1].y) }
            out.push(q)
            pts.splice(i, 0, q)
            carried = 0
        } else {
            carried += d
        }
    }
    while (out.length < count)
        out.push({ x: pts[pts.length - 1].x, y: pts[pts.length - 1].y })
    return out.slice(0, count)
}

// Points as [{x, y}] in any units -> [[x, y], ...] ready to compare, or null
// when it's too small to be a shape.
function normalize(points) {
    if (!points || points.length < 2 || pathLength(points) < MIN_LENGTH)
        return null
    var pts = resample(points, POINTS)
    var minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity, cx = 0, cy = 0
    for (var i = 0; i < pts.length; ++i) {
        minX = Math.min(minX, pts[i].x); maxX = Math.max(maxX, pts[i].x)
        minY = Math.min(minY, pts[i].y); maxY = Math.max(maxY, pts[i].y)
        cx += pts[i].x; cy += pts[i].y
    }
    var size = Math.max(maxX - minX, maxY - minY)
    if (size <= 0)
        return null
    cx /= pts.length
    cy /= pts.length
    return pts.map(function(p) { return [(p.x - cx) / size, (p.y - cy) / size] })
}

function distance(a, b) {
    if (!a || !b || a.length !== b.length)
        return Infinity
    var sum = 0
    for (var i = 0; i < a.length; ++i)
        sum += Math.hypot(a[i][0] - b[i][0], a[i][1] - b[i][1])
    return sum / a.length
}

// How close a normalized stroke comes to the nearest recorded one.
function nearest(stroke, templates) {
    var best = Infinity
    for (var i = 0; i < (templates || []).length; ++i)
        best = Math.min(best, distance(stroke, templates[i]))
    return best
}

// The tolerance for a set of recordings: a little looser than they were with
// each other, within bounds that keep other shapes out.
function thresholdFor(templates) {
    var widest = 0
    for (var i = 0; i < templates.length; ++i)
        for (var j = i + 1; j < templates.length; ++j)
            widest = Math.max(widest, distance(templates[i], templates[j]))
    return Math.min(0.2, Math.max(0.1, widest * 1.6))
}

// Raw points from a drawing -> does it match.
function matches(points, templates, threshold) {
    var stroke = normalize(points)
    return stroke !== null && nearest(stroke, templates) <= threshold
}
