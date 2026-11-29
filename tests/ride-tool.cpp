// SPDX-License-Identifier: GPL-3.0-or-later
//
// Rides without a watch: makes one up, and turns journals into files.
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

#include "sim.h"
#include "store.h"

using namespace ride;

static int simulate(int argc, char **argv)
{
    std::string kind = argv[2];
    sim::Config c;
    c.seconds = argc > 4 ? atoi(argv[4]) : 3600;
    c.seed = argc > 5 ? uint32_t(atoi(argv[5])) : 1;
    c.utc = int64_t(time(nullptr)) * 1000;
    c.boot = 1000000;
    if (kind == "day" || kind == "rough") {
        c.slope = sim::hills;
        c.speed = [](double s) { return std::fmod(s, 900) > 860 ? 0 : 6.5 + 2 * std::sin(s / 90); };
        c.hr = [](double s) { return 138 + 32 * std::sin(s / 200) + 4 * std::sin(s / 7); };
    } else if (kind == "city") {
        c.speed = sim::lights;
    }
    if (kind == "rough") {
        c.gusts = 8;
        c.drift = 80;
        c.fix = [](double s) { return s > 60 && std::fmod(s, 1800) > 120; };
        c.contact = [](double s) { return std::fmod(s, 1000) > 150; };
        c.altitudeError = [](double s) { return s > 2000 && s < 2060 ? 300.0 : 0.0; };
        c.clockError = -40LL * 86400 * 1000;
        c.pressureStep = [](double s) { return std::fmod(s, 500) < 10 ? 70.0 : 0.0; };
    }
    sim::Ride r = sim::make(c);
    JournalWriter w;
    JournalHeader h;
    h.base = c.boot;
    remove(argv[3]);
    if (int e = w.create(argv[3], h)) {
        fprintf(stderr, "%s: %s\n", argv[3], strerror(e));
        return 1;
    }
    int n = 0;
    for (const Event &e : r.events) {
        if (int x = w.append(e)) {
            fprintf(stderr, "%s\n", strerror(x));
            return 1;
        }
        if (std::holds_alternative<Tick>(e.data) && ++n % 1200 == 0)
            w.append({ e.t + 1, Lap{} });
    }
    w.append({ r.events.back().t + 1, Finish{} });
    printf("{\"distance\": %.1f, \"ascent\": %.1f, \"descent\": %.1f, \"moving\": %.0f, \"start\": %lld}\n", r.distance,
           r.ascent, r.descent, r.moving, static_cast<long long>(c.utc));
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && !strcmp(argv[1], "sim"))
        return simulate(argc, argv);
    if (argc == 4 && !strcmp(argv[1], "finish")) {
        Saved s = finalize(argv[2], argv[3]);
        if (s.error)
            fprintf(stderr, "%s\n", strerror(s.error));
        else
            puts(s.file.c_str());
        return s.error != 0;
    }
    if (argc == 4 && !strcmp(argv[1], "gpx")) {
        int e = writeGpx(argv[2], argv[3]);
        if (e)
            fprintf(stderr, "%s\n", strerror(e));
        return e != 0;
    }
    if (argc == 3 && !strcmp(argv[1], "bench")) {
        // The engine's share of a ride: one line of microseconds per second of it
        Journal j = readJournal(argv[2]);
        struct timespec a, b;
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a);
        Engine e;
        for (const Event &ev : j.events)
            e.apply(ev);
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b);
        double us = (b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3;
        printf("%.2f us for each second of %lld\n", us / (e.elapsed() / 1000), static_cast<long long>(e.elapsed() / 1000));
        return 0;
    }
    fprintf(stderr, "usage: ride-tool sim steady|day|rough|city JOURNAL [SECONDS [SEED]]\n"
                    "       ride-tool finish JOURNAL DIRECTORY\n"
                    "       ride-tool gpx FIT GPX\n"
                    "       ride-tool bench JOURNAL\n");
    return 2;
}
