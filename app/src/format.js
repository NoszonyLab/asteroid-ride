.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later

var none = "–"

function known(v) {
    return v !== undefined && v !== null && !isNaN(v)
}

function speed(v, imperial) {
    return known(v) ? (v * (imperial ? 2.2369363 : 3.6)).toFixed(1) : none
}

function speedUnit(imperial) {
    return imperial ? "mph" : "km/h"
}

function distance(m, imperial) {
    if (!known(m))
        return none
    var d = m / (imperial ? 1609.344 : 1000)
    return d.toFixed(d < 100 ? 2 : 1)
}

function distanceUnit(imperial) {
    return imperial ? "mi" : "km"
}

// Short ones in metres or feet, with the unit
function near(m, imperial) {
    if (!known(m))
        return none
    if (imperial)
        return m < 300 ? Math.round(m * 3.28084) + " ft" : (m / 1609.344).toFixed(m < 16000 ? 1 : 0) + " mi"
    return m < 1000 ? Math.round(m) + " m" : (m / 1000).toFixed(m < 100000 ? 1 : 0) + " km"
}

function height(m, imperial) {
    return known(m) ? Math.round(m * (imperial ? 3.28084 : 1)).toString() : none
}

function heightUnit(imperial) {
    return imperial ? "ft" : "m"
}

function grade(g) {
    if (!known(g))
        return none
    var text = Math.abs(g).toFixed(Math.abs(g) < 10 ? 1 : 0)
    return (g <= -0.05 ? "−" : "") + text
}

function time(s) {
    if (!known(s))
        return none
    s = Math.floor(s)
    var h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, rest = s % 60
    return (h > 0 ? h + ":" + (m < 10 ? "0" : "") : "") + m + ":" + (rest < 10 ? "0" : "") + rest
}

function clock(date) {
    var m = date.getMinutes()
    return date.getHours() + ":" + (m < 10 ? "0" : "") + m
}

function bpm(v) {
    return v > 0 ? v.toString() : none
}

var zoneColors = ["#9AA5B1", "#5AB0FF", "#3BD67F", "#FFD43B", "#FF922B", "#FF4D4D"]
