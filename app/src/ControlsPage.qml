// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

Item {
    id: page

    readonly property bool paused: Ride.state.state === "paused"
    signal finishWanted
    signal settingsWanted

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(9)
        color: page.paused ? "#FFD43B" : "white"
        font.pixelSize: Dims.l(7)
        font.weight: Font.DemiBold
        text: page.paused
              //% "Paused"
              ? qsTrId("id-paused") : Format.time(Ride.state.timer)
    }

    RoundButton {
        x: Dims.w(50) - width - Dims.w(4)
        y: Dims.h(24)
        width: Dims.l(36)
        color: page.paused ? "#1F8A4C" : "#B07A00"
        iconName: page.paused ? "ios-play" : "ios-pause"
        text: page.paused
              //% "Resume"
              ? qsTrId("id-resume")
              //% "Pause"
              : qsTrId("id-pause")
        onTriggered: Ride.call(page.paused ? "Resume" : "Pause")
    }
    RoundButton {
        x: Dims.w(50) + Dims.w(4)
        y: Dims.h(24)
        width: Dims.l(36)
        color: "#A52A2A"
        iconName: "ios-square"
        //% "Finish"
        text: qsTrId("id-finish")
        onTriggered: page.finishWanted()
    }
    RoundButton {
        x: Dims.w(50) - width - Dims.w(4)
        y: Dims.h(71)
        width: Dims.l(20)
        iconName: "ios-flag"
        enabled: !page.paused
        opacity: enabled ? 1 : 0.4
        onTriggered: Ride.call("Lap")
    }
    RoundButton {
        x: Dims.w(50) + Dims.w(4)
        y: Dims.h(71)
        width: Dims.l(20)
        iconName: "ios-settings"
        onTriggered: page.settingsWanted()
    }
}
