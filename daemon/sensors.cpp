// SPDX-License-Identifier: GPL-3.0-or-later
#include "sensors.h"

#include <QDebug>
#include <QPressureSensor>

// AsteroidOS's patch to QtSensors
#if __has_include(<QtSensors/qhrmsensor.h>)
#include <QtSensors/qhrmsensor.h>
#define HAVE_HRM
#endif

PressureSource::PressureSource(QObject *parent)
    : Source(parent)
{
}

void PressureSource::start()
{
    if (!m_sensor) {
        m_sensor = new QPressureSensor(this);
        m_sensor->setAlwaysOn(true);
        m_sensor->setDataRate(1);
        connect(m_sensor, &QSensor::readingChanged, this, [this] {
            if (const QPressureReading *r = m_sensor->reading())
                Q_EMIT data(ride::Pressure{ float(r->pressure()) }); // Pa, by the adaptor in whole ones
        });
    }
    if (!m_sensor->start())
        qWarning("no barometer");
}

void PressureSource::stop()
{
    if (m_sensor)
        m_sensor->stop();
}

HeartSource::HeartSource(QObject *parent)
    : Source(parent)
{
}

void HeartSource::start()
{
#ifdef HAVE_HRM
    if (!m_sensor) {
        m_sensor = new QHrmSensor(this);
        m_sensor->setAlwaysOn(true);
        // The status is set before each reading, and not with it
        connect(m_sensor, &QSensor::readingChanged, this, [this] {
            const QHrmReading *r = m_sensor->reading();
            if (!r)
                return;
            const bool good = m_sensor->status() != QHrmSensor::NoContact
                              && m_sensor->status() != QHrmSensor::Unreliable;
            Q_EMIT data(ride::HeartRate{ uint8_t(good && r->bpm() > 0 && r->bpm() < 250 ? r->bpm() : 0) });
        });
    }
    if (!m_sensor->start())
        qWarning("no heart rate sensor");
#else
    qWarning("built without a heart rate sensor");
#endif
}

void HeartSource::stop()
{
#ifdef HAVE_HRM
    if (m_sensor)
        m_sensor->stop();
#endif
}
