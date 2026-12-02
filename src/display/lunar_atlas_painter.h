#pragma once

// Shared QPainter renderer for the Lunar Atlas overlay (15-degree selenographic
// grid, dashed fitted lunar limb, foreshortened crater rings, diamond landing
// site markers, decluttered feature labels, and Lunar North compass arrow).
// Used by both PreviewWidget (live viewport) and renderLunarAtlasOverlayImage
// (recording export PNG) so live display and saved overlays share one renderer.

#include "display/lunar_atlas.h"

#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QRectF>
#include <QtCore/QSize>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QFontMetricsF>
#include <QtGui/QPainter>
#include <QtGui/QPen>
#include <QtGui/QPolygonF>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

// Screen-space geometry of one actually painted Lunar Atlas feature, recorded
// by paintLunarAtlasOverlay() so PreviewWidget hit-testing matches the exact
// drawn labels, markers, and rotated crater rims while preserving stable
// catalog identity across live overlay updates.
struct LunarAtlasHitTarget
{
    const LunarFeature* feature{nullptr};
    QPointF center;
    bool hasLabel{false};
    QRectF labelPill;
    bool isCraterRing{false};
    double rx{0.0};
    double ry{0.0};
    double angleDeg{0.0};
    bool hasMarker{false};
    double markerRadius{0.0};
};

