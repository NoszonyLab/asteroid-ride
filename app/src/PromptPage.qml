// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

// A question over everything else
Rectangle {
    id: prompt

    property string title
    property string text
    property string yesIcon: "ios-checkmark"
    property string noIcon: "ios-close"
    property string yesText
    property string noText
    property color yesColor: "#1F8A4C"
    property int holdFor: 0
    signal yes
    signal no

    anchors.fill: parent
    color: "#F0000000"

    MouseArea { anchors.fill: parent } // nothing gets through

    Column {
        anchors.centerIn: parent
        width: Dims.w(80)
        spacing: Dims.h(3)

        Text {
            width: parent.width
            text: prompt.title
            color: "white"
            font.pixelSize: Dims.l(8.5)
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: prompt.text
            color: "#D5DCE3"
            font.pixelSize: Dims.l(6)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Dims.w(10)
            RoundButton {
                width: Dims.l(26)
                iconName: prompt.noIcon
                text: prompt.noText
                onTriggered: prompt.no()
            }
            RoundButton {
                width: Dims.l(26)
                iconName: prompt.yesIcon
                text: prompt.yesText
                color: prompt.yesColor
                holdFor: prompt.holdFor
                onTriggered: prompt.yes()
            }
        }
    }
}
