// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <functional>
#include <limits>

#include "engine.h"
#include "fix.h"
#include "geo.h"

using namespace ride;

namespace {

const int64_t kUtc = 1796000000000; // 2026

Position at(double north, double speed, int64_t utc)
{
    Position p;
    p.lat = 52 + north / 111195.0;
    p.lon = 17;
    p.speed = float(speed);
    p.hAcc = 4;
    p.utc = utc;
    return p;
}

// Positions of a ride of 8 m/s, with what the source says of its speed
int speeds(const std::function<double(int)> &said, int seconds, int from)
{
    FixCheck c;
    int n = 0;
    for (int s = 0; s < seconds; s++) {
        Position p = at(8.0 * s, said(s), kUtc + s * 1000);
        REQUIRE(c.accept(1000 + s * 1000, kUtc + s * 1000, p));
        n += s >= from && known(p.speed);
    }
    return n;
}

} // namespace

TEST_CASE("fix: the first one counts when it is one of now")
{
    FixCheck c;
    Position p = at(0, 5, kUtc - 2000);
    CHECK(c.accept(1000, kUtc, p));
    p.utc += 1000;
    CHECK(c.accept(2000, kUtc + 1000, p));
}

TEST_CASE("fix: a repeated one of earlier does not count, however often")
{
    for (int64_t age : { 11000, 60000, 86400000 }) {
        FixCheck c;
        for (int s = 0; s < 100; s++) {
            Position p = at(0, 5, kUtc - age);
            CHECK_FALSE(c.accept(1000 + s * 1000, kUtc + s * 1000, p));
        }
        // the receiver's own
        Position p = at(100, 5, kUtc + 100000);
        CHECK(c.accept(101000, kUtc + 100000, p));
    }
}

TEST_CASE("fix: two of earlier in a moment do not count")
{
    FixCheck c;
    Position a = at(0, 5, kUtc - 60000), b = at(0, 5, kUtc - 58000);
    CHECK_FALSE(c.accept(1000, kUtc, a));
    CHECK_FALSE(c.accept(1100, kUtc + 100, b));
}

TEST_CASE("fix: a clock that is wrong, of the watch or of the receiver")
{
    for (int64_t off : { int64_t(-619315200000), int64_t(40000), int64_t(-40000), int64_t(86400000) }) {
        FixCheck c;
        int first = -1;
        for (int s = 0; s < 10 && first < 0; s++) {
            Position p = at(5 * s, 5, kUtc + off + s * 1000);
            if (c.accept(1000 + s * 1000, kUtc + s * 1000, p))
                first = s;
        }
        CHECK(first == 3);
    }
}

TEST_CASE("fix: a time that stands still, and goes on")
{
    FixCheck c;
    int n = 0;
    for (int s = 0; s < 60; s++) {
        Position p = at(5 * s, 5, kUtc + (s < 10 || s >= 40 ? s : 9) * 1000);
        n += c.accept(1000 + s * 1000, kUtc + s * 1000, p);
    }
    CHECK(n == 30);
}

TEST_CASE("fix: whole seconds, two of them the same")
{
    FixCheck c;
    int n = 0;
    for (int s = 0; s < 100; s++) {
        Position p = at(5 * s, 5, (kUtc + s * 990) / 1000 * 1000);
        n += c.accept(1000 + s * 990, kUtc + s * 990, p);
    }
    CHECK(n >= 98);
}

TEST_CASE("fix: the time goes back by the leap seconds")
{
    FixCheck c;
    int n = 0;
    for (int s = 0; s < 60; s++) {
        Position p = at(5 * s, 5, kUtc + s * 1000 - (s >= 30 ? 18000 : 0));
        n += c.accept(1000 + s * 1000, kUtc + s * 1000, p);
    }
    CHECK(n >= 56);
}

TEST_CASE("fix: without times only the first is in doubt")
{
    FixCheck c;
    Position p = at(0, 5, 0);
    CHECK_FALSE(c.accept(1000, kUtc, p));
    CHECK(c.accept(2000, kUtc, p));
}

