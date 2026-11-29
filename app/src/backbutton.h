// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointF>
#include <QSizeF>

// The watch's lower button. The launcher takes its key, F20, and gives an
// application that overrides system gestures a swipe to the right instead:
// nine touch points at 1 + 0.1 * width * i, exactly in the middle of the
// height. A finger does not do that, so this swipe is the button, and it is
// kept from everything else.
class BackButton : public QObject
{
    Q_OBJECT

public:
    explicit BackButton(QObject *window);

Q_SIGNALS:
    void pressed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum { None, Following, Finger } m_state = None;
    int m_step = 0;
};
