// SPDX-License-Identifier: GPL-3.0-or-later
#include "geoclue.h"

#include <QDBusArgument>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QStandardPaths>

static const QString kGeoclue = QStringLiteral("org.freedesktop.Geoclue");
static const QString kPosition = QStringLiteral("org.freedesktop.Geoclue.Position");
static const QString kVelocity = QStringLiteral("org.freedesktop.Geoclue.Velocity");
static const QString kSatellite = QStringLiteral("org.freedesktop.Geoclue.Satellite");
static const int kAddTimeout = 150000; // ms
static const double kKnot = 1852.0 / 3600; // m/s

std::optional<GeoclueProvider> GeoclueProvider::find(const QDBusConnection &bus)
{
    const QStringList dirs = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
                                                       QStringLiteral("geoclue-providers"),
                                                       QStandardPaths::LocateDirectory);
    for (const QString &dir : dirs) {
        const QDir d(dir);
        const QStringList files = d.entryList({ QStringLiteral("*.provider") }, QDir::Files, QDir::Name);
        for (const QString &name : files) {
            QFile f(d.filePath(name));
            if (!f.open(QIODevice::ReadOnly))
                continue;
            QHash<QString, QString> keys;
            const QList<QByteArray> lines = f.readAll().split('\n');
            for (const QByteArray &line : lines) {
                const qsizetype i = line.indexOf('=');
                if (i > 0)
                    keys.insert(QString::fromUtf8(line.left(i).trimmed()), QString::fromUtf8(line.mid(i + 1).trimmed()));
            }
            const GeoclueProvider p{ keys.value(QStringLiteral("Service")), keys.value(QStringLiteral("Path")) };
            if (keys.value(QStringLiteral("Requires")).split(QLatin1Char(';')).contains(QLatin1String("RequiresGPS"))
                && keys.value(QStringLiteral("Interfaces")).split(QLatin1Char(';')).contains(kPosition)
                && !p.service.isEmpty() && p.path.startsWith(QLatin1Char('/')) && onBus(bus, p.service))
                return p;
        }
    }
    return std::nullopt;
}

GeoclueSource::GeoclueSource(const QDBusConnection &bus, QObject *parent)
    : PositionSource(parent)
    , m_bus(bus)
{
    m_watcher.setConnection(bus);
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        m_held = false;
        retry(QStringLiteral("the provider ended"));
    });
}

GeoclueSource::~GeoclueSource()
{
    stop();
}

bool GeoclueSource::available()
{
    return GeoclueProvider::find(m_bus).has_value();
}

QDBusMessage GeoclueSource::method(const char *interface, const char *name) const
{
    return QDBusMessage::createMethodCall(m_provider.service, m_provider.path, QLatin1String(interface),
                                          QLatin1String(name));
}

void GeoclueSource::listen(bool on)
{
    if (on == m_listening)
        return;
    m_listening = on;
    const struct { QString interface, signal; const char *slot; } signals_[] = {
        { kPosition, QStringLiteral("PositionChanged"), SLOT(onPosition(QDBusMessage)) },
        { kVelocity, QStringLiteral("VelocityChanged"), SLOT(onVelocity(QDBusMessage)) },
        { kSatellite, QStringLiteral("SatelliteChanged"), SLOT(onSatellites(QDBusMessage)) },
        { kGeoclue, QStringLiteral("StatusChanged"), SLOT(onStatus(int)) },
    };
    for (const auto &s : signals_) {
        if (on)
            m_bus.connect(m_provider.service, m_provider.path, s.interface, s.signal, this, s.slot);
        else
            m_bus.disconnect(m_provider.service, m_provider.path, s.interface, s.signal, this, s.slot);
    }
    m_watcher.setWatchedServices(on ? QStringList{ m_provider.service } : QStringList());
}

