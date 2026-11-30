// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <memory>
#include <vector>

#include "engine.h"
#include "journal.h"
#include "locator.h"
#include "mce.h"
#include "power.h"
#include "settings.h"
#include "source.h"
#include "store.h"

// The ride that is recorded, or the sensors before one.
class Recorder : public QObject
{
    Q_OBJECT

public:
    struct Options {
        ride::Paths paths;
        QString settings;
        QString replay; // a journal instead of the sensors
        QDBusConnection system, session;
        double patience;
    };

    explicit Recorder(const Options &options);
    ~Recorder();

    void recover(); // what a crash or a shutdown left

    QString start();  // an error, empty if there is none; as the others
    QString pause();
    QString resume();
    QString lap();
    QString finish();
    QString discard();

    bool recording() const { return m_engine != nullptr; }
    void setPrepared(bool prepared); // the sensors run without a ride
    void setWatched(bool watched);   // somebody wants the state

    AppSettings &settings() { return m_settings; }
    void settingsChanged();

    QJsonObject state() const;
    QJsonObject track(int from) const;
    const Options &options() const { return m_options; }

Q_SIGNALS:
    void changed();

private:
    void update();
    void tick();
    void data(const ride::Data &d);
    void apply(const ride::Data &d);
    void write(const ride::Event &e);
    void startSources(bool on);
    void end();
    const ride::Engine &shown() const { return m_engine ? *m_engine : *m_preview; }

    Options m_options;
    AppSettings m_settings;
    Mce m_mce;
    Power m_power;
    std::vector<Source *> m_sources;
    Locator *m_locator = nullptr;

    std::unique_ptr<ride::Engine> m_engine, m_preview;
    ride::JournalWriter m_journal;
    QString m_journalPath;
    QTimer m_tick;
    bool m_prepared = false, m_watched = false, m_running = false;
    int m_writeError = 0;
    int m_sinceSync = 0;
    QString m_lastRide; // the file name of the last one that was saved
    QString m_problem;
    ride::Event m_last[3]; // position, pressure, heart rate, for the beginning of a ride
};
