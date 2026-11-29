// SPDX-License-Identifier: GPL-3.0-or-later
#include "mce.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

static const QString kService = QStringLiteral("com.nokia.mce");
static const QString kSignals = QStringLiteral("com.nokia.mce.signal");

Mce::Mce(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    const QString path = QStringLiteral("/com/nokia/mce/signal");
    m_bus.connect(QString(), path, kSignals, QStringLiteral("display_status_ind"), this, SLOT(onDisplay(QString)));
    m_bus.connect(QString(), path, kSignals, QStringLiteral("battery_level_ind"), this, SLOT(onLevel(int)));
    m_bus.connect(QString(), path, kSignals, QStringLiteral("battery_status_ind"), this, SLOT(onStatus(QString)));
    m_bus.connect(QString(), path, kSignals, QStringLiteral("charger_state_ind"), this, SLOT(onCharger(QString)));
    get<const QString &>("get_display_status", &Mce::onDisplay);
    get<int>("get_battery_level", &Mce::onLevel);
    get<const QString &>("get_charger_state", &Mce::onCharger);
}

template<typename T>
void Mce::get(const char *method, void (Mce::*slot)(T))
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, QStringLiteral("/com/nokia/mce/request"),
                                                    QStringLiteral("com.nokia.mce.request"), QLatin1String(method));
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, slot](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<std::decay_t<T>> reply = *w;
        if (reply.isValid())
            (this->*slot)(reply.value());
        w->deleteLater();
    });
}

void Mce::onDisplay(const QString &state)
{
    const bool on = state != QLatin1String("off");
    if (on == m_displayOn)
        return;
    m_displayOn = on;
    Q_EMIT displayChanged();
}

void Mce::onLevel(int level)
{
    m_battery = level >= 0 && level <= 100 ? level : -1;
}

void Mce::onStatus(const QString &status)
{
    if (status == QLatin1String("empty") && !m_charging)
        Q_EMIT batteryEmpty();
}

void Mce::onCharger(const QString &state)
{
    m_charging = state == QLatin1String("on");
}
