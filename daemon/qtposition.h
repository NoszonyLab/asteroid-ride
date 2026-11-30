// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QGeoPositionInfoSource>
#include <QGeoSatelliteInfoSource>

#include <memory>

#include "position.h"

// QtPositioning's default source
class QtPositionSource : public PositionSource
{
    Q_OBJECT

public:
    QtPositionSource(const QDBusConnection &system, const QDBusConnection &session, QObject *parent);
    ~QtPositionSource();

    QString name() const override;
    bool available() override;

protected:
    void request() override;
    void release() override;

private:
    void onPosition(const QGeoPositionInfo &info);
    void onError(QGeoPositionInfoSource::Error error);
    QGeoPositionInfoSource *create();

    QDBusConnection m_system, m_session;
    std::unique_ptr<QGeoPositionInfoSource> m_source;
    std::unique_ptr<QGeoSatelliteInfoSource> m_satellites;
    QString m_plugin;
    int m_visible = 0, m_used = 0;
    quint64 m_call = 0;
};

class QtPositionPlugin : public QObject, public PositionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PositionPlugin_iid)
    Q_INTERFACES(PositionPlugin)

public:
    PositionSource *create(const QDBusConnection &system, const QDBusConnection &session, QObject *parent) override
    {
        return new QtPositionSource(system, session, parent);
    }
};
