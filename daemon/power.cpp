// SPDX-License-Identifier: GPL-3.0-or-later
#include "power.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <algorithm>

static const QString kService = QStringLiteral("org.asteroidos.RidePower");
static const QString kPath = QStringLiteral("/org/asteroidos/RidePower");
static const QString kInterface = QStringLiteral("org.asteroidos.RidePower1");

Power::Power(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_watcher(kService, bus, QDBusServiceWatcher::WatchForUnregistration)
{
    m_renew.setSingleShot(true);
    connect(&m_renew, &QTimer::timeout, this, &Power::hold);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (m_wanted)
            m_renew.start(500);
    });
}

Power::~Power()
{
    setWanted(false);
}

void Power::setWanted(bool wanted)
{
    if (wanted == m_wanted)
        return;
    m_wanted = wanted;
    if (wanted) {
        hold();
    } else {
        m_renew.stop();
        release();
    }
}

void Power::hold()
{
    if (!m_wanted)
        return;
    m_renew.start(10000); // unless the answer says otherwise
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("Hold"));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<uint> reply = *w;
        w->deleteLater();
        if (!m_wanted) {
            if (reply.isValid())
                release(); // it came too late
            return;
        }
        m_failed = !reply.isValid();
        if (m_failed)
            qWarning("the watch may fall asleep: %s", qPrintable(reply.error().message()));
        else
            m_renew.start(int(std::max(1u, reply.value() / 3) * 1000));
    });
}

void Power::release()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("Release"));
    m.setAutoStartService(false);
    m_bus.send(m);
}
