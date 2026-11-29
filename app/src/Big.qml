// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

// A number to read at a glance
Text {
    color: "white"
    font.pixelSize: Dims.l(20)
    font.weight: Font.DemiBold
    font.features: ({ "tnum": 1 })
    horizontalAlignment: Text.AlignHCenter
    textFormat: Text.PlainText
}
