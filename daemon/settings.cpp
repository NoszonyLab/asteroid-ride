// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings.h"

#include <QJsonArray>
#include <QStringList>

#include <algorithm>

namespace {

const int kMaxHr = 190;

// 50, 60, 70, 80 and 90 percent
QList<int> defaultZones(int maxHr)
{
    QList<int> z;
    for (int percent = 50; percent <= 90; percent += 10)
        z << (maxHr * percent + 50) / 100;
    return z;
}

QList<int> checkedZones(const QString &text, int maxHr)
{
    QList<int> z;
    const QStringList parts = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &p : parts)
        z << p.toInt();
    if (z.size() != 5)
        return defaultZones(maxHr);
    for (int i = 0; i < 5; i++)
        if (z[i] < 40 || z[i] > 240 || (i && z[i] <= z[i - 1]))
            return defaultZones(maxHr);
    return z;
}

} // namespace

const QStringList &AppSettings::allScreens()
{
    static const QStringList all{ QStringLiteral("main"), QStringLiteral("heart"), QStringLiteral("climb"),
                                  QStringLiteral("track"), QStringLiteral("lap"), QStringLiteral("averages"),
                                  QStringLiteral("clock") };
    return all;
}

AppSettings::AppSettings(const QString &file)
    : m_file(file, QSettings::IniFormat)
{
}

QJsonObject AppSettings::json() const
{
    QJsonObject o;
    const int maxHr = std::clamp(m_file.value(QStringLiteral("maxHr"), kMaxHr).toInt(), 120, 230);
    o[QStringLiteral("maxHr")] = maxHr;
    QJsonArray zones;
    for (int z : checkedZones(m_file.value(QStringLiteral("zones")).toString(), maxHr))
        zones << z;
    o[QStringLiteral("zones")] = zones;
    o[QStringLiteral("autoPause")] = m_file.value(QStringLiteral("autoPause"), true).toBool();
    o[QStringLiteral("autoPauseKmh")] =
        std::clamp(m_file.value(QStringLiteral("autoPauseKmh"), 3.0).toDouble(), 2.0, 10.0);
    o[QStringLiteral("imperial")] = m_file.value(QStringLiteral("imperial"), false).toBool();
    o[QStringLiteral("mapUrl")] = m_file.value(QStringLiteral("mapUrl")).toString();
    o[QStringLiteral("headingUp")] = m_file.value(QStringLiteral("headingUp"), false).toBool();
    QJsonArray screens;
    const QStringList chosen = m_file.value(QStringLiteral("screens"), allScreens().join(QLatin1Char(' ')))
                                   .toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &s : chosen)
        if (allScreens().contains(s) && !screens.contains(s))
            screens << s;
    if (screens.isEmpty())
        screens << allScreens().constFirst();
    o[QStringLiteral("screens")] = screens;
    o[QStringLiteral("allScreens")] = QJsonArray::fromStringList(allScreens());
    return o;
}

void AppSettings::set(const QString &key, const QVariant &value)
{
    m_file.setValue(key, value);
}

bool AppSettings::merge(const QJsonObject &changes)
{
    const QJsonObject before = json();
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        const QString key = it.key();
        if (key == QLatin1String("maxHr") && it->isDouble()) {
            set(key, it->toInt());
            m_file.remove(QStringLiteral("zones")); // they follow
        } else if ((key == QLatin1String("autoPause") || key == QLatin1String("imperial")
                    || key == QLatin1String("headingUp")) && it->isBool()) {
            set(key, it->toBool());
        } else if (key == QLatin1String("autoPauseKmh") && it->isDouble()) {
            set(key, it->toDouble());
        } else if ((key == QLatin1String("zones") || key == QLatin1String("screens")) && it->isArray()) {
            QStringList parts;
            const QJsonArray a = it->toArray();
            for (const QJsonValue &v : a)
                parts << v.toVariant().toString();
            set(key, parts.join(QLatin1Char(' ')));
        }
    }
    m_file.sync();
    return json() != before;
}

ride::Settings AppSettings::engine() const
{
    const QJsonObject o = json();
    ride::Settings s;
    s.autoPause = o[QStringLiteral("autoPause")].toBool();
    s.autoPauseSpeed = float(o[QStringLiteral("autoPauseKmh")].toDouble() / 3.6);
    const QJsonArray z = o[QStringLiteral("zones")].toArray();
    for (int i = 0; i < 5; i++)
        s.zones[size_t(i)] = uint8_t(z[i].toInt());
    return s;
}
