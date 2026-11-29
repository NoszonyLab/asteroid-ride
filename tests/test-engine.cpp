// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "engine.h"
#include "sim.h"

using namespace ride;

namespace {

Engine run(const sim::Config &c, sim::Ride *out = nullptr)
{
    sim::Ride r = sim::make(c);
    Engine e;
    for (const Event &ev : r.events)
        e.apply(ev);
    if (out)
        *out = r;
    return e;
}

} // namespace

TEST_CASE("engine: a steady hour")
{
    sim::Ride r;
    Engine e = run({}, &r);
    CHECK(e.totals().distance == doctest::Approx(r.distance).epsilon(0.01));
    CHECK(e.totals().timer == doctest::Approx(3600000).epsilon(0.001));
    CHECK(e.totals().moving == doctest::Approx(3600000).epsilon(0.002));
    CHECK(e.totals().maxSpeed == doctest::Approx(6.0).epsilon(0.08));
    CHECK(e.totals().avgHr() == doctest::Approx(130).epsilon(0.02));
    CHECK(e.laps().empty());
    CHECK(e.track().size() <= 1000);
}

TEST_CASE("engine: a city with lights")
{
    sim::Config c;
    c.speed = sim::lights;
    c.seconds = 7200;
    sim::Ride r;
    Engine e = run(c, &r);
    CHECK(e.totals().distance == doctest::Approx(r.distance).epsilon(0.015));
    CHECK(e.totals().moving / 1000.0 == doctest::Approx(r.moving).epsilon(0.03));
    CHECK(std::llabs(e.totals().timer - e.totals().moving) <= 1000);
    CHECK(e.elapsed() >= 7199000);
}

TEST_CASE("engine: without auto-pause the timer runs on, moving time does not")
{
    sim::Config c;
    c.speed = sim::lights;
    sim::Ride r = sim::make(c);
    std::get<Start>(r.events[0].data).settings.autoPause = false;
    Engine e;
    for (const Event &ev : r.events)
        e.apply(ev);
    CHECK(e.totals().timer / 1000.0 == doctest::Approx(3600).epsilon(0.002));
    CHECK(e.totals().moving / 1000.0 == doctest::Approx(r.moving).epsilon(0.03));
    CHECK(!e.autoPaused());
}

TEST_CASE("engine: standing does not add up to a distance")
{
    sim::Config c;
    c.speed = [](double) { return 0.0; };
    c.speedNoise = 0.3;
    Engine e = run(c);
    CHECK(e.totals().distance < 60);
    CHECK(e.autoPaused());
    CHECK(e.totals().timer < 120000);
}

TEST_CASE("engine: tunnels")
{
    sim::Config c;
    c.turn = [](double) { return 90.0; };
    c.fix = [](double s) { return !(s > 600 && s < 690) && !(s > 1800 && s < 1900); };
    sim::Ride r;
    Engine e = run(c, &r);
    CHECK(e.totals().distance == doctest::Approx(r.distance).epsilon(0.01));
    CHECK(e.totals().moving == doctest::Approx(3600000).epsilon(0.005));

    // A stop at its entrance
    c.speed = [](double s) { return s > 560 && s < 605 ? 0.0 : 6.0; };
    c.fix = [](double s) { return !(s > 600 && s < 690); };
    Engine g = run(c, &r);
    CHECK(g.totals().distance == doctest::Approx(r.distance).epsilon(0.01));
    CHECK(g.totals().moving / 1000.0 == doctest::Approx(r.moving).epsilon(0.01));

    // Standing in one
    c.speed = [](double s) { return s > 602 && s < 1200 ? 0.0 : 6.0; };
    c.fix = [](double s) { return !(s > 600 && s < 1205); };
    Engine f = run(c, &r);
    CHECK(f.totals().distance == doctest::Approx(r.distance).epsilon(0.01));
    CHECK(f.totals().moving / 1000.0 == doctest::Approx(r.moving).epsilon(0.02));
}

