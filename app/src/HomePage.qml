// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

Item {
    id: page

    property var stack
    property var historyComponent
    property var settingsComponent
    readonly property var s: Ride.state
    property string error: ""

    // The sensors run while this page is looked at
    readonly property bool looking: Qt.application.active && stack.layers.length === 0 && Ride.connected
    onLookingChanged: Ride.call("Prepare", [looking])
    Component.onCompleted: if (looking) Ride.call("Prepare", [true])
    Component.onDestruction: Ride.call("Prepare", [false])

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(6)
        width: Dims.w(60)
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: Dims.l(5.8)
        color: page.s.fix ? "#3BD67F" : page.s.gnss === "failed" || page.s.gnss === "none" ? "#FF4D4D" : "#FFD43B"
        text: {
            if (!Ride.connected) {
                //% "Connecting"
                return qsTrId("id-connecting")
            }
            if (page.s.fix) {
                //% "Position to %1"
                return qsTrId("id-fix").arg(Format.near(page.s.accuracy, Ride.settings.imperial === true))
            }
            if (page.s.gnss === "none") {
                //% "No GPS"
                return qsTrId("id-no-gps")
            }
            if (page.s.gnss === "failed") {
                //% "No GNSS receiver"
                return qsTrId("id-gnss-failed")
            }
            //% "Looking for satellites"
            return qsTrId("id-searching") + (page.s.satellites > 0 ? " " + page.s.satellites : "")
        }
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(15)
        spacing: Dims.w(6)
        Text {
            color: page.s.hr > 0 ? "white" : "#7A8590"
            font.pixelSize: Dims.l(7)
            text: "♥ " + Format.bpm(page.s.hr)
        }
        Text {
            visible: page.s.battery >= 0
            color: page.s.battery < 20 ? "#FF922B" : "white"
            font.pixelSize: Dims.l(7)
            text: page.s.battery + " %"
        }
    }

    RoundButton {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: Dims.h(2)
        width: Dims.l(44)
        color: "#1F8A4C"
        iconName: "ios-bicycle"
        enabled: Ride.connected
        opacity: enabled ? 1 : 0.4
        onTriggered: Ride.call("Start", [], function (e) { page.error = e })
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(75)
        width: Dims.w(80)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: problem !== "" ? "#FF922B" : "#B8C2CC"
        font.pixelSize: Dims.l(problem !== "" && page.s.gnss !== "none" ? 5 : 4.2)
        text: problem !== "" ? problem : (page.s.source || "")
        readonly property string problem: {
            if (!Ride.connected)
                return Ride.problem
            if (page.error === "storage") {
                //% "No room for a ride"
                return qsTrId("id-no-room")
            }
            if (page.s.problem === "save") {
                //% "The ride could not be saved yet"
                return qsTrId("id-save-failed")
            }
            if (page.s.gnss === "none") {
                //% "This watch has no GPS for AsteroidOS"
                return qsTrId("id-no-gps-why")
            }
            return ""
        }
    }

    IconButton {
        x: Dims.w(22)
        y: Dims.h(80)
        width: Dims.l(15)
        iconName: "ios-list"
        onClicked: stack.push(historyComponent, { "stack": stack })
    }
    IconButton {
        x: Dims.w(63)
        y: Dims.h(80)
        width: Dims.l(15)
        iconName: "ios-settings"
        onClicked: stack.push(settingsComponent, { "stack": stack })
    }
}
