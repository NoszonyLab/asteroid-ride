// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <filesystem>

#include "bytes.h"
#include "sim.h"
#include "store.h"

using namespace ride;

TEST_CASE("crc: the check value of CRC-16/ARC, which FIT uses")
{
    CHECK(crc16(reinterpret_cast<const uint8_t *>("123456789"), 9) == 0xBB3D);
}

TEST_CASE("fit: read back")
{
    sim::Config c;
    c.seconds = 1800;
    c.slope = sim::hills;
    c.speed = sim::lights;
    c.fix = [](double s) { return s < 700 || s > 760; };
    sim::Ride r = sim::make(c);
    char t[] = "/tmp/ride-test-XXXXXX";
    std::string dir = mkdtemp(t);
    JournalWriter w;
    JournalHeader h;
    h.base = c.boot;
    REQUIRE(w.create(dir + "/j.journal", h) == 0);
    Engine e;
    for (const Event &ev : r.events) {
        w.append(ev);
        e.apply(ev);
    }
    w.close();
    Saved s = finalize(dir + "/j.journal", dir);
    REQUIRE(s.error == 0);
    FitFile f = readFit(s.file);
    REQUIRE(f.valid);
    REQUIRE(f.complete);
    CHECK(f.summary.distance == doctest::Approx(e.totals().distance).epsilon(0.0001));
    CHECK(f.summary.timer == doctest::Approx(e.totals().timer / 1000.0));
    CHECK(f.summary.ascent == doctest::Approx(e.totals().ascent).epsilon(0.02));
    CHECK(f.summary.maxHr == e.totals().maxHr);
    CHECK(f.summary.tzOffset == 7200);
    CHECK(f.summary.start == c.utc);
    CHECK(f.summary.laps == 1);
    CHECK(f.points.size() == size_t(e.totals().timer / 1000));
    int64_t last = 0;
    double d = 0;
    bool unknownInTunnel = false;
    for (const FitPoint &p : f.points) {
        CHECK(p.utc > last);
        CHECK(p.distance >= d);
        last = p.utc;
        d = p.distance;
        unknownInTunnel |= !known(p.lat);
    }
    CHECK(unknownInTunnel);

    CHECK(writeGpx(s.file, dir + "/r.gpx") == 0);
    std::vector<uint8_t> x;
    REQUIRE(readFile(dir + "/r.gpx", x));
    std::string text(x.begin(), x.end());
    CHECK(text.find("<trkpt lat=\"52.4") != std::string::npos);
    CHECK(text.find("</trkseg>\n<trkseg>") != std::string::npos);

    REQUIRE(readFile(s.file, x));
    x[x.size() / 2] ^= 1;
    FILE *o = fopen(s.file.c_str(), "w");
    fwrite(x.data(), 1, x.size(), o);
    fclose(o);
    CHECK(!readFit(s.file).valid);
    CHECK(writeGpx(s.file, dir + "/r.gpx") != 0);
    std::filesystem::remove_all(dir);
}
