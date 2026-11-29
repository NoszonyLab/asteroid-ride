// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusConnection>
#include <QObject>

// What mce says about the display and the battery
class Mce : public QObject
{
    Q_OBJECT

public:
    explicit Mce(const QDBusConnection &bus, QObject *parent = nullptr);
    bool displayOn() const { return m_displayOn; }
    int battery() const { return m_battery; } // percent, -1 unknown
    bool charging() const { return m_charging; }

Q_SIGNALS:
    void displayChanged();
    void batteryEmpty();

private Q_SLOTS:
    void onDisplay(const QString &state);
    void onLevel(int level);
    void onStatus(const QString &status);
    void onCharger(const QString &state);

private:
    template<typename T>
    void get(const char *method, void (Mce::*slot)(T));

    QDBusConnection m_bus;
    bool m_displayOn = true, m_charging = false;
    int m_battery = -1;
};
