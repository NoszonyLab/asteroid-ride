// SPDX-License-Identifier: GPL-3.0-or-later
//
// FIT activity files: written as a stream, and read back as far as this
// application writes them.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "engine.h"

namespace ride {

class FitWriter {
public:
    ~FitWriter();
    int open(const std::string &path, int64_t startUtc); // 0 or errno, as the others
    void record(const Record &r, int64_t utc);
    void timer(int64_t utc, bool running, bool automatic);
    void lap(const LapData &lap, int index, int64_t startUtc, int64_t endUtc, bool manual);
    // The session and the end of the file, on the disk when it returns 0
    int finish(const Engine &e);

private:
    void define(int local, uint16_t global, const std::vector<std::array<uint8_t, 3>> &fields);
    void message(int local, const std::vector<uint8_t> &payload);
    void bytes(const std::vector<uint8_t> &b);

    FILE *m_file = nullptr;
    uint16_t m_crc = 0;
    uint32_t m_size = 0;
    int m_error = 0;
    bool m_stopped = true;
};

struct Summary {
    int64_t start = 0; // ms since 1970
    int32_t tzOffset = 0;
    double elapsed = 0, timer = 0, moving = 0; // s
    double distance = 0;                       // m
    double ascent = 0, descent = 0, avgSpeed = 0, maxSpeed = 0;
    int avgHr = 0, maxHr = 0, laps = 0;
    std::array<double, 6> zoneTime{}; // s
};

struct FitPoint {
    int64_t utc = 0; // ms
    double lat = kNaN, lon = kNaN, altitude = kNaN, speed = kNaN, distance = kNaN;
    int hr = 0;
};

struct FitFile {
    bool valid = false; // header, size and CRC
    bool complete = false; // with a session
    Summary summary;
    std::vector<FitPoint> points;
};

FitFile readFit(const std::string &path);

} // namespace ride
