// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

// One screen of numbers
Loader {
    id: page

    property string screen
    readonly property var s: Ride.state
    readonly property bool imperial: Ride.settings.imperial === true
    readonly property color zoneColor: s.zone > 0 ? Format.zoneColors[s.zone] : "white"
    property date now: new Date()

    Connections {
        target: Ride
        enabled: page.active
        function onStateChanged() { page.now = new Date() }
    }

    sourceComponent: ({ "main": main, "heart": heart, "climb": climb, "lap": lap, "averages": averages,
                        "clock": clock })[screen]

    Component {
        id: main
        Item {
            Rectangle {
                anchors.fill: parent
                anchors.margins: Dims.l(0.6)
                visible: page.s.zone > 0
                color: "transparent"
                radius: width / 2
                border.width: Dims.l(2.2)
                border.color: page.zoneColor
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(6)
                color: "#B8C2CC"
                font.pixelSize: Dims.l(6.5)
                text: Format.clock(page.now)
            }
            Big {
                id: speed
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(9)
                font.pixelSize: Dims.l(33)
                text: Format.speed(page.s.speed, page.imperial)
                color: page.s.fix ? "white" : "#7A8590"
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(45)
                color: "#B8C2CC"
                font.pixelSize: Dims.l(5)
                text: page.s.fix ? Format.speedUnit(page.imperial)
                      //% "No position"
                      : qsTrId("id-no-position")
            }
            Field {
                x: Dims.w(8)
                y: Dims.h(52)
                width: Dims.w(42)
                value: Format.distance(page.s.distance, page.imperial)
                unit: Format.distanceUnit(page.imperial)
                size: Dims.l(13)
            }
            Field {
                x: Dims.w(50)
                y: Dims.h(52)
                width: Dims.w(42)
                value: Format.time(page.s.timer)
                size: Dims.l(13)
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(69)
                spacing: Dims.w(2)
                Icon {
                    width: Dims.l(9)
                    height: width
                    anchors.verticalCenter: parent.verticalCenter
                    name: "ios-heart"
                    color: page.s.hr > 0 ? page.zoneColor : "#7A8590"
                }
                Big {
                    text: Format.bpm(page.s.hr)
                    color: page.zoneColor
                    font.pixelSize: Dims.l(16)
                }
            }
        }
    }

    Component {
        id: heart
        Item {
            Big {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(1)
                font.pixelSize: Dims.l(26)
                color: page.zoneColor
                text: Format.bpm(page.s.hr)
            }
            Field {
                x: Dims.w(8)
                y: Dims.h(33)
                width: Dims.w(42)
                //% "Average"
                label: qsTrId("id-average")
                value: Format.bpm(page.s.avgHr)
                size: Dims.l(10)
            }
            Field {
                x: Dims.w(50)
                y: Dims.h(33)
                width: Dims.w(42)
                //% "Maximum"
                label: qsTrId("id-maximum")
                value: Format.bpm(page.s.maxHr)
                size: Dims.l(10)
            }
            ZoneBars {
                x: Dims.w(17)
                y: Dims.h(53)
                width: Dims.w(64)
                times: page.s.zoneTime || []
            }
        }
    }

    Component {
        id: climb
        Item {
            Field {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(6)
                width: Dims.w(70)
                //% "Grade"
                label: qsTrId("id-grade")
                value: Format.grade(page.s.grade)
                unit: "%"
                size: Dims.l(24)
            }
            Field {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(42)
                width: Dims.w(70)
                //% "Altitude"
                label: qsTrId("id-altitude")
                value: Format.height(page.s.altitude, page.imperial)
                unit: Format.heightUnit(page.imperial)
                size: Dims.l(14)
            }
            Field {
                x: Dims.w(10)
                y: Dims.h(67)
                //% "Ascent"
                label: qsTrId("id-ascent")
                value: Format.height(page.s.ascent, page.imperial)
                unit: Format.heightUnit(page.imperial)
                size: Dims.l(11.5)
            }
            Field {
                x: Dims.w(50)
                y: Dims.h(67)
                //% "Descent"
                label: qsTrId("id-descent")
                value: Format.height(page.s.descent, page.imperial)
                unit: Format.heightUnit(page.imperial)
                size: Dims.l(11.5)
            }
        }
    }

    Component {
        id: lap
        Item {
            readonly property var l: page.s.lap || ({})
            readonly property var last: page.s.lastLap
            Field {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(6)
                width: Dims.w(70)
                //% "Lap %1"
                label: qsTrId("id-lap").arg(l.number || 1)
                value: Format.time(l.timer)
                size: Dims.l(24)
            }
            Field {
                x: Dims.w(8)
                y: Dims.h(42)
                width: Dims.w(42)
                value: Format.distance(l.distance, page.imperial)
                unit: Format.distanceUnit(page.imperial)
                size: Dims.l(12.5)
            }
            Field {
                x: Dims.w(50)
                y: Dims.h(42)
                width: Dims.w(42)
                value: Format.speed(l.avgSpeed, page.imperial)
                unit: Format.speedUnit(page.imperial)
                size: Dims.l(12.5)
            }
            Field {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(58)
                value: "♥ " + Format.bpm(l.avgHr)
                size: Dims.l(10)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(75)
                width: Dims.w(64)
                visible: last !== undefined
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: "#B8C2CC"
                font.pixelSize: Dims.l(5.5)
                text: last === undefined ? ""
                      //% "Last lap %1"
                      : qsTrId("id-last-lap").arg(Format.time(last.timer)) + "\n"
                        + Format.speed(last.avgSpeed, page.imperial) + " " + Format.speedUnit(page.imperial)
            }
        }
    }

    Component {
        id: averages
        Item {
            Field {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(8)
                width: Dims.w(70)
                //% "Average"
                label: qsTrId("id-average")
                value: Format.speed(page.s.avgSpeed, page.imperial)
                unit: Format.speedUnit(page.imperial)
                size: Dims.l(22)
            }
            Field {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(41)
                width: Dims.w(70)
                //% "Maximum"
                label: qsTrId("id-maximum")
                value: Format.speed(page.s.maxSpeed, page.imperial)
                unit: Format.speedUnit(page.imperial)
                size: Dims.l(15)
            }
            Field {
                x: Dims.w(8)
                y: Dims.h(65)
                width: Dims.w(42)
                //% "Moving"
                label: qsTrId("id-moving")
                value: Format.time(page.s.moving)
                size: Dims.l(11)
            }
            Field {
                x: Dims.w(50)
                y: Dims.h(65)
                width: Dims.w(42)
                //% "Elapsed"
                label: qsTrId("id-elapsed")
                value: Format.time(page.s.elapsed)
                size: Dims.l(11)
            }
        }
    }

    Component {
        id: clock
        Item {
            Big {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(16)
                font.pixelSize: Dims.l(32)
                text: Format.clock(page.now)
            }
            Field {
                x: Dims.w(8)
                y: Dims.h(56)
                width: Dims.w(42)
                //% "Battery"
                label: qsTrId("id-battery")
                value: page.s.battery >= 0 ? page.s.battery : Format.none
                unit: "%"
                size: Dims.l(13)
            }
            Field {
                x: Dims.w(50)
                y: Dims.h(56)
                width: Dims.w(42)
                //% "Position"
                label: qsTrId("id-position")
                value: page.s.fix ? Format.near(page.s.accuracy, page.imperial) : Format.none
                size: Dims.l(13)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(79)
                color: "#B8C2CC"
                font.pixelSize: Dims.l(5.5)
                visible: page.s.satellites > 0
                //% "%1 of %2 satellites"
                text: qsTrId("id-satellites").arg(page.s.used).arg(page.s.satellites)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(86)
                width: Dims.w(50)
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                color: "#7A8590"
                font.pixelSize: Dims.l(4.5)
                text: page.s.source || ""
            }
        }
    }
}
