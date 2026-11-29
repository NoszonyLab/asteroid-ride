// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

Item {
    id: page

    property var stack
    property var valueComponent
    property var screensComponent
    property var pop
    property int depth
    readonly property var v: Ride.settings
    readonly property bool imperial: v.imperial === true

    function ask(title, value, from, to, step, unit, done) {
        stack.push(valueComponent, { "title": title, "value": value, "from": from, "to": to, "step": step,
                                     "unit": unit, "done": done })
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.height
        Column {
            id: column
            width: parent.width

            Item { width: 1; height: Dims.h(22) }

            LabeledSwitch {
                width: parent.width
                height: Dims.h(18)
                //% "Auto-pause"
                text: qsTrId("id-auto-pause")
                checked: page.v.autoPause === true
                onClicked: Ride.set("autoPause", checked)
            }
            SettingItem {
                //% "Pause below"
                title: qsTrId("id-pause-below")
                value: Format.speed((page.v.autoPauseKmh || 0) / 3.6, page.imperial) + " "
                       + Format.speedUnit(page.imperial)
                onClicked: page.ask(qsTrId("id-pause-below"), page.v.autoPauseKmh, 2, 10, 1, "km/h",
                                    function (x) { Ride.set("autoPauseKmh", x) })
            }
            SettingItem {
                //% "Maximum heart rate"
                title: qsTrId("id-max-hr")
                value: page.v.maxHr || ""
                onClicked: page.ask(qsTrId("id-max-hr"), page.v.maxHr, 120, 230, 1, "bpm",
                                    function (x) { Ride.set("maxHr", x) })
            }
            Repeater {
                model: 5
                SettingItem {
                    readonly property int limit: page.v.zones ? page.v.zones[index] : 0
                    //% "Zone %1 from"
                    title: qsTrId("id-zone-from").arg(index + 1)
                    value: limit
                    onClicked: page.ask(title, limit,
                                        index > 0 ? page.v.zones[index - 1] + 1 : 40,
                                        index < 4 ? page.v.zones[index + 1] - 1 : 240, 1, "bpm",
                                        function (x) {
                        var zones = page.v.zones.slice()
                        zones[index] = x
                        Ride.set("zones", zones)
                    })
                }
            }
            LabeledSwitch {
                width: parent.width
                height: Dims.h(18)
                //% "Miles and feet"
                text: qsTrId("id-imperial")
                checked: page.imperial
                onClicked: Ride.set("imperial", checked)
            }
            SettingItem {
                //% "Screens"
                title: qsTrId("id-screens")
                value: "›"
                onClicked: page.stack.push(page.screensComponent, {})
            }
            Item { width: 1; height: Dims.h(22) }
        }
    }

    PageHeader {
        //% "Settings"
        text: qsTrId("id-settings")
    }
}
