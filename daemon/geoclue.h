// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>

#include <optional>

#include "position.h"

struct GeoclueProvider {
    QString service, path;

    // The one of geoclue 0.12 that has a GPS
    static std::optional<GeoclueProvider> find(const QDBusConnection &bus);
};

// A provider of geoclue 0.12, on the bus of the user. Without geoclue's master,
// which only chooses one, and tells nothing of satellites.
class GeoclueSource : public PositionSource
{
    Q_OBJECT

public:
    GeoclueSource(const QDBusConnection &bus, QObject *parent = nullptr);
    ~GeoclueSource();

    QString name() const override { return QStringLiteral("geoclue"); }
    bool available() override;
    int satellites() const override;
    int used() const override;

protected:
    void request() override;
    void release() override;

private Q_SLOTS:
    void onPosition(const QDBusMessage &message);
    void onVelocity(const QDBusMessage &message);
    void onSatellites(const QDBusMessage &message);
    void onStatus(int status);

private:
    void listen(bool on);
    void drop();
    void send(QDBusMessage message);
    QDBusMessage method(const char *interface, const char *name) const;

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    GeoclueProvider m_provider;
    bool m_listening = false, m_held = false, m_adding = false;
    quint64 m_call = 0;
    QElapsedTimer m_seen; // the satellites
    int m_velocityTime = 0;
    float m_speed = ride::kNaNf, m_course = ride::kNaNf; // at that time
};