TEST_CASE("engine: no fix for the first ten minutes")
{
    sim::Config c;
    c.fix = [](double s) { return s > 600; };
    Engine e = run(c);
    CHECK(e.totals().distance == doctest::Approx(3000 * 6).epsilon(0.02));
    CHECK(e.totals().timer == doctest::Approx(3600000).epsilon(0.001));
    CHECK(known(e.startLat()));
}

TEST_CASE("engine: never a fix")
{
    sim::Config c;
    c.fix = [](double) { return false; };
    Engine e = run(c);
    CHECK(e.totals().distance == 0);
    CHECK(e.totals().moving == 0);
    CHECK(e.totals().timer == doctest::Approx(3600000).epsilon(0.001));
    CHECK(!known(e.speed()));
    CHECK(e.totals().avgSpeed() == 0);
}

TEST_CASE("engine: a reflection and bad fixes change nothing")
{
    sim::Config c;
    sim::Ride r = sim::make(c);
    Engine e;
    int n = 0;
    for (Event ev : r.events) {
        if (Position *p = std::get_if<Position>(&ev.data)) {
            n++;
            if (n % 500 == 0)
                p->lat += 0.02;
            if (n % 700 == 0)
                p->speed = 38;
            if (n % 900 == 0)
                p->hAcc = 300;
            if (n % 1100 == 0)
                p->lat = p->lon = 0;
            if (n % 1300 == 0)
                p->lat = kNaN;
        }
        e.apply(ev);
    }
    CHECK(e.totals().distance == doctest::Approx(r.distance).epsilon(0.02));
    CHECK(e.totals().maxSpeed < 7);
}

TEST_CASE("engine: heart rate, zones and lost contact")
{
    sim::Config c;
    c.seconds = 1200;
    c.hr = [](double s) { return s <= 600 ? 120.0 : 160.0; };
    c.contact = [](double s) { return !(s > 300 && s <= 600); };
    Engine e = run(c);
    CHECK(e.totals().hrTime / 1000.0 == doctest::Approx(900).epsilon(0.01));
    CHECK(e.totals().maxHr == 160);
    CHECK(e.totals().zoneTime[2] / 1000.0 == doctest::Approx(300).epsilon(0.02)); // 114 to 132
    CHECK(e.totals().zoneTime[4] / 1000.0 == doctest::Approx(600).epsilon(0.02)); // 152 to 170
    CHECK(e.zone(0) == 0);
    CHECK(e.zone(94) == 0);
    CHECK(e.zone(95) == 1);
    CHECK(e.zone(171) == 5);

    // A sensor that went silent is no heart rate for ever
    Engine f;
    f.apply({ 0, Start{} });
    f.apply({ 100, HeartRate{ 120 } });
    for (int s = 1; s < 60; s++)
        f.apply({ s * 1000, Tick{} });
    CHECK(f.hr() == 120);
    for (int s = 60; s < 65; s++)
        f.apply({ s * 1000, Tick{} });
    CHECK(f.hr() == 0);
}

TEST_CASE("engine: pauses and laps")
{
    sim::Config c;
    c.seconds = 1800;
    sim::Ride r = sim::make(c);
    Engine e;
    for (const Event &ev : r.events) {
        double s = (ev.t - c.boot) / 1000.0;
        e.apply(ev);
        if (s == 600.5)
            e.apply({ ev.t + 1, Lap{} });
        if (s == 601.5)
            e.apply({ ev.t + 1, Lap{} }); // a bounce
        if (s == 900.5)
            e.apply({ ev.t + 1, Pause{} });
        if (s == 1000.5) {
            CHECK(e.state() == Engine::State::Paused);
            e.apply({ ev.t + 1, Lap{} }); // none in a pause
        }
        if (s == 1200.5)
            e.apply({ ev.t + 1, Resume{} });
    }
    e.apply({ c.boot + 1800600, Finish{} });
    REQUIRE(e.laps().size() == 2);
    CHECK(e.totals().timer / 1000.0 == doctest::Approx(1500).epsilon(0.003));
    CHECK(e.totals().distance == doctest::Approx(1500 * 6).epsilon(0.02));
    CHECK(e.laps()[0].totals.distance == doctest::Approx(600 * 6).epsilon(0.02));
    CHECK(e.laps()[0].totals.distance + e.laps()[1].totals.distance == doctest::Approx(e.totals().distance));
    CHECK(e.laps()[0].totals.timer + e.laps()[1].totals.timer == e.totals().timer);
    CHECK(e.laps()[0].totals.hrTime + e.laps()[1].totals.hrTime == e.totals().hrTime);
    CHECK(e.state() == Engine::State::Finished);
    e.apply({ c.boot + 1900000, Resume{} });
    CHECK(e.state() == Engine::State::Finished);
}

