// SPDX-License-Identifier: GPL-3.0-or-later
#include "recorder.h"

#include <QDateTime>
#include <QDebug>
#include <QFileInfo>
#include <QJsonArray>

#include <sys/statvfs.h>
#include <unistd.h>

#include <cstring>

#include "clock.h"
#include "geo.h"
#include "geoclue.h"
#include "gnss.h"
#include "replay.h"
#ifdef HAVE_SENSORS
#include "sensors.h"
#endif

namespace {

const int64_t kResumeLimit = 10 * 60 * 1000; // ms since the last event, or the ride is over
const uint64_t kMinFree = 8 << 20;           // bytes, a long day's journal and file
const int kSyncEvery = 10;                   // s

QJsonValue number(double v)
{
    return ride::known(v) ? QJsonValue(v) : QJsonValue();
}

QJsonObject totals(const ride::Totals &t)
{
    QJsonObject o;
    o[QStringLiteral("distance")] = t.distance;
    o[QStringLiteral("timer")] = double(t.timer / 1000);
    o[QStringLiteral("moving")] = double(t.moving / 1000);
    o[QStringLiteral("ascent")] = t.ascent;
    o[QStringLiteral("descent")] = t.descent;
    o[QStringLiteral("avgSpeed")] = t.avgSpeed();
    o[QStringLiteral("maxSpeed")] = t.maxSpeed;
    o[QStringLiteral("avgHr")] = qRound(t.avgHr());
    o[QStringLiteral("maxHr")] = t.maxHr;
    return o;
}

} // namespace

Recorder::Recorder(const Options &options)
    : m_options(options)
    , m_settings(options.settings)
    , m_mce(options.system)
    , m_power(options.system)
    , m_preview(std::make_unique<ride::Engine>())
{
    if (!options.replay.isEmpty()) {
        m_sources.push_back(new ReplaySource(options.replay, this));
    } else {
        std::vector<PositionSource *> positions{ new GnssSource(options.system, this) };
        if (PositionSource *s = loadQtPosition(options.system, options.session, this))
            positions.push_back(s);
        positions.push_back(new GeoclueSource(options.session, this));
        m_locator = new Locator(std::move(positions), options.patience, this);
        m_sources.push_back(m_locator);
#ifdef HAVE_SENSORS
        m_sources.push_back(new PressureSource(this));
        m_sources.push_back(new HeartSource(this));
#endif
    }
    for (Source *s : m_sources)
        connect(s, &Source::data, this, &Recorder::data);
    m_tick.setInterval(int(1000 / Clock::rate()));
    connect(&m_tick, &QTimer::timeout, this, &Recorder::tick);
    connect(&m_mce, &Mce::displayChanged, this, [this] {
        for (Source *s : m_sources)
            s->setDisplayOn(m_mce.displayOn());
        update();
        Q_EMIT changed();
    });
    connect(&m_mce, &Mce::batteryEmpty, this, [this] {
        if (recording()) {
            qWarning("the battery is empty: the ride is saved");
            finish();
        }
    });
}

// The journal of a ride stays: whoever comes next goes on with it or makes the
// file of it.
Recorder::~Recorder()
{
    m_journal.close();
    startSources(false);
    m_power.setWanted(false);
}

void Recorder::recover()
{
    const auto boot = Clock::bootId();
    const auto names = ride::listFiles(m_options.paths.journals, ".journal");
    for (size_t i = 0; i < names.size(); i++) {
        const std::string path = m_options.paths.journals + "/" + names[i];
        ride::Journal j = ride::readJournal(path);
        const bool over = j.events.empty() || std::holds_alternative<ride::Finish>(j.events.back().data);
        const int64_t age = j.events.empty() ? 0 : Clock::now() - j.events.back().t;
        if (i + 1 == names.size() && j.valid && !over && j.header.boot == boot && age >= 0 && age < kResumeLimit
            && std::holds_alternative<ride::Start>(j.events.front().data)
            && m_journal.reopen(path, j.header, j.goodSize) == 0) {
            m_engine = std::make_unique<ride::Engine>();
            for (const ride::Event &e : j.events)
                m_engine->apply(e);
            m_journalPath = QString::fromStdString(path);
            qWarning("the ride goes on after %lld s", static_cast<long long>(age / 1000));
            update();
            continue;
        }
        const ride::Saved s = ride::finalize(path, m_options.paths.rides);
        if (s.error)
            qWarning("%s: %s", path.c_str(), strerror(s.error));
        else if (!s.file.empty()) {
            m_lastRide = QFileInfo(QString::fromStdString(s.file)).fileName();
            qWarning("saved what was left of a ride: %s", s.file.c_str());
        }
    }
}

