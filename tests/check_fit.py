#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""check_fit.py FIT TRUTH_JSON [GPX [TOLERANCE]]: what other people's FIT parsers make of it.

Needs garmin-fit-sdk, fitparse, fitdecode and, for a GPX file, gpxpy."""
import json
import sys

import fitdecode
import fitparse
from garmin_fit_sdk import Decoder, Stream

path, truth = sys.argv[1], json.loads(sys.argv[2])
tolerance = float(sys.argv[4]) if len(sys.argv) > 4 else 0.02


def close(name, value, want, relative, absolute=0):
    assert abs(value - want) <= max(want * relative, absolute), f"{name}: {value}, not {want}"


decoder = Decoder(Stream.from_file(path))
assert decoder.is_fit() and decoder.check_integrity()
messages, errors = Decoder(Stream.from_file(path)).read()
assert not errors, errors
assert messages["file_id_mesgs"][0]["type"] == "activity"
records, session, laps = messages["record_mesgs"], messages["session_mesgs"][0], messages["lap_mesgs"]
assert len(messages["activity_mesgs"]) == 1 and session["sport"] == "cycling"
assert session["num_laps"] == len(laps)
close("distance", session["total_distance"], truth["distance"], tolerance, 20)
close("ascent", session["total_ascent"], truth["ascent"], 0.15, 25)
close("descent", session["total_descent"], truth["descent"], 0.15, 25)
close("moving", session["total_moving_time"], truth["moving"], 0.06)
close("start", session["start_time"].timestamp(), truth["start"] / 1000, 0, 2)
for total, field in (("total_distance", "total_distance"), ("total_timer_time", "total_timer_time")):
    close(f"sum of {total}", sum(l[field] for l in laps), session[total], 0.001)
stamps = [r["timestamp"] for r in records]
assert all(a < b for a, b in zip(stamps, stamps[1:]))
assert 0 <= session["total_timer_time"] - len(records) <= tolerance * len(records)
d = [r["distance"] for r in records]
assert all(a <= b for a, b in zip(d, d[1:]))
assert max(r["heart_rate"] for r in records if "heart_rate" in r) == session["max_heart_rate"]
starts = [e["event_type"] for e in messages["event_mesgs"]]
assert starts[0] == "start" and starts[-1] == "stop_all" and starts == ["start", "stop_all"] * (len(starts) // 2)
close("altitude", records[-1]["enhanced_altitude"], records[-1]["altitude"], 0.001)

fp = fitparse.FitFile(path, check_crc=True)
rows = [m.get_values() for m in fp.get_messages("record")]
assert len(rows) == len(records)
close("fitparse speed", rows[-1]["enhanced_speed"], records[-1]["enhanced_speed"], 0.001)

with fitdecode.FitReader(path, check_crc=fitdecode.CrcCheck.RAISE, error_handling=fitdecode.ErrorHandling.RAISE) as f:
    n = sum(1 for x in f if x.frame_type == fitdecode.FIT_FRAME_DATA and x.name == "record")
assert n == len(records)
print(f"{path}: {len(records)} records, {len(laps)} laps, {session['total_distance']:.0f} m ({truth['distance']:.0f}), "
      f"+{session['total_ascent']} ({truth['ascent']:.0f}) -{session['total_descent']} ({truth['descent']:.0f}) m, "
      f"{session['total_moving_time']:.0f} s moving ({truth['moving']:.0f}), "
      f"HR {session['avg_heart_rate']}/{session['max_heart_rate']}, {len(starts) // 2 - 1} pauses")

if len(sys.argv) > 3:
    import gpxpy
    g = gpxpy.parse(open(sys.argv[3]))
    points = sum(len(s.points) for t in g.tracks for s in t.segments)
    assert points == sum("position_lat" in r for r in records)
    length = g.length_3d()
    print(f"{sys.argv[3]}: {points} points in {sum(len(t.segments) for t in g.tracks)} segments, {length:.0f} m")
