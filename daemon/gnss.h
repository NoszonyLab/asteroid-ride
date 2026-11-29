// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QTimer>

#include "source.h"

// org.fresh.Gnss: starts with its first client, may fail, may go away.
class GnssSource : public Source
{
    Q_OBJECT

public:
    GnssSource(const QDBusConnection &bus, QObject *parent = nullptr);
    ~GnssSource();

    void start() override;
    void stop() override;
    void setDisplayOn(bool on) override { m_displayOn = on; }

    QString state() const { return m_state; } // off, starting, searching, fix, failed
    QString error() const { return m_error; }
    int satellites() const { return m_visible; }
    int used() const { return m_used; }

private Q_SLOTS:
    void onPosition(const QVariantMap &position);
    void onSatellites(const QDBusMessage &message);
    void onStateChanged(const QString &state, const QString &error);

private:
    void request();
    void retry(const QString &why);
    void setState(const QString &state, const QString &error = QString());

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    QTimer m_retry;
    QString m_state, m_error;
    bool m_wanted = false, m_displayOn = true;
    int m_failures = 0, m_visible = 0, m_used = 0;
    quint64 m_call = 0;
};
