// SPDX-License-Identifier: GPL-3.0-or-later
#include "fit.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <unistd.h>

#include "bytes.h"

namespace ride {

namespace {

constexpr int64_t kEpoch = 631065600; // s, 1989-12-31 UTC

// Base types
enum : uint8_t { eEnum = 0x00, eU8 = 0x02, eS16 = 0x83, eU16 = 0x84, eS32 = 0x85, eU32 = 0x86, eString = 0x07,
                 eU32z = 0x8C };

enum : uint16_t { gFileId = 0, gSession = 18, gLap = 19, gRecord = 20, gEvent = 21, gActivity = 34, gCreator = 49 };
enum { lRecord = 0, lEvent = 1, lLap = 2, lOther = 3 };

uint32_t stamp(int64_t utcMs)
{
    return uint32_t(std::clamp<int64_t>((utcMs + 500) / 1000 - kEpoch, 0, UINT32_MAX - 1));
}

// Scaled, and the type's "invalid" for what is unknown or does not fit
uint16_t u16(double v, double scale = 1, double offset = 0)
{
    double x = std::round((v + offset) * scale);
    return known(v) && x >= 0 && x < 0xFFFF ? uint16_t(x) : 0xFFFF;
}

uint32_t u32(double v, double scale = 1)
{
    double x = std::round(v * scale);
    return known(v) && x >= 0 && x < 4294967295.0 ? uint32_t(x) : 0xFFFFFFFF;
}

uint8_t u8(double v)
{
    return known(v) && v >= 0.5 && v < 254.5 ? uint8_t(std::lround(v)) : 0xFF;
}

int32_t semicircles(double deg)
{
    return known(deg) ? int32_t(std::clamp(std::round(deg * (2147483648.0 / 180)), -2147483648.0, 2147483646.0))
                      : 0x7FFFFFFF;
}

int16_t s16(double v, double scale)
{
    double x = std::round(v * scale);
    return known(v) && std::fabs(x) < 0x7FFF ? int16_t(x) : int16_t(0x7FFF);
}

void putTotals(std::vector<uint8_t> &b, const Totals &t, double elapsedS)
{
    put(b, u32(elapsedS, 1000));
    put(b, u32(t.timer / 1000.0, 1000));
    put(b, u32(t.distance, 100));
    put(b, u32(t.moving / 1000.0, 1000));
    put(b, u16(t.timer > 0 ? t.distance / (t.timer / 1000.0) : 0, 1000));
    put(b, u16(t.maxSpeed, 1000));
    put(b, u16(std::round(t.ascent)));
    put(b, u16(std::round(t.descent)));
    put(b, u8(t.hrTime ? t.avgHr() : kNaN));
    put(b, u8(t.maxHr ? t.maxHr : kNaN));
    for (int64_t ms : t.zoneTime)
        put(b, u32(ms / 1000.0, 1000));
}

} // namespace

FitWriter::~FitWriter()
{
    if (m_file)
        fclose(m_file);
}

void FitWriter::bytes(const std::vector<uint8_t> &b)
{
    if (fwrite(b.data(), 1, b.size(), m_file) != b.size() && !m_error)
        m_error = errno ? errno : EIO;
    m_crc = crc16(b.data(), b.size(), m_crc);
    m_size += b.size();
}

void FitWriter::define(int local, uint16_t global, const std::vector<std::array<uint8_t, 3>> &fields)
{
    std::vector<uint8_t> b{ uint8_t(0x40 | local), 0, 0 };
    put(b, global);
    b.push_back(uint8_t(fields.size()));
    for (const auto &f : fields)
        b.insert(b.end(), f.begin(), f.end());
    bytes(b);
}

void FitWriter::message(int local, const std::vector<uint8_t> &payload)
{
    std::vector<uint8_t> b{ uint8_t(local) };
    b.insert(b.end(), payload.begin(), payload.end());
    bytes(b);
}

int FitWriter::open(const std::string &path, int64_t startUtc)
{
    m_file = fopen(path.c_str(), "w+e");
    if (!m_file)
        return errno;
    bytes(std::vector<uint8_t>(14)); // the header, when the size is known
    m_crc = 0;
    m_size = 0;

    static const char name[16] = "asteroid-ride";
    define(lOther, gFileId, { { 0, 1, eEnum }, { 1, 2, eU16 }, { 2, 2, eU16 }, { 3, 4, eU32z }, { 4, 4, eU32 },
                              { 8, sizeof name, eString } });
    std::vector<uint8_t> b;
    put<uint8_t>(b, 4);     // activity
    put<uint16_t>(b, 255);  // manufacturer: development
    put<uint16_t>(b, 1);
    put<uint32_t>(b, stamp(startUtc)); // one ride at a time: a serial number of sorts
    put<uint32_t>(b, stamp(startUtc));
    b.insert(b.end(), name, name + sizeof name);
    message(lOther, b);

    define(lOther, gCreator, { { 0, 2, eU16 } });
    b.clear();
    put<uint16_t>(b, 100);
    message(lOther, b);

    define(lEvent, gEvent, { { 253, 4, eU32 }, { 0, 1, eEnum }, { 1, 1, eEnum }, { 3, 4, eU32 } });
    define(lRecord, gRecord, { { 253, 4, eU32 }, { 0, 4, eS32 }, { 1, 4, eS32 }, { 5, 4, eU32 }, { 2, 2, eU16 },
                               { 6, 2, eU16 }, { 9, 2, eS16 }, { 3, 1, eU8 }, { 31, 1, eU8 } });
    define(lLap, gLap, { { 253, 4, eU32 }, { 2, 4, eU32 }, { 254, 2, eU16 }, { 0, 1, eEnum }, { 1, 1, eEnum },
                         { 24, 1, eEnum }, { 25, 1, eEnum },
                         { 3, 4, eS32 }, { 4, 4, eS32 }, { 5, 4, eS32 }, { 6, 4, eS32 },
                         { 7, 4, eU32 }, { 8, 4, eU32 }, { 9, 4, eU32 }, { 52, 4, eU32 },
                         { 13, 2, eU16 }, { 14, 2, eU16 }, { 21, 2, eU16 }, { 22, 2, eU16 },
                         { 15, 1, eU8 }, { 16, 1, eU8 }, { 57, 24, eU32 } });
    return m_error;
}

void FitWriter::timer(int64_t utc, bool running, bool automatic)
{
    std::vector<uint8_t> b;
    put(b, stamp(utc));
    put<uint8_t>(b, 0);                // timer
    put<uint8_t>(b, running ? 0 : 4);  // start, stop_all
    put<uint32_t>(b, automatic ? 1 : 0);
    message(lEvent, b);
    m_stopped = !running;
}

void FitWriter::record(const Record &r, int64_t utc)
{
    std::vector<uint8_t> b;
    put(b, stamp(utc));
    put(b, semicircles(r.lat));
    put(b, semicircles(r.lon));
    put(b, u32(r.distance, 100));
    put(b, u16(r.altitude, 5, 500));
    put(b, u16(r.speed, 1000));
    put(b, s16(r.grade, 100));
    put(b, u8(r.hr ? r.hr : kNaN));
    put(b, u8(r.hAcc));
    message(lRecord, b);
}

void FitWriter::lap(const LapData &l, int index, int64_t startUtc, int64_t endUtc, bool manual)
{
    std::vector<uint8_t> b;
    put(b, stamp(endUtc));
    put(b, stamp(startUtc));
    put<uint16_t>(b, uint16_t(index));
    put<uint8_t>(b, 9); // lap
    put<uint8_t>(b, 1); // stop
    put<uint8_t>(b, manual ? 0 : 7); // by the button, or the end of the session
    put<uint8_t>(b, 2); // cycling
    put(b, semicircles(l.startLat));
    put(b, semicircles(l.startLon));
    put(b, semicircles(l.endLat));
    put(b, semicircles(l.endLon));
    putTotals(b, l.totals, (l.end - l.start) / 1000.0);
    message(lLap, b);
}

int FitWriter::finish(const Engine &e)
{
    if (!m_file)
        return EBADF;
    int64_t start = e.utc(e.startTime()), end = e.utc(e.time());
    if (!m_stopped)
        timer(end, false, false);

    define(lOther, gSession, { { 253, 4, eU32 }, { 2, 4, eU32 }, { 254, 2, eU16 }, { 0, 1, eEnum }, { 1, 1, eEnum },
                               { 5, 1, eEnum }, { 6, 1, eEnum }, { 28, 1, eEnum }, { 25, 2, eU16 }, { 26, 2, eU16 },
                               { 3, 4, eS32 }, { 4, 4, eS32 },
                               { 7, 4, eU32 }, { 8, 4, eU32 }, { 9, 4, eU32 }, { 59, 4, eU32 },
                               { 14, 2, eU16 }, { 15, 2, eU16 }, { 22, 2, eU16 }, { 23, 2, eU16 },
                               { 16, 1, eU8 }, { 17, 1, eU8 }, { 65, 24, eU32 } });
    std::vector<uint8_t> b;
    put(b, stamp(end));
    put(b, stamp(start));
    put<uint16_t>(b, 0);
    put<uint8_t>(b, 8); // session
    put<uint8_t>(b, 1); // stop
    put<uint8_t>(b, 2); // cycling
    put<uint8_t>(b, 0);
    put<uint8_t>(b, 0); // trigger: activity end
    put<uint16_t>(b, 0);
    put<uint16_t>(b, uint16_t(e.laps().size()));
    put(b, semicircles(e.startLat()));
    put(b, semicircles(e.startLon()));
    putTotals(b, e.totals(), e.elapsed() / 1000.0);
    message(lOther, b);

    define(lOther, gActivity, { { 253, 4, eU32 }, { 0, 4, eU32 }, { 1, 2, eU16 }, { 2, 1, eEnum }, { 3, 1, eEnum },
                                { 4, 1, eEnum }, { 5, 4, eU32 } });
    b.clear();
    put(b, stamp(end));
    put(b, u32(e.totals().timer / 1000.0, 1000));
    put<uint16_t>(b, 1);
    put<uint8_t>(b, 0);  // manual
    put<uint8_t>(b, 26); // activity
    put<uint8_t>(b, 1);  // stop
    put(b, stamp(end + e.tzOffset() * 1000LL));
    message(lOther, b);

    uint32_t size = m_size;
    uint16_t crc = m_crc;
    std::vector<uint8_t> h{ 14, 0x10 };
    put<uint16_t>(h, 2132);
    put(h, size);
    for (char c : { '.', 'F', 'I', 'T' })
        h.push_back(uint8_t(c));
    put(h, crc16(h.data(), h.size()));
    std::vector<uint8_t> tail;
    put(tail, crc); // the header's own CRC makes it zero for this one
    bytes(tail);
    if (!m_error && (fseek(m_file, 0, SEEK_SET) || fwrite(h.data(), 1, h.size(), m_file) != h.size()))
        m_error = errno ? errno : EIO;
    if (!m_error && (fflush(m_file) || fsync(fileno(m_file))))
        m_error = errno;
    if (fclose(m_file) && !m_error)
        m_error = errno;
    m_file = nullptr;
    return m_error;
}

FitFile readFit(const std::string &path)
{
    FitFile f;
    std::vector<uint8_t> b;
    if (!readFile(path, b) || b.size() < 16 || b[0] != 14 || memcmp(&b[8], ".FIT", 4))
        return f;
    size_t end = 14 + size_t(get<uint32_t>(&b[4]));
    if (b.size() != end + 2 || get<uint16_t>(&b[12]) != crc16(&b[0], 12)
        || crc16(&b[0], end) != get<uint16_t>(&b[end]))
        return f;

    struct Definition { uint16_t global = 0xFFFF; std::vector<std::array<uint8_t, 3>> fields; size_t size = 0; };
    Definition defs[16];
    auto number = [](const uint8_t *p, size_t n) -> double {
        uint32_t v = 0;
        for (size_t i = 0; i < n && i < 4; i++)
            v |= uint32_t(p[i]) << (8 * i);
        return n == 1 ? (v == 0xFF ? kNaN : v) : n == 2 ? (v == 0xFFFF ? kNaN : v) : v == 0xFFFFFFFF ? kNaN : v;
    };
    auto degrees = [](const uint8_t *p) {
        int32_t v = get<int32_t>(p);
        return v == 0x7FFFFFFF ? kNaN : v * (180 / 2147483648.0);
    };
    auto utc = [](double s) { return int64_t((s + kEpoch) * 1000); };
    auto or0 = [](double v) { return known(v) ? v : 0; };

    size_t i = 14;
    Summary &s = f.summary;
    double stampEnd = 0;
    while (i < end) {
        uint8_t h = b[i++];
        Definition &d = defs[h & 15];
        if (h & 0x80)
            return f; // compressed timestamps: not ours
        if (h & 0x40) {
            if (i + 5 > end || b[i + 1] != 0)
                return f;
            d = Definition{};
            d.global = get<uint16_t>(&b[i + 2]);
            size_t n = b[i + 4];
            i += 5;
            if (i + 3 * n > end)
                return f;
            for (size_t k = 0; k < n; k++, i += 3) {
                d.fields.push_back({ b[i], b[i + 1], b[i + 2] });
                d.size += b[i + 1];
            }
            continue;
        }
        if (d.global == 0xFFFF || i + d.size > end)
            return f;
        FitPoint p;
        for (const auto &[num, size, type] : d.fields) {
            const uint8_t *v = &b[i];
            i += size;
            if (d.global == gRecord) {
                if (num == 253) p.utc = utc(number(v, size));
                else if (num == 0 && size == 4) p.lat = degrees(v);
                else if (num == 1 && size == 4) p.lon = degrees(v);
                else if (num == 5) p.distance = number(v, size) / 100;
                else if (num == 2) p.altitude = number(v, size) / 5 - 500;
                else if (num == 6) p.speed = number(v, size) / 1000;
                else if (num == 3) p.hr = int(or0(number(v, size)));
            } else if (d.global == gSession) {
                double x = number(v, size);
                switch (num) {
                case 2: s.start = utc(x); break;
                case 7: s.elapsed = or0(x) / 1000; break;
                case 8: s.timer = or0(x) / 1000; break;
                case 9: s.distance = or0(x) / 100; break;
                case 59: s.moving = or0(x) / 1000; break;
                case 15: s.maxSpeed = or0(x) / 1000; break;
                case 22: s.ascent = or0(x); break;
                case 23: s.descent = or0(x); break;
                case 16: s.avgHr = int(or0(x)); break;
                case 17: s.maxHr = int(or0(x)); break;
                case 26: s.laps = int(or0(x)); break;
                case 65:
                    for (size_t z = 0; z < 6 && 4 * z + 4 <= size; z++)
                        s.zoneTime[z] = or0(number(v + 4 * z, 4)) / 1000;
                    break;
                }
                f.complete = true;
            } else if (d.global == gActivity) {
                if (num == 253) stampEnd = number(v, size);
                else if (num == 5 && stampEnd > 0) s.tzOffset = int32_t(number(v, size) - stampEnd);
            }
        }
        if (d.global == gRecord)
            f.points.push_back(p);
    }
    s.avgSpeed = s.moving > 0 ? s.distance / s.moving : 0;
    f.valid = true;
    return f;
}

} // namespace ride
