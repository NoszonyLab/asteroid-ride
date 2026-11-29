// SPDX-License-Identifier: GPL-3.0-or-later
#include "trackitem.h"

#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>

#include <cmath>

QPointF Mercator::project(double lat, double lon)
{
    const double s = std::sin(lat * M_PI / 180);
    return { lon / 360 + 0.5, 0.5 - std::log((1 + s) / (1 - s)) / (4 * M_PI) };
}

TrackItem::TrackItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    connect(this, &TrackItem::viewChanged, this, &QQuickItem::update);
    connect(this, &TrackItem::pointsChanged, this, &QQuickItem::update);
}

bool TrackItem::append(const QVariantMap &track, int from)
{
    const int total = track.value(QStringLiteral("count")).toInt();
    const double lat = track.value(QStringLiteral("lat")).toDouble();
    const double lon = track.value(QStringLiteral("lon")).toDouble();
    if (from != m_points.size() || total < from || (from && (lat != m_lat0 || lon != m_lon0)))
        return false;
    m_lat0 = lat;
    m_lon0 = lon;
    const QVariantList d = track.value(QStringLiteral("points")).toList();
    for (qsizetype i = 0; i + 1 < d.size(); i += 2)
        m_points << Mercator::project(lat + d[i].toDouble() / 1e6, lon + d[i + 1].toDouble() / 1e6);
    Q_EMIT pointsChanged();
    return true;
}

void TrackItem::clear()
{
    m_points.clear();
    Q_EMIT pointsChanged();
}

double TrackItem::fit(double size) const
{
    double radius = 1e-7;
    const QPointF c = Mercator::project(m_lat, m_lon);
    for (const QPointF &p : m_points)
        radius = std::max(radius, std::hypot(p.x() - c.x(), p.y() - c.y()));
    return std::log2(size / 2 / radius / 256);
}

QSGNode *TrackItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    if (m_points.size() < 2) {
        delete old;
        return nullptr;
    }
    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) {
        node = new QSGGeometryNode;
        auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 0);
        g->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(g);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGFlatColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
    }
    static_cast<QSGFlatColorMaterial *>(node->material())->setColor(m_color);

    const double scale = 256 * std::exp2(m_zoom);
    const QPointF c = Mercator::project(m_lat, m_lon);
    const QPointF middle(width() / 2, height() / 2);
    // Only what can be seen, whichever way it is turned
    const double reach = std::hypot(width(), height()) / 2 + m_lineWidth;
    QList<QPointF> points;
    QList<qsizetype> joints;
    QPointF last;
    for (qsizetype i = 0; i < m_points.size(); i++) {
        const QPointF p = (m_points[i] - c) * scale;
        if (i > 0 && p != last) {
            const QPointF d = p - last;
            const double t = std::clamp(-QPointF::dotProduct(last, d) / QPointF::dotProduct(d, d), 0.0, 1.0);
            const QPointF near = last + d * t;
            if (std::hypot(near.x(), near.y()) < reach)
                points << last << p;
        }
        last = p;
    }
    // A quad for each piece, and a square over its end as a joint
    QSGGeometry *g = node->geometry();
    g->allocate(int(points.size() / 2 * 12));
    QSGGeometry::Point2D *v = g->vertexDataAsPoint2D();
    const double w = m_lineWidth / 2;
    auto quad = [&v, &middle](const QPointF &a, const QPointF &b, const QPointF &n) {
        const QPointF q[6] = { a + n, a - n, b + n, b + n, a - n, b - n };
        for (const QPointF &x : q)
            (v++)->set(float(x.x() + middle.x()), float(x.y() + middle.y()));
    };
    for (qsizetype i = 0; i + 1 < points.size(); i += 2) {
        const QPointF a = points[i], b = points[i + 1], d = b - a;
        const double length = std::hypot(d.x(), d.y());
        const QPointF u = d / length * w * 0.7, n(-d.y() / length * w, d.x() / length * w);
        quad(a, b, n);
        quad(b - u, b + u, n * 0.7);
    }
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}
