// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"

#include <algorithm>
#include <cstdlib>

#include "geo.h"

namespace ride {

namespace {
constexpr float kMaxHAcc = 50;       // m, worse is not a position
constexpr double kStill = 0.5;       // m/s, below it a receiver at rest
constexpr double kMaxSpeed = 40;     // m/s, faster is not a bicycle
constexpr int64_t kPauseAfter = 3000;
constexpr size_t kMaxTrack = 1000;
constexpr int64_t kMinUtc = 1704067200000; // 2024: before it, a receiver without a date
constexpr int64_t kMaxUtc = 4102444800000;
}

void Motion::speed(int64_t t, double v, double threshold)
{
    if (!known(v)) {
        lost();
        return;
    }
    if (m_moving) {
        if (v >= threshold)
            m_low = INT64_MIN;
        else if (m_low == INT64_MIN)
            m_low = t;
        else if (t - m_low >= kPauseAfter) {
            m_moving = false;
            m_high = 0;
        }
    } else {
        m_high = v >= threshold + 0.3 ? m_high + 1 : 0;
        // Two fixes, or one that no receiver at rest makes up
        if (m_high >= 2 || v >= 2 * threshold + 0.5) {
            m_moving = true;
            m_low = INT64_MIN;
        }
    }
}

int Engine::zone(int bpm) const
{
    int z = 0;
    for (uint8_t limit : m_settings.zones)
        z += bpm >= limit;
    return bpm > 0 ? z : 0;
}

void Engine::apply(const Event &e)
{
    if (const Start *s = std::get_if<Start>(&e.data)) {
        if (m_state != State::Idle)
            return;
        m_settings = s->settings;
        m_tz = s->tzOffset;
        if (!m_gnssClock)
            m_clock = s->utc - e.t;
        m_state = State::Recording;
        m_start = m_now = e.t;
        m_nextTick = e.t + 1000;
        m_lap = LapData{};
        m_lap.start = e.t;
        timerChanged(e.t, false);
        return;
    }
    if (m_state == State::Finished)
        return;
    advance(e.t);
    if (const Position *p = std::get_if<Position>(&e.data)) {
        position(e.t, *p);
    } else if (const Pressure *p = std::get_if<Pressure>(&e.data)) {
        m_altitude.pressure(e.t, p->pa, speed());
    } else if (const HeartRate *h = std::get_if<HeartRate>(&e.data)) {
        m_hr = h->bpm >= 25 && h->bpm <= 240 ? h->bpm : 0;
        m_hrTime = e.t;
    } else if (const Settings *s = std::get_if<Settings>(&e.data)) {
        m_settings = *s;
        timerChanged(e.t, true);
    } else if (std::holds_alternative<Pause>(e.data)) {
        if (m_state == State::Recording) {
            bool ran = timerRuns();
            m_state = State::Paused;
            m_lastCounts = false;
            m_unknown = m_outage = 0;
            if (ran)
                timerChanged(e.t, false);
        }
    } else if (std::holds_alternative<Resume>(e.data)) {
        if (m_state == State::Paused) {
            m_state = State::Recording;
            timerChanged(e.t, false);
        }
    } else if (std::holds_alternative<Lap>(e.data)) {
        if (m_state == State::Recording && e.t - m_lap.start >= 2000) {
            closeLap(e.t);
            m_lap = LapData{};
            m_lap.start = e.t;
            m_lap.startLat = endLat();
            m_lap.startLon = endLon();
        }
    } else if (std::holds_alternative<Finish>(e.data)) {
        if (m_state != State::Idle) {
            m_state = State::Finished;
            timerChanged(e.t, false);
            closeLap(e.t);
        }
    }
}

void Engine::timerChanged(int64_t t, bool automatic)
{
    bool runs = timerRuns();
    if (runs == m_timerShown)
        return;
    m_timerShown = runs;
    if (m_sink)
        m_sink->timer(t, runs, automatic);
}

void Engine::closeLap(int64_t t)
{
    m_lap.end = t;
    m_lap.endLat = endLat();
    m_lap.endLon = endLon();
    m_laps.push_back(m_lap);
    if (m_sink)
        m_sink->lap(m_lap, int(m_laps.size()) - 1);
}

void Engine::advance(int64_t t)
{
    if (t <= m_now && m_state != State::Idle)
        return; // events of one instant; the clock does not go back
    if (m_state == State::Idle) {
        m_now = std::max(m_now, t);
        return;
    }
    if (t - m_now > kOutage) {
        // Nobody recorded: the watch slept or the daemon was gone. Its time is
        // elapsed, but nothing is known about it.
        if (m_state == State::Recording)
            m_outage += t - m_now;
        m_nextTick = t + 1000;
        m_now = t;
        m_motion.lost();
        return;
    }
    while (m_nextTick <= t) {
        m_now = m_nextTick;
        tick(m_now);
        m_nextTick += 1000;
    }
    m_now = t;
}

void Engine::addDistance(double d)
{
    m_totals.distance += d;
    m_lap.totals.distance += d;
}

void Engine::addMoving(int64_t ms)
{
    m_totals.moving += ms;
    m_lap.totals.moving += ms;
}

void Engine::tick(int64_t t)
{
    if (!haveFix())
        m_motion.lost();
    double v = speed();
    m_altitude.tick(t, m_totals.distance, v, m_state == State::Recording);
    for (Totals *s : { &m_lap.totals, &m_totals }) { // the lap's are differences of the ride's
        s->ascent += m_altitude.ascent() - m_totals.ascent;
        s->descent += m_altitude.descent() - m_totals.descent;
    }
    if (!timerRuns()) {
        if (m_state == State::Recording && !known(v))
            m_outage += 1000; // standing, but who knows for how long
        return;
    }
    for (Totals *s : { &m_totals, &m_lap.totals })
        s->timer += 1000;
    if (!known(v))
        m_unknown += 1000;
    else if (m_motion.moving())
        addMoving(1000);

    int bpm = hr();
    if (bpm) {
        for (Totals *s : { &m_totals, &m_lap.totals }) {
            s->hrTime += 1000;
            s->hrSum += bpm * 1000.0;
            s->maxHr = std::max<int>(s->maxHr, bpm);
            s->zoneTime[zone(bpm)] += 1000;
        }
    }
    if (m_sink) {
        Record r;
        r.t = t;
        if (haveFix()) {
            r.lat = m_position.lat;
            r.lon = m_position.lon;
            r.hAcc = m_position.hAcc;
        }
        r.altitude = altitude();
        r.speed = v;
        r.grade = grade();
        r.distance = m_totals.distance;
        r.hr = bpm;
        m_sink->record(r);
    }
}

// The clock of the watch may be wrong, or be set during the ride. Event times
// are not, so one offset makes all of them right, whenever it is learnt.
void Engine::clock(int64_t t, int64_t utc)
{
    if (utc < kMinUtc || utc > kMaxUtc)
        return;
    int64_t c = utc - t;
    if (m_gnssClock && std::llabs(c - m_clock) <= 2000) {
        m_clockVotes = 0;
        return;
    }
    if (m_clockVotes == 0 || std::llabs(c - m_clockCandidate) > 2000) {
        m_clockCandidate = c;
        m_clockVotes = 0;
    }
    if (++m_clockVotes >= (m_gnssClock ? 10 : 3)) {
        m_clock = m_clockCandidate;
        m_gnssClock = true;
        m_clockVotes = 0;
    }
}

bool usable(const Position &p)
{
    return std::fabs(p.lat) <= 90 && std::fabs(p.lon) <= 180 && !(p.lat == 0 && p.lon == 0)
           && !(known(p.hAcc) && p.hAcc > kMaxHAcc);
}

void Engine::position(int64_t t, const Position &p)
{
    if (!usable(p))
        return;
    clock(t, p.utc);
    if (m_lastFix != INT64_MIN && t <= m_lastFix)
        return;

    bool first = m_lastFix == INT64_MIN;
    int64_t gap = first ? 0 : t - m_lastFix;
    double straight = first ? 0 : distance(m_position.lat, m_position.lon, p.lat, p.lon);
    // A reflection off a house. Five of the same are where we are.
    double slack = (known(p.hAcc) ? p.hAcc : 20) + (known(m_position.hAcc) ? m_position.hAcc : 20);
    if (!first && straight > kMaxSpeed * gap / 1000.0 + slack && ++m_jumps < 5)
        return;
    bool moved = m_jumps >= 5; // a jump that was accepted is not a distance
    m_jumps = 0;

    double v = known(p.speed) && p.speed >= 0 && p.speed <= kMaxSpeed && !(known(p.sAcc) && p.sAcc > 3)
                   ? p.speed : kNaN;
    if (!known(v) && !known(p.speed) && !first && !moved && gap <= kFixAge && gap >= 500 && slack <= 50)
        v = std::min(straight / (gap / 1000.0), kMaxSpeed);
    if (known(v) && v < kStill)
        v = 0;

    bool counts = m_state == State::Recording;
    bool ran = timerRuns();
    if (counts && m_lastCounts && !moved) {
        if (gap <= kFixAge) {
            // Doppler speed: unlike the distance between positions it does not
            // grow while standing.
            if (known(v) && known(m_speed)) {
                if (ran)
                    addDistance((v + m_speed) / 2 * gap / 1000.0);
                m_unknown = 0;
            }
        } else {
            // A tunnel: at least the straight line was ridden, unless that is
            // too slow to be riding, too fast to be true, or the error of two fixes.
            double s = straight / (gap / 1000.0);
            if (s >= m_settings.autoPauseSpeed && s <= kMaxSpeed && straight > slack) {
                addDistance(straight);
                addMoving(m_unknown + m_outage);
                for (Totals *s : { &m_totals, &m_lap.totals })
                    s->timer += m_outage;
            }
            m_unknown = 0;
        }
    }
    m_outage = 0;

    m_position = p;
    m_lastFix = t;
    m_lastCounts = counts;
    m_speed = v;
    m_altitude.gnss(t, p);
    if (known(v) && v >= 1.0 && known(p.course))
        m_course = p.course;

    if (counts) {
        m_motion.speed(t, v, m_settings.autoPauseSpeed);
        timerChanged(t, true);
        // The maximum that two of three fixes reach: one Doppler spike is none
        if (known(v)) {
            m_speeds = { m_speeds[1], m_speeds[2], float(v) };
            float median = std::max(std::min(m_speeds[0], m_speeds[1]),
                                    std::min(std::max(m_speeds[0], m_speeds[1]), m_speeds[2]));
            if (timerRuns())
                for (Totals *s : { &m_totals, &m_lap.totals })
                    s->maxSpeed = std::max(s->maxSpeed, median);
        }
        if (!known(m_originLat)) {
            m_originLat = p.lat;
            m_originLon = p.lon;
        }
        if (!known(m_lap.startLat)) {
            m_lap.startLat = p.lat;
            m_lap.startLon = p.lon;
        }
        addTrack(p.lat, p.lon);
    }
}

void Engine::addTrack(double lat, double lon)
{
    if (!m_track.empty() && distance(m_track.back().lat, m_track.back().lon, lat, lon) < m_trackStep)
        return;
    m_track.push_back({ lat, lon });
    if (m_track.size() > kMaxTrack) {
        // Half of the points, twice the step: the size stays as it is
        size_t n = 0;
        for (size_t i = 0; i < m_track.size(); i += 2)
            m_track[n++] = m_track[i];
        m_track.resize(n);
        m_trackStep *= 2;
    }
}

} // namespace ride
