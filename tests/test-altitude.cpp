// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "engine.h"
#include "sim.h"

using namespace ride;

namespace {

struct Result {
    double ascent, descent, altitude; // at the end
    double gradeRms, gradeShown;      // percent; share of riding seconds with a grade
    double altitudeRms;               // m, after ten minutes
};

Result run(const sim::Config &c, double *truthAscent = nullptr)
{
    sim::Ride r = sim::make(c);
    struct Grades : Sink {
        std::vector<Record> records;
        void record(const Record &x) override { records.push_back(x); }
    } sink;
    Engine e(&sink);
    for (const Event &ev : r.events)
        e.apply(ev);
    double sum = 0, asum = 0;
    int n = 0, an = 0, riding = 0;
    for (const Record &x : sink.records) {
        size_t s = size_t((x.t - c.boot) / 1000);
        if (s < 1 || s > r.grade.size())
            continue;
        riding += r.speed[s - 1] > 2;
        if (known(x.grade)) {
            // The window ends here and reaches back 80 m: compare with its middle
            size_t back = std::min<size_t>(s - 1, size_t(40 / std::max(1.0, r.speed[s - 1])));
            double d = x.grade - r.grade[s - 1 - back];
            sum += d * d;
            n++;
        }
        if (s > 600 && known(x.altitude)) {
            double d = x.altitude - r.altitude[s - 1];
            asum += d * d;
            an++;
        }
    }
    if (truthAscent)
        *truthAscent = r.ascent;
    Result out{ e.totals().ascent, e.totals().descent, e.altitude(), n ? std::sqrt(sum / n) : NAN,
                riding ? double(n) / riding : 0, an ? std::sqrt(asum / an) : NAN };
    MESSAGE("ascent " << out.ascent << " (" << r.ascent << ") descent " << out.descent << " (" << r.descent
            << ") altitude rms " << out.altitudeRms << " grade rms " << out.gradeRms << " shown " << out.gradeShown);
    return out;
}

} // namespace

TEST_CASE("climb: turning points lose nothing to the threshold")
{
    Climb c(2);
    for (double a : { 0.0, 5.0, 10.0, 9.0, 10.0, 4.0, 5.5, 4.0, 14.0 })
        c.add(a);
    CHECK(c.ascent() == doctest::Approx(20));
    CHECK(c.descent() == doctest::Approx(6));
}

TEST_CASE("climb: what stays within the threshold is nothing")
{
    Climb c(2);
    for (int i = 0; i < 10000; i++)
        c.add(0.9 * std::sin(i * 0.7));
    CHECK(c.ascent() == 0);
    CHECK(c.descent() == 0);
}

TEST_CASE("altitude: rolling hills")
{
    sim::Config c;
    c.slope = sim::hills;
    c.seconds = 7200;
    for (uint32_t seed = 1; seed <= 5; seed++) {
        c.seed = seed;
        double truth;
        Result r = run(c, &truth);
        CHECK(r.ascent == doctest::Approx(truth).epsilon(0.05));
        CHECK(r.altitudeRms < 6);
        CHECK(r.gradeRms < 1.5);
        CHECK(r.gradeShown > 0.95);
    }
}

TEST_CASE("altitude: a flat ride climbs next to nothing")
{
    sim::Config c;
    c.seconds = 3 * 3600;
    for (uint32_t seed = 1; seed <= 5; seed++) {
        c.seed = seed;
        Result r = run(c);
        CHECK(r.ascent < 25);
        CHECK(r.gradeRms < 1);
    }
}

TEST_CASE("altitude: weather, 2 hPa in an hour, is corrected by GNSS")
{
    sim::Config c;
    c.seconds = 3 * 3600;
    c.drift = 200; // 17 m/h
    for (uint32_t seed = 1; seed <= 5; seed++) {
        c.seed = seed;
        Result r = run(c);
        CHECK(r.altitudeRms < 9);
        CHECK(r.ascent + r.descent < 50); // 50 m of drift alone
    }
}

TEST_CASE("altitude: pressure steps are no climbs")
{
    sim::Config c;
    c.seconds = 3600;
    c.pressureStep = [](double s) { return std::fmod(s, 120) < 20 ? 60.0 : 0.0; }; // 5 m, every two minutes
    Result r = run(c);
    CHECK(r.ascent < 25); // 150 m of steps
    CHECK(r.gradeRms < 1.5);
}

