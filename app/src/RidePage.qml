// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.utils
import org.asteroid.ride
import "format.js" as Format

// The screens of a ride, the controls in front of them
Item {
    id: page

    property var stack
    property var settingsComponent
    property string prompt: ""
    // Text: settings that leave it alone do not rebuild the screens
    readonly property string screens: (Ride.settings.screens || ["main"]).join(" ")
    signal finishing
    property alias currentIndex: view.currentIndex

    ListView {
        id: view
        anchors.fill: parent
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        highlightMoveDuration: 150
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 1
        model: ("controls " + page.screens).split(" ")
        onModelChanged: currentIndex = 1

        delegate: Item {
            id: cell
            clip: true // the track turns in more than its screen
            required property string modelData
            required property int index
            readonly property bool isCurrent: ListView.isCurrentItem
            width: view.width
            height: view.height

            Loader {
                anchors.fill: parent
                active: cell.modelData === "controls"
                sourceComponent: ControlsPage {
                    onFinishWanted: page.prompt = "finish"
                    onSettingsWanted: page.stack.push(page.settingsComponent, { "stack": page.stack })
                }
            }
            Loader {
                anchors.fill: parent
                active: cell.modelData === "track"
                sourceComponent: TrackPage { current: cell.isCurrent && Qt.application.active }
            }
            DataPages {
                anchors.fill: parent
                active: cell.modelData !== "controls" && cell.modelData !== "track"
                screen: cell.modelData
            }
        }
        Component.onCompleted: positionViewAtIndex(1, ListView.Beginning)
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(95)
        spacing: Dims.w(1.4)
        Repeater {
            model: view.count
            Rectangle {
                width: Dims.l(1.6)
                height: width
                radius: width / 2
                color: index === view.currentIndex ? "white" : "#5A656F"
            }
        }
    }

    // Why the numbers stand still, or that something is wrong
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(1.5)
        width: banner.width + Dims.w(6)
        height: banner.height
        radius: height / 2
        visible: banner.text !== "" && view.currentIndex > 0
        color: Ride.state.problem ? "#A52A2A" : "#B07A00"
        Text {
            id: banner
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: Dims.l(5)
            text: {
                if (!Ride.connected)
                    return qsTrId("id-connecting")
                if (Ride.state.problem === "write") {
                    //% "Not saved: no room"
                    return qsTrId("id-write-failed")
                }
                if (Ride.state.problem === "power") {
                    //% "May fall asleep"
                    return qsTrId("id-power-failed")
                }
                if (Ride.state.state === "paused")
                    return qsTrId("id-paused")
                if (Ride.state.autoPaused) {
                    //% "Auto-pause"
                    return qsTrId("id-auto-paused")
                }
                return ""
            }
        }
    }

    // A lap, for a few seconds
    function lapPressed() {
        Ride.call("Lap", [], function () { lapShown.restart() })
    }
    Timer {
        id: lapShown
        interval: 5000
    }
    Rectangle {
        anchors.fill: parent
        visible: lapShown.running && Ride.state.lastLap !== undefined
        color: "black"
        Field {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Dims.h(20)
            width: Dims.w(80)
            label: qsTrId("id-lap").arg(Ride.state.lap ? Ride.state.lap.number - 1 : 1)
            value: Format.time(Ride.state.lastLap ? Ride.state.lastLap.timer : 0)
            size: Dims.l(28)
        }
        Field {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Dims.h(62)
            width: Dims.w(80)
            value: Format.speed(Ride.state.lastLap ? Ride.state.lastLap.avgSpeed : 0, Ride.settings.imperial === true)
            unit: Format.speedUnit(Ride.settings.imperial === true)
            size: Dims.l(16)
        }
        MouseArea {
            anchors.fill: parent
            onClicked: lapShown.stop()
        }
    }

    // From the left border, where the launcher would end the application
    BorderGestureArea {
        anchors.fill: parent
        acceptsRight: true
        onGestureFinished: (gesture) => { if (progress > 0.15) page.prompt = "leave" }
    }

    Loader {
        anchors.fill: parent
        active: page.prompt === "leave"
        sourceComponent: PromptPage {
            //% "Leave?"
            title: qsTrId("id-leave")
            //% "The ride is still recorded."
            text: qsTrId("id-leave-hint")
            yesIcon: "ios-log-out"
            noIcon: "ios-bicycle"
            onYes: Qt.quit()
            onNo: page.prompt = ""
        }
    }
    Loader {
        anchors.fill: parent
        active: page.prompt === "finish"
        sourceComponent: PromptPage {
            //% "Finish the ride?"
            title: qsTrId("id-finish-ride")
            text: Format.distance(Ride.state.distance, Ride.settings.imperial === true) + " "
                  + Format.distanceUnit(Ride.settings.imperial === true) + "   " + Format.time(Ride.state.timer)
            yesIcon: "ios-checkmark"
            noIcon: "ios-undo"
            //% "Save"
            yesText: qsTrId("id-save")
            //% "Back"
            noText: qsTrId("id-back")
            onYes: {
                page.finishing()
                Ride.call("Finish")
            }
            onNo: page.prompt = ""
            RoundButton {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(80)
                width: Dims.l(15)
                iconName: "ios-trash"
                color: "#A52A2A"
                onTriggered: page.prompt = "discard"
            }
        }
    }
    Loader {
        anchors.fill: parent
        active: page.prompt === "discard"
        sourceComponent: PromptPage {
            //% "Throw it away?"
            title: qsTrId("id-discard")
            //% "Hold to delete the ride."
            text: qsTrId("id-discard-hint")
            yesIcon: "ios-trash"
            noIcon: "ios-undo"
            yesColor: "#A52A2A"
            holdFor: 1200
            onYes: Ride.call("Discard")
            onNo: page.prompt = ""
        }
    }
}
