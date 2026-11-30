// SPDX-License-Identifier: GPL-3.0-or-later
#include "qtposition.h"

#include <QDateTime>

#include "geoclue.h"

static const QString kGeoclue = QStringLiteral("geoclue");
static const QString kGeoclue2 = QStringLiteral("geoclue2");

QtPositionSource::QtPositionSource(const QDBusConnection &system, const QDBusConnection &session, QObject *parent)
    : PositionSource(parent)
    , m_system(system)
    , m_session(session)
{
}

QtPositionSource::~QtPositionSource()
{
    stop();
}

QString QtPositionSource::name() const
{
    return QStringLiteral("QtPositioning") + (m_plugin.isEmpty() ? QString() : QLatin1Char(' ') + m_plugin);
}

// Plugins are also there without anything behind them
QGeoPositionInfoSource *QtPositionSource::create()
{
    std::unique_ptr<QGeoPositionInfoSource> s(QGeoPositionInfoSource::createDefaultSource(nullptr));
    if (!s)
        return nullptr;
    const QString plugin = s->sourceName();
    if (plugin == kGeoclue2 && !onBus(m_system, QStringLiteral("org.freedesktop.GeoClue2")))
        return nullptr;
    if (plugin == kGeoclue && (!onBus(m_session, QStringLiteral("org.freedesktop.Geoclue.Master"))
                                || !GeoclueProvider::find(m_session)))
        return nullptr;
    m_plugin = plugin;
    return s.release();
}

bool QtPositionSource::available()
{
    if (m_source)
        return true;
    const std::unique_ptr<QGeoPositionInfoSource> s(create());
    return s != nullptr;
}

void QtPositionSource::request()
{
    m_satellites.reset();
    m_source.reset(create());
    if (!m_source) {
        retry(QStringLiteral("no source"));
        return;
    }
    QGeoPositionInfoSource *s = m_source.get();
    connect(s, &QGeoPositionInfoSource::positionUpdated, this, &QtPositionSource::onPosition);
    const quint64 call = ++m_call;
    connect(s, &QGeoPositionInfoSource::errorOccurred, this, [this, call](QGeoPositionInfoSource::Error error) {
        if (call == m_call)
            onError(error);
    }, Qt::QueuedConnection);
    s->setPreferredPositioningMethods(QGeoPositionInfoSource::SatellitePositioningMethods);
    s->setUpdateInterval(1000);
    m_visible = m_used = 0;
    m_satellites.reset(QGeoSatelliteInfoSource::createSource(m_plugin, nullptr));
    if (m_satellites) {
        connect(m_satellites.get(), &QGeoSatelliteInfoSource::satellitesInViewUpdated, this,
                [this](const QList<QGeoSatelliteInfo> &l) { setSatellites(m_visible = int(l.size()), m_used); });
        connect(m_satellites.get(), &QGeoSatelliteInfoSource::satellitesInUseUpdated, this,
                [this](const QList<QGeoSatelliteInfo> &l) { setSatellites(m_visible, m_used = int(l.size())); });
        m_satellites->setUpdateInterval(1000);
        m_satellites->startUpdates();
    }
    setState(QStringLiteral("searching"));
    s->startUpdates();
}

void QtPositionSource::release()
{
    m_call++;
    if (m_satellites)
        m_satellites->stopUpdates();
    if (m_source)
        m_source->stopUpdates();
    m_satellites.reset();
    m_source.reset();
}

void QtPositionSource::onError(QGeoPositionInfoSource::Error error)
{
    if (error == QGeoPositionInfoSource::NoError || error == QGeoPositionInfoSource::UpdateTimeoutError) {
        if (error != QGeoPositionInfoSource::NoError && state() == QLatin1String("fix"))
            setState(QStringLiteral("searching"));
        return;
    }
    retry(error == QGeoPositionInfoSource::AccessError  ? QStringLiteral("no access")
          : error == QGeoPositionInfoSource::ClosedError ? QStringLiteral("closed") : QStringLiteral("error"));
}

void QtPositionSource::onPosition(const QGeoPositionInfo &info)
{
    const auto attribute = [&info](QGeoPositionInfo::Attribute a) {
        return info.hasAttribute(a) ? float(info.attribute(a)) : ride::kNaNf;
    };
    const QGeoCoordinate c = info.coordinate();
    ride::Position p;
    p.lat = c.latitude();
    p.lon = c.longitude();
    // geoclue's is Android's, of the ellipsoid; those of NMEA and geoclue2 are of the sea
    (m_plugin == kGeoclue ? p.ellipsoid : p.altitude) = float(c.altitude());
    p.speed = attribute(QGeoPositionInfo::GroundSpeed); // m/s
    p.course = attribute(QGeoPositionInfo::Direction);
    p.hAcc = attribute(QGeoPositionInfo::HorizontalAccuracy);
    p.vAcc = attribute(QGeoPositionInfo::VerticalAccuracy);
    p.utc = info.timestamp().isValid() ? info.timestamp().toMSecsSinceEpoch() : 0;
    checked(p);
}
