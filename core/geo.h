// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>

namespace ride {

constexpr double kEarth = 6371008.8;
constexpr double kRad = M_PI / 180;

struct Enu { double east, north; };

// On a plane around `lat0`: good to a fraction of a percent over a ride's size.
inline Enu offset(double lat0, double lon0, double lat, double lon)
{
    double dlon = std::remainder(lon - lon0, 360.0);
    return { dlon * kRad * kEarth * std::cos((lat + lat0) / 2 * kRad), (lat - lat0) * kRad * kEarth };
}

inline double distance(double lat0, double lon0, double lat, double lon)
{
    double s1 = std::sin((lat - lat0) / 2 * kRad), s2 = std::sin((lon - lon0) / 2 * kRad);
    double h = s1 * s1 + std::cos(lat0 * kRad) * std::cos(lat * kRad) * s2 * s2;
    return 2 * kEarth * std::asin(std::sqrt(std::fmin(1.0, h)));
}

// Degrees clockwise from north, 0 to 360
inline double bearing(double lat0, double lon0, double lat, double lon)
{
    double d = (lon - lon0) * kRad;
    double y = std::sin(d) * std::cos(lat * kRad);
    double x = std::cos(lat0 * kRad) * std::sin(lat * kRad) - std::sin(lat0 * kRad) * std::cos(lat * kRad) * std::cos(d);
    return std::fmod(std::atan2(y, x) / kRad + 360, 360);
}

inline double pressureAltitude(double pa)
{
    return 44330.77 * (1 - std::pow(pa / 101325.0, 0.190263));
}

} // namespace ride