void GeoclueSource::request()
{
    if (!m_listening) {
        const auto p = GeoclueProvider::find(m_bus);
        if (!p) {
            retry(QStringLiteral("no provider"));
            return;
        }
        m_provider = *p;
        listen(true);
    }
    drop(); // the reference of a try that failed
    m_velocityTime = 0;
    m_seen.invalidate();
    m_held = m_adding = true;
    const quint64 call = ++m_call;
    // The bus gives up on starting the provider before this does
    auto *w = new QDBusPendingCallWatcher(
        m_bus.asyncCall(method("org.freedesktop.Geoclue", "AddReference"), kAddTimeout), this);
    const QDBusMessage remove = method("org.freedesktop.Geoclue", "RemoveReference");
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, call, remove](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        // It may come to a provider that hangs later, and one too many does no harm
        const bool late = w->error().type() == QDBusError::NoReply || w->error().type() == QDBusError::Timeout;
        if (call != m_call) { // nobody waits for it any more
            if (!w->isError() || late)
                send(remove);
            return;
        }
        m_adding = false;
        m_held = !w->isError();
        if (w->isError()) {
            if (late)
                send(remove);
            retry(w->error().message());
            return;
        }
        QDBusMessage options = method("org.freedesktop.Geoclue", "SetOptions");
        options << QVariantMap{ { QStringLiteral("UpdateInterval"), 1000u } };
        m_bus.send(options);
        auto *s = new QDBusPendingCallWatcher(
            m_bus.asyncCall(method("org.freedesktop.Geoclue", "GetStatus"), 30000), this);
        connect(s, &QDBusPendingCallWatcher::finished, this, [this, call](QDBusPendingCallWatcher *s) {
            s->deleteLater();
            if (call != m_call)
                return;
            if (s->isError())
                retry(s->error().message());
            else
                onStatus(s->reply().arguments().value(0).toInt());
        });
    });
}

void GeoclueSource::send(QDBusMessage message)
{
    message.setAutoStartService(false);
    m_bus.send(message);
}

void GeoclueSource::release()
{
    drop();
    m_call++;
    listen(false);
    m_seen.invalidate();
}

// The receiver runs as long as somebody holds a reference. One that is still on
// its way to a provider that starts cannot be overtaken: it is given back when
// its answer is there.
void GeoclueSource::drop()
{
    if (m_held && !m_adding)
        send(method("org.freedesktop.Geoclue", "RemoveReference"));
    m_held = m_adding = false;
}

// Error, unavailable, acquiring, available
void GeoclueSource::onStatus(int status)
{
    if (!wanted() || state() == QLatin1String("failed"))
        return;
    if (status == 0)
        retry(QStringLiteral("the receiver does not start"));
    else if (status == 2)
        setState(QStringLiteral("searching"));
    else if (status == 1)
        setState(QStringLiteral("starting"));
}

void GeoclueSource::onVelocity(const QDBusMessage &m)
{
    if (!wanted() || m.signature() != QLatin1String("iiddd"))
        return;
    const QVariantList a = m.arguments();
    const int fields = a[0].toInt();
    m_velocityTime = a[1].toInt();
    m_speed = fields & 1 ? float(a[2].toDouble() * kKnot) : ride::kNaNf;
    m_course = fields & 2 ? float(a[3].toDouble()) : ride::kNaNf;
}

void GeoclueSource::onPosition(const QDBusMessage &m)
{
    if (!wanted() || m.signature() != QLatin1String("iiddd(idd)"))
        return;
    const QVariantList a = m.arguments();
    const int fields = a[0].toInt(), time = a[1].toInt();
    if ((fields & 3) != 3) {
        if (state() == QLatin1String("fix"))
            setState(QStringLiteral("searching"));
        return;
    }
    ride::Position p;
    p.lat = a[2].toDouble();
    p.lon = a[3].toDouble();
    if (fields & 4)
        p.ellipsoid = float(a[4].toDouble()); // as Android's HAL has it
    const QDBusArgument accuracy = a[5].value<QDBusArgument>();
    int level;
    double horizontal, vertical;
    accuracy.beginStructure();
    accuracy >> level >> horizontal >> vertical;
    accuracy.endStructure();
    p.hAcc = float(horizontal);
    p.vAcc = float(vertical);
    // The velocity comes before the position
    if (time == m_velocityTime) {
        p.speed = m_speed;
        p.course = m_course;
    }
    p.utc = qint64(time) * 1000;
    checked(p);
}

void GeoclueSource::onSatellites(const QDBusMessage &m)
{
    if (!wanted() || m.signature() != QLatin1String("iiiaia(iiii)"))
        return;
    m_seen.start();
    setSatellites(m.arguments()[2].toInt(), m.arguments()[1].toInt());
}

int GeoclueSource::satellites() const
{
    return m_seen.isValid() && !m_seen.hasExpired(10000) ? PositionSource::satellites() : 0;
}

int GeoclueSource::used() const
{
    return satellites() ? PositionSource::used() : 0;
}
