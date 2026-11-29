// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QTimer>

// A wake lock by ride-powerd, for as long as it is wanted and this process
// lives and renews it.
class Power : public QObject
{
    Q_OBJECT

public:
    explicit Power(const QDBusConnection &bus, QObject *parent = nullptr);
    ~Power();
    void setWanted(bool wanted);
    bool failed() const { return m_wanted && m_failed; }

private:
    void hold();
    void release();

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    QTimer m_renew;
    bool m_wanted = false, m_failed = false;
};
