// SPDX-License-Identifier: GPL-3.0-or-later
//
// Rides that never happened, with everything a wrist does to them.
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <vector>

#include "event.h"
#include "geo.h"

namespace sim {

using namespace ride;

struct Config {
    uint32_t seed = 1;
    int seconds = 3600;
    int64_t boot = 1000000;             // ms, of the first event
    int64_t utc = 1780000000000;        // ms, the true time of the first event
    int64_t clockError = 0;             // ms, the watch's clock minus the true time
    std::function<double(double)> speed = [](double) { return 6.0; };      // m/s at s
    std::function<double(double)> slope = [](double) { return 0.0; };      // at m
    std::function<double(double)> turn = [](double s) { return 60 + 40 * std::sin(s / 300); }; // course at m
    std::function<bool(double)> fix = [](double) { return true; };         // at s
    std::function<bool(double)> baro = [](double) { return true; };
    std::function<bool(double)> contact = [](double) { return true; };
    std::function<double(double)> hr = [](double t) { return 130 + 15 * std::sin(t / 60); };
    std::function<double(double)> pressureStep = [](double) { return 0.0; }; // Pa at s
    std::function<double(double)> altitudeError = [](double) { return 0.0; }; // m at s, GNSS
    double positionNoise = 3, speedNoise = 0.15, altitudeNoise = 6, pressureNoise = 2;
    double drift = 0;                   // Pa/h
    double gusts = 0;                   // Pa, a few seconds long
    double dynamic = 0;                 // share of the dynamic pressure the wrist's port sees
    double geoid = 35;
    bool msl = true;
    double altitude0 = 90;
};

struct Ride {
    std::vector<Event> events;
    double distance = 0, ascent = 0, descent = 0, moving = 0, maxSpeed = 0; // the truth
    std::vector<double> altitude, grade, speed; // per second
};

inline Ride make(const Config &c)
{
    Ride r;
    std::mt19937 rng(c.seed);
    std::normal_distribution<double> n(0, 1);
    double lat = 52.4064, lon = 16.9252, alt = c.altitude0;
    double en = 0, ee = 0, gust = 0, ea = n(rng) * c.altitudeNoise; // errors that barely change in a second
    Settings settings;
    r.events.push_back({ c.boot, Start{ c.utc + c.clockError, 7200, settings } });
    for (int s = 1; s <= c.seconds; s++) {
        double v = c.speed(s), g = c.slope(r.distance), course = c.turn(r.distance);
        r.distance += v;
        alt += v * g;
        (g > 0 ? r.ascent : r.descent) += v * std::fabs(g);
        r.moving += v > 1;
        r.maxSpeed = std::max(r.maxSpeed, v);
        r.altitude.push_back(alt);
        r.grade.push_back(100 * g);
        r.speed.push_back(v);
        lat += v * std::cos(course * kRad) / kEarth / kRad;
        lon += v * std::sin(course * kRad) / kEarth / kRad / std::cos(lat * kRad);

        const double k = std::exp(-1 / 60.0), w = std::sqrt(1 - k * k);
        en = en * k + n(rng) * w * c.positionNoise;
        ee = ee * k + n(rng) * w * c.positionNoise;
        ea = ea * k + n(rng) * w * c.altitudeNoise;

        int64_t t = c.boot + s * 1000;
        double pa = 101325 * std::pow(1 - alt / 44330.77, 1 / 0.190263);
        pa += c.drift * s / 3600 + c.pressureStep(s) + n(rng) * c.pressureNoise;
        gust = gust * std::exp(-1 / 3.0) + n(rng) * c.gusts * std::sqrt(1 - std::exp(-2 / 3.0));
        pa += gust - c.dynamic * 0.6 * v * v;
        if (c.baro(s))
            r.events.push_back({ t + 120, Pressure{ float(std::floor(pa)) } });
        if (c.fix(s)) {
            Position p;
            p.lat = lat + en / kEarth / kRad;
            p.lon = lon + ee / kEarth / kRad / std::cos(lat * kRad);
            double a = alt + ea + c.altitudeError(s);
            p.ellipsoid = float(a + c.geoid);
            if (c.msl)
                p.altitude = float(a);
            p.speed = float(std::max(0.0, std::fabs(v + n(rng) * c.speedNoise)));
            p.course = float(std::fmod(course + 360, 360));
            p.hAcc = 5;
            p.vAcc = 6;
            p.sAcc = 0.5;
            p.utc = c.utc + s * 1000;
            r.events.push_back({ t + 350, p });
        }
        r.events.push_back({ t + 400, HeartRate{ uint8_t(c.contact(s) ? std::lround(c.hr(s)) : 0) } });
        r.events.push_back({ t + 500, Tick{} });
    }
    return r;
}

// Rolling country: climbs of 3 to 8 percent
inline double hills(double m)
{
    return 0.05 * std::sin(m / 400) + 0.02 * std::sin(m / 130);
}

// A city: lights every few minutes
inline double lights(double s)
{
    double phase = std::fmod(s, 300);
    if (phase > 240)
        return 0;
    return 7 * std::min({ 1.0, phase / 8, (240 - phase) / 8 });
}

} // namespace sim
