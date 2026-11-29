// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

Item {
    id: page

    property bool current: false
    readonly property var s: Ride.state
    readonly property bool imperial: Ride.settings.imperial === true
    readonly property bool headingUp: Ride.settings.headingUp === true
    readonly property real heading: headingUp && Format.known(s.course) ? s.course : 0
    // 0 shows the whole ride
    property real zoom: 0
    readonly property real fitted: { track.count; s.lat; s.lon; return Math.min(17, track.fit(Dims.l(66))) }
    readonly property real shown: zoom > 0 ? zoom : fitted
    property real fetchedAt: -1000

    function fetch() {
        if (!current || !s.fix || Math.abs(s.distance - fetchedAt) < 15)
            return
        fetchedAt = s.distance
        var from = track.count
        Ride.call("GetTrack", [from], function (t) {
            if (t.count !== undefined && !track.append(t, from)) {
                track.clear()
                Ride.call("GetTrack", [0], function (all) { track.append(all, 0) })
            }
        })
    }

    function zoomBy(step) {
        zoom = Math.max(9, Math.min(18, Math.round(shown) + step))
    }

    onCurrentChanged: fetch()
    Component.onCompleted: fetch()
    Connections {
        target: Ride
        enabled: page.current
        function onStateChanged() { page.fetch() }
    }

    // The part that turns, around the position
    Item {
        id: turning
        width: parent.width * 1.5
        height: width
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2 + (page.headingUp ? Dims.h(12) : 0)
        rotation: -page.heading
        visible: page.s.lat !== undefined

        MapLayer {
            anchors.fill: parent
            lat: page.s.lat || 0
            lon: page.s.lon || 0
            zoom: page.shown
            radius: page.width / 2 + (page.headingUp ? Dims.h(12) : 0)
        }

        TrackItem {
            id: track
            anchors.fill: parent
            lat: page.s.lat || 0
            lon: page.s.lon || 0
            zoom: page.shown
            lineWidth: Dims.l(1.6)
            color: "#FF4DF0"
        }

        // The start
        Rectangle {
            readonly property real d: page.s.startDistance || 0
            readonly property real b: (page.s.startBearing || 0) * Math.PI / 180
            readonly property real scale_: 256 * Math.pow(2, page.shown)
                                           / (40075017 * Math.cos((page.s.lat || 0) * Math.PI / 180))
            visible: page.s.startDistance !== undefined
            width: Dims.l(6)
            height: width
            radius: width / 2
            color: "#3BD67F"
            border.color: "black"
            border.width: 2
            x: parent.width / 2 + Math.sin(b) * d * scale_ - width / 2
            y: parent.height / 2 - Math.cos(b) * d * scale_ - height / 2
        }
    }

    // The position, and where it goes
    Item {
        x: page.width / 2
        y: page.height / 2 + (page.headingUp ? Dims.h(12) : 0)
        rotation: Format.known(page.s.course) ? page.s.course - page.heading : 0
        opacity: page.s.fix ? 1 : 0.4
        Canvas {
            anchors.centerIn: parent
            width: Dims.l(10)
            height: width
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.fillStyle = "white"
                c.strokeStyle = "black"
                c.lineWidth = width / 12
                c.beginPath()
                c.moveTo(width * 0.5, height * 0.05)
                c.lineTo(width * 0.9, height * 0.95)
                c.lineTo(width * 0.5, height * 0.72)
                c.lineTo(width * 0.1, height * 0.95)
                c.closePath()
                c.fill()
                c.stroke()
            }
        }
    }

    // Where the start is, on the rim
    Item {
        anchors.fill: parent
        visible: page.s.startDistance > 30
        rotation: (page.s.startBearing || 0) - page.heading
        Canvas {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Dims.h(0.5)
            width: Dims.l(8)
            height: Dims.l(6)
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.fillStyle = "#3BD67F"
                c.beginPath()
                c.moveTo(width / 2, 0)
                c.lineTo(width, height)
                c.lineTo(width / 2, height * 0.7)
                c.lineTo(0, height)
                c.fill()
            }
        }
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(8)
        width: toStart.width + Dims.w(6)
        height: toStart.height
        radius: height / 2
        color: "#B0000000"
        visible: toStart.text !== ""
        Text {
            id: toStart
            anchors.centerIn: parent
            color: "#3BD67F"
            font.pixelSize: Dims.l(7)
            font.weight: Font.DemiBold
            text: page.s.startDistance === undefined ? "" : Format.near(page.s.startDistance, page.imperial)
        }
    }

    Text {
        anchors.centerIn: parent
        visible: page.s.lat === undefined
        color: "#B8C2CC"
        font.pixelSize: Dims.l(7)
        text: qsTrId("id-no-position")
    }

    PinchHandler {
        target: null
        property real before: 15
        onActiveChanged: if (active) before = page.shown
        onActiveScaleChanged: if (active) page.zoom = Math.max(9, Math.min(18, before + Math.log2(activeScale)))
    }

    // Whole ride or close; north or heading
    MouseArea {
        anchors.centerIn: parent
        width: Dims.w(50)
        height: Dims.h(50)
        onClicked: page.zoom = page.zoom > 0 ? 0 : 15
        onPressAndHold: Ride.set("headingUp", !page.headingUp)
    }
    IconButton {
        x: Dims.w(24)
        y: Dims.h(79)
        width: Dims.l(14)
        iconName: "ios-remove-circle-outline"
        onClicked: page.zoomBy(-1)
    }
    IconButton {
        x: Dims.w(62)
        y: Dims.h(79)
        width: Dims.l(14)
        iconName: "ios-add-circle-outline"
        onClicked: page.zoomBy(1)
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(91)
        width: attribution.width + Dims.w(2)
        height: attribution.height
        color: "#A0000000"
        visible: Maps.available && page.shown >= Maps.minZoom - 1
        Text {
            id: attribution
            anchors.centerIn: parent
            color: "#D5DCE3"
            font.pixelSize: Dims.l(3.2)
            text: Maps.attribution
        }
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(82)
        color: "#B8C2CC"
        font.pixelSize: Dims.l(5)
        //% "N"
        text: page.headingUp ? "▲" : qsTrId("id-north")
    }
}
