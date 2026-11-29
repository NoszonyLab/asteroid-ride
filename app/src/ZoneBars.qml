// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import "format.js" as Format

// The time in each heart rate zone
Column {
    id: bars

    property var times: []
    readonly property real most: Math.max(1, times[1] || 0, times[2] || 0, times[3] || 0, times[4] || 0, times[5] || 0)

    spacing: Dims.h(0.8)

    Repeater {
        model: 5
        Row {
            readonly property int zone: 5 - index
            readonly property real seconds: bars.times[zone] || 0
            spacing: Dims.w(2)

            Text {
                width: Dims.w(6)
                text: zone
                color: Format.zoneColors[zone]
                font.pixelSize: Dims.l(4.8)
                font.bold: true
            }
            Item {
                width: bars.width - Dims.w(24)
                height: Dims.h(5)
                anchors.verticalCenter: parent.verticalCenter
                Rectangle {
                    width: parent.width * seconds / bars.most
                    height: parent.height * 0.8
                    anchors.verticalCenter: parent.verticalCenter
                    color: Format.zoneColors[zone]
                    radius: height / 4
                }
            }
            Text {
                width: Dims.w(14)
                text: Format.time(seconds)
                color: "white"
                font.pixelSize: Dims.l(4.8)
                font.features: ({ "tnum": 1 })
                horizontalAlignment: Text.AlignRight
            }
        }
    }
}
