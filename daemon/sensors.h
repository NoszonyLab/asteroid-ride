// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "source.h"

class QSensor;
class QPressureSensor;
class QHrmSensor;

// Both through QtSensors and sensorfw, with the display off as well. sensorfw
// reports changes only.
class PressureSource : public Source
{
    Q_OBJECT

public:
    explicit PressureSource(QObject *parent = nullptr);
    void start() override;
    void stop() override;

private:
    QPressureSensor *m_sensor = nullptr;
};

class HeartSource : public Source
{
    Q_OBJECT

public:
    explicit HeartSource(QObject *parent = nullptr);
    void start() override;
    void stop() override;

private:
    QHrmSensor *m_sensor = nullptr;
};
