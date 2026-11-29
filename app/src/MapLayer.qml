// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.ride

// The tiles around a place that is in the middle of the item, north up
Item {
    id: map

    property real lat
    property real lon
    property real zoom
    property real radius: 280 // px around the middle that can be seen

    readonly property int tileZoom: Math.max(Maps.minZoom, Math.min(Maps.maxZoom + 2, Math.round(zoom)))
    readonly property real size: 256 * Math.pow(2, zoom - tileZoom)
    readonly property bool shown: Maps.available && zoom >= Maps.minZoom - 1
    readonly property int count: shown ? Math.ceil(2 * radius / size) + 1 : 0
    readonly property real cx: (lon / 360 + 0.5) * Math.pow(2, tileZoom)
    readonly property real cy: {
        var s = Math.sin(lat * Math.PI / 180)
        return (0.5 - Math.log((1 + s) / (1 - s)) / (4 * Math.PI)) * Math.pow(2, tileZoom)
    }
    readonly property int firstX: Math.floor(cx - count / 2 + 0.5)
    readonly property int firstY: Math.floor(cy - count / 2 + 0.5)

    function wrap(i, first) {
        return first + ((i - first) % count + count) % count
    }

    // Each image keeps its tile until that is out of sight
    Repeater {
        model: map.count * map.count
        Image {
            readonly property int tx: map.wrap(index % map.count, map.firstX)
            readonly property int ty: map.wrap(Math.floor(index / map.count), map.firstY)
            readonly property real dx: (tx - map.cx) * map.size
            readonly property real dy: (ty - map.cy) * map.size
            readonly property bool near: {
                var nx = Math.max(dx, Math.min(0, dx + width)), ny = Math.max(dy, Math.min(0, dy + height))
                return nx * nx + ny * ny < map.radius * map.radius
            }
            x: map.width / 2 + dx
            y: map.height / 2 + dy
            width: map.size
            height: map.size
            visible: near
            source: near ? "image://map/" + map.tileZoom + "/" + tx + "/" + ty : ""
            asynchronous: true
            cache: false
            smooth: true
        }
    }
}