void Recorder::startSources(bool on)
{
    if (on == m_running)
        return;
    m_running = on;
    for (Source *s : m_sources)
        on ? s->start() : s->stop();
    if (!on)
        m_preview = std::make_unique<ride::Engine>();
}

void Recorder::update()
{
    const bool preview = m_prepared && m_watched && m_mce.displayOn();
    m_power.setWanted(recording());
    startSources(recording() || preview);
    if (recording() || preview) {
        if (!m_tick.isActive())
            m_tick.start();
    } else {
        m_tick.stop();
    }
}

void Recorder::setPrepared(bool prepared)
{
    m_prepared = prepared;
    update();
}

void Recorder::setWatched(bool watched)
{
    m_watched = watched;
    if (!watched)
        m_prepared = false;
    update();
}

void Recorder::data(const ride::Data &d)
{
    const ride::Event e{ Clock::now(), d };
    if (std::holds_alternative<ride::Position>(d))
        m_last[0] = e;
    else if (std::holds_alternative<ride::Pressure>(d))
        m_last[1] = e;
    else if (std::holds_alternative<ride::HeartRate>(d))
        m_last[2] = e;
    if (m_engine)
        apply(d);
    else
        m_preview->apply(e);
}

void Recorder::write(const ride::Event &e)
{
    const int error = m_journal.append(e);
    if (error && error != m_writeError)
        qWarning("journal: %s", strerror(error));
    m_writeError = error;
}

void Recorder::apply(const ride::Data &d)
{
    const ride::Event e{ Clock::now(), d };
    write(e);
    m_engine->apply(e);
}

void Recorder::tick()
{
    if (m_engine) {
        apply(ride::Tick{});
        if (++m_sinceSync >= kSyncEvery) {
            m_sinceSync = 0;
            const int error = m_journal.sync();
            if (error)
                m_writeError = error;
        }
    } else {
        m_preview->apply({ Clock::now(), ride::Tick{} });
    }
    if (!m_watched)
        return;
    // With the display off only for the launcher's next ambient update, which
    // is on the minute
    if (m_mce.displayOn() || QDateTime::currentDateTime().time().second() == 57)
        Q_EMIT changed();
}

QString Recorder::start()
{
    if (recording())
        return QString();
    m_problem.clear();
    int error = ride::makeDirs(m_options.paths.journals);
    struct statvfs vfs;
    if (!error && statvfs(m_options.paths.journals.c_str(), &vfs) == 0
        && uint64_t(vfs.f_bavail) * vfs.f_frsize < kMinFree)
        return QStringLiteral("storage");
    ride::JournalHeader h;
    h.boot = Clock::bootId();
    h.base = Clock::now();
    const int64_t utc = Clock::utc();
    const std::string path = m_options.paths.journals + "/ride-" + std::to_string(utc) + ".journal";
    if (!error)
        error = m_journal.create(path, h);
    if (error) {
        qWarning("%s: %s", path.c_str(), strerror(error));
        m_journal.close();
        unlink(path.c_str());
        return QStringLiteral("storage");
    }
    m_journalPath = QString::fromStdString(path);
    m_engine = std::make_unique<ride::Engine>();
    m_writeError = m_sinceSync = 0;
    apply(ride::Start{ utc, Clock::tzOffset(), m_settings.engine() });
    // sensorfw would not repeat these until they change
    for (int i = 1; i < 3; i++)
        if (m_running && m_last[i].t && Clock::now() - m_last[i].t < 60000)
            apply(m_last[i].data);
    m_journal.sync();
    update();
    Q_EMIT changed();
    return QString();
}

QString Recorder::pause()
{
    if (!recording())
        return QStringLiteral("idle");
    apply(ride::Pause{});
    m_journal.sync();
    Q_EMIT changed();
    return QString();
}

QString Recorder::resume()
{
    if (!recording())
        return QStringLiteral("idle");
    apply(ride::Resume{});
    m_journal.sync();
    Q_EMIT changed();
    return QString();
}

QString Recorder::lap()
{
    if (!recording())
        return QStringLiteral("idle");
    apply(ride::Lap{});
    m_journal.sync();
    Q_EMIT changed();
    return QString();
}

void Recorder::end()
{
    m_journal.close();
    m_engine.reset();
    m_journalPath.clear();
    m_preview = std::make_unique<ride::Engine>();
}

