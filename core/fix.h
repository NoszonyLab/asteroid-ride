// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a source of positions nobody has tested says, before it counts.
#pragma once

#include <cstdint>

#include "event.h"

namespace ride {

class FixCheck {
public:
    // Whether the position is one of now. Takes out of it what cannot be true.
    // clock: ms since 1970 by the system clock, which may be wrong.
    bool accept(int64_t t, int64_t clock, Position &p);

    static constexpr int64_t kOld = 10000;   // ms
    static constexpr int64_t kSteady = 3000; // ms of times that advance as the clock does
    static constexpr float kMaxSpeed = 40;   // m/s, as in the engine

private:
    bool isNow(int64_t t, int64_t clock, int64_t utc);
    void speed(int64_t t, Position &p);

    bool m_seen = false;
    int64_t m_t = 0, m_utc = 0; // the last one seen
    int64_t m_run = 0;          // ms, for how long the times are steady

    // Speed against the way between the positions
    struct Window {
        int64_t begin = 0;
        Position first;
        double way = 0, sum = 0; // m, by the positions and by the speeds
    };
    static constexpr int64_t kGap = 3000, kShort = 20000, kLong = 180000; // ms
    Window m_short, m_long;
    int m_slow = 0;
    bool m_tooFast = false, m_held = false;
    int64_t m_last = 0;
    Position m_prev;
};

} // namespace ride
