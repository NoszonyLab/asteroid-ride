#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes a map package for the watch, an MBTiles file with PNG tiles, of an
extract of OpenStreetMap's data, for example from https://download.geofabrik.de
Nothing is downloaded, least of all from OpenStreetMap's tile servers."""
import argparse
import hashlib
import math
import os
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile

import mapnik

import style

TILE, META = 256, 8
WORLD = 20037508.342789244
ATTRIBUTION = "© OpenStreetMap contributors"


def tile_of(lat, lon, zoom):
    n = 2 ** zoom
    s = math.sin(math.radians(lat))
    return (lon / 360 + 0.5) * n, (0.5 - math.log((1 + s) / (1 - s)) / (4 * math.pi)) * n


def arguments():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("extract", help="an .osm.pbf file")
    p.add_argument("package", help="the .mbtiles file to write")
    area = p.add_mutually_exclusive_group(required=True)
    area.add_argument("--bbox", help="west,south,east,north")
    area.add_argument("--center", help="latitude,longitude, with --size")
    area.add_argument("--gpx", help="along a track or route, with --corridor")
    p.add_argument("--size", type=float, default=30, help="km from side to side (30)")
    p.add_argument("--corridor", type=float, default=3, help="km to each side (3)")
    p.add_argument("--zooms", default="12-16", help="first-last (12-16)")
    p.add_argument("--style", choices=sorted(style.PALETTES), default="dark")
    p.add_argument("--colors", type=int, default=32, help="of a tile's palette (32)")
    return p.parse_args()


def gpx_points(path):
    with open(path, encoding="utf-8") as f:
        text = f.read()
    points = []
    for tag in re.findall(r"<(?:\w+:)?(?:trkpt|rtept)\b[^>]*>", text):
        lat, lon = re.search(r'lat\s*=\s*["\']([^"\']+)', tag), re.search(r'lon\s*=\s*["\']([^"\']+)', tag)
        points.append((float(lat[1]), float(lon[1])))
    if not points:
        sys.exit(f"{path}: no track and no route")
    return points


def area(a):
    """The box, and a test whether a tile belongs to the package"""
    if a.bbox:
        return [float(x) for x in a.bbox.split(",")], lambda z, x, y: True
    if a.center:
        lat, lon = (float(x) for x in a.center.split(","))
        dlat = a.size / 2 / 111.2
        dlon = dlat / math.cos(math.radians(lat))
        return [lon - dlon, lat - dlat, lon + dlon, lat + dlat], lambda z, x, y: True
    points = gpx_points(a.gpx)
    dlat = a.corridor / 111.2
    dlon = dlat / math.cos(math.radians(points[0][0]))
    box = [min(p[1] for p in points) - dlon, min(p[0] for p in points) - dlat,
           max(p[1] for p in points) + dlon, max(p[0] for p in points) + dlat]
    wanted = {}

    def member(z, x, y):
        if z not in wanted:
            wanted[z] = set()
            for lat, lon in points:
                x0, y0 = tile_of(lat + dlat, lon - dlon, z)
                x1, y1 = tile_of(lat - dlat, lon + dlon, z)
                wanted[z].update((i, j) for i in range(int(x0), int(x1) + 1) for j in range(int(y0), int(y1) + 1))
        return (x, y) in wanted[z]

    return box, member


def prepare(a, box, work):
    """The data of the box, as a GeoPackage"""
    margin = 0.02
    clip = ",".join(str(v) for v in (box[0] - margin, box[1] - margin, box[2] + margin, box[3] + margin))
    pbf, gpkg = f"{work}/clip.osm.pbf", f"{work}/map.gpkg"
    subprocess.run(["osmium", "extract", "--bbox", clip, "--strategy", "smart", "-o", pbf, a.extract], check=True)
    here = os.path.dirname(os.path.abspath(__file__))
    subprocess.run(["ogr2ogr", "-f", "GPKG", gpkg, pbf, "points", "lines", "multipolygons",
                    "-oo", f"CONFIG_FILE={here}/osmconf.ini", "-gt", "65536"], check=True,
                   env=dict(os.environ, OSM_MAX_TMPFILE_SIZE="1024"))
    return gpkg


