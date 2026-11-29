// SPDX-License-Identifier: GPL-3.0-or-later
#include "gnss.h"

#include <QDBusArgument>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>

#include <algorithm>

#include "clock.h"

static const QString kService = QStringLiteral("org.fresh.Gnss");
static const QString kPath = QStringLiteral("/org/fresh/Gnss");

GnssSource::GnssSource(const QDBusConnection &bus, QObject *parent)
    : Source(parent)
    , m_bus(bus)
    , m_watcher(kService, bus, QDBusServiceWatcher::WatchForUnregistration)
    , m_state(QStringLiteral("off"))
{
    m_bus.connect(kService, kPath, kService, QStringLiteral("Position"), this, SLOT(onPosition(QVariantMap)));
    m_bus.connect(kService, kPath, kService, QStringLiteral("Satellites"), this, SLOT(onSatellites(QDBusMessage)));
    m_bus.connect(kService, kPath, kService, QStringLiteral("StateChanged"), this,
                  SLOT(onStateChanged(QString, QString)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (m_wanted)
            retry(QStringLiteral("the service ended"));
    });
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &GnssSource::request);
}

GnssSource::~GnssSource()
{
    stop();
}

void GnssSource::start()
{
    if (m_wanted)
        return;
    m_wanted = true;
    m_failures = 0;
    request();
}

void GnssSource::stop()
{
    if (!m_wanted)
        return;
    m_wanted = false;
    m_retry.stop();
    m_call++;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Stop"));
    m.setAutoStartService(false);
    m_bus.send(m);
    m_visible = m_used = 0;
    setState(QStringLiteral("off"));
}

void GnssSource::request()
{
    if (!m_wanted)
        return;
    setState(QStringLiteral("starting"));
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Start"));
    m << QVariantMap();
    const quint64 call = ++m_call;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 60000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, call](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<> reply = *w;
        w->deleteLater();
        if (call == m_call && m_wanted && reply.isError())
            retry(reply.error().message());
    });
}

// Forever, but no more often than once a minute in the end: it may be broken,
// and the ride is recorded without it.
void GnssSource::retry(const QString &why)
{
    static const int delays[] = { 1, 2, 5, 10, 30, 60 };
    if (m_retry.isActive())
        return;
    qWarning("gnss: %s", qPrintable(why));
    m_visible = m_used = 0;
    setState(QStringLiteral("failed"), why);
    const int delay = delays[std::min<int>(m_failures++, std::size(delays) - 1)];
    m_retry.start(int(delay * 1000 / Clock::rate()));
}

void GnssSource::setState(const QString &state, const QString &error)
{
    if (m_state == state && m_error == error)
        return;
    m_state = state;
    m_error = error;
    Q_EMIT statusChanged();
}

void GnssSource::onStateChanged(const QString &state, const QString &error)
{
    if (!m_wanted)
        return;
    if (state == QLatin1String("failed"))
        retry(error);
    else if (state == QLatin1String("searching") || state == QLatin1String("fix"))
        setState(state);
    else
        setState(QStringLiteral("starting"));
}

void GnssSource::onSatellites(const QDBusMessage &message)
{
    if (!m_wanted || !m_displayOn || message.arguments().isEmpty()
        || message.signature() != QLatin1String("a(ynddddb)"))
        return;
    const QDBusArgument a = message.arguments().constFirst().value<QDBusArgument>();
    m_visible = m_used = 0;
    a.beginArray();
    while (!a.atEnd()) {
        uchar constellation;
        short id;
        double cn0, elevation, azimuth, frequency;
        bool used;
        a.beginStructure();
        a >> constellation >> id >> cn0 >> elevation >> azimuth >> frequency >> used;
        a.endStructure();
        m_visible += cn0 > 0;
        m_used += used;
    }
    a.endArray();
}

void GnssSource::onPosition(const QVariantMap &m)
{
    if (!m_wanted)
        return;
    auto number = [&m](const char *key) {
        const QVariant v = m.value(QLatin1String(key));
        return v.isValid() ? v.toDouble() : ride::kNaN;
    };
    ride::Position p;
    p.lat = number("latitude");
    p.lon = number("longitude");
    p.altitude = float(number("altitude"));
    p.ellipsoid = float(number("altitude-ellipsoid"));
    p.speed = float(number("speed"));
    p.course = float(number("bearing"));
    p.hAcc = float(number("horizontal-accuracy"));
    p.vAcc = float(number("vertical-accuracy"));
    p.sAcc = float(number("speed-accuracy"));
    p.utc = m.value(QStringLiteral("time")).toLongLong();
    m_failures = 0;
    setState(QStringLiteral("fix"));
    Q_EMIT data(p);
}
