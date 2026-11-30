// SPDX-License-Identifier: GPL-3.0-or-later
//
// A ride, event by event.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "altitude.h"
#include "event.h"

namespace ride {

// Riding or standing, by the speed alone.
class Motion {
public:
    // Every speed there is; NaN when a position comes without one
    void speed(int64_t t, double v, double threshold);
    void lost() { m_low = INT64_MIN; } // the position: says nothing about moving
    bool moving() const { return m_moving; }

private:
    bool m_moving = true;
    int64_t m_low = INT64_MIN; // since when it is below the threshold
    int m_high = 0;            // fixes above it
};

struct Totals {
    double distance = 0;    // m
    int64_t timer = 0;      // ms the clock ran: no pauses
    int64_t moving = 0;     // ms
    double ascent = 0, descent = 0;
    float maxSpeed = 0;     // m/s
    int64_t hrTime = 0;     // ms with a heart rate
    double hrSum = 0;       // bpm * ms
    uint8_t maxHr = 0;
    std::array<int64_t, 6> zoneTime{}; // ms, below the first zone, then 1 to 5

    double avgSpeed() const { return moving > 0 ? distance / (moving / 1000.0) : 0; }
    double avgHr() const { return hrTime > 0 ? hrSum / hrTime : 0; }
};

struct LapData {
    int64_t start = 0, end = 0; // ms, event time
    double startLat = kNaN, startLon = kNaN, endLat = kNaN, endLon = kNaN;
    Totals totals;
};

struct Record {
    int64_t t = 0;
    double lat = kNaN, lon = kNaN;
    float altitude = kNaNf, speed = kNaNf, grade = kNaNf, hAcc = kNaNf;
    double distance = 0;
    uint8_t hr = 0;
};

struct Sink {
    virtual ~Sink() = default;
    virtual void record(const Record &) {}
    virtual void lap(const LapData &, int index) { (void)index; }
    virtual void timer(int64_t t, bool running, bool automatic) { (void)t, (void)running, (void)automatic; }
};

struct TrackPoint { double lat, lon; };

// Good enough to count
bool usable(const Position &p);

class Engine {
public:
    enum class State { Idle, Recording, Paused, Finished };

    explicit Engine(Sink *sink = nullptr) : m_sink(sink) {}
    void apply(const Event &e);

    State state() const { return m_state; }
    bool autoPaused() const { return m_state == State::Recording && m_settings.autoPause && !m_motion.moving(); }
    bool timerRuns() const { return m_state == State::Recording && !autoPaused(); }
    int64_t startTime() const { return m_start; }
    int64_t time() const { return m_now; }
    int64_t elapsed() const { return m_state == State::Idle ? 0 : m_now - m_start; }
    const Settings &settings() const { return m_settings; }

    const Totals &totals() const { return m_totals; }
    const LapData &lap() const { return m_lap; }
    const std::vector<LapData> &laps() const { return m_laps; }

    bool haveFix() const { return m_lastFix != INT64_MIN && m_now - m_lastFix <= kFixAge; }
    bool everFix() const { return m_lastFix != INT64_MIN; }
    const Position &position() const { return m_position; }
    double speed() const { return haveFix() ? m_speed : kNaN; }
    double course() const { return m_course; } // NaN until it was ridden
    int hr() const { return m_hr && m_now - m_hrTime <= kHrAge ? m_hr : 0; }
    int zone(int bpm) const;
    double altitude() const { return m_altitude.altitude(m_now); }
    double grade() const { return m_altitude.grade(); }
    bool barometer() const { return m_altitude.barometer(m_now); }

    const std::vector<TrackPoint> &track() const { return m_track; }
    double startLat() const { return m_originLat; }
    double startLon() const { return m_originLon; }
    double endLat() const { return m_lastFix == INT64_MIN ? kNaN : m_position.lat; }
    double endLon() const { return m_lastFix == INT64_MIN ? kNaN : m_position.lon; }

    // ms since 1970 at an event time: by GNSS as soon as there was one
    int64_t utc(int64_t t) const { return t + m_clock; }
    bool clockByGnss() const { return m_gnssClock; }
    int32_t tzOffset() const { return m_tz; }

    static constexpr int64_t kFixAge = 3000;    // ms, then the speed is unknown
    static constexpr int64_t kHrAge = 60000;    // ms: sensorfw reports changes only
    static constexpr int64_t kOutage = 5000;    // ms without any event: nobody recorded

private:
    void advance(int64_t t);
    void tick(int64_t t);
    void position(int64_t t, const Position &p);
    void clock(int64_t t, int64_t utc);
    void addTrack(double lat, double lon);
    void closeLap(int64_t t);
    void addDistance(double m);
    void addMoving(int64_t ms);
    void timerChanged(int64_t t, bool automatic);

    Sink *m_sink;
    State m_state = State::Idle;
    Settings m_settings;
    int64_t m_start = 0, m_now = 0, m_nextTick = 0;
    bool m_timerShown = false;

    Motion m_motion;
    Altitude m_altitude;
    Totals m_totals;
    LapData m_lap;
    std::vector<LapData> m_laps;

    Position m_position;
    int64_t m_lastFix = INT64_MIN;
    bool m_lastCounts = false; // the last fix was with the timer running
    int m_jumps = 0;
    double m_speed = kNaN, m_course = kNaN;
    std::array<float, 3> m_speeds{0, 0, 0};
    int64_t m_unknown = 0; // ms of timer without a speed, until the next fix
    int64_t m_outage = 0;  // ms nobody recorded or that may not have been a stop, as above

    uint8_t m_hr = 0;
    int64_t m_hrTime = 0;

    std::vector<TrackPoint> m_track;
    double m_trackStep = 5; // m
    double m_originLat = kNaN, m_originLon = kNaN;

    int64_t m_clock = 0, m_clockCandidate = 0;
    int m_clockVotes = 0;
    bool m_gnssClock = false;
    int32_t m_tz = 0;
};

} // namespace ride
