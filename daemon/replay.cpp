// SPDX-License-Identifier: GPL-3.0-or-later
#include "replay.h"

#include <algorithm>

#include "clock.h"

ReplaySource::ReplaySource(const QString &journal, QObject *parent)
    : Source(parent)
    , m_journal(ride::readJournal(journal.toStdString()))
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ReplaySource::next);
    if (!m_journal.valid)
        qWarning("not a journal: %s", qPrintable(journal));
}

void ReplaySource::start()
{
    if (m_index >= m_journal.events.size())
        return;
    if (m_index == 0)
        m_shift = Clock::now() - m_journal.events.front().t;
    next();
}

void ReplaySource::stop()
{
    m_timer.stop();
}

void ReplaySource::next()
{
    const int64_t now = Clock::now() - m_shift;
    while (m_index < m_journal.events.size() && m_journal.events[m_index].t <= now) {
        const ride::Data &d = m_journal.events[m_index++].data;
        if (std::holds_alternative<ride::Position>(d) || std::holds_alternative<ride::Pressure>(d)
            || std::holds_alternative<ride::HeartRate>(d))
            Q_EMIT data(d);
    }
    if (m_index < m_journal.events.size())
        m_timer.start(std::max(1, int((m_journal.events[m_index].t - now) / Clock::rate())));
}
