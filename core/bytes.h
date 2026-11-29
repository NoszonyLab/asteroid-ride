// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ride {

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__);

template<typename T>
void put(std::vector<uint8_t> &b, T v)
{
    uint8_t raw[sizeof(T)];
    memcpy(raw, &v, sizeof(T));
    b.insert(b.end(), raw, raw + sizeof(T));
}

template<typename T>
T get(const uint8_t *p)
{
    T v;
    memcpy(&v, p, sizeof(T));
    return v;
}

// The CRC-16 of FIT files
inline uint16_t crc16(const uint8_t *data, size_t n, uint16_t crc = 0)
{
    static const uint16_t table[16] = { 0x0000, 0xCC01, 0xD801, 0x1400, 0xF001, 0x3C00, 0x2800, 0xE401,
                                        0xA001, 0x6C00, 0x7800, 0xB401, 0x5000, 0x9C01, 0x8801, 0x4400 };
    for (size_t i = 0; i < n; i++) {
        uint16_t t = table[crc & 0xF];
        crc = ((crc >> 4) & 0x0FFF) ^ t ^ table[data[i] & 0xF];
        t = table[crc & 0xF];
        crc = ((crc >> 4) & 0x0FFF) ^ t ^ table[(data[i] >> 4) & 0xF];
    }
    return crc;
}

inline bool readFile(const std::string &path, std::vector<uint8_t> &out)
{
    FILE *f = fopen(path.c_str(), "re");
    if (!f)
        return false;
    uint8_t buf[65536];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        out.insert(out.end(), buf, buf + n);
    bool ok = !ferror(f);
    fclose(f);
    return ok;
}

} // namespace ride
