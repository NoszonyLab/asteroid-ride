// SPDX-License-Identifier: GPL-3.0-or-later
#include "clock.h"

#include <QDateTime>
#include <QFile>
#include <QUuid>

#include <ctime>

namespace Clock {

namespace {
double g_rate = 1;

int64_t boottime()
{
    struct timespec ts;
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}
}

int64_t now()
{
    return g_rate == 1 ? boottime() : int64_t(boottime() * g_rate);
}

int64_t utc()
{
    return QDateTime::currentMSecsSinceEpoch();
}

int32_t tzOffset()
{
    return QDateTime::currentDateTime().offsetFromUtc();
}

std::array<uint8_t, 16> bootId()
{
    std::array<uint8_t, 16> id{};
    QFile f(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray b = QUuid::fromString(QString::fromLatin1(f.readAll().trimmed())).toRfc4122();
        std::copy_n(b.begin(), std::min<size_t>(16, b.size()), id.begin());
    }
    return id;
}

void setRate(double rate)
{
    g_rate = rate;
}

double rate()
{
    return g_rate;
}

} // namespace Clock
