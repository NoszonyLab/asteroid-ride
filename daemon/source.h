// SPDX-License-Identifier: GPL-3.0-or-later
//
// Where the numbers come from. A sensor of another kind is another Source, and
// another kind of event in core/event.h if its values are new.
#pragma once

#include <QObject>
#include <QString>

#include "event.h"

class Source : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual void setDisplayOn(bool) {} // nobody looks at details while it is off

Q_SIGNALS:
    void data(const ride::Data &data);
    void statusChanged();
};
