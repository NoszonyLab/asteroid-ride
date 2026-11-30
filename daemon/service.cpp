// SPDX-License-Identifier: GPL-3.0-or-later
#include "service.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstring>

#include "fit.h"
#include "recorder.h"
#include "store.h"

namespace {

const int kIdleExit = 30000; // ms

QString text(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QString text(const QJsonArray &a)
{
    return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
}

QJsonObject summary(const QString &file, const ride::FitFile &f)
{
    const ride::Summary &s = f.summary;
    QJsonObject o;
    o[QStringLiteral("file")] = file;
    o[QStringLiteral("valid")] = f.valid && f.complete;
    o[QStringLiteral("start")] = double(s.start);
    o[QStringLiteral("tz")] = s.tzOffset;
    o[QStringLiteral("elapsed")] = s.elapsed;
    o[QStringLiteral("timer")] = s.timer;
    o[QStringLiteral("moving")] = s.moving;
    o[QStringLiteral("distance")] = s.distance;
    o[QStringLiteral("ascent")] = s.ascent;
    o[QStringLiteral("descent")] = s.descent;
    o[QStringLiteral("avgSpeed")] = s.avgSpeed;
    o[QStringLiteral("maxSpeed")] = s.maxSpeed;
    o[QStringLiteral("avgHr")] = s.avgHr;
    o[QStringLiteral("maxHr")] = s.maxHr;
    o[QStringLiteral("laps")] = s.laps;
    QJsonArray zones;
    for (double z : s.zoneTime)
        zones << z;
    o[QStringLiteral("zoneTime")] = zones;
    return o;
}

} // namespace

Service::Service(Recorder *recorder)
    : m_recorder(recorder)
    , m_clients(QString(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    connect(&m_clients, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
        m_clients.removeWatchedService(name);
        m_attached.remove(name);
        m_recorder->setWatched(!m_attached.isEmpty());
        touch();
    });
    connect(recorder, &Recorder::changed, this, [this] {
        if (!m_attached.isEmpty())
            Q_EMIT StateChanged(text(m_recorder->state()));
    });
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if (m_attached.isEmpty() && !m_recorder->recording())
            QCoreApplication::quit();
    });
    touch();
}

void Service::touch()
{
    if (m_attached.isEmpty() && !m_recorder->recording())
        m_idle.start(kIdleExit);
    else
        m_idle.stop();
}

QString Service::Attach()
{
    if (calledFromDBus() && !m_attached.contains(message().service())) {
        m_attached.insert(message().service());
        m_clients.addWatchedService(message().service());
        m_recorder->setWatched(true);
    }
    touch();
    return GetState();
}

void Service::Prepare(bool on)
{
    m_recorder->setPrepared(on);
    touch();
}

QString Service::GetState()
{
    touch();
    return text(m_recorder->state());
}

QString Service::GetTrack(int from)
{
    touch();
    return text(m_recorder->track(from));
}

QString Service::Start()
{
    const QString e = m_recorder->start();
    touch();
    return e;
}

QString Service::Pause()
{
    return m_recorder->pause();
}

QString Service::Resume()
{
    return m_recorder->resume();
}

QString Service::Lap()
{
    return m_recorder->lap();
}

QString Service::Finish()
{
    const QString e = m_recorder->finish();
    touch();
    return e;
}

QString Service::Discard()
{
    const QString e = m_recorder->discard();
    touch();
    return e;
}

QString Service::GetSettings()
{
    touch();
    return text(m_recorder->settings().json());
}

QString Service::SetSettings(const QString &changes)
{
    if (m_recorder->settings().merge(QJsonDocument::fromJson(changes.toUtf8()).object()))
        m_recorder->settingsChanged();
    return GetSettings();
}

QString Service::path(const QString &file) const
{
    if (file.contains(QLatin1Char('/')) || file.startsWith(QLatin1Char('.')) || !file.endsWith(QLatin1String(".fit")))
        return QString();
    return QString::fromStdString(m_recorder->options().paths.rides) + QLatin1Char('/') + file;
}

QString Service::GetRides(int offset, int count)
{
    touch();
    const std::string dir = m_recorder->options().paths.rides;
    const auto names = ride::listFiles(dir, ".fit");
    QJsonArray a;
    const int n = int(names.size());
    for (int i = n - 1 - std::max(0, offset); i >= 0 && a.size() < std::min(count, 50); i--)
        a << summary(QString::fromStdString(names[size_t(i)]), ride::readFit(dir + "/" + names[size_t(i)]));
    return text(a);
}

QString Service::GetRide(const QString &file)
{
    touch();
    const QString p = path(file);
    if (p.isEmpty())
        return QStringLiteral("{}");
    const ride::FitFile f = ride::readFit(p.toStdString());
    QJsonObject o = summary(file, f);
    // Enough of the heights for a picture of them
    QJsonArray heights;
    const size_t step = f.points.size() / 120 + 1;
    for (size_t i = 0; i < f.points.size(); i += step)
        heights << (ride::known(f.points[i].altitude) ? QJsonValue(std::round(f.points[i].altitude)) : QJsonValue());
    o[QStringLiteral("heights")] = heights;
    o[QStringLiteral("gpx")] = QFile::exists(p.chopped(4) + QStringLiteral(".gpx"));
    return text(o);
}

QString Service::ExportGpx(const QString &file)
{
    const QString p = path(file);
    if (p.isEmpty())
        return QString();
    const QString gpx = p.chopped(4) + QStringLiteral(".gpx");
    const int e = ride::writeGpx(p.toStdString(), gpx.toStdString());
    if (e) {
        qWarning("%s: %s", qPrintable(gpx), strerror(e));
        return QString();
    }
    return gpx;
}

QString Service::DeleteRide(const QString &file)
{
    const QString p = path(file);
    if (p.isEmpty() || !QFile::remove(p))
        return QStringLiteral("file");
    QFile::remove(p.chopped(4) + QStringLiteral(".gpx"));
    return QString();
}
