// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QSet>
#include <QTimer>

class Recorder;

// org.asteroidos.Ride on the session bus. Structured values are JSON. Commands
// answer with an error, which is empty if there is none.
class Service : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.asteroidos.Ride1")

public:
    explicit Service(Recorder *recorder);

public Q_SLOTS:
    Q_SCRIPTABLE QString Attach(); // the state, and StateChanged until the caller leaves
    Q_SCRIPTABLE void Prepare(bool on); // the sensors, before a ride
    Q_SCRIPTABLE QString GetState();
    Q_SCRIPTABLE QString GetTrack(int from);
    Q_SCRIPTABLE QString Start();
    Q_SCRIPTABLE QString Pause();
    Q_SCRIPTABLE QString Resume();
    Q_SCRIPTABLE QString Lap();
    Q_SCRIPTABLE QString Finish();
    Q_SCRIPTABLE QString Discard();
    Q_SCRIPTABLE QString GetSettings();
    Q_SCRIPTABLE QString SetSettings(const QString &changes);
    Q_SCRIPTABLE QString GetRides(int offset, int count); // newest first
    Q_SCRIPTABLE QString GetRide(const QString &file);
    Q_SCRIPTABLE QString ExportGpx(const QString &file); // the path of the new one
    Q_SCRIPTABLE QString DeleteRide(const QString &file);

Q_SIGNALS:
    Q_SCRIPTABLE void StateChanged(const QString &state);

private:
    void touch();
    QString path(const QString &file) const; // empty if it is not a ride

    Recorder *m_recorder;
    QDBusServiceWatcher m_clients;
    QSet<QString> m_attached;
    QTimer m_idle;
};
