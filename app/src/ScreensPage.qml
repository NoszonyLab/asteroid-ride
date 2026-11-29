// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride

// Which screens there are in a ride, in which order: tap for yes or no, the
// arrow for further up.
Item {
    id: page

    property var pop
    property int depth
    readonly property var shown: Ride.settings.screens || []
    readonly property var rows: shown.concat((Ride.settings.allScreens || []).filter(function (s) {
        return shown.indexOf(s) < 0
    }))

    function name(screen) {
        switch (screen) {
        //% "Speed"
        case "main": return qsTrId("id-screen-main")
        //% "Heart rate"
        case "heart": return qsTrId("id-screen-heart")
        //% "Climb"
        case "climb": return qsTrId("id-screen-climb")
        //% "Track"
        case "track": return qsTrId("id-screen-track")
        //% "Lap"
        case "lap": return qsTrId("id-screen-lap")
        //% "Averages"
        case "averages": return qsTrId("id-screen-averages")
        //% "Clock"
        case "clock": return qsTrId("id-screen-clock")
        }
        return screen
    }

    function toggle(screen) {
        var s = shown.slice(), i = s.indexOf(screen)
        if (i < 0)
            s.push(screen)
        else if (s.length > 1)
            s.splice(i, 1)
        Ride.set("screens", s)
    }

    function up(i) {
        var s = shown.slice()
        s.splice(i - 1, 0, s.splice(i, 1)[0])
        Ride.set("screens", s)
    }

    ListView {
        id: list
        anchors.fill: parent
        model: page.rows
        header: Item { width: 1; height: Dims.h(22) }
        footer: Item { width: 1; height: Dims.h(22) }
        delegate: Item {
            readonly property bool on: index < page.shown.length
            width: list.width
            height: Dims.h(17)
            IconButton {
                x: Dims.w(12)
                anchors.verticalCenter: parent.verticalCenter
                width: Dims.l(12)
                iconName: on ? "ios-checkmark-circle" : "ios-radio-button-off"
                opacity: on ? 1 : 0.5
                onClicked: page.toggle(modelData)
            }
            Text {
                x: Dims.w(28)
                anchors.verticalCenter: parent.verticalCenter
                color: on ? "white" : "#7A8590"
                font.pixelSize: Dims.l(7)
                text: page.name(modelData)
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.toggle(modelData)
                }
            }
            IconButton {
                x: Dims.w(76)
                anchors.verticalCenter: parent.verticalCenter
                width: Dims.l(12)
                visible: on && index > 0
                iconName: "ios-arrow-round-up"
                onClicked: page.up(index)
            }
        }
    }

    PageHeader {
        text: qsTrId("id-screens")
    }
}
