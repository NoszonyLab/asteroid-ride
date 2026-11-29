// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

// A number to set
Item {
    id: page

    property string title
    property real value
    property real from
    property real to
    property real step: 1
    property string unit
    property var done
    property var pop
    property int depth

    function change(by) {
        value = Math.max(from, Math.min(to, value + by * step))
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(14)
        width: Dims.w(70)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: "#B8C2CC"
        font.pixelSize: Dims.l(6)
        text: page.title
    }
    Field {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Dims.h(6)
        value: page.value
        unit: page.unit
        size: Dims.l(22)
    }
    Repeater {
        model: [{ by: -1, icon: "ios-remove" }, { by: 1, icon: "ios-add" }]
        RoundButton {
            x: Dims.w(index === 0 ? 12 : 64)
            y: Dims.h(57)
            width: Dims.l(24)
            iconName: modelData.icon
            onPressed: page.change(modelData.by)
            onPressAndHold: repeat.start()
            Timer {
                id: repeat
                interval: 70
                repeat: true
                running: false
                onTriggered: parent.containsPress ? page.change(modelData.by) : stop()
            }
        }
    }
    RoundButton {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(70)
        width: Dims.l(22)
        color: "#1F8A4C"
        iconName: "ios-checkmark"
        onTriggered: {
            page.done(page.value)
            page.pop()
        }
    }
}
