// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

// A number, what it is, and its unit
Column {
    id: field

    property string label
    property string value
    property string unit
    property real size: Dims.l(14)
    property color color: "white"

    width: Dims.w(40)

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: text !== ""
        text: field.label
        color: "#B8C2CC"
        font.pixelSize: Dims.l(5.2)
        textFormat: Text.PlainText
    }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Dims.w(1)
        Big {
            id: number
            text: field.value
            color: field.color
            font.pixelSize: field.size
        }
        Text {
            anchors.baseline: number.baseline
            visible: field.unit !== "" && field.value !== "–"
            text: field.unit
            color: "#B8C2CC"
            font.pixelSize: Math.max(Dims.l(5), field.size * 0.36)
            textFormat: Text.PlainText
        }
    }
}
