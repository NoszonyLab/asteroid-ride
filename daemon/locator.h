// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTimer>

#include <vector>

#include "position.h"

// The positions: from the first of its sources that gives any. One that gives
// nothing for a while is left for the next one the watch has.
class Locator : public Source
{
    Q_OBJECT

public:
    Locator(std::vector<PositionSource *> sources, double patience, QObject *parent = nullptr);

    void start() override;
    void stop() override;
    void setDisplayOn(bool on) override;

    // As of the source, and "none": there is nothing to choose from
    QString state() const;
    QString error() const { return m_current ? m_current->error() : QString(); }
    QString name() const { return m_current ? m_current->name() : QString(); }
    int satellites() const { return m_current ? m_current->satellites() : 0; }
    int used() const { return m_current ? m_current->used() : 0; }

    // s without a position that counts: without a sign of it, when it searches, when it sees satellites
    static constexpr double kNothing = 60, kSearching = 180, kSatellites = 600;

private:
    void choose();
    void use(PositionSource *source);
    void next();
    void check();

    std::vector<PositionSource *> m_sources, m_candidates;
    PositionSource *m_current = nullptr, *m_good = nullptr;
    QTimer m_check, m_again;
    double m_patience; // what the times above are multiplied with
    bool m_wanted = false;
    int m_failed = 0; // sources in a row
    int64_t m_life = 0;
};
