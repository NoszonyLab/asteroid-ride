// SPDX-License-Identifier: GPL-3.0-or-later
#include "gnss.h"

#include <QDBusArgument>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

static const QString kService = QStringLiteral("org.fresh.Gnss");
static const QString kPath = QStringLiteral("/org/fresh/Gnss");

GnssSource::GnssSource(const QDBusConnection &bus, QObject *parent)
    : PositionSource(parent)
    , m_bus(bus)
    , m_watcher(kService, bus, QDBusServiceWatcher::WatchForUnregistration)
{
    m_bus.connect(kService, kPath, kService, QStringLiteral("Position"), this, SLOT(onPosition(QVariantMap)));
    m_bus.connect(kService, kPath, kService, QStringLiteral("Satellites"), this, SLOT(onSatellites(QDBusMessage)));
    m_bus.connect(kService, kPath, kService, QStringLiteral("StateChanged"), this,
                  SLOT(onStateChanged(QString, QString)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        retry(QStringLiteral("the service ended"));
    });
}

GnssSource::~GnssSource()
{
    stop();
}

bool GnssSource::available()
{
    return onBus(m_bus, kService);
}

void GnssSource::release()
{
    m_call++;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Stop"));
    m.setAutoStartService(false);
    m_bus.send(m);
}

void GnssSource::request()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Start"));
    m << QVariantMap();
    const quint64 call = ++m_call;
    // The bus gives up on starting the service before this does
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 150000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, call](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<> reply = *w;
        w->deleteLater();
        if (call == m_call && reply.isError())
            retry(reply.error().message());
        else if (!wanted() && !reply.isError())
            release(); // the Stop found nobody yet
    });
}

void GnssSource::onStateChanged(const QString &state, const QString &error)
{
    if (!wanted())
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
    if (!wanted() || !m_displayOn || message.arguments().isEmpty()
        || message.signature() != QLatin1String("a(ynddddb)"))
        return;
    const QDBusArgument a = message.arguments().constFirst().value<QDBusArgument>();
    int visible = 0, inUse = 0;
    a.beginArray();
    while (!a.atEnd()) {
        uchar constellation;
        short id;
        double cn0, elevation, azimuth, frequency;
        bool used;
        a.beginStructure();
        a >> constellation >> id >> cn0 >> elevation >> azimuth >> frequency >> used;
        a.endStructure();
        visible += cn0 > 0;
        inUse += used;
    }
    a.endArray();
    setSatellites(visible, inUse);
}

void GnssSource::onPosition(const QVariantMap &m)
{
    if (!wanted())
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
    fixed(p);
}
