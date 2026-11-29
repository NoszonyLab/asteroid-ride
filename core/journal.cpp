// SPDX-License-Identifier: GPL-3.0-or-later
#include "journal.h"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include "bytes.h"

namespace ride {

namespace {

constexpr uint8_t kSync = 0xA5;
constexpr size_t kOverhead = 1 + 1 + 1 + 4 + 2;

enum Type : uint8_t {
    tHeader = 0x52, // 'R'
    tTick = 1, tStart, tPosition, tPressure, tHeart, tPause, tResume, tLap, tFinish, tSettings,
};

constexpr size_t kHeaderSize = 16 + 8 + 4;
constexpr size_t kSettingsSize = 1 + 4 + 5;
constexpr size_t kStartSize = 8 + 4 + kSettingsSize;
constexpr size_t kPositionSize = 2 * 8 + 7 * 4 + 8;
constexpr uint32_t kMagic = 0x31445221; // "!RD1"

int payloadSize(uint8_t type)
{
    switch (type) {
    case tHeader: return kHeaderSize;
    case tStart: return kStartSize;
    case tPosition: return kPositionSize;
    case tPressure: return 4;
    case tHeart: return 1;
    case tSettings: return kSettingsSize;
    case tTick: case tPause: case tResume: case tLap: case tFinish: return 0;
    default: return -1;
    }
}

std::vector<uint8_t> frame(uint8_t type, uint32_t t, const std::vector<uint8_t> &payload)
{
    std::vector<uint8_t> f{ kSync, type, uint8_t(payload.size()) };
    put(f, t);
    f.insert(f.end(), payload.begin(), payload.end());
    put(f, crc16(f.data(), f.size()));
    return f;
}

void putSettings(std::vector<uint8_t> &b, const Settings &s)
{
    put<uint8_t>(b, s.autoPause);
    put(b, s.autoPauseSpeed);
    b.insert(b.end(), s.zones.begin(), s.zones.end());
}

Settings getSettings(const uint8_t *p)
{
    Settings s;
    s.autoPause = p[0];
    s.autoPauseSpeed = get<float>(p + 1);
    std::copy(p + 5, p + 10, s.zones.begin());
    return s;
}

struct Encoder {
    std::vector<uint8_t> &b;
    uint8_t operator()(const Tick &) { return tTick; }
    uint8_t operator()(const Pause &) { return tPause; }
    uint8_t operator()(const Resume &) { return tResume; }
    uint8_t operator()(const Lap &) { return tLap; }
    uint8_t operator()(const Finish &) { return tFinish; }
    uint8_t operator()(const Pressure &p) { put(b, p.pa); return tPressure; }
    uint8_t operator()(const HeartRate &h) { put(b, h.bpm); return tHeart; }
    uint8_t operator()(const Settings &s) { putSettings(b, s); return tSettings; }
    uint8_t operator()(const Start &s)
    {
        put(b, s.utc);
        put(b, s.tzOffset);
        putSettings(b, s.settings);
        return tStart;
    }
    uint8_t operator()(const Position &p)
    {
        put(b, p.lat);
        put(b, p.lon);
        for (float f : { p.altitude, p.ellipsoid, p.speed, p.course, p.hAcc, p.vAcc, p.sAcc })
            put(b, f);
        put(b, p.utc);
        return tPosition;
    }
};

bool decode(uint8_t type, const uint8_t *p, Data &d)
{
    switch (type) {
    case tTick: d = Tick{}; return true;
    case tPause: d = Pause{}; return true;
    case tResume: d = Resume{}; return true;
    case tLap: d = Lap{}; return true;
    case tFinish: d = Finish{}; return true;
    case tPressure: d = Pressure{ get<float>(p) }; return true;
    case tHeart: d = HeartRate{ p[0] }; return true;
    case tSettings: d = getSettings(p); return true;
    case tStart: d = Start{ get<int64_t>(p), get<int32_t>(p + 8), getSettings(p + 12) }; return true;
    case tPosition: {
        Position q;
        q.lat = get<double>(p);
        q.lon = get<double>(p + 8);
        float *f[] = { &q.altitude, &q.ellipsoid, &q.speed, &q.course, &q.hAcc, &q.vAcc, &q.sAcc };
        for (int i = 0; i < 7; i++)
            *f[i] = get<float>(p + 16 + 4 * i);
        q.utc = get<int64_t>(p + 44);
        d = q;
        return true;
    }
    default:
        return false;
    }
}

} // namespace

std::vector<uint8_t> encodeEvent(const Event &e, int64_t base)
{
    std::vector<uint8_t> payload;
    uint8_t type = std::visit(Encoder{ payload }, e.data);
    return frame(type, uint32_t(std::clamp<int64_t>(e.t - base, 0, UINT32_MAX)), payload);
}

JournalWriter::~JournalWriter()
{
    close();
}

int JournalWriter::create(const std::string &path, const JournalHeader &h)
{
    close();
    m_fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (m_fd < 0)
        return errno;
    m_base = h.base;
    m_size = 0;
    std::vector<uint8_t> p(h.boot.begin(), h.boot.end());
    put(p, h.base);
    put(p, kMagic);
    if (int e = write(frame(tHeader, 0, p)))
        return e;
    // The name has to be there after a crash, too
    std::string dir = path.substr(0, path.find_last_of('/'));
    int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        fsync(fd);
        ::close(fd);
    }
    return sync();
}