TEST_CASE("engine: a lift during a pause is no climb")
{
    Engine e;
    e.apply({ 0, Start{} });
    auto at = [&](int s, double h) {
        e.apply({ s * 1000, Pressure{ float(101325 * std::pow(1 - h / 44330.77, 1 / 0.190263)) } });
        e.apply({ s * 1000 + 100, Tick{} });
    };
    for (int s = 1; s < 60; s++)
        at(s, 100);
    e.apply({ 60000, Pause{} });
    for (int s = 61; s < 160; s++)
        at(s, 100 + (s - 60) * 0.8);
    e.apply({ 160000, Resume{} });
    for (int s = 161; s < 260; s++)
        at(s, 180);
    CHECK(e.totals().ascent < 1);
}

TEST_CASE("engine: a wrong clock is put right by GNSS, for the whole ride")
{
    sim::Config c;
    c.clockError = -5LL * 365 * 86400 * 1000;
    Engine e = run(c);
    CHECK(e.clockByGnss());
    CHECK(std::llabs(e.utc(c.boot) - c.utc) < 1000);

    // A receiver that wakes up with a date of its own, and corrects it
    sim::Ride r = sim::make({});
    Engine f;
    int n = 0;
    for (Event ev : r.events) {
        if (Position *p = std::get_if<Position>(&ev.data); p && n++ < 60)
            p->utc -= 1024LL * 7 * 86400 * 1000 / 8;
        f.apply(ev);
    }
    CHECK(std::llabs(f.utc(c.boot) - c.utc) < 1000);
}

TEST_CASE("engine: an outage is elapsed time, its straight line counts")
{
    sim::Config c;
    c.turn = [](double) { return 0.0; };
    sim::Ride r = sim::make(c);
    Engine e;
    for (const Event &ev : r.events) {
        double s = (ev.t - c.boot) / 1000.0;
        if (s > 1000 && s < 1120)
            continue;
        e.apply(ev);
    }
    CHECK(e.totals().distance == doctest::Approx(r.distance).epsilon(0.01));
    CHECK(e.totals().moving == doctest::Approx(3600000).epsilon(0.005));
    CHECK(e.totals().timer == doctest::Approx(3600000).epsilon(0.005));
}

TEST_CASE("engine: events out of order, twice, or before the start")
{
    Engine e;
    e.apply({ 500, Tick{} });
    e.apply({ 600, Position{ 52, 17 } });
    e.apply({ 700, Lap{} });
    e.apply({ 1000, Start{} });
    e.apply({ 1000, Start{} });
    e.apply({ 3000, Tick{} });
    e.apply({ 2000, Tick{} });
    Position p{ 52, 17 };
    p.speed = 5;
    e.apply({ 2500, p });
    e.apply({ 2500, p });
    CHECK(e.totals().distance == 0);
    CHECK(e.elapsed() == 2000);
}

TEST_CASE("engine: the track stays small")
{
    sim::Config c;
    c.seconds = 5 * 3600;
    c.speed = [](double) { return 9.0; };
    Engine e = run(c);
    CHECK(e.track().size() <= 1000);
    CHECK(e.track().size() > 400);
}
