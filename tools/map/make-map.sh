#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs make_map.py in a container that has mapnik, osmium and GDAL:
#   make-map.sh EXTRACT.osm.pbf MAP.mbtiles --center 52.41,16.93 --size 30
set -e
here=$(cd "$(dirname "$0")" && pwd)
engine=${ENGINE:-podman}
$engine build -q -t asteroid-ride-map "$here" >/dev/null
exec $engine run --rm --security-opt label=disable -v "$PWD:/work" -w /work asteroid-ride-map "$@"