int JournalWriter::reopen(const std::string &path, const JournalHeader &h, uint64_t size)
{
    close();
    m_fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (m_fd < 0)
        return errno;
    if (ftruncate(m_fd, off_t(size)) || lseek(m_fd, 0, SEEK_END) < 0) {
        int e = errno;
        close();
        return e;
    }
    m_base = h.base;
    m_size = size;
    return 0;
}

int JournalWriter::write(const std::vector<uint8_t> &f)
{
    if (m_fd < 0)
        return EBADF;
    size_t done = 0;
    while (done < f.size()) {
        ssize_t n = ::write(m_fd, f.data() + done, f.size() - done);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            int e = n < 0 ? errno : EIO;
            // A full disk must not leave half a frame in front of the next one
            if (done && !ftruncate(m_fd, off_t(m_size)))
                lseek(m_fd, off_t(m_size), SEEK_SET);
            return e;
        }
        done += size_t(n);
    }
    m_size += f.size();
    m_dirty = true;
    return 0;
}

int JournalWriter::append(const Event &e)
{
    return write(encodeEvent(e, m_base));
}

int JournalWriter::sync()
{
    if (m_fd < 0 || !m_dirty)
        return 0;
    if (fdatasync(m_fd))
        return errno;
    m_dirty = false;
    return 0;
}

void JournalWriter::close()
{
    if (m_fd < 0)
        return;
    sync();
    ::close(m_fd);
    m_fd = -1;
}

Journal readJournal(const std::string &path)
{
    Journal j;
    std::vector<uint8_t> b;
    if (!readFile(path, b))
        return j;
    size_t i = 0;
    while (i < b.size()) {
        int size = i + kOverhead <= b.size() && b[i] == kSync ? payloadSize(b[i + 1]) : -1;
        size_t n = kOverhead + size_t(std::max(size, 0));
        if (size < 0 || b[i + 2] != size || i + n > b.size()
            || get<uint16_t>(&b[i + n - 2]) != crc16(&b[i], n - 2)) {
            i++;
            j.skipped++;
            continue;
        }
        const uint8_t *p = &b[i + 7];
        if (b[i + 1] == tHeader) {
            if (i == 0 && get<uint32_t>(p + 24) == kMagic) {
                std::copy(p, p + 16, j.header.boot.begin());
                j.header.base = get<int64_t>(p + 16);
                j.valid = true;
            }
        } else if (Event e; j.valid && decode(b[i + 1], p, e.data)) {
            e.t = j.header.base + get<uint32_t>(&b[i + 3]);
            j.events.push_back(e);
        }
        i += n;
        j.goodSize = i;
    }
    return j;
}

} // namespace ride