TEST_CASE("fix: a tunnel of minutes")
{
    FixCheck c;
    Position p = at(0, 5, kUtc);
    CHECK(c.accept(1000, kUtc, p));
    p = at(3000, 5, kUtc + 600000);
    CHECK(c.accept(601000, kUtc + 600000, p));
}

TEST_CASE("fix: no position")
{
    const double inf = std::numeric_limits<double>::infinity();
    FixCheck c;
    for (auto [lat, lon] : { std::pair{ kNaN, 17.0 }, { 52.0, kNaN }, { 0.0, 0.0 }, { 91.0, 0.0 }, { 0.0, 181.0 },
                             { inf, 0.0 }, { 0.0, -inf } }) {
        Position p = at(0, 5, kUtc);
        p.lat = lat;
        p.lon = lon;
        CHECK_FALSE(c.accept(1000, kUtc, p));
    }
}

TEST_CASE("fix: values that cannot be are left out")
{
    const float inf = std::numeric_limits<float>::infinity();
    for (float bad : { kNaNf, inf, -inf, -1.0f, 1e9f }) {
        FixCheck c;
        Position p = at(0, 5, kUtc);
        p.speed = p.course = bad;
        p.altitude = p.ellipsoid = bad == -1.0f ? -9999 : bad;
        REQUIRE(c.accept(1000, kUtc, p));
        CHECK_FALSE(known(p.speed));
        CHECK_FALSE(known(p.course));
        CHECK_FALSE(known(p.altitude));
        CHECK_FALSE(known(p.ellipsoid));
    }
    for (float bad : { kNaNf, inf, -inf, -1.0f, 0.0f }) {
        FixCheck c;
        Position p = at(0, 5, kUtc);
        p.hAcc = p.vAcc = p.sAcc = bad;
        REQUIRE(c.accept(1000, kUtc, p));
        CHECK_FALSE(known(p.hAcc));
        CHECK_FALSE(known(p.vAcc));
        CHECK_FALSE(known(p.sAcc));
    }
}

TEST_CASE("fix: a speed that is right stays, one that is not goes")
{
    CHECK(speeds([](int) { return 8.0; }, 120, 0) == 120);
    CHECK(speeds([](int s) { return 8 + std::sin(s); }, 120, 0) == 120);
    CHECK(speeds([](int) { return 8.0 * 1.9438; }, 120, 60) == 0); // knots
    CHECK(speeds([](int) { return 8.0 * 3.6; }, 120, 60) == 0);    // km/h
    CHECK(speeds([](int) { return 0.0; }, 160, 80) == 0);          // stands still
    CHECK(speeds([](int) { return 8.0 / 1.9438; }, 160, 80) == 0);
    CHECK(speeds([](int s) { return s < 100 ? 0.0 : 8.0; }, 280, 160) == 120); // until it is right
}

TEST_CASE("fix: knots at every speed of a bicycle and with every accuracy")
{
    for (double v : { 3.0, 4.0, 6.0, 8.0, 12.0 }) {
        for (float acc : { kNaNf, 4.0f, 10.0f, 20.0f }) {
            FixCheck c;
            int right = 0, wrong = 0;
            for (int s = 0; s < 1200; s++) {
                Position p = at(v * s, v * 1.9438, kUtc + s * 1000);
                p.hAcc = acc;
                REQUIRE(c.accept(1000 + s * 1000, kUtc + s * 1000, p));
                wrong += s >= 180 && known(p.speed);
            }
            FixCheck good;
            for (int s = 0; s < 1200; s++) {
                Position p = at(v * s, v, kUtc + s * 1000);
                p.hAcc = acc;
                REQUIRE(good.accept(1000 + s * 1000, kUtc + s * 1000, p));
                right += known(p.speed);
            }
            CAPTURE(v);
            CAPTURE(acc);
            CHECK(wrong == 0);
            CHECK(right == 1200);
        }
    }
}

