// SPDX-License-Identifier: GPL-3.0-or-later
#include "position.h"

#include <QCoreApplication>
#include <QDBusConnectionInterface>
#include <QPluginLoader>

#include <algorithm>

#include "clock.h"

PositionSource::PositionSource(QObject *parent)
    : Source(parent)
    , m_state(QStringLiteral("off"))
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        setState(QStringLiteral("starting"));
        request();
    });
}

void PositionSource::start()
{
    if (m_wanted)
        return;
    m_wanted = true;
    m_failures = 0;
    m_check = {};
    setState(QStringLiteral("starting"));
    request();
}

void PositionSource::stop()
{
    if (!m_wanted)
        return;
    m_wanted = false;
    m_retry.stop();
    release();
    m_visible = m_used = 0;
    setState(QStringLiteral("off"));
}

// Forever, but no more often than once a minute in the end: it may be broken,
// and the ride is recorded without it.
void PositionSource::retry(const QString &why)
{
    static const int delays[] = { 1, 2, 5, 10, 30, 60 };
    if (!m_wanted || m_retry.isActive())
        return;
    qWarning("%s: %s", qPrintable(name()), qPrintable(why));
    m_visible = m_used = 0;
    const int delay = delays[std::min<int>(m_failures++, std::size(delays) - 1)];
    m_retry.start(int(delay * 1000 / Clock::rate()));
    setState(QStringLiteral("failed"), why);
}

void PositionSource::setState(const QString &state, const QString &error)
{
    if (m_state == state && m_error == error)
        return;
    m_state = state;
    m_error = error;
    Q_EMIT statusChanged();
}

void PositionSource::setSatellites(int visible, int used)
{
    m_visible = visible;
    m_used = used;
}

void PositionSource::fixed(const ride::Position &p)
{
    if (!m_wanted)
        return;
    m_failures = 0;
    setState(QStringLiteral("fix"));
    Q_EMIT data(p);
}

void PositionSource::checked(ride::Position p)
{
    if (m_wanted && m_check.accept(Clock::now(), Clock::utc(), p))
        fixed(p);
}

bool onBus(const QDBusConnection &bus, const QString &service)
{
    QDBusConnectionInterface *i = bus.interface();
    if (!i)
        return false;
    if (i->isServiceRegistered(service))
        return true;
    const QDBusReply<QStringList> names = i->activatableServiceNames();
    return names.isValid() && names.value().contains(service);
}

PositionSource *loadQtPosition(const QDBusConnection &system, const QDBusConnection &session, QObject *parent)
{
    QPluginLoader loader(QCoreApplication::applicationDirPath() + QStringLiteral("/libride-qtposition.so"));
    PositionPlugin *plugin = qobject_cast<PositionPlugin *>(loader.instance());
    if (!plugin)
        qInfo("no QtPositioning: %s", qPrintable(loader.errorString()));
    return plugin ? plugin->create(system, session, parent) : nullptr;
}
