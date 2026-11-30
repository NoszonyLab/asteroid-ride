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

- AsteroidOS. Without a position the ride has time, and heart rate and climb where there are sensors.
- For speed, distance and the track: a source of positions, see [below](#gps).
- For heart rate and its zones: a heart rate sensor in sensorfw. Optional.
- For climb to metres, and for the grade: a barometer in sensorfw. Optional; without it the climb is a rough one
  from GPS.
- Qt 6.

## GPS

The app takes the first of these that is there, and the next when one gives nothing for a while. The name of
the source is on the first page and on the one with the clock.

1. `org.fresh.Gnss` on D-Bus, the GNSS of the Galaxy Watch 4
2. the default source of QtPositioning
3. a provider of geoclue 0.12 on D-Bus, such as AsteroidOS's `geoclue-provider-hybris-hal` or `-binder`

| Watch | Positions |
|---|---|
| Galaxy Watch 4 (`fresh`) | 1, of [meta-fresh](https://github.com/NoszonyLab/meta-fresh) |
| Pixel Watch 2 (`aurora`) | 2 and 3 are in AsteroidOS's image |
| OPPO Watch (`beluga`), TicWatch Pro 2018/20 (`catfish`), Fossil Gen 6 (`hoki`), Fossil Gen 5 (`triggerfish`) | 3, if `geoclue-provider-hybris-binder` is built into the image |
| Casio WSD-F20 (`koi`), LG Watch W7 (`narwhal`), Polar M600 (`pike`), Skagen Falster 2 (`ray`), Fossil Gen 4 (`firefish`), Huawei Watch 2 (`sawfish`), Sony Smartwatch 3 (`tetra`), MTK6580 watches (`harmony`, `inharmony`) | 3, if `geoclue-provider-hybris-hal` is built into the image |
| others | 2 or 3, if such a service is built into the image; none known |

No ride was recorded outdoors on any of these watches, and the app never ran on one other than the Galaxy
Watch 4. All else is tested on a computer, against made-up services: the sources, bad data, the recorder, the
files and the maps.

## Install

Build the package as described below and install it on the watch:

```sh
opkg install asteroid-ride_*.ipk
```

## Use

Open **Ride** and start once it says it has a position, or without one. Swipe between the screens; the controls are to the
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

`rided` records: it reads positions, heart rate and the barometer, and holds a wake lock through a small root
helper for as long as it records. The app only shows what it is told. Grade and climb come from the
barometer, GPS keeps it from drifting. Details are in [`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md).

## Build

Add `layer/` to `bblayers.conf` of an AsteroidOS build and run:

```sh
bitbake asteroid-ride
```

The recipe builds the last commit on `main`. The package is in `tmp/deploy/ipk/`, with
`asteroid-ride-qtpositioning` for images that have QtPositioning.

To run the tests on a computer with
[qml-asteroid](https://github.com/AsteroidOS/qml-asteroid):

```sh
cmake -S . -B build -DSTANDALONE=ON && cmake --build build && ctest --test-dir build
```

## License

GPL-3.0-or-later, see [`LICENSE.md`](LICENSE.md).
