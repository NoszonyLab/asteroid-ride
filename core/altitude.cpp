// SPDX-License-Identifier: GPL-3.0-or-later
#include "altitude.h"

#include <algorithm>

#include "geo.h"

namespace ride {

void Climb::add(double a)
{
    if (!known(a))
        return;
    if (m_dir == 0) {
        if (!known(m_low))
            m_low = m_high = a;
        m_low = std::min(m_low, a);
        m_high = std::max(m_high, a);
        if (a - m_low >= m_threshold) {
            m_dir = 1;
            m_base = m_low;
            m_ext = a;
        } else if (m_high - a >= m_threshold) {
            m_dir = -1;
            m_base = m_high;
            m_ext = a;
        }
        return;
    }
    if ((a - m_ext) * m_dir > 0) {
        m_ext = a;
    } else if ((m_ext - a) * m_dir >= m_threshold) {
        (m_dir > 0 ? m_ascent : m_descent) += std::fabs(m_ext - m_base);
        m_base = m_ext;
        m_ext = a;
        m_dir = -m_dir;
    }
}

Altitude::Altitude(const Params &p) : m(p), m_climb(p.gnssThreshold) {}

bool Altitude::barometer(int64_t t) const
{
    return m_baroTime != INT64_MIN && t - m_baroTime <= m.staleBaro * 1000;
}

void Altitude::pressure(int64_t t, double pa, double speed)
{
    if (!(pa > 30000 && pa < 115000))
        return;
    double h = pressureAltitude(pa);
    if (m_baroTime == INT64_MIN) {
        m_raw = m_median = m_smooth = h;
        m_last = { kNaN, kNaN, h };
        m_climb.setThreshold(m.baroThreshold);
        // On with the climb from where GNSS left it
        m_reference = known(m_climbed) ? h - m_climbed : 0;
        m_baroTime = t;
        return;
    }
    double dt = std::max<int64_t>(1, t - m_baroTime) / 1000.0;

    // A door, a gust or a lorry is faster than any road at this speed. The
    // sensor reports whole seconds at most, so a shorter interval is jitter.
    double limit = std::max(1.0, dt) * (m.maxStill + (known(speed) ? speed : 15.0) * m.maxSlope);
    double jump = h - m_raw;
    if (std::fabs(jump) > limit) {
        m_steps -= jump;
        // If it was real after all, GNSS gets to say so sooner
        m_variance += jump * jump / 10;
    }
    m_raw = h;

    double x = h + m_steps;
    if (dt > m.staleBaro) {
        m_last = { kNaN, kNaN, x };
        m_median = m_smooth = x;
    } else {
        m_last = { m_last[1], m_last[2], x };
        m_median = known(m_last[0]) ? std::clamp(x, std::min(m_last[0], m_last[1]), std::max(m_last[0], m_last[1])) : x;
        m_smooth += (m_median - m_smooth) * (1 - std::exp(-dt / m.smooth));
    }
    m_baroTime = t;
}

// Another zero for the same place: no climb comes of it.
void Altitude::restart(double z, int64_t t)
{
    m_reference += z - m_offset;
    m_offset = z;
    m_variance = 400;
    m_settling = 0;
    m_pending = 0;
    m_rejected = 0;
    m_haveOffset = true;
    m_gnssTime = t;
}

void Altitude::measure(double z, double r, int64_t t)
{
    if (!m_haveOffset) {
        restart(z, t);
        return;
    }
    double dt = std::clamp((t - m_gnssTime) / 1000.0, 0.0, 3600.0);
    m_gnssTime = t;
    m_variance += m.drift * m.drift / 3600 * dt;

    double innovation = z - m_offset;
    double gate = 4 * std::sqrt(m_variance + r) + 10;
    if (std::fabs(innovation) > gate) {
        // Wrong altitudes come in groups: only two minutes of the same wrong
        // one are a reason to believe it.
        if (m_rejected == 0 || std::fabs(innovation - m_rejectMean) > 15) {
            m_rejected = 0;
            m_rejectMean = innovation;
        }
        m_rejectMean += (innovation - m_rejectMean) / ++m_rejected;
        if (m_rejected >= 120)
            restart(m_offset + m_rejectMean, t);
        return;
    }
    m_rejected = 0;
    // One measurement in two correlation times, spread over the seconds
    double step = std::clamp(dt, 0.0, 2 * m.correlation);
    double k = step <= 0 ? 0 : m_variance / (m_variance + r * 2 * m.correlation / step);
    double change = k * innovation;
    m_offset += change;
    m_variance *= 1 - k;
    // Finding out where we are is not climbing. After that the climb follows
    // the offset slowly, so that it loses the weather but not gains the errors
    // of GNSS, which change within minutes.
    m_reference += change;
    if (m_settling < m.settle)
        m_settling += std::min(dt, 5.0);
    else
        m_pending += change;
    double follow = m_pending * (1 - std::exp(-dt / m.follow));
    m_pending -= follow;
    m_reference -= follow;
}

void Altitude::gnss(int64_t t, const Position &p)
{
    bool msl = known(p.altitude);
    double alt = msl ? p.altitude : p.ellipsoid;
    if (!known(alt) || alt < -500 || alt > 9000)
        return;
    double v = std::max(m.minVAcc, known(p.vAcc) ? double(p.vAcc) : 15.0);
    if (v > 60)
        return;

    if (barometer(t)) {
        if (msl != m_msl) // from the ellipsoid to the sea or back
            m_haveOffset = false;
        measure(alt - m_median, v * v, t);
        m_msl = msl;
        return;
    }
    if (m_baroTime != INT64_MIN)
        return; // it may come back: no climb from what GNSS makes up meanwhile
    double dt = m_gnssTime == INT64_MIN ? 0 : std::clamp((t - m_gnssTime) / 1000.0, 0.0, 600.0);
    bool wrong = known(m_gnssAlt) && std::fabs(alt - m_gnssAlt) > 50;
    m_rejected = wrong ? m_rejected + 1 : 0;
    if (!known(m_gnssAlt)) {
        m_gnssAlt = alt;
    } else if (msl != m_msl || m_rejected >= 120) {
        m_reference += alt - m_gnssAlt;
        m_gnssAlt = alt;
        m_rejected = 0;
    } else if (!wrong) {
        m_gnssAlt += (alt - m_gnssAlt) * (1 - std::exp(-dt / m.gnssSmooth));
    }
    m_msl = msl;
    m_gnssTime = t;
}

double Altitude::altitude(int64_t t) const
{
    if (m_baroTime == INT64_MIN)
        return m_gnssAlt;
    // Nothing but pressure yet: a height, but above nothing in particular
    if (!m_haveOffset || !barometer(t))
        return kNaN;
    return m_smooth + m_offset;
}

void Altitude::tick(int64_t t, double distance, double speed, bool counts)
{
    bool baro = barometer(t);
    if (m_baroTime == INT64_MIN || baro) {
        if (counts) {
            m_climbed = climbAltitude();
            m_climb.add(m_climbed);
        } else if (known(m_climbed)) {
            m_smooth = m_median;
            m_reference += climbAltitude() - m_climbed;
        }
    }

    // Standing, or where the barometer is not enough: no grade instead of one
    // made up.
    if (!baro || !known(speed) || speed < m.stopSpeed) {
        m_window.clear();
        m_grade = kNaN;
        return;
    }
    m_window.push_back({ t, distance, m_median });
    while (m_window.size() > 2
           && (distance - m_window.front().d > m.window || t - m_window.front().t > m.windowTime * 1000))
        m_window.pop_front();
    size_t n = m_window.size();
    double span = distance - m_window.front().d;
    if (speed < m.minSpeed || span < m.minSpan || n < 4) {
        m_grade = kNaN;
        return;
    }
    double md = 0, mh = 0;
    for (const Sample &s : m_window) {
        md += s.d;
        mh += s.h;
    }
    md /= n;
    mh /= n;
    double num = 0, den = 0;
    for (const Sample &s : m_window) {
        num += (s.d - md) * (s.h - mh);
        den += (s.d - md) * (s.d - md);
    }
    double g = den > 0 ? 100 * num / den : kNaN;
    m_grade = known(g) && std::fabs(g) <= m.maxGrade ? g : kNaN;
}

} // namespace ride
