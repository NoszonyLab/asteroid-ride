// SPDX-License-Identifier: GPL-3.0-or-later
#include "store.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "bytes.h"

namespace ride {

namespace {

void syncDir(const std::string &dir)
{
    int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        fsync(fd);
        ::close(fd);
    }
}

std::string dirOf(const std::string &path)
{
    size_t i = path.find_last_of('/');
    return i == std::string::npos ? "." : path.substr(0, i);
}

std::string format(int64_t utcMs, const char *fmt)
{
    time_t t = time_t((utcMs + 500) / 1000);
    struct tm tm;
    char buf[64];
    gmtime_r(&t, &tm);
    strftime(buf, sizeof buf, fmt, &tm);
    return buf;
}

struct FitSink : Sink {
    FitWriter w;
    const Engine *clock = nullptr; // a run before this one: its clock is the final one
    size_t laps = 0;
    size_t records = 0;

    void record(const Record &r) override
    {
        w.record(r, clock->utc(r.t));
        records++;
    }
    void lap(const LapData &l, int index) override
    {
        w.lap(l, index, clock->utc(l.start), clock->utc(l.end), size_t(index) + 1 < laps);
    }
    void timer(int64_t t, bool running, bool automatic) override { w.timer(clock->utc(t), running, automatic); }
};

} // namespace

int makeDirs(const std::string &path)
{
    for (size_t i = 1; i <= path.size(); i++)
        if (i == path.size() || path[i] == '/')
            if (mkdir(path.substr(0, i).c_str(), 0755) && errno != EEXIST)
                return errno;
    return 0;
}

std::vector<std::string> listFiles(const std::string &dir, const std::string &suffix)
{
    std::vector<std::string> names;
    if (DIR *d = opendir(dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            std::string n = e->d_name;
            if (n[0] != '.' && n.size() > suffix.size() && n.ends_with(suffix))
                names.push_back(n);
        }
        closedir(d);
    }
    std::sort(names.begin(), names.end());
    return names;
}

Saved finalize(const std::string &path, const std::string &rides)
{
    Saved out;
    Journal j = readJournal(path);
    if (!j.valid || j.events.empty()) {
        struct stat st;
        if (stat(path.c_str(), &st))
            out.error = errno;
        else
            unlink(path.c_str()); // died before its first event
        return out;
    }
    int64_t last = j.events.back().t;
    if (!std::holds_alternative<Finish>(j.events.back().data))
        j.events.push_back({ last, Finish{} });

    Engine first;
    for (const Event &e : j.events)
        first.apply(e);
    if (first.totals().timer == 0) {
        unlink(path.c_str());
        return out;
    }

    if ((out.error = makeDirs(rides)))
        return out;
    std::string name = format(first.utc(first.startTime()) + first.tzOffset() * 1000LL, "%Y%m%d-%H%M%S");
    std::string temp = rides + "/." + name + ".part";
    FitSink sink;
    sink.clock = &first;
    sink.laps = first.laps().size();
    out.error = sink.w.open(temp, first.utc(first.startTime()));
    Engine second(&sink);
    if (!out.error) {
        for (const Event &e : j.events)
            second.apply(e);
        out.error = sink.w.finish(second);
    }
    if (!out.error) {
        FitFile check = readFit(temp);
        if (!check.valid || !check.complete || check.points.size() != sink.records)
            out.error = EIO;
    }
    if (out.error) {
        unlink(temp.c_str());
        return out;
    }

    std::vector<uint8_t> fresh, old;
    readFile(temp, fresh);
    std::string file = rides + "/" + name + ".fit";
    for (int n = 2; access(file.c_str(), F_OK) == 0; n++) {
        if (readFile(file, old) && old == fresh)
            break; // the crash was after the rename
        file = rides + "/" + name + "-" + std::to_string(n) + ".fit";
    }
    if (rename(temp.c_str(), file.c_str())) {
        out.error = errno;
        unlink(temp.c_str());
        return out;
    }
    syncDir(rides);
    unlink(path.c_str());
    syncDir(dirOf(path));
    out.file = file;
    return out;
}

int writeGpx(const std::string &fit, const std::string &gpx)
{
    FitFile f = readFit(fit);
    if (!f.valid)
        return EINVAL;
    std::string temp = gpx + ".part";
    FILE *o = fopen(temp.c_str(), "we");
    if (!o)
        return errno;
    fprintf(o, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<gpx version=\"1.1\" creator=\"asteroid-ride\" xmlns=\"http://www.topografix.com/GPX/1/1\"\n"
               " xmlns:tpx=\"http://www.garmin.com/xmlschemas/TrackPointExtension/v1\">\n"
               "<metadata><time>%s</time></metadata>\n<trk><type>cycling</type>\n<trkseg>\n",
            format(f.summary.start, "%Y-%m-%dT%H:%M:%SZ").c_str());
    int64_t last = 0;
    bool any = false;
    for (const FitPoint &p : f.points) {
        if (!known(p.lat) || !known(p.lon))
            continue;
        if (any && p.utc - last > 10000) // a pause or a tunnel
            fprintf(o, "</trkseg>\n<trkseg>\n");
        last = p.utc;
        any = true;
        fprintf(o, "<trkpt lat=\"%.7f\" lon=\"%.7f\">", p.lat, p.lon);
        if (known(p.altitude))
            fprintf(o, "<ele>%.1f</ele>", p.altitude);
        fprintf(o, "<time>%s</time>", format(p.utc, "%Y-%m-%dT%H:%M:%SZ").c_str());
        if (p.hr)
            fprintf(o, "<extensions><tpx:TrackPointExtension><tpx:hr>%d</tpx:hr></tpx:TrackPointExtension></extensions>",
                    p.hr);
        fprintf(o, "</trkpt>\n");
    }
    fprintf(o, "</trkseg>\n</trk>\n</gpx>\n");
    int e = ferror(o) ? EIO : 0;
    if (!e && (fflush(o) || fsync(fileno(o))))
        e = errno;
    if (fclose(o) && !e)
        e = errno;
    if (!e && rename(temp.c_str(), gpx.c_str()))
        e = errno;
    if (e)
        unlink(temp.c_str());
    return e;
}

} // namespace ride
