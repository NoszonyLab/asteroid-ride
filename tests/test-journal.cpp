// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <random>

#include "bytes.h"
#include "sim.h"
#include "store.h"

using namespace ride;
namespace fs = std::filesystem;

namespace {

struct Dir {
    std::string path;
    Dir()
    {
        char t[] = "/tmp/ride-test-XXXXXX";
        path = mkdtemp(t);
    }
    ~Dir() { fs::remove_all(path); }
    std::string operator/(const char *n) const { return path + "/" + n; }
};

void write(const std::string &p, const std::vector<uint8_t> &b)
{
    FILE *f = fopen(p.c_str(), "w");
    REQUIRE(f);
    fwrite(b.data(), 1, b.size(), f);
    fclose(f);
}

std::string record(const Dir &d, const std::vector<Event> &events, const char *name = "ride-1.journal")
{
    JournalWriter w;
    JournalHeader h;
    h.base = events.front().t;
    h.boot[3] = 7;
    REQUIRE(w.create(d / name, h) == 0);
    for (const Event &e : events)
        REQUIRE(w.append(e) == 0);
    w.close();
    return d / name;
}

} // namespace

TEST_CASE("journal: what went in comes out")
{
    Dir d;
    sim::Config c;
    c.seconds = 600;
    sim::Ride r = sim::make(c);
    r.events.push_back({ r.events.back().t + 1, Settings{ false, 1.5f, { 1, 2, 3, 4, 5 } } });
    r.events.push_back({ r.events.back().t + 1, Pause{} });
    r.events.push_back({ r.events.back().t + 1, Resume{} });
    r.events.push_back({ r.events.back().t + 1, Lap{} });
    r.events.push_back({ r.events.back().t + 1, Finish{} });
    Journal j = readJournal(record(d, r.events));
    REQUIRE(j.valid);
    CHECK(j.header.boot[3] == 7);
    CHECK(j.skipped == 0);
    REQUIRE(j.events.size() == r.events.size());
    for (size_t i = 0; i < j.events.size(); i++)
        CHECK(encodeEvent(j.events[i], c.boot) == encodeEvent(r.events[i], c.boot));
}

TEST_CASE("journal: cut at every byte of its end")
{
    Dir d;
    sim::Config c;
    c.seconds = 120;
    sim::Ride r = sim::make(c);
    std::string p = record(d, r.events);
    std::vector<uint8_t> b;
    REQUIRE(readFile(p, b));
    size_t last = 0;
    for (size_t n = 0; n <= b.size(); n += n < 400 || n > b.size() - 400 ? 1 : 37) {
        write(p, { b.begin(), b.begin() + long(n) });
        Journal j = readJournal(p);
        CHECK(j.valid == (n >= 37));
        CHECK(j.events.size() >= last);
        CHECK(j.goodSize + j.skipped >= n);
        last = j.events.size();

        // and recording goes on behind it
        JournalWriter w;
        if (j.valid) {
            REQUIRE(w.reopen(p, j.header, j.goodSize) == 0);
            REQUIRE(w.append({ c.boot + 500000, Finish{} }) == 0);
            w.close();
            Journal k = readJournal(p);
            CHECK(k.events.size() == j.events.size() + 1);
            CHECK(k.skipped == 0);
        }
    }
    CHECK(last == r.events.size());
}

TEST_CASE("journal: damage in the middle costs what it hits")
{
    Dir d;
    sim::Config c;
    c.seconds = 600;
    sim::Ride r = sim::make(c);
    std::string p = record(d, r.events);
    std::vector<uint8_t> b;
    REQUIRE(readFile(p, b));
    std::mt19937 rng(3);
    std::vector<uint8_t> x = b;
    for (int i = 0; i < 20; i++)
        x[100 + rng() % (x.size() - 100)] ^= uint8_t(1 + rng() % 255);
    write(p, x);
    Journal j = readJournal(p);
    REQUIRE(j.valid);
    CHECK(j.events.size() >= r.events.size() - 40);
    CHECK(j.skipped > 0);
    Saved s = finalize(p, d / "rides");
    CHECK(s.error == 0);
    CHECK(readFit(s.file).complete);

    // Not a journal at all
    for (int i = 0; i < 200; i++) {
        std::vector<uint8_t> junk(rng() % 3000);
        for (uint8_t &v : junk)
            v = uint8_t(rng() % 4 ? rng() : 0xA5);
        write(p, junk);
        CHECK(!readJournal(p).valid);
        CHECK(finalize(p, d / "rides").file.empty());
        CHECK(!fs::exists(p));
    }
}

TEST_CASE("journal: the engine after a crash is the engine before it")
{
    Dir d;
    sim::Config c;
    c.seconds = 3000;
    c.speed = sim::lights;
    c.slope = sim::hills;
    sim::Ride r = sim::make(c);
    Engine live;
    for (const Event &e : r.events)
        live.apply(e);
    Engine again;
    for (const Event &e : readJournal(record(d, r.events)).events)
        again.apply(e);
    CHECK(again.totals().distance == live.totals().distance);
    CHECK(again.totals().ascent == live.totals().ascent);
    CHECK(again.totals().hrSum == live.totals().hrSum);
    CHECK(again.totals().moving == live.totals().moving);
    CHECK(again.track().size() == live.track().size());
}

TEST_CASE("store: a crash anywhere in the making of the file")
{
    Dir d;
    sim::Config c;
    c.seconds = 900;
    std::string p = record(d, sim::make(c).events);
    std::vector<uint8_t> b;
    REQUIRE(readFile(p, b));
    Saved s = finalize(p, d / "rides");
    REQUIRE(s.error == 0);
    CHECK(!fs::exists(p));
    CHECK(fs::path(s.file).filename() == "20260528-222640.fit"); // local time

    // Before the journal was removed
    write(p, b);
    Saved t = finalize(p, d / "rides");
    CHECK(t.file == s.file);
    CHECK(listFiles(d / "rides", ".fit").size() == 1);

    // A half written one
    write(d / "rides/.20260528-222640.part", { 1, 2, 3 });
    fs::remove(s.file);
    write(p, b);
    CHECK(finalize(p, d / "rides").file == s.file);
    CHECK(!fs::exists(d / "rides/.20260528-222640.part"));

    // Another ride of the same second
    write(s.file, { 1, 2, 3 });
    write(p, b);
    CHECK(finalize(p, d / "rides").file == d / "rides/20260528-222640-2.fit");
}

TEST_CASE("store: no room keeps the journal")
{
    Dir d;
    sim::Config c;
    c.seconds = 60;
    std::string p = record(d, sim::make(c).events);
    write(d / "rides", { 1 }); // not a directory
    Saved s = finalize(p, d / "rides");
    CHECK(s.error == ENOTDIR);
    CHECK(fs::exists(p));
}

TEST_CASE("journal: a full disk")
{
    JournalWriter w;
    JournalHeader h;
    CHECK(w.create("/nowhere/at/all", h) == ENOENT);
    CHECK(w.append({ 0, Tick{} }) == EBADF);
    CHECK(w.reopen("/dev/full", h, 0) != 0);
}

TEST_CASE("store: a start and nothing else is not a ride")
{
    Dir d;
    std::string p = record(d, { { 1000, Start{} }, { 1400, Finish{} } });
    Saved s = finalize(p, d / "rides");
    CHECK(s.error == 0);
    CHECK(s.file.empty());
    CHECK(!fs::exists(p));
}
