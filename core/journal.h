// SPDX-License-Identifier: GPL-3.0-or-later
//
// The events of a ride in a file that only grows. A frame is
//     0xA5, type, length, time (u32, ms since the header's), payload, CRC-16
// so whatever a crash or an empty battery leaves at the end is recognised, and
// damage in the middle costs the frames it hit.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "event.h"

namespace ride {

struct JournalHeader {
    std::array<uint8_t, 16> boot{}; // event times are of this boot
    int64_t base = 0;               // ms of CLOCK_BOOTTIME
};

class JournalWriter {
public:
    ~JournalWriter();
    // errno style results: 0 or a positive errno
    int create(const std::string &path, const JournalHeader &header);
    int reopen(const std::string &path, const JournalHeader &header, uint64_t size);
    int append(const Event &e);
    int sync();
    void close();
    bool isOpen() const { return m_fd >= 0; }

private:
    int write(const std::vector<uint8_t> &frame);
    int m_fd = -1;
    int64_t m_base = 0;
    bool m_dirty = false;
    uint64_t m_size = 0;
};

struct Journal {
    bool valid = false;
    JournalHeader header;
    std::vector<Event> events;
    uint64_t goodSize = 0; // bytes up to the end of the last whole frame
    uint64_t skipped = 0;  // bytes that were no frame
};

Journal readJournal(const std::string &path);

std::vector<uint8_t> encodeEvent(const Event &e, int64_t base);

} // namespace ride
