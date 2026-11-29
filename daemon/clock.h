// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

namespace Clock {

int64_t now(); // ms of CLOCK_BOOTTIME; faster than it in a replay
int64_t utc(); // ms by the system clock
int32_t tzOffset();
std::array<uint8_t, 16> bootId();

void setRate(double rate); // before anything asks for the time
double rate();

} // namespace Clock
