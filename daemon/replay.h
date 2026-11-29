// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTimer>

#include "source.h"
#include "journal.h"

// The sensors of a ride that was recorded, or made up by ride-tool, instead of
// the ones of the watch.
class ReplaySource : public Source
{
    Q_OBJECT

public:
    explicit ReplaySource(const QString &journal, QObject *parent = nullptr);
    void start() override;
    void stop() override;

private:
    void next();

    ride::Journal m_journal;
    QTimer m_timer;
    size_t m_index = 0;
    int64_t m_shift = 0;
};
