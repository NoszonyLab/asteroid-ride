// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusConnection>
#include <QTimer>

#include "fix.h"
#include "source.h"

// Somewhere positions come from: may be missing, fail, or go away.
class PositionSource : public Source
{
    Q_OBJECT

public:
    explicit PositionSource(QObject *parent = nullptr);

    virtual QString name() const = 0;
    virtual bool available() = 0; // is there anything to start, asked while it is stopped

    void start() override;
    void stop() override;

    QString state() const { return m_state; } // off, starting, searching, fix, failed
    QString error() const { return m_error; }
    virtual int satellites() const { return m_visible; }
    virtual int used() const { return m_used; }

protected:
    virtual void request() = 0; // asks for positions, again after each retry()
    virtual void release() = 0; // and no longer
    void retry(const QString &why);
    void setState(const QString &state, const QString &error = QString());
    void setSatellites(int visible, int used);
    void fixed(const ride::Position &p);   // one to believe
    void checked(ride::Position p);        // one to look at first
    bool wanted() const { return m_wanted; }

private:
    QTimer m_retry;
    QString m_state, m_error;
    ride::FixCheck m_check;
    bool m_wanted = false;
    int m_failures = 0;
    int m_visible = 0, m_used = 0;
};

// Owned, or started by a call
bool onBus(const QDBusConnection &bus, const QString &service);

// A part of rided that is loaded when the libraries it needs are there.
class PositionPlugin
{
public:
    virtual ~PositionPlugin() = default;
    virtual PositionSource *create(const QDBusConnection &system, const QDBusConnection &session,
                                   QObject *parent) = 0;
};
#define PositionPlugin_iid "org.asteroidos.Ride.PositionPlugin/1"
Q_DECLARE_INTERFACE(PositionPlugin, PositionPlugin_iid)

// nullptr without QtPositioning
PositionSource *loadQtPosition(const QDBusConnection &system, const QDBusConnection &session, QObject *parent);
