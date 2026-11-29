// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

// Big enough for a thumb on a bumpy road. With `holdFor` it has to be held.
MouseArea {
    id: button

    property string iconName
    property string text
    property color color: "#2A3138"
    property int holdFor: 0
    signal triggered

    width: Dims.l(30)
    height: width + (label.visible ? label.height : 0)
    preventStealing: holdFor > 0

    onClicked: if (holdFor === 0) triggered()
    onPressed: if (holdFor > 0) hold.restart()
    onReleased: hold.stop()
    onCanceled: hold.stop()
    onContainsPressChanged: if (!containsPress) hold.stop()

    NumberAnimation {
        id: hold
        target: ring
        property: "width"
        from: disc.width * 0.3
        to: disc.width
        duration: button.holdFor
        onFinished: button.triggered()
        onStopped: ring.width = 0
    }

    Rectangle {
        id: disc
        width: parent.width
        height: width
        radius: width / 2
        color: button.color
        opacity: button.containsPress ? 0.75 : 1

        Rectangle {
            id: ring
            anchors.centerIn: parent
            width: 0
            height: width
            radius: width / 2
            color: "#66FFFFFF"
        }
        Icon {
            anchors.centerIn: parent
            width: parent.width * 0.58
            height: width
            name: button.iconName
        }
    }
    Text {
        id: label
        anchors.top: disc.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        visible: text !== ""
        text: button.text
        color: "white"
        font.pixelSize: Dims.l(5.5)
    }
}
