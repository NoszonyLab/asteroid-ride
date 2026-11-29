// SPDX-License-Identifier: GPL-3.0-or-later
//
// Altitude, climb and grade.
//
// The barometer gives height differences to a few decimetres but drifts with
// the weather and its temperature; GNSS altitude is wrong by metres for minutes
// but does not drift. So the height above a ride's start comes from the
// barometer, and a slow offset to GNSS is estimated by a scalar Kalman filter:
// the drift is a random walk, and the error of GNSS, which barely changes from
// one second to the next, counts as one new measurement in two minutes.
#pragma once

#include <array>
#include <cstdint>
#include <deque>

#include "event.h"

namespace ride {

// Sum of the rises and falls larger than a threshold. Turning points are
// tracked, so a climb loses nothing to the threshold at its top and bottom.
class Climb {
public:
    explicit Climb(double threshold) : m_threshold(threshold) {}
    void add(double altitude);
    void setThreshold(double t) { m_threshold = t; }
    double ascent() const { return m_ascent + (m_dir > 0 ? m_ext - m_base : 0); }
    double descent() const { return m_descent + (m_dir < 0 ? m_base - m_ext : 0); }

private:
    double m_threshold, m_ascent = 0, m_descent = 0;
    double m_base = kNaN, m_ext = kNaN; // the last turning point, the extreme since
    double m_low = kNaN, m_high = kNaN; // before the first direction
    int m_dir = 0;
};

class Altitude {
public:
    struct Params {
        double drift = 10;         // m, standard deviation of the offset's walk in an hour
        double correlation = 60;   // s, of the error of GNSS altitude
        double minVAcc = 5;        // m, what a receiver claims below this is not believed
        double settle = 180;       // s of GNSS before its offset counts as climb
        double follow = 1800;      // s, of the climb after the offset
        double smooth = 4;         // s, of the altitude climb is measured on
        double baroThreshold = 2;  // m
        double gnssThreshold = 8;  // m, without a barometer
        double gnssSmooth = 20;    // s, without a barometer
        double maxSlope = 0.30;    // steeper, at the speed there is, is not a road
        double maxStill = 1.0;     // m/s of height nobody rides for
        double staleBaro = 10;     // s
        // grade
        double window = 80, minSpan = 20; // m
        double windowTime = 30;           // s
        double minSpeed = 1.5;            // m/s
        double stopSpeed = 0.5;           // m/s
        double maxGrade = 40;             // percent
    };

    Altitude() : Altitude(Params()) {}
    explicit Altitude(const Params &p);

    void pressure(int64_t t, double pa, double speed);
    void gnss(int64_t t, const Position &p);
    // Once a second; `distance` is the ride's, speed NaN when unknown. What
    // happens while it does not count, as in a pause, is no climb.
    void tick(int64_t t, double distance, double speed, bool counts);

    double altitude(int64_t t) const; // m above sea level, NaN if unknown
    double grade() const { return m_grade; } // percent, NaN if unknown
    double ascent() const { return m_climb.ascent(); }
    double descent() const { return m_climb.descent(); }
    bool barometer(int64_t t) const;

private:
    void measure(double z, double r, int64_t t);
    void restart(double z, int64_t t);
    double climbAltitude() const { return (m_baroTime == INT64_MIN ? m_gnssAlt : m_smooth + m_offset) - m_reference; }

    Params m;
    // barometer
    int64_t m_baroTime = INT64_MIN;
    double m_raw = kNaN;    // last height of the standard atmosphere
    double m_steps = 0;     // jumps that were taken out
    std::array<double, 3> m_last{kNaN, kNaN, kNaN};
    double m_median = kNaN, m_smooth = kNaN;
    // offset to GNSS
    bool m_haveOffset = false, m_msl = false;
    double m_offset = 0, m_variance = 0, m_reference = 0;
    double m_pending = 0;  // m of the offset the climb has not followed yet
    double m_settling = 0; // s of GNSS that went into the offset
    int64_t m_gnssTime = INT64_MIN;
    double m_gnssAlt = kNaN; // smoothed, without a barometer
    double m_rejectMean = 0;
    int m_rejected = 0;
    Climb m_climb;
    double m_climbed = kNaN; // the last altitude it was given
    // grade
    struct Sample { int64_t t; double d, h; };
    std::deque<Sample> m_window;
    double m_grade = kNaN;
};

} // namespace ride
