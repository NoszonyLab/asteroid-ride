// SPDX-License-Identifier: GPL-3.0-or-later
#include "fix.h"

#include <algorithm>
#include <cstdlib>

#include "geo.h"

namespace ride {

namespace {

constexpr float kStill = 0.5; // m/s, as in the engine

void limit(float &v, float low, float high)
{
    if (!(v >= low && v <= high))
        v = kNaNf;
}

} // namespace

bool FixCheck::accept(int64_t t, int64_t clock, Position &p)
{
    if (!(std::fabs(p.lat) <= 90 && std::fabs(p.lon) <= 180) || (p.lat == 0 && p.lon == 0))
        return false;
    if (!isNow(t, clock, p.utc))
        return false;
    limit(p.altitude, -500, 9000);
    limit(p.ellipsoid, -500, 9000);
    limit(p.speed, 0, kMaxSpeed);
    limit(p.course, 0, 360);
    // Zero is what is left out, and no receiver is that good
    for (float *a : { &p.hAcc, &p.vAcc, &p.sAcc }) {
        if (!(*a > 0 && std::isfinite(*a)))
            *a = kNaNf;
    }
    speed(t, p);
    return true;
}

// Services repeat the last position they knew, at the start and when their
// receiver hangs.
bool FixCheck::isNow(int64_t t, int64_t clock, int64_t utc)
{
    const bool first = !m_seen;
    m_seen = true;
    if (utc <= 0)
        return !first; // nothing to tell it by; only the first is a repeated one
    const int64_t step = utc - m_utc, passed = t - m_t;
    const bool known = !first && m_utc > 0;
    if (known && step == 0)
        return false;
    const bool steady = known && step > 0 && std::llabs(step - passed) <= 5000;
    m_run = steady ? m_run + passed : 0;
    m_t = t;
    m_utc = utc;
    if (m_run >= kSteady)
        return true; // the clock of the watch is wrong, or the receiver's by whole weeks
    return std::llabs(utc - clock) <= kOld && (!known || step > 0);
}

// A speed in another unit, or one that stands still, is worse than none: the
// engine then takes the distance between the positions.
void FixCheck::speed(int64_t t, Position &p)
{
    const float v = p.speed;
    const auto error = [](const Position &q) { return ride::known(q.hAcc) ? std::min(double(q.hAcc), 50.0) : 20.0; };
    bool compare = ride::known(v) && m_last != 0 && t > m_last && t - m_last <= kGap && ride::known(m_prev.speed);
    if (compare) {
        const double d = distance(m_prev.lat, m_prev.lon, p.lat, p.lon), dt = double(t - m_last) / 1000;
        // Positions that stand still, the way back from there, and jumps are no measure of a speed
        const bool held = d == 0 && v > kStill;
        compare = !held && !m_held && d <= kMaxSpeed * dt + error(m_prev) + error(p);
        m_held = held;
        for (Window *w : { &m_short, &m_long }) {
            w->way += d;
            w->sum += (m_prev.speed + v) / 2 * dt;
        }
    } else {
        m_held = false;
    }
    const auto begin = [&](Window &w) { w = { t, p, 0, 0 }; };
    if (!compare) {
        begin(m_short);
        begin(m_long);
    }
    const auto slack = [&](const Window &w) { return 20 + error(p) + error(w.first); };
    // The way in short steps is too long by the errors of the positions, the
    // straight one too short. Over minutes they drift, also when standing.
    if (t - m_short.begin >= kShort) {
        const bool slow = distance(m_short.first.lat, m_short.first.lon, p.lat, p.lon)
                          > 1.5 * m_short.sum + slack(m_short);
        m_slow = slow ? m_slow + 1 : 0; // thrice, or it is an error of the positions
        begin(m_short);
    }
    const bool enough = m_long.sum >= 9 * slack(m_long);
    if (t - m_long.begin >= kShort && (enough || t - m_long.begin >= kLong)) {
        if (enough)
            m_tooFast = m_long.sum > 1.5 * m_long.way + slack(m_long);
        begin(m_long);
    }
    m_last = t;
    m_prev = p; // with the speed
    if (m_slow >= 3 || (m_tooFast && v >= kStill)) // no unit makes another zero
        p.speed = kNaNf;
}

} // namespace ride