TEST_CASE("altitude: the barometer starts with an error GNSS finds out")
{
    sim::Config c;
    c.drift = 0;
    c.pressureStep = [](double) { return -800.0; }; // a low, 68 m
    Result r = run(c);
    CHECK(r.altitudeRms < 9);
    CHECK(r.ascent < 20);
}

TEST_CASE("altitude: wrong GNSS altitudes for a while are not believed")
{
    sim::Config c;
    c.altitudeError = [](double s) { return s > 1800 && s < 1890 ? 400.0 : 0.0; };
    Result r = run(c);
    CHECK(r.altitudeRms < 9);
    CHECK(r.ascent < 20);
}

TEST_CASE("altitude: the geoid arrives late")
{
    sim::Config c;
    c.slope = sim::hills;
    sim::Ride r = sim::make(c);
    Engine e;
    int n = 0;
    for (Event ev : r.events) {
        if (Position *p = std::get_if<Position>(&ev.data); p && n++ < 900)
            p->altitude = kNaNf;
        e.apply(ev);
    }
    CHECK(e.altitude() == doctest::Approx(r.altitude.back()).epsilon(0.15));
    CHECK(e.totals().ascent == doctest::Approx(r.ascent).epsilon(0.08));
}

TEST_CASE("altitude: no grade standing, pushing the bicycle, or without a barometer")
{
    sim::Config c;
    c.slope = [](double) { return 0.06; };
    c.speed = [](double s) { return s < 300 ? 6.0 : s < 600 ? 1.0 : 0.0; };
    c.seconds = 900;
    sim::Ride r = sim::make(c);
    Engine e;
    for (const Event &ev : r.events) {
        e.apply(ev);
        double s = (ev.t - c.boot) / 1000.0;
        if (s > 20 && s < 300)
            CHECK(e.grade() == doctest::Approx(6).epsilon(0.35));
        if (s > 310)
            CHECK(!known(e.grade()));
    }
    c.baro = [](double) { return false; };
    Engine g;
    for (const Event &ev : sim::make(c).events) {
        g.apply(ev);
        CHECK(!known(g.grade()));
    }
    CHECK(known(g.altitude()));
}

TEST_CASE("altitude: without a barometer GNSS alone gives a rough climb")
{
    sim::Config c;
    c.baro = [](double) { return false; };
    c.slope = [](double m) { return 0.06 * std::sin(m / 1500); };
    c.seconds = 7200;
    double truth;
    Result r = run(c, &truth);
    CHECK(r.ascent == doctest::Approx(truth).epsilon(0.2));
}

TEST_CASE("altitude: the barometer comes late or leaves for a while")
{
    sim::Config c;
    c.slope = sim::hills;
    c.seconds = 5400;
    c.baro = [](double s) { return s > 300 && !(s > 2000 && s < 2300); };
    double truth;
    Result r = run(c, &truth);
    CHECK(r.ascent == doctest::Approx(truth).epsilon(0.25));
    CHECK(r.altitudeRms < 12);
}

TEST_CASE("altitude: a windy day in the hills, with everything at once")
{
    sim::Config c;
    c.slope = sim::hills;
    c.seconds = 3 * 3600;
    c.drift = 100;
    c.gusts = 12;
    c.dynamic = 0.3;
    c.altitudeNoise = 10;
    // Slow uphill, fast downhill, a stop every ten minutes
    double at = 0;
    c.speed = [&](double s) {
        double v = std::fmod(s, 600) > 540 ? 0 : std::clamp(6.5 - 60 * sim::hills(at), 2.5, 14.0);
        at += v;
        return v;
    };
    c.fix = [](double s) { return std::fmod(s, 1500) > 45; };
    for (uint32_t seed = 1; seed <= 5; seed++) {
        c.seed = seed;
        at = 0;
        double truth;
        Result r = run(c, &truth);
        CHECK(r.ascent == doctest::Approx(truth).epsilon(0.12));
        CHECK(r.altitudeRms < 10);
        CHECK(r.gradeRms < 2.5);
    }
}