def render(a, box, member, gpkg, db):
    m = mapnik.Map(TILE * META, TILE * META)
    mapnik.load_map_from_string(m, style.xml(gpkg, a.style))
    first, last = (int(v) for v in a.zooms.split("-"))
    fmt = f"png8:m=h:c={a.colors}:z=9"
    count, known = 0, {}
    for zoom in range(first, last + 1):
        x0, y0 = (int(v) for v in tile_of(box[3], box[0], zoom))
        x1, y1 = (int(v) for v in tile_of(box[1], box[2], zoom))
        size = 2 * WORLD / 2 ** zoom
        tiles = 0
        for my in range(y0 // META, y1 // META + 1):
            for mx in range(x0 // META, x1 // META + 1):
                inside = [(x, y) for x in range(mx * META, mx * META + META) for y in range(my * META, my * META + META)
                          if x0 <= x <= x1 and y0 <= y <= y1 and member(zoom, x, y)]
                if not inside:
                    continue
                m.zoom_to_box(mapnik.Box2d(mx * META * size - WORLD, WORLD - (my + 1) * META * size,
                                           (mx + 1) * META * size - WORLD, WORLD - my * META * size))
                image = mapnik.Image(TILE * META, TILE * META)
                mapnik.render(m, image)
                for x, y in inside:
                    data = image.view((x - mx * META) * TILE, (y - my * META) * TILE, TILE, TILE).to_string(fmt)
                    digest = hashlib.sha1(data).digest()
                    key = known.get(digest)
                    if key is None:
                        key = known[digest] = len(known) + 1
                        db.execute("INSERT INTO images VALUES (?, ?)", (key, data))
                    db.execute("INSERT INTO map VALUES (?, ?, ?, ?)", (zoom, x, 2 ** zoom - 1 - y, key))
                    tiles += 1
        count += tiles
        size = db.execute("SELECT sum(length(tile_data)) FROM images WHERE tile_id IN "
                          "(SELECT tile_id FROM map WHERE zoom_level = ?)", (zoom,)).fetchone()[0] or 0
        print(f"zoom {zoom}: {tiles} tiles, {size / 1e6:.1f} MB", flush=True)
    return first, last, count


def main():
    a = arguments()
    box, member = area(a)
    work = tempfile.mkdtemp(prefix="make-map-")
    part = a.package + ".part"
    try:
        if os.path.exists(part):
            os.unlink(part)
        gpkg = prepare(a, box, work)
        db = sqlite3.connect(part)
        db.executescript("""PRAGMA page_size = 1024;
            CREATE TABLE metadata (name TEXT, value TEXT);
            CREATE TABLE images (tile_id INTEGER PRIMARY KEY, tile_data BLOB);
            CREATE TABLE map (zoom_level INTEGER, tile_column INTEGER, tile_row INTEGER, tile_id INTEGER,
                              PRIMARY KEY (zoom_level, tile_column, tile_row)) WITHOUT ROWID;
            CREATE VIEW tiles AS SELECT zoom_level, tile_column, tile_row, tile_data
                              FROM map JOIN images ON map.tile_id = images.tile_id;""")
        first, last, count = render(a, box, member, gpkg, db)
        name = os.path.splitext(os.path.basename(a.package))[0]
        db.executemany("INSERT INTO metadata VALUES (?, ?)", [
            ("name", name), ("format", "png"), ("type", "baselayer"), ("version", "1"),
            ("bounds", ",".join(f"{v:.6f}" for v in box)), ("minzoom", str(first)), ("maxzoom", str(last)),
            ("attribution", ATTRIBUTION)])
        db.commit()
        db.execute("VACUUM")
        db.close()
        os.replace(part, a.package)
        print(f"{a.package}: {count} tiles, {os.path.getsize(a.package) / 1e6:.1f} MB")
    finally:
        shutil.rmtree(work)


if __name__ == "__main__":
    main()