TEST_CASE("fix: positions held in a tunnel, and jumps, keep a speed that is right")
{
    FixCheck c;
    for (int s = 0; s < 600; s++) {
        const bool tunnel = s % 100 >= 60 && s % 100 < 90;
        Position p = at(6.0 * (tunnel ? s / 100 * 100 + 60 : s) + (s % 70 == 69 ? 900 : 0), 6, kUtc + s * 1000);
        REQUIRE(c.accept(1000 + s * 1000, kUtc + s * 1000, p));
        CHECK(known(p.speed));
    }
}

TEST_CASE("fix: standing with the errors of a receiver keeps its speed")
{
    FixCheck c;
    for (int s = 0; s < 600; s++) {
        Position p = at(6 * std::sin(s / 7.0) + (s % 2), 0.1, kUtc + s * 1000);
        REQUIRE(c.accept(1000 + s * 1000, kUtc + s * 1000, p));
        CHECK(known(p.speed));
    }
}

TEST_CASE("fix: standing for long with positions that drift")
{
    for (double drift : { 40.0, 100.0 }) {
        for (bool knots : { false, true }) {
            if (knots && drift > 50)
                continue; // the drift is as fast as the error of the speed
            FixCheck c;
            Engine e;
            e.apply({ 0, Start{} });
            double north = 0;
            for (int s = 1; s <= 1600; s++) {
                const double v = s <= 300 || s > 1300 ? 5 : 0;
                north += v;
                Position p = at(north + drift * std::sin(s / 60.0), knots ? v * 1.9438 : v, kUtc + s * 1000);
                p.hAcc = 8;
                REQUIRE(c.accept(s * 1000, kUtc + s * 1000, p));
                if (v == 0)
                    CHECK(p.speed == 0);
                e.apply({ s * 1000, p });
                e.apply({ s * 1000 + 1, Tick{} });
            }
            CHECK(e.totals().distance == doctest::Approx(3000).epsilon(knots ? 0.2 : 0.02));
        }
    }
}

TEST_CASE("fix: bends and circles keep the speed")
{
    FixCheck c;
    for (int s = 0; s < 600; s++) {
        Position p = at(0, 8, kUtc + s * 1000);
        const double r = 25, a = 8.0 * s / r;
        p.lat += r * std::sin(a) / 111195.0;
        p.lon += r * std::cos(a) / 111195.0 / std::cos(52 * 3.14159265 / 180);
        REQUIRE(c.accept(1000 + s * 1000, kUtc + s * 1000, p));
        CHECK(known(p.speed));
    }
}

TEST_CASE("fix: the distance of a ride with a speed in knots")
{
    FixCheck c;
    Engine e;
    e.apply({ 0, Start{} });
    for (int s = 1; s <= 600; s++) {
        Position p = at(8.0 * s, 8.0 * 1.9438, kUtc + s * 1000);
        if (c.accept(s * 1000, kUtc + s * 1000, p))
            e.apply({ s * 1000, p });
        e.apply({ s * 1000 + 1, Tick{} });
    }
    // The first window is the price
    CHECK(e.totals().distance == doctest::Approx(4792 + 160).epsilon(0.02));
    CHECK(e.speed() == doctest::Approx(8).epsilon(0.02));
}

TEST_CASE("fix: jumps are the engine's")
{
    FixCheck c;
    Engine e;
    e.apply({ 0, Start{} });
    for (int s = 1; s <= 300; s++) {
        Position p = at(5.0 * s + (s % 50 == 0 ? 900 : 0), 5, kUtc + s * 1000);
        if (c.accept(s * 1000, kUtc + s * 1000, p))
            e.apply({ s * 1000, p });
        e.apply({ s * 1000 + 1, Tick{} });
    }
    CHECK(e.totals().distance == doctest::Approx(1495).epsilon(0.02));
}
