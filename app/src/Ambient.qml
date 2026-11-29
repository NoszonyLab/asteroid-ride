// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

// A ride while the display is off and the launcher shows this once a minute,
// on the minute: the daemon sends its state three seconds before.
Rectangle {
    id: ambient

    readonly property bool imperial: Ride.settings.imperial === true
    property date now: new Date()
    property real dx: 0
    property real dy: 0

    anchors.fill: parent
    color: "black"

    Connections {
        target: Ride
        function onStateChanged() {
            ambient.now = new Date(Date.now() + 5000)
            // Against burn-in
            ambient.dx = (Math.random() - 0.5) * Dims.w(6)
            ambient.dy = (Math.random() - 0.5) * Dims.h(6)
        }
    }

    Column {
        x: (parent.width - width) / 2 + ambient.dx
        y: (parent.height - height) / 2 + ambient.dy
        opacity: 0.6

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Format.clock(ambient.now)
            color: "white"
            font.pixelSize: Dims.l(22)
            font.weight: Font.Light
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Dims.w(6)
            Text {
                text: Format.speed(Ride.state.speed, ambient.imperial) + " " + Format.speedUnit(ambient.imperial)
                color: "white"
                font.pixelSize: Dims.l(8)
            }
            Text {
                text: "♥ " + Format.bpm(Ride.state.hr)
                color: "white"
                font.pixelSize: Dims.l(8)
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Format.distance(Ride.state.distance, ambient.imperial) + " " + Format.distanceUnit(ambient.imperial)
                  + (Ride.state.state === "paused" ? "  ❚❚" : "")
            color: "white"
            font.pixelSize: Dims.l(8)
        }
    }
}