// Paints the Lunar Atlas overlay mapped from native frameSize onto displayRect,
// clipped to clipRect. When fontPixelSize > 0, uses that explicit pixel height
// for crisp offscreen image exports; otherwise scales from the painter's font.
// When hitTargetsOut is non-null, records every actually painted feature's
// screen-space geometry and stable catalog pointer for exact hit-testing.
inline void paintLunarAtlasOverlay(QPainter& painter, const QRectF& displayRect,
    const QRect& clipRect, QSize frameSize, const LunarAtlasOverlay& atlas,
    int fontPixelSize = 0, std::vector<LunarAtlasHitTarget>* hitTargetsOut = nullptr)
{
    if (hitTargetsOut)
        hitTargetsOut->clear();
    if (!atlas.view.valid || frameSize.width() <= 0 || frameSize.height() <= 0
        || displayRect.width() <= 0.0 || displayRect.height() <= 0.0)
    {
        return;
    }

    const double sx = displayRect.width() / static_cast<double>(frameSize.width());
    const double sy = displayRect.height() / static_cast<double>(frameSize.height());
    const auto atlasToScreen = [&](QPointF fp) {
        return QPointF(displayRect.x() + fp.x() * sx, displayRect.y() + fp.y() * sy);
    };

    painter.save();
    painter.setClipRect(clipRect);
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (atlas.dimmed)
        painter.setOpacity(0.28);

    // 1. Optional 15-degree selenographic lat/lon grid.
    if (atlas.filter.showGrid)
    {
        QPen gridPen(QColor(134, 224, 196, 65), 1.0, Qt::DotLine);
        painter.setPen(gridPen);
        for (int lat = -75; lat <= 75; lat += 15)
        {
            QPolygonF poly;
            for (int lon = -90; lon <= 90; lon += 4)
            {
                if (auto p = atlas.view.project(lon, lat, atlas.shiftDx, atlas.shiftDy))
                    poly << atlasToScreen(*p);
                else if (poly.size() > 1)
                {
                    painter.drawPolyline(poly);
                    poly.clear();
                }
                else
                    poly.clear();
            }
            if (poly.size() > 1) painter.drawPolyline(poly);
        }
        for (int lon = -75; lon <= 75; lon += 15)
        {
            QPolygonF poly;
            for (int lat = -84; lat <= 84; lat += 4)
            {
                if (auto p = atlas.view.project(lon, lat, atlas.shiftDx, atlas.shiftDy))
                    poly << atlasToScreen(*p);
                else if (poly.size() > 1)
                {
                    painter.drawPolyline(poly);
                    poly.clear();
                }
                else
                    poly.clear();
            }
            if (poly.size() > 1) painter.drawPolyline(poly);
        }
    }

    // 2. Subtle dashed fitted lunar limb circle.
    if (atlas.filter.showLimb)
    {
        const QPointF diskC = atlasToScreen(QPointF(atlas.view.cx + atlas.shiftDx, atlas.view.cy + atlas.shiftDy));
        painter.setPen(QPen(QColor(255, 209, 102, 165), 1.5, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(diskC, atlas.view.radiusPx * sx, atlas.view.radiusPx * sy);
    }

    // 3. Projected craters, maria, mountains/valleys, and landing sites.
    QFont labelFont = painter.font();
    if (fontPixelSize > 0)
        labelFont.setPixelSize(fontPixelSize);
    else
        labelFont.setPointSizeF(std::max(8.5, labelFont.pointSizeF()));
    labelFont.setBold(true);
    painter.setFont(labelFont);
    const QFontMetricsF fm(labelFont);
    const double strokeScale = fontPixelSize > 0 ? std::clamp(fontPixelSize / 12.0, 1.0, 2.0) : 1.0;

    const auto colourFor = [](LunarFeatureKind kind) {
        switch (kind)
        {
        case LunarFeatureKind::Crater: return QColor("#86e0c4");
        case LunarFeatureKind::Mare: return QColor("#8fb3c4");
        case LunarFeatureKind::MountainOrValley: return QColor("#c5b3e6");
        case LunarFeatureKind::LandingSite: return QColor("#ffd166");
        }
        return QColor("#86e0c4");
    };

    for (int i = 0; i < static_cast<int>(atlas.features.size()); ++i)
    {
        const ProjectedLunarFeature& pf = atlas.features[static_cast<size_t>(i)];
        if (!pf.feature) continue;
        const bool active = (i == atlas.selectedIndex || i == atlas.hoveredIndex);
        if (!pf.labelVisible && !active
            && !(atlas.filter.showCraterRings && pf.feature->kind == LunarFeatureKind::Crater && pf.radiusPx * sx >= 8.0))
            continue;

        const QPointF sc = atlasToScreen(pf.position);
        const QColor col = active ? QColor("#ffffff") : colourFor(pf.feature->kind);
        LunarAtlasHitTarget target;
        target.feature = pf.feature;
        target.center = sc;

        if (pf.feature->kind == LunarFeatureKind::LandingSite)
        {
            painter.setPen(QPen(active ? QColor("#ffd166") : col, (active ? 2.2 : 1.6) * strokeScale));
            painter.setBrush(QColor(255, 209, 102, active ? 110 : 45));
            const double r = (active ? 7.0 : 5.5) * strokeScale;
            QPolygonF diamond;
            diamond << QPointF(sc.x(), sc.y() - r) << QPointF(sc.x() + r, sc.y())
                    << QPointF(sc.x(), sc.y() + r) << QPointF(sc.x() - r, sc.y());
            painter.drawPolygon(diamond);
            target.hasMarker = true;
            target.markerRadius = r;
        }
        else if (pf.feature->kind == LunarFeatureKind::Crater && (atlas.filter.showCraterRings || active) && pf.radiusPx * sx >= 4.0)
        {
            const double rx = pf.radiusPx * sx;
            const double ry = std::max(2.0, rx * pf.minorRatio);
            painter.save();
            painter.translate(sc);
            painter.rotate(pf.ellipseAngleDeg);
            painter.setPen(QPen(active ? QColor("#ffd166") : QColor(col.red(), col.green(), col.blue(), 175),
                (active ? 2.2 : 1.2) * strokeScale));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QPointF(0, 0), rx, ry);
            painter.restore();
            target.isCraterRing = true;
            target.rx = rx;
            target.ry = ry;
            target.angleDeg = pf.ellipseAngleDeg;
        }
        else if (pf.labelVisible || active)
        {
            painter.setPen(QPen(active ? QColor("#ffd166") : col, (active ? 2.0 : 1.4) * strokeScale));
            painter.setBrush(Qt::NoBrush);
            const double mr = (active ? 5.0 : 3.2) * strokeScale;
            painter.drawEllipse(sc, mr, mr);
            target.hasMarker = true;
            target.markerRadius = mr;
        }

        if (pf.labelVisible || active)
        {
            QString text = QString::fromUtf8(pf.feature->name);
            if (active && pf.feature->diameterKm > 0.0)
                text += QString(" (%1 km)").arg(pf.feature->diameterKm, 0, 'f', pf.feature->diameterKm < 10.0 ? 1 : 0);
            const double pillW = fm.horizontalAdvance(text) + 8.0 * strokeScale;
            const double pillH = fm.height() + 2.0;
            double px = sc.x() + 7.0 * strokeScale;
            if (px + pillW > clipRect.right() - 4.0)
                px = sc.x() - 7.0 * strokeScale - pillW;
            px = std::clamp(px, static_cast<double>(clipRect.left()) + 4.0,
                std::max(static_cast<double>(clipRect.left()) + 4.0, static_cast<double>(clipRect.right()) - pillW - 4.0));
            const double py = std::clamp(sc.y() - pillH * 0.5,
                static_cast<double>(clipRect.top()) + 4.0,
                std::max(static_cast<double>(clipRect.top()) + 4.0, static_cast<double>(clipRect.bottom()) - pillH - 4.0));
            const QRectF pill(px, py, pillW, pillH);
            painter.fillRect(pill, QColor(8, 13, 18, active ? 215 : 155));
            if (active)
            {
                painter.setPen(QPen(QColor("#ffd166"), 1.0 * strokeScale));
                painter.drawRect(pill);
            }
            painter.setPen(active ? QColor("#ffd166") : col);
            painter.drawText(pill, Qt::AlignCenter, text);
            target.hasLabel = true;
            target.labelPill = pill;
        }
        if (hitTargetsOut && (target.hasLabel || target.isCraterRing || target.hasMarker))
            hitTargetsOut->push_back(target);
    }

    // 4. Lunar North arrow in top-left corner of the visible frame.
    if (atlas.filter.showGrid)
    {
        const double rhoRad = atlas.view.rhoDeg * 3.14159265358979323846 / 180.0;
        // Unit vector toward Lunar North (lat+): (xs=0, ys=1) -> screen dx = -sin(rho), dy = -cos(rho).
        const double nx = -std::sin(rhoRad);
        const double ny = -std::cos(rhoRad);
        const double boxHalf = 24.0 * strokeScale;
        const double arrowLen = 20.0 * strokeScale;
        const QPointF origin(clipRect.left() + boxHalf + 10.0, clipRect.top() + boxHalf + 12.0);
        const QPointF tip(origin.x() + nx * arrowLen, origin.y() + ny * arrowLen);
        painter.fillRect(QRectF(origin.x() - boxHalf, origin.y() - boxHalf, boxHalf * 2.0, boxHalf * 2.0),
            QColor(8, 13, 18, 150));
        painter.setPen(QPen(QColor("#86e0c4"), 1.8 * strokeScale));
        painter.drawLine(origin, tip);
        const QPointF perp(-ny, nx);
        painter.drawLine(tip, tip - QPointF(nx, ny) * (6.0 * strokeScale) + perp * (4.0 * strokeScale));
        painter.drawLine(tip, tip - QPointF(nx, ny) * (6.0 * strokeScale) - perp * (4.0 * strokeScale));
        const double nBox = 10.0 * strokeScale;
        painter.drawText(QRectF(tip.x() - nBox, tip.y() - nBox, nBox * 2.0, nBox * 2.0), Qt::AlignCenter, "N");
    }
    painter.restore();
}
