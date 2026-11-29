// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a ride is made of. The journal keeps these events and the engine is a
// pure function of them: the live numbers, the FIT file and the state after a
// crash all come from the same code.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <variant>

namespace ride {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr float kNaNf = std::numeric_limits<float>::quiet_NaN();

struct Settings {
    bool autoPause = true;
    float autoPauseSpeed = 3.0f / 3.6f;                 // m/s
    std::array<uint8_t, 5> zones{95, 114, 133, 152, 171}; // lower limits, bpm

    bool operator==(const Settings &) const = default;
};

struct Start {
    int64_t utc = 0;      // ms, by the system clock
    int32_t tzOffset = 0; // s east of UTC
    Settings settings;
};

struct Position {
    double lat = kNaN, lon = kNaN;
    float altitude = kNaNf;  // m above mean sea level
    float ellipsoid = kNaNf; // m above the WGS84 ellipsoid
    float speed = kNaNf, course = kNaNf;
    float hAcc = kNaNf, vAcc = kNaNf, sAcc = kNaNf;
    int64_t utc = 0; // ms, 0 unknown
};

struct Pressure { float pa = kNaNf; };
struct HeartRate { uint8_t bpm = 0; }; // 0: none, no contact or not to be trusted
struct Tick {};
struct Pause {};
struct Resume {};
struct Lap {};
struct Finish {};

using Data = std::variant<Tick, Start, Position, Pressure, HeartRate, Pause, Resume, Lap, Finish, Settings>;

struct Event {
    int64_t t = 0; // ms of CLOCK_BOOTTIME: nobody sets this clock
    Data data;
};

inline bool known(double v) { return std::isfinite(v); }

} // namespace ride
