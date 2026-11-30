# asteroid-ride

A cycling computer for [AsteroidOS](https://asteroidos.org) watches. It records rides into FIT files.

| Ride | Heart rate | Climb | Map |
|---|---|---|---|
| ![Speed, distance, time and heart rate](docs/main.png) | ![Heart rate zones](docs/heart.png) | ![Grade and altitude](docs/climb.png) | ![Track on a map](docs/map.png) |

- speed, distance, time, heart rate with zones, altitude, climb and grade, laps
- the track, with the way back to the start, over offline OpenStreetMap maps
- auto-pause, laps from the watch's lower button
- FIT and GPX files on the watch
- recording goes on when the app is closed, and survives a crash

## Requirements

- AsteroidOS on a watch with GNSS on D-Bus as `org.fresh.Gnss`, and a heart rate sensor and a barometer
  in sensorfw.
- Qt 6.

## Install

Build the package as described below and install it on the watch:

```sh
opkg install asteroid-ride_*.ipk
```

## Use

Open **Ride** and start once it says it has a position. Swipe between the screens; the controls are to the
left of the first one. The lower button starts a lap, and in the pages goes back.

Rides are in `~/Rides`:

```sh
rsync -av ceres@<watch>:Rides/ rides/
```

## Maps

Maps are optional. A package of an area of 30 km, for a computer with podman and an
[extract](https://download.geofabrik.de) of OpenStreetMap:

```sh
tools/map/make-map.sh extract.osm.pbf poznan.mbtiles --center 52.41,16.93 --size 30
scp poznan.mbtiles ceres@<watch>:Maps/
```

For the surroundings of a route use `--gpx route.gpx --corridor 3`. Map data © OpenStreetMap contributors,
ODbL.

## How it works

`rided` records: it reads GNSS, heart rate and the barometer, and holds a wake lock through a small root
helper for as long as it records. The app only shows what it is told. Grade and climb come from the
barometer, GNSS keeps it from drifting. Details are in [`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md).

## Build

Add `layer/` to `bblayers.conf` of an AsteroidOS build and run:

```sh
bitbake asteroid-ride
```

The recipe builds the last commit on `main`. The package is in `tmp/deploy/ipk/`.

To run the tests on a computer with
[qml-asteroid](https://github.com/AsteroidOS/qml-asteroid):

```sh
cmake -S . -B build -DSTANDALONE=ON && cmake --build build && ctest --test-dir build
```

## License

GPL-3.0-or-later, see [`LICENSE.md`](LICENSE.md).