QString Recorder::finish()
{
    if (!recording())
        return QStringLiteral("idle");
    apply(ride::Finish{});
    const std::string path = m_journalPath.toStdString();
    end();
    const ride::Saved s = ride::finalize(path, m_options.paths.rides);
    // Until here: the file has to be there before the watch may sleep
    update();
    if (s.error) {
        qWarning("%s: %s", path.c_str(), strerror(s.error));
        m_problem = QStringLiteral("save");
    } else {
        m_lastRide = QFileInfo(QString::fromStdString(s.file)).fileName();
    }
    Q_EMIT changed();
    return m_problem;
}

QString Recorder::discard()
{
    if (!recording())
        return QStringLiteral("idle");
    const std::string path = m_journalPath.toStdString();
    end();
    unlink(path.c_str());
    update();
    Q_EMIT changed();
    return QString();
}

void Recorder::settingsChanged()
{
    if (m_engine) {
        const ride::Settings s = m_settings.engine();
        if (!(s == m_engine->settings()))
            apply(s);
    }
    Q_EMIT changed();
}

QJsonObject Recorder::state() const
{
    const ride::Engine &e = shown();
    QJsonObject o = totals(e.totals());
    const bool paused = e.state() == ride::Engine::State::Paused;
    o[QStringLiteral("state")] = !recording() ? QStringLiteral("idle")
                                 : paused     ? QStringLiteral("paused") : QStringLiteral("recording");
    o[QStringLiteral("autoPaused")] = recording() && e.autoPaused();
    o[QStringLiteral("elapsed")] = double(e.elapsed() / 1000);
    o[QStringLiteral("fix")] = e.haveFix();
    o[QStringLiteral("speed")] = number(e.speed());
    o[QStringLiteral("course")] = number(e.course());
    o[QStringLiteral("hr")] = e.hr();
    o[QStringLiteral("zone")] = recording() ? e.zone(e.hr()) : 0;
    o[QStringLiteral("altitude")] = number(e.altitude());
    o[QStringLiteral("grade")] = number(e.grade());
    o[QStringLiteral("barometer")] = e.barometer();
    if (e.everFix()) {
        const ride::Position &p = e.position();
        o[QStringLiteral("lat")] = p.lat;
        o[QStringLiteral("lon")] = p.lon;
        o[QStringLiteral("accuracy")] = number(p.hAcc);
        if (recording() && ride::known(e.startLat())) {
            o[QStringLiteral("startDistance")] = ride::distance(p.lat, p.lon, e.startLat(), e.startLon());
            o[QStringLiteral("startBearing")] = ride::bearing(p.lat, p.lon, e.startLat(), e.startLon());
        }
    }
    QJsonArray zones;
    for (int64_t ms : e.totals().zoneTime)
        zones << double(ms / 1000);
    o[QStringLiteral("zoneTime")] = zones;
    QJsonObject lap = totals(e.lap().totals);
    lap[QStringLiteral("number")] = int(e.laps().size()) + 1;
    o[QStringLiteral("lap")] = lap;
    if (!e.laps().empty())
        o[QStringLiteral("lastLap")] = totals(e.laps().back().totals);
    if (m_locator) {
        o[QStringLiteral("gnss")] = m_locator->state();
        o[QStringLiteral("gnssError")] = m_locator->error();
        o[QStringLiteral("source")] = m_locator->name();
        o[QStringLiteral("satellites")] = m_locator->satellites();
        o[QStringLiteral("used")] = m_locator->used();
    } else {
        o[QStringLiteral("gnss")] = e.haveFix() ? QStringLiteral("fix") : QStringLiteral("searching");
    }
    o[QStringLiteral("battery")] = m_mce.battery();
    o[QStringLiteral("charging")] = m_mce.charging();
    o[QStringLiteral("displayOn")] = m_mce.displayOn();
    o[QStringLiteral("lastRide")] = m_lastRide;
    o[QStringLiteral("problem")] = m_writeError       ? QStringLiteral("write")
                                   : m_power.failed() ? QStringLiteral("power") : m_problem;
    return o;
}

// Differences to the first point, in millionths of a degree
QJsonObject Recorder::track(int from) const
{
    QJsonArray points;
    const auto &t = shown().track();
    if (!recording() || t.empty())
        return {};
    for (size_t i = size_t(std::max(0, from)); i < t.size(); i++) {
        points << std::round((t[i].lat - t[0].lat) * 1e6)
               << std::round(std::remainder(t[i].lon - t[0].lon, 360.0) * 1e6);
    }
    return { { QStringLiteral("lat"), t[0].lat }, { QStringLiteral("lon"), t[0].lon },
             { QStringLiteral("count"), int(t.size()) }, { QStringLiteral("points"), points } };
}
