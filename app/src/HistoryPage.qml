// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.ride
import "format.js" as Format

Item {
    id: page

    property var stack
    property var detailComponent
    property var pop
    property int depth
    property bool more: true
    readonly property bool imperial: Ride.settings.imperial === true

    function load() {
        if (!more)
            return
        more = false
        Ride.call("GetRides", [rides.count, 10], function (list) {
            list.forEach(function (r) { rides.append({ "ride": r }) })
            more = list.length === 10
        })
    }

    function reload() {
        rides.clear()
        more = true
        load()
    }

    Component.onCompleted: load()

    ListModel {
        id: rides
        dynamicRoles: true
    }

    ListView {
        id: list
        anchors.fill: parent
        model: rides
        onAtYEndChanged: if (atYEnd) page.load()
        header: Item { width: 1; height: Dims.h(22) }
        footer: Item { width: 1; height: Dims.h(22) }

        delegate: MouseArea {
            width: list.width
            height: Dims.h(21)
            onClicked: page.stack.push(page.detailComponent, {
                "file": model.ride.file, "stack": page.stack, "list": page
            })
            Column {
                anchors.centerIn: parent
                width: Dims.w(78)
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    color: "#B8C2CC"
                    font.pixelSize: Dims.l(5.5)
                    text: model.ride.valid ? new Date(model.ride.start).toLocaleString(Qt.locale(), "ddd d MMM yyyy  H:mm")
                                           : model.ride.file
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    color: "white"
                    font.pixelSize: Dims.l(8)
                    font.weight: Font.DemiBold
                    text: model.ride.valid ? Format.distance(model.ride.distance, page.imperial) + " "
                                             + Format.distanceUnit(page.imperial) + "   "
                                             + Format.time(model.ride.timer)
                          //% "Damaged file"
                          : qsTrId("id-damaged")
                }
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: rides.count === 0 && !page.more
        color: "#B8C2CC"
        font.pixelSize: Dims.l(7)
        //% "No rides yet"
        text: qsTrId("id-no-rides")
    }

    PageHeader {
        //% "Rides"
        text: qsTrId("id-rides")
    }
}
