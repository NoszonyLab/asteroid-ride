// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window
import org.asteroid.controls
import org.asteroid.ride

Application {
    id: app

    readonly property bool riding: Ride.connected ? Ride.state.state !== "idle" && Ride.state.state !== undefined
                                                  : wasRiding
    property bool wasRiding: false
    readonly property bool displayOn: Ride.state.displayOn !== false
    property bool finishing: false
    onRidingChanged: {
        wasRiding = riding
        if (!riding && finishing && Ride.state.lastRide)
            Qt.callLater(function () {
                layers.push(detailPage, { "file": Ride.state.lastRide, "stack": layers, "list": null })
            })
        finishing = false
    }

    centerColor: "#1F8A4C"
    outerColor: "#03140A"
    topIndicVisible: false
    leftIndicVisible: false

    // Black, and the mesh behind it does not move
    Rectangle {
        anchors.fill: parent
        color: "black"
    }
    Component.onCompleted: {
        for (var i = 0; i < children.length; i++)
            if (children[i].animated !== undefined) {
                children[i].animated = false
                children[i].visible = false
            }
    }

    // During a ride, and in the pages behind the first, the swipe from the left
    // border and the lower button are the application's.
    readonly property bool ownGestures: riding || layers.layers.length > 0
    onOwnGesturesChanged: setOverridesSystemGestures(ownGestures)

    Connections {
        target: BackButton
        function onPressed() {
            if (layers.layers.length > 0)
                layers.popAnim()
            else if (app.riding && layers.firstPageItem.prompt !== "")
                layers.firstPageItem.prompt = ""
            else if (Ride.state.state === "recording")
                layers.firstPageItem.lapPressed()
        }
    }

    // The launcher ends the application five seconds after the display went
    // off. During a ride it stays, to be there as the ambient screen and when
    // the display is on again.
    Connections {
        target: app.Window.window
        function onClosing(close) {
            if (app.riding && !app.displayOn)
                close.accepted = false
        }
    }

    Component { id: valuePage; ValuePage {} }
    Component { id: screensPage; ScreensPage {} }
    Component { id: detailPage; RideDetailPage {} }
    Component { id: historyPage; HistoryPage { detailComponent: detailPage } }
    Component {
        id: settingsPage
        SettingsPage {
            valueComponent: valuePage
            screensComponent: screensPage
        }
    }
    Component {
        id: homePage
        HomePage {
            stack: layers
            historyComponent: historyPage
            settingsComponent: settingsPage
        }
    }
    Component {
        id: ridePage
        RidePage {
            stack: layers
            settingsComponent: settingsPage
            onFinishing: app.finishing = true
        }
    }

    LayerStack {
        id: layers
        win: null
        firstPage: app.riding ? ridePage : homePage
    }

    Loader {
        anchors.fill: parent
        z: 100
        active: app.riding && !app.displayOn
        sourceComponent: Ambient {}
    }
}
