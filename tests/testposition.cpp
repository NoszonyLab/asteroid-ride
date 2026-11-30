// SPDX-License-Identifier: GPL-3.0-or-later
//
// A plugin of QtPositioning that does what $RIDE_TEST_POSITION, a file, says.
#include <QDateTime>
#include <QFile>
#include <QGeoPositionInfoSource>
#include <QGeoPositionInfoSourceFactory>
#include <QGeoSatelliteInfoSource>
#include <QTimer>

static QByteArray mode()
{
    QFile f(qEnvironmentVariable("RIDE_TEST_POSITION"));
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

static void note(const char *what)
{
    QFile f(qEnvironmentVariable("RIDE_TEST_POSITION") + QStringLiteral(".log"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Append))
        f.write(QByteArray(what) + '\n');
}

class TestPosition : public QGeoPositionInfoSource
{
    Q_OBJECT

public:
    explicit TestPosition(QObject *parent)
        : QGeoPositionInfoSource(parent)
    {
        connect(&m_timer, &QTimer::timeout, this, &TestPosition::tick);
    }
    QGeoPositionInfo lastKnownPosition(bool) const override { return {}; }
    PositioningMethods supportedPositioningMethods() const override { return SatellitePositioningMethods; }
    int minimumUpdateInterval() const override { return 1000; }
    Error error() const override { return m_error; }
    void startUpdates() override
    {
        note("start");
        if (mode() == "denied")
            fail(AccessError);
        // As geoclue's plugin: what it knew the last time
        if (mode() == "stale" || mode() == "stale only")
            Q_EMIT positionUpdated(QGeoPositionInfo(QGeoCoordinate(10, 10), QDateTime::currentDateTimeUtc().addSecs(-3600)));
        m_timer.start(1000);
    }
    void stopUpdates() override
    {
        note("stop");
        m_timer.stop();
    }
    void requestUpdate(int) override {}

private:
    void fail(Error e)
    {
        m_error = e;
        Q_EMIT errorOccurred(e);
    }
    void tick()
    {
        const QByteArray m = mode();
        if (m.isEmpty() || m == "silent" || m == "denied" || m == "stale only" || m == "satellites")
            return;
        if (m == "closed") {
            m_timer.stop();
            fail(ClosedError);
            return;
        }
        if (m == "timeout") {
            fail(UpdateTimeoutError);
            return;
        }
        m_north += 5;
        QGeoPositionInfo i(QGeoCoordinate(50 + m_north / 111195.0, 17, 100), QDateTime::currentDateTimeUtc());
        if (m == "frozen") {
            if (!m_frozen.isValid())
                m_frozen = i.timestamp();
            i.setTimestamp(m_frozen);
        }
        if (m == "nan") {
            i.setCoordinate(QGeoCoordinate(qQNaN(), qQNaN(), qQNaN()));
            i.setAttribute(QGeoPositionInfo::GroundSpeed, qQNaN());
        } else if (m != "bare") {
            i.setAttribute(QGeoPositionInfo::GroundSpeed, 5);
            i.setAttribute(QGeoPositionInfo::Direction, 0);
            i.setAttribute(QGeoPositionInfo::HorizontalAccuracy, 4);
        }
        Q_EMIT positionUpdated(i);
    }

    QTimer m_timer;
    Error m_error = NoError;
    QDateTime m_frozen;
    double m_north = 0;
};

class TestSatellites : public QGeoSatelliteInfoSource
{
    Q_OBJECT

public:
    explicit TestSatellites(QObject *parent)
        : QGeoSatelliteInfoSource(parent)
    {
        connect(&m_timer, &QTimer::timeout, this, [this] {
            const bool any = mode() == "good" || mode() == "satellites";
            Q_EMIT satellitesInViewUpdated(QList<QGeoSatelliteInfo>(any ? 7 : 0));
            Q_EMIT satellitesInUseUpdated(QList<QGeoSatelliteInfo>(any ? 5 : 0));
        });
    }
    int minimumUpdateInterval() const override { return 1000; }
    Error error() const override { return NoError; }
    void startUpdates() override { m_timer.start(500); }
    void stopUpdates() override { m_timer.stop(); }
    void requestUpdate(int) override {}

private:
    QTimer m_timer;
};

class TestFactory : public QObject, public QGeoPositionInfoSourceFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.qt.position.sourcefactory/6.0" FILE "testposition.json")
    Q_INTERFACES(QGeoPositionInfoSourceFactory)

public:
    QGeoPositionInfoSource *positionInfoSource(QObject *parent, const QVariantMap &) override
    {
        return mode().isEmpty() ? nullptr : new TestPosition(parent);
    }
    QGeoSatelliteInfoSource *satelliteInfoSource(QObject *parent, const QVariantMap &) override
    {
        return new TestSatellites(parent);
    }
    QGeoAreaMonitorSource *areaMonitor(QObject *, const QVariantMap &) override { return nullptr; }
};

#include "testposition.moc"
