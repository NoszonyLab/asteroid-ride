// SPDX-License-Identifier: GPL-3.0-or-later
//
// The rides on the disk: a journal while one is recorded, a FIT file when it is
// over, GPX on request.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "engine.h"
#include "fit.h"
#include "journal.h"

namespace ride {

struct Paths {
    std::string rides;    // <date>-<time>.fit
    std::string journals; // ride-<utc ms>.journal
};

int makeDirs(const std::string &path); // 0 or errno
std::vector<std::string> listFiles(const std::string &dir, const std::string &suffix); // names, sorted

struct Saved {
    std::string file; // empty: nothing was worth a file
    int error = 0;    // errno; the journal stays
};

// A finished FIT file takes the place of the journal; safe to repeat after a
// crash at any point of it.
Saved finalize(const std::string &journal, const std::string &rides);

int writeGpx(const std::string &fit, const std::string &gpx);

} // namespace ride
