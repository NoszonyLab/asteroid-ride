// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QQuickItem>
#include <QVariantList>

// A line of places in Web Mercator, at a zoom and around a centre that is in
// the middle of the item. North is up.
class TrackItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(double lat MEMBER m_lat NOTIFY viewChanged)
    Q_PROPERTY(double lon MEMBER m_lon NOTIFY viewChanged)
    Q_PROPERTY(double zoom MEMBER m_zoom NOTIFY viewChanged)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY viewChanged)
    Q_PROPERTY(double lineWidth MEMBER m_lineWidth NOTIFY viewChanged)
    Q_PROPERTY(int count READ count NOTIFY pointsChanged)

public:
    explicit TrackItem(QQuickItem *parent = nullptr);
    int count() const { return int(m_points.size()); }

    // An answer of GetTrack; false if it does not fit to what there is
    Q_INVOKABLE bool append(const QVariantMap &track, int from);
    Q_INVOKABLE void clear();
    // The zoom at which everything fits into `size` pixels
    Q_INVOKABLE double fit(double size) const;

Q_SIGNALS:
    void viewChanged();
    void pointsChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *) override;

private:
    double m_lat = 0, m_lon = 0, m_zoom = 15, m_lineWidth = 6;
    QColor m_color = Qt::white;
    double m_lat0 = 0, m_lon0 = 0;
    QList<QPointF> m_points; // Mercator, the world is 1
};

namespace Mercator {
QPointF project(double lat, double lon);
}
