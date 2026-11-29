// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QSettings>

#include "event.h"

// The user's settings, checked. The application reads and writes them through
// the daemon.
class AppSettings
{
public:
    explicit AppSettings(const QString &file);
    QJsonObject json() const;
    bool merge(const QJsonObject &changes); // true if any is new
    ride::Settings engine() const;

    static const QStringList &allScreens();

private:
    void set(const QString &key, const QVariant &value);

    mutable QSettings m_file;
};
