// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>

#include "position.h"

// org.fresh.Gnss: starts with its first client.
class GnssSource : public PositionSource
{
    Q_OBJECT

public:
    GnssSource(const QDBusConnection &bus, QObject *parent = nullptr);
    ~GnssSource();

    QString name() const override { return QStringLiteral("org.fresh.Gnss"); }
    bool available() override;
    void setDisplayOn(bool on) override { m_displayOn = on; }

private Q_SLOTS:
    void onPosition(const QVariantMap &position);
    void onSatellites(const QDBusMessage &message);
    void onStateChanged(const QString &state, const QString &error);

protected:
    void request() override;
    void release() override;

private:
    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    bool m_displayOn = true;
    quint64 m_call = 0;
};
