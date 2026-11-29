// SPDX-License-Identifier: GPL-3.0-or-later
#include "backbutton.h"

#include <QTouchEvent>
#include <QWindow>

#include <cmath>

BackButton::BackButton(QObject *window)
    : QObject(window)
{
    window->installEventFilter(this);
}

bool BackButton::eventFilter(QObject *watched, QEvent *event)
{
    const auto type = event->type();
    if (type != QEvent::TouchBegin && type != QEvent::TouchUpdate && type != QEvent::TouchEnd
        && type != QEvent::TouchCancel)
        return false;
    const auto *window = static_cast<QWindow *>(watched);
    const auto *touch = static_cast<QTouchEvent *>(event);
    if (type == QEvent::TouchCancel || touch->points().size() != 1) {
        const bool ours = m_state != None;
        m_state = None;
        return ours;
    }
    // Whole pixels may be lost on the way
    const QPointF p = touch->points().constFirst().scenePosition();
    const double width = window->width(), step = (p.x() - 1) / (width * 0.1);
    const bool exact = std::fabs(p.y() - window->height() / 2) <= 0.6
                       && std::fabs(step - std::round(step)) * width * 0.1 <= 0.6;
    if (type == QEvent::TouchBegin) {
        m_state = exact && std::round(step) == 0 ? Following : None;
        m_step = 0;
        return m_state == Following;
    }
    if (m_state == None)
        return false;
    // Moves may be compressed, but never backwards
    if (!exact || std::round(step) < m_step)
        m_state = Finger; // the rest of it is lost: it began as the button does
    m_step = int(std::round(step));
    if (type == QEvent::TouchEnd) {
        // A release has the position of the last move
        if (m_state == Following && m_step >= 6)
            Q_EMIT pressed();
        m_state = None;
    }
    return true;
}
