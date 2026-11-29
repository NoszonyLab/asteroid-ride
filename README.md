# asteroid-ride

A cycling computer for AsteroidOS watches with GNSS, a heart rate sensor and a
barometer: it records rides into FIT files.

| Directory | What it is |
|---|---|
| `core/` | a ride as a function of its events: filters, totals, laps, journal, FIT, GPX; C++ without dependencies |
| `daemon/` | `rided`: sensors, recording and history, `org.asteroidos.Ride` on the session bus |
| `powerd/` | `ride-powerd`: holds a wake lock for `rided`, as root and with nothing else to do |
| `app/` | the QML application, a client of `rided` |
| `tools/map/` | makes a map package on a PC |

## In a ride

Swipe between the screens; the controls are to the left of the first one. The
lower button is a lap. A swipe from the left border asks whether to leave; the
ride is recorded without the application, too, and when the launcher ends it.
On the track a tap changes between the whole ride and close, a long press
between north and heading up.

The launcher takes the lower button's key, F20. An application that overrides
system gestures gets a swipe of nine exact touch points instead, which no finger
makes; `app/src/backbutton.cpp` recognises it. During a ride it is a lap, in
the pages behind the first it goes back.

## Files

Rides are in `~/Rides`, one `YYYYMMDD-HHMMSS.fit` each, and a `.gpx` next to it
when exported:

    rsync -av ceres@<watch>:Rides/ rides/

A ride that is being recorded is a journal in `~/.local/share/asteroid-ride`,
written to every second and synced every ten. After a crash `rided` goes on with
it, after ten minutes or another boot it makes the FIT file of it.

Settings are in `~/.config/asteroid-ride/settings.ini`.

## Maps

Optional: every `.mbtiles` file with PNG tiles in `~/Maps` is shown under the
track. To make one, with podman, of an extract from https://download.geofabrik.de
for a square of 30 km or the surroundings of a route:

    tools/map/make-map.sh extract.osm.pbf poznan.mbtiles --center 52.41,16.93 --size 30
    tools/map/make-map.sh extract.osm.pbf tour.mbtiles --gpx tour.gpx --corridor 3
    scp poznan.mbtiles ceres@<watch>:Maps/

Without zoom 16 (`--zooms 12-15`) a package has less than half the size; the
tiles of the last zoom are enlarged then.

With `mapUrl=https://server/{z}/{x}/{y}.png` in the settings, tiles that no
package has are downloaded as they are looked at, and kept. The server learns
where the watch is.

Map data © OpenStreetMap contributors, ODbL.

## Altitude and grade

Height differences come from the barometer, the height above the sea from GNSS:
a Kalman filter estimates the offset between them as a random walk of 10 m in an
hour, and takes the error of GNSS altitude, which lasts about a minute, as one
measurement in two minutes. That is a time constant of some ten minutes. The
climb follows that offset with another half an hour, so that it loses the
weather without gaining the errors of GNSS. Jumps that no road has at the
current speed are taken out. Rises count from 2 m, 8 m without a barometer.

The grade is the slope of a line through the last 80 m, at most 30 s. There is
none below 5.4 km/h, in the first 20 m, or without a barometer.

## Power

Only a ride, or the first page with the display on, runs the sensors. The wake
lock is a lease of 90 s that `rided` renews; it ends when `rided` does, and by a
timeout in the kernel if `ride-powerd` is gone as well.

With the display off the launcher ends applications after five seconds. During
a ride this one stays and shows time, speed and heart rate as the ambient
screen, updated once a minute, if ambient mode is on.

## Building

    cmake -S . -B build -DSTANDALONE=ON && cmake --build build && ctest --test-dir build

`STANDALONE` is for a PC with
[qml-asteroid](https://github.com/AsteroidOS/qml-asteroid). `rided --replay`
takes the sensors from a journal; `ride-tool sim` makes one up.
