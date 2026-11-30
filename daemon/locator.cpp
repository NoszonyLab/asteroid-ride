// SPDX-License-Identifier: GPL-3.0-or-later
#include "locator.h"

#include <algorithm>

#include "clock.h"
#include "engine.h"

Locator::Locator(std::vector<PositionSource *> sources, double patience, QObject *parent)
    : Source(parent)
    , m_sources(std::move(sources))
    , m_patience(patience)
{
    for (PositionSource *s : m_sources) {
        connect(s, &Source::data, this, [this, s](const ride::Data &d) {
            if (s != m_current)
                return;
            const ride::Position *p = std::get_if<ride::Position>(&d);
            if (p && ride::usable(*p)) {
                m_life = Clock::now();
                m_failed = 0;
                m_good = s;
            }
            Q_EMIT data(d);
        });
        connect(s, &Source::statusChanged, this, [this, s] {
            if (s != m_current)
                return;
            // Later, as it is in the middle of it. The sources that fail one
            // after the other are not asked faster than one would be alone.
            if (s->state() == QLatin1String("failed") && m_candidates.size() > 1 && !m_again.isActive()) {
                static const int delays[] = { 1, 2, 5, 10, 30, 60 };
                const size_t round = size_t(m_failed++) / m_candidates.size();
                const int delay = round ? delays[std::min(round - 1, std::size(delays) - 1)] : 0;
                m_again.start(int(delay * 1000 / Clock::rate()));
            }
            Q_EMIT statusChanged();
        });
    }
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, [this] {
        if (m_current && m_current->state() == QLatin1String("failed"))
            next();
    });
    connect(&m_check, &QTimer::timeout, this, &Locator::check);
}

void Locator::start()
{
    if (m_wanted)
        return;
    m_wanted = true;
    m_failed = 0;
    choose();
    use(m_candidates.empty() ? nullptr : m_candidates.front());
    m_check.start(int(1000 / Clock::rate()));
}

void Locator::stop()
{
    if (!m_wanted)
        return;
    m_wanted = false;
    m_check.stop();
    m_again.stop();
    use(nullptr);
}

void Locator::setDisplayOn(bool on)
{
    for (PositionSource *s : m_sources)
        s->setDisplayOn(on);
}

QString Locator::state() const
{
    if (m_current)
        return m_current->state();
    return m_wanted ? QStringLiteral("none") : QStringLiteral("off");
}

// Those that are there, in their order, but first the one that worked.
void Locator::choose()
{
    m_candidates.clear();
    for (PositionSource *s : m_sources) {
        if (s == m_current || s->available())
            m_candidates.push_back(s);
    }
    const auto good = std::find(m_candidates.begin(), m_candidates.end(), m_good);
    if (good != m_candidates.end())
        std::rotate(m_candidates.begin(), good, good + 1);
}

void Locator::use(PositionSource *source)
{
    PositionSource *old = m_current;
    m_current = nullptr;
    if (old)
        old->stop();
    m_current = source;
    m_life = Clock::now();
    if (source) {
        qInfo("position: %s", qPrintable(source->name()));
        source->start();
    }
    Q_EMIT statusChanged();
}

void Locator::next()
{
    if (!m_wanted)
        return;
    const auto it = std::find(m_candidates.begin(), m_candidates.end(), m_current);
    PositionSource *source = nullptr;
    if (it != m_candidates.end() && it + 1 != m_candidates.end()) {
        source = *(it + 1);
    } else { // around: some may have come or gone
        choose();
        if (!m_candidates.empty())
            source = m_candidates.front() != m_current || m_candidates.size() == 1 ? m_candidates.front()
                                                                                  : m_candidates[1];
    }
    if (source == m_current) {
        m_life = Clock::now();
        return;
    }
    use(source);
}

void Locator::check()
{
    const int64_t quiet = Clock::now() - m_life;
    if (!m_current) {
        if (quiet < 10000)
            return;
        m_life = Clock::now();
        choose();
        if (!m_candidates.empty())
            use(m_candidates.front());
        return;
    }
    if (m_again.isActive())
        return;
    const QString state = m_current->state();
    const bool runs = state == QLatin1String("searching") || state == QLatin1String("fix");
    const double limit = m_current->satellites() > 0 ? kSatellites : runs ? kSearching : kNothing;
    if (quiet < limit * 1000 * m_patience)
        return;
    m_life = Clock::now();
    if (m_candidates.size() < 2)
        choose(); // there may be another one by now
    if (m_candidates.size() > 1)
        next();
}
