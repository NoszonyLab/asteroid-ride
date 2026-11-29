// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

Item {
    id: page

    property var stack
    property var list
    property string file
    property var pop
    property int depth
    property var r: ({})
    property string gpx: ""
    readonly property bool imperial: Ride.settings.imperial === true

    Component.onCompleted: Ride.call("GetRide", [file], function (x) { r = x })

    Flickable {
        anchors.fill: parent
        contentHeight: column.height

        Column {
            id: column
            width: parent.width
            spacing: Dims.h(3)

            Item { width: 1; height: Dims.h(18) }

            Field {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Dims.w(80)
                label: page.r.start ? new Date(page.r.start).toLocaleString(Qt.locale(), "d MMM yyyy  H:mm") : ""
                value: Format.distance(page.r.distance, page.imperial)
                unit: Format.distanceUnit(page.imperial)
                size: Dims.l(20)
            }

            Grid {
                anchors.horizontalCenter: parent.horizontalCenter
                columns: 2
                rowSpacing: Dims.h(2)
                Repeater {
                    model: [
                        [qsTrId("id-moving"), Format.time(page.r.moving), ""],
                        [qsTrId("id-elapsed"), Format.time(page.r.elapsed), ""],
                        [qsTrId("id-average"), Format.speed(page.r.avgSpeed, page.imperial), Format.speedUnit(page.imperial)],
                        [qsTrId("id-maximum"), Format.speed(page.r.maxSpeed, page.imperial), Format.speedUnit(page.imperial)],
                        [qsTrId("id-ascent"), Format.height(page.r.ascent, page.imperial), Format.heightUnit(page.imperial)],
                        [qsTrId("id-descent"), Format.height(page.r.descent, page.imperial), Format.heightUnit(page.imperial)],
                        ["♥ " + qsTrId("id-average"), Format.bpm(page.r.avgHr), ""],
                        ["♥ " + qsTrId("id-maximum"), Format.bpm(page.r.maxHr), ""]
                    ]
                    Field {
                        width: Dims.w(42)
                        label: modelData[0]
                        value: modelData[1]
                        unit: modelData[2]
                        size: Dims.l(10)
                    }
                }
            }

            Canvas {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Dims.w(76)
                height: Dims.h(20)
                property var heights: page.r.heights || []
                visible: heights.filter(Format.known).length > 2
                onHeightsChanged: requestPaint()
                onPaint: {
                    var h = heights.filter(Format.known), c = getContext("2d")
                    c.reset()
                    if (h.length < 3)
                        return
                    var low = Math.min.apply(null, h), high = Math.max(low + 20, Math.max.apply(null, h))
                    c.fillStyle = "#2F6F9F"
                    c.beginPath()
                    c.moveTo(0, height)
                    for (var i = 0; i < h.length; i++)
                        c.lineTo(width * i / (h.length - 1), height - (h[i] - low) / (high - low) * height * 0.9)
                    c.lineTo(width, height)
                    c.fill()
                }
            }

            ZoneBars {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Dims.w(70)
                visible: page.r.avgHr > 0
                times: page.r.zoneTime || []
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Dims.w(12)
                RoundButton {
                    width: Dims.l(22)
                    iconName: page.gpx !== "" || page.r.gpx ? "ios-checkmark" : "ios-share"
                    text: "GPX"
                    onTriggered: Ride.call("ExportGpx", [page.file], function (path) { page.gpx = path })
                }
                RoundButton {
                    width: Dims.l(22)
                    iconName: "ios-trash"
                    color: "#A52A2A"
                    holdFor: 1200
                    //% "Hold"
                    text: qsTrId("id-hold")
                    onTriggered: Ride.call("DeleteRide", [page.file], function () {
                        if (page.list)
                            page.list.reload()
                        page.pop()
                    })
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Dims.w(70)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WrapAnywhere
                color: "#B8C2CC"
                font.pixelSize: Dims.l(4.5)
                text: page.gpx !== "" ? page.gpx : page.file
            }
            Item { width: 1; height: Dims.h(22) }
        }
    }
}
