#include "ui/collab_moon_map.h"

#include <QtCore/QDateTime>
#include <QtCore/QtMath>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QRadialGradient>
#include <QtWidgets/QToolTip>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

constexpr int kRenderSizePx = 560;
constexpr double kRenderRadiusPx = 248.0;
constexpr double kMoonRadiusKm = 1737.4;
constexpr qint64 kRippleDurationMs = 2800;

bool isFeaturedLandmark(const LunarFeature& f)
{
    static const QSet<QString> kFeatured{
        QStringLiteral("Mare Imbrium"),
        QStringLiteral("Mare Serenitatis"),
        QStringLiteral("Mare Tranquillitatis"),
        QStringLiteral("Oceanus Procellarum"),
        QStringLiteral("Mare Crisium"),
        QStringLiteral("Mare Fecunditatis"),
        QStringLiteral("Mare Nectaris"),
        QStringLiteral("Mare Humorum"),
        QStringLiteral("Mare Nubium"),
        QStringLiteral("Tycho"),
        QStringLiteral("Copernicus"),
        QStringLiteral("Plato"),
        QStringLiteral("Aristarchus"),
        QStringLiteral("Kepler"),
        QStringLiteral("Grimaldi"),
        QStringLiteral("Clavius"),
    };
    return kFeatured.contains(QString::fromUtf8(f.name));
}

QColor tierColor(CollabEventTier tier, UiTheme theme)
{
    if (theme == UiTheme::NightRed)
    {
        switch (tier)
        {
        case CollabEventTier::ConfirmedMultiSite: return QColor(255, 110, 70);
        case CollabEventTier::RecoveredSupport:   return QColor(235, 130, 85);
        case CollabEventTier::CoLocatedOnly:      return QColor(200, 95, 55);
        case CollabEventTier::SingleSite:         return QColor(175, 65, 65);
        }
    }
    switch (tier)
    {
    case CollabEventTier::ConfirmedMultiSite: return QColor(43, 224, 132);  // Vivid emerald
    case CollabEventTier::RecoveredSupport:   return QColor(56, 189, 248);  // Cyan-sky
    case CollabEventTier::CoLocatedOnly:      return QColor(245, 158, 11);  // Warm amber
    case CollabEventTier::SingleSite:         return QColor(129, 169, 248); // Cool steel-blue
    }
    return QColor(129, 169, 248);
}

QImage tintImageForTheme(const QImage& shaded, const QImage& albedo, bool useShaded, UiTheme theme)
{
    const QImage& primary = useShaded && !shaded.isNull() ? shaded : albedo;
    if (primary.isNull()) return {};

    QImage out(primary.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);

    const int w = primary.width();
    const int h = primary.height();
    const double cx = w * 0.5;
    const double cy = h * 0.5;
    const double rLim = kRenderRadiusPx + 1.5;

    for (int y = 0; y < h; ++y)
    {
        QRgb* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        const double dy = y - cy;
        for (int x = 0; x < w; ++x)
        {
            const double dx = x - cx;
            const double dist = std::hypot(dx, dy);
            if (dist > rLim)
            {
                dst[x] = 0;
                continue;
            }
            const int pVal = qGray(primary.pixel(x, y));
            int v = pVal;
            if (useShaded && !albedo.isNull() && albedo.size() == primary.size())
            {
                // Soft earthshine underlayer so the dark hemisphere shows authentic
                // lunar maria/craters where impact flashes occur.
                const int aVal = qGray(albedo.pixel(x, y));
                const double blended = 0.78 * pVal + 0.24 * aVal + 8.0;
                v = std::clamp(static_cast<int>(std::lround(blended)), 0, 255);
            }
            // Anti-alias edge pixel smoothly at the limb.
            const double edgeAlpha = std::clamp(rLim - dist, 0.0, 1.0);
            const int alpha = static_cast<int>(std::lround(edgeAlpha * 255.0));

            int r = v;
            int g = v;
            int b = v;
            if (theme == UiTheme::NightRed)
            {
                r = static_cast<int>(v * 0.74);
                g = static_cast<int>(v * 0.14);
                b = static_cast<int>(v * 0.12);
            }
            else
            {
                // Subtle cool-silver moonlight tint.
                r = std::clamp(static_cast<int>(v * 0.96), 0, 255);
                g = std::clamp(static_cast<int>(v * 0.98), 0, 255);
                b = std::clamp(static_cast<int>(v * 1.03), 0, 255);
            }
            dst[x] = qPremultiply(qRgba(r, g, b, alpha));
        }
    }
    return out;
}

} // namespace

CollabMoonMapWidget::CollabMoonMapWidget(std::shared_ptr<LocalLunarSolver> sharedSolver, QWidget* parent)
    : QWidget(parent)
    , solver_(sharedSolver ? std::move(sharedSolver) : std::make_shared<LocalLunarSolver>())
    , theme_(currentUiTheme())
{
    setObjectName(QStringLiteral("collabMoonMap"));
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    ephemeris_ = computeLunarEphemeris(std::chrono::system_clock::now());

    baseMoonTimer_.setInterval(50);
    connect(&baseMoonTimer_, &QTimer::timeout, this, &CollabMoonMapWidget::takeBaseMoon);

    animTimer_.setInterval(33);
    connect(&animTimer_, &QTimer::timeout, this, [this] {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        ripples_.erase(std::remove_if(ripples_.begin(), ripples_.end(),
            [now](const Ripple& r) { return (now - r.startedMs) >= kRippleDurationMs; }), ripples_.end());
        if (ripples_.isEmpty()) animTimer_.stop();
        update();
    });
}

void CollabMoonMapWidget::setSnapshot(const CollabSnapshot& snapshot)
{
    snapshot_ = snapshot;
    update();
}

void CollabMoonMapWidget::setSelectedEventId(const QString& eventId)
{
    if (selectedEventId_ == eventId) return;
    selectedEventId_ = eventId;
    update();
}

void CollabMoonMapWidget::pulseEvent(const QString& eventId, bool confirmed)
{
    if (eventId.isEmpty()) return;
    ripples_.append(Ripple{eventId, QDateTime::currentMSecsSinceEpoch(), confirmed});
    if (ripples_.size() > 24) ripples_.removeFirst();
    updateAnimationTimer();
    update();
}

void CollabMoonMapWidget::setPhaseShaded(bool shaded)
{
    if (phaseShaded_ == shaded) return;
    phaseShaded_ = shaded;
    baseMoonDirty_ = true;
    update();
}

void CollabMoonMapWidget::setShowGrid(bool show)
{
    showGrid_ = show;
    update();
}

void CollabMoonMapWidget::setShowLandmarks(bool show)
{
    showLandmarks_ = show;
    update();
}

void CollabMoonMapWidget::setShowErrorCircles(bool show)
{
    showErrorCircles_ = show;
    update();
}

void CollabMoonMapWidget::setClickInjectMode(bool enabled)
{
    clickInjectMode_ = enabled;
    setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void CollabMoonMapWidget::refreshTheme(UiTheme theme)
{
    if (theme_ == theme && !baseMoonDirty_) return;
    theme_ = theme;
    baseMoonDirty_ = true;
    update();
}

void CollabMoonMapWidget::updateAnimationTimer()
{
    if (!ripples_.isEmpty() && !animTimer_.isActive())
        animTimer_.start();
}

// The solver draws the Moon, and may be busy with a solve. The window shows the
// previous picture until the new one is ready.
void CollabMoonMapWidget::startDrawingBaseMoon()
{
    if (!baseMoonDirty_ || baseMoonJob_.valid()) return;
    baseMoonDirty_ = false;
    baseMoonJob_ = std::async(std::launch::async, [solver = solver_, ephemeris = ephemeris_, shaded = phaseShaded_, theme = theme_] {
        const auto draw = [&](bool withShadows) {
            return QImage::fromData(QByteArray::fromBase64(solver->renderSyntheticMoonJpeg(
                ephemeris, kRenderRadiusPx, kRenderSizePx, kRenderSizePx, withShadows)), "JPEG");
        };
        return tintImageForTheme(shaded ? draw(true) : QImage(), draw(false), shaded, theme);
    });
    baseMoonTimer_.start();
}

void CollabMoonMapWidget::takeBaseMoon()
{
    if (baseMoonJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    baseMoonTimer_.stop();
    baseMoonImage_ = baseMoonJob_.get();
    update(); // Draws again when the theme or the shading has changed meanwhile.
}

CollabMoonMapWidget::DiskGeometry CollabMoonMapWidget::computeDiskGeometry() const
{
    DiskGeometry g;
    const double padTop = 36.0;
    const double padBottom = 30.0;
    const double padSide = 18.0;
    const double availW = std::max(80.0, width() - 2.0 * padSide);
    const double availH = std::max(80.0, height() - padTop - padBottom);
    const double side = std::min(availW, availH);
    const double cx = width() * 0.5;
    const double cy = padTop + availH * 0.5;
    const double radius = side * 0.455;
    const double imgScale = radius / kRenderRadiusPx;
    const double imgSide = kRenderSizePx * imgScale;

    g.center = QPointF(cx, cy);
    g.radius = radius;
    g.rect = QRectF(cx - imgSide * 0.5, cy - imgSide * 0.5, imgSide, imgSide);

    g.view.valid = true;
    g.view.solved = true;
    g.view.cx = cx;
    g.view.cy = cy;
    g.view.radiusPx = radius;
    g.view.rhoDeg = 0.0;
    g.view.parity = 1;
    g.view.lon0Deg = ephemeris_.lon0Deg;
    g.view.lat0Deg = ephemeris_.lat0Deg;
    g.view.scaleKmPerPx = kMoonRadiusKm / std::max(1.0, radius);
    return g;
}

QString CollabMoonMapWidget::hitTestEvent(const QPointF& widgetPos, const DiskGeometry& geom) const
{
    QString bestId;
    double bestDist = 18.0;
    for (const auto& ev : snapshot_.events)
    {
        if (ev.reports.isEmpty()) continue;
        const auto pt = geom.view.project(ev.meanLongitudeDeg(), ev.meanLatitudeDeg());
        if (!pt) continue;
        const double d = std::hypot(pt->x() - widgetPos.x(), pt->y() - widgetPos.y());
        if (d < bestDist)
        {
            bestDist = d;
            bestId = ev.eventId;
        }
    }
    return bestId;
}

void CollabMoonMapWidget::paintEvent(QPaintEvent*)
{
    startDrawingBaseMoon();

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF bounds = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    const bool nightRed = (theme_ == UiTheme::NightRed);

    // Space backdrop inside a crisp rounded observatory frame.
    const QColor bgTop = nightRed ? QColor(20, 4, 4) : (theme_ == UiTheme::System ? QColor(22, 29, 42) : QColor(11, 16, 24));
    const QColor bgBot = nightRed ? QColor(12, 2, 2) : (theme_ == UiTheme::System ? QColor(15, 20, 30) : QColor(7, 10, 16));
    QLinearGradient bgGrad(bounds.topLeft(), bounds.bottomLeft());
    bgGrad.setColorAt(0.0, bgTop);
    bgGrad.setColorAt(1.0, bgBot);

    QPainterPath framePath;
    framePath.addRoundedRect(bounds, 8, 8);
    p.fillPath(framePath, bgGrad);
    p.setPen(QPen(nightRed ? QColor(95, 22, 22) : QColor(48, 62, 84), 1.0));
    p.drawPath(framePath);

    p.save();
    p.setClipPath(framePath);

    const DiskGeometry geom = computeDiskGeometry();

    // Subtle atmospheric lunar glow halo around the limb.
    QRadialGradient halo(geom.center, geom.radius * 1.18);
    halo.setColorAt(0.75, nightRed ? QColor(110, 22, 18, 42) : QColor(115, 165, 235, 36));
    halo.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.setBrush(halo);
    p.setPen(Qt::NoPen);
    p.drawEllipse(geom.center, geom.radius * 1.18, geom.radius * 1.18);

    // Render NASA LRO/LOLA orthographic Moon (or fallback sphere if maps absent).
    if (!baseMoonImage_.isNull())
    {
        p.drawImage(geom.rect, baseMoonImage_);
    }
    else
    {
        QRadialGradient moonGrad(geom.center - QPointF(geom.radius * 0.28, geom.radius * 0.25), geom.radius * 1.2);
        moonGrad.setColorAt(0.0, nightRed ? QColor(120, 26, 22) : QColor(140, 148, 160));
        moonGrad.setColorAt(1.0, nightRed ? QColor(36, 8, 8) : QColor(34, 40, 50));
        p.setBrush(moonGrad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(geom.center, geom.radius, geom.radius);
    }

    // Crisp lunar limb outline.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(nightRed ? QColor(150, 42, 34, 150) : QColor(180, 205, 235, 110), 1.1));
    p.drawEllipse(geom.center, geom.radius, geom.radius);

    // Optional selenographic graticule every 30 degrees.
    if (showGrid_)
    {
        p.setPen(QPen(nightRed ? QColor(145, 36, 32, 70) : QColor(160, 195, 235, 52), 0.85, Qt::DotLine));
        for (int lat = -60; lat <= 60; lat += 30)
        {
            QPainterPath path;
            bool penDown = false;
            for (int lon = -90; lon <= 90; lon += 4)
            {
                const auto pt = geom.view.project(lon, lat);
                if (pt)
                {
                    if (!penDown) { path.moveTo(*pt); penDown = true; }
                    else path.lineTo(*pt);
                }
                else penDown = false;
            }
            p.drawPath(path);
        }
        for (int lon = -60; lon <= 60; lon += 30)
        {
            QPainterPath path;
            bool penDown = false;
            for (int lat = -86; lat <= 86; lat += 4)
            {
                const auto pt = geom.view.project(lon, lat);
                if (pt)
                {
                    if (!penDown) { path.moveTo(*pt); penDown = true; }
                    else path.lineTo(*pt);
                }
                else penDown = false;
            }
            p.drawPath(path);
        }
    }

    // Optional prominent IAU/USGS landmark labels.
    if (showLandmarks_)
    {
        QFont labelFont = font();
        labelFont.setPointSizeF(std::max(7.2, labelFont.pointSizeF() - 1.4));
        p.setFont(labelFont);
        for (const LunarFeature& f : lunarCatalog())
        {
            if (!isFeaturedLandmark(f)) continue;
            const auto pt = geom.view.project(f.lonDeg, f.latDeg);
            if (!pt) continue;
            if (geom.view.foreshortening(f.lonDeg, f.latDeg) < 0.22) continue;

            const bool isMare = (f.kind == LunarFeatureKind::Mare);
            const QColor textCol = nightRed
                ? (isMare ? QColor(195, 70, 58, 155) : QColor(215, 95, 78, 175))
                : (isMare ? QColor(186, 212, 245, 138) : QColor(224, 236, 250, 170));
            const QString label = QString::fromUtf8(f.name);
            const QFontMetricsF fm(labelFont);
            const QRectF textRect = fm.boundingRect(label);
            QPointF drawPt = *pt + QPointF(isMare ? -textRect.width() * 0.5 : 5.0, isMare ? 4.0 : 3.0);

            if (!isMare)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(textCol);
                p.drawEllipse(*pt, 1.8, 1.8);
            }
            p.setPen(QColor(0, 0, 0, 145));
            p.drawText(drawPt + QPointF(1, 1), label);
            p.setPen(textCol);
            p.drawText(drawPt, label);
        }
    }

    // Build projected coordinates map for events so we can draw ambiguous links first.
    QMap<QString, QPointF> eventPoints;
    for (const auto& ev : snapshot_.events)
    {
        if (ev.reports.isEmpty()) continue;
        const auto pt = geom.view.project(ev.meanLongitudeDeg(), ev.meanLatitudeDeg());
        if (pt) eventPoints.insert(ev.eventId, *pt);
    }

    // Ambiguous related_event_ids dashed connectors.
    QSet<QString> drawnLinks;
    for (const auto& ev : snapshot_.events)
    {
        if (!eventPoints.contains(ev.eventId)) continue;
        const QPointF p1 = eventPoints.value(ev.eventId);
        for (const QString& relId : ev.relatedEventIds)
        {
            if (!eventPoints.contains(relId)) continue;
            const QString key = ev.eventId < relId ? (ev.eventId + QLatin1Char('|') + relId) : (relId + QLatin1Char('|') + ev.eventId);
            if (drawnLinks.contains(key)) continue;
            drawnLinks.insert(key);
            const QPointF p2 = eventPoints.value(relId);
            QPen linkPen(nightRed ? QColor(240, 120, 60, 200) : QColor(251, 191, 36, 210), 1.6, Qt::DashLine);
            p.setPen(linkPen);
            p.drawLine(p1, p2);
        }
    }

    // Animated expanding ripples on recent reports / confirmations.
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    for (const Ripple& r : ripples_)
    {
        if (!eventPoints.contains(r.eventId)) continue;
        const double t = std::clamp(static_cast<double>(nowMs - r.startedMs) / kRippleDurationMs, 0.0, 1.0);
        const QPointF pt = eventPoints.value(r.eventId);
        const double rad = 8.0 + t * (r.confirmed ? 44.0 : 28.0);
        QColor col = r.confirmed
            ? tierColor(CollabEventTier::ConfirmedMultiSite, theme_)
            : tierColor(CollabEventTier::SingleSite, theme_);
        col.setAlphaF((1.0 - t) * 0.85);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(col, r.confirmed ? 2.4 : 1.7));
        p.drawEllipse(pt, rad, rad);
    }

    // Plot each event marker + error circle + concise pill badge.
    QFont badgeFont = font();
    badgeFont.setPointSizeF(std::max(7.4, badgeFont.pointSizeF() - 1.2));
    badgeFont.setBold(true);

    for (const auto& ev : snapshot_.events)
    {
        if (!eventPoints.contains(ev.eventId)) continue;
        const QPointF pt = eventPoints.value(ev.eventId);
        const CollabEventTier tier = ev.tier();
        const QColor col = tierColor(tier, theme_);
        const bool isSelected = (ev.eventId == selectedEventId_);
        const bool isHovered = (ev.eventId == hoveredEventId_);

        if (showErrorCircles_)
        {
            const double errPx = std::clamp((ev.representativeErrorKm() / kMoonRadiusKm) * geom.radius, 5.0, 42.0);
            QColor fill = col;
            fill.setAlpha(isSelected ? 52 : 28);
            QColor stroke = col;
            stroke.setAlpha(isSelected ? 210 : 120);
            p.setBrush(fill);
            p.setPen(QPen(stroke, isSelected ? 1.4 : 1.0, Qt::DashLine));
            p.drawEllipse(pt, errPx, errPx);
        }

        // Glow halo under confirmed or selected hits.
        if (tier == CollabEventTier::ConfirmedMultiSite || isSelected || isHovered)
        {
            QRadialGradient glow(pt, isSelected ? 18.0 : 14.0);
            QColor gCol = col;
            gCol.setAlpha(isSelected ? 140 : 105);
            glow.setColorAt(0.0, gCol);
            glow.setColorAt(1.0, QColor(col.red(), col.green(), col.blue(), 0));
            p.setBrush(glow);
            p.setPen(Qt::NoPen);
            p.drawEllipse(pt, isSelected ? 18.0 : 14.0, isSelected ? 18.0 : 14.0);
        }

        // Core target marker.
        const double coreR = (tier == CollabEventTier::ConfirmedMultiSite) ? 5.5 : 4.2;
        p.setBrush(col);
        p.setPen(QPen(QColor(8, 12, 18, 220), 1.4));
        p.drawEllipse(pt, coreR, coreR);

        // Selection bracket ring.
        if (isSelected || isHovered)
        {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(nightRed ? QColor(255, 165, 130) : QColor(255, 255, 255, 235), isSelected ? 1.8 : 1.2));
            p.drawEllipse(pt, coreR + 4.5, coreR + 4.5);
        }

        // Concise pill label next to marker for confirmed, recovered, ambiguous, or selected hits.
        if (tier == CollabEventTier::ConfirmedMultiSite || tier == CollabEventTier::RecoveredSupport
            || ev.ambiguous || isSelected || isHovered)
        {
            QString tag;
            if (tier == CollabEventTier::ConfirmedMultiSite)
                tag = QStringLiteral("✓ %1 sites").arg(ev.distinctReportingSites().size());
            else if (tier == CollabEventTier::RecoveredSupport)
                tag = QStringLiteral("+rec %1s").arg(ev.distinctSupportingSites().size());
            else if (tier == CollabEventTier::CoLocatedOnly)
                tag = QStringLiteral("co-loc");
            else
                tag = QStringLiteral("#%1").arg(ev.eventId);
            if (ev.ambiguous) tag += QStringLiteral(" ⚠");

            p.setFont(badgeFont);
            const QFontMetricsF fm(badgeFont);
            const QRectF tr = fm.boundingRect(tag);
            const QRectF pill(pt.x() + 9.0, pt.y() - tr.height() * 0.65, tr.width() + 10.0, tr.height() + 4.0);
            p.setBrush(QColor(10, 15, 22, 210));
            p.setPen(QPen(col, 1.0));
            p.drawRoundedRect(pill, 4.0, 4.0);
            p.setPen(col);
            p.drawText(pill, Qt::AlignCenter, tag);
        }
    }

    // HUD top-left chip: concise lunar phase & illumination.
    QFont hudFont = font();
    hudFont.setPointSizeF(std::max(7.8, hudFont.pointSizeF() - 1.0));
    p.setFont(hudFont);
    const QString phaseText = phaseShaded_
        ? QStringLiteral("%1 · %2%").arg(ephemeris_.phaseName.isEmpty() ? QStringLiteral("Moon") : ephemeris_.phaseName)
            .arg(std::lround(ephemeris_.phaseFraction * 100.0))
        : QStringLiteral("Full Albedo");
    const QFontMetricsF hudFm(hudFont);
    const QRectF leftChip(10, 8, hudFm.horizontalAdvance(phaseText) + 16, 22);
    p.setBrush(QColor(12, 18, 28, 195));
    p.setPen(QPen(nightRed ? QColor(120, 32, 28) : QColor(62, 82, 112), 1.0));
    p.drawRoundedRect(leftChip, 5, 5);
    p.setPen(nightRed ? QColor(235, 115, 100) : QColor(215, 228, 245));
    p.drawText(leftChip, Qt::AlignCenter, phaseText);

    // HUD top-right chip: confirmed count + active notices.
    int confirmedCount = 0;
    for (const auto& ev : snapshot_.events)
        if (ev.tier() == CollabEventTier::ConfirmedMultiSite) ++confirmedCount;
    const QString rightText = snapshot_.activeNotices.isEmpty()
        ? QStringLiteral("%1 confirmed / %2").arg(confirmedCount).arg(snapshot_.events.size())
        : QStringLiteral("%1 conf · %2 notice").arg(confirmedCount).arg(snapshot_.activeNotices.size());
    const double rw = hudFm.horizontalAdvance(rightText) + 16;
    const QRectF rightChip(width() - rw - 10, 8, rw, 22);
    p.setBrush(QColor(12, 18, 28, 195));
    p.setPen(QPen(!snapshot_.activeNotices.isEmpty()
        ? tierColor(CollabEventTier::CoLocatedOnly, theme_)
        : (confirmedCount > 0 ? tierColor(CollabEventTier::ConfirmedMultiSite, theme_) : QColor(62, 82, 112)), 1.0));
    p.drawRoundedRect(rightChip, 5, 5);
    p.setPen(nightRed ? QColor(245, 130, 110) : QColor(225, 238, 250));
    p.drawText(rightChip, Qt::AlignCenter, rightText);

    // HUD bottom-left coordinate / click-inject banner.
    QString bottomText;
    if (clickInjectMode_)
    {
        bottomText = hoveredCoord_
            ? QStringLiteral("Click to inject test flash at %1").arg(formatSelenographicCoord(*hoveredCoord_))
            : QStringLiteral("Click anywhere on the Moon to inject a simulated multi-site flash");
    }
    else if (hoveredCoord_)
    {
        bottomText = formatSelenographicCoord(*hoveredCoord_);
    }
    else if (snapshot_.events.isEmpty())
    {
        bottomText = QStringLiteral("Live lunar map ready — confirmed hits and reports appear in real time");
    }
    if (!bottomText.isEmpty())
    {
        const double bw = std::min(static_cast<double>(width() - 20), hudFm.horizontalAdvance(bottomText) + 16);
        const QRectF botChip(10, height() - 26, bw, 20);
        p.setBrush(QColor(12, 18, 28, 190));
        p.setPen(QPen(clickInjectMode_ ? tierColor(CollabEventTier::CoLocatedOnly, theme_) : QColor(52, 68, 92), 1.0));
        p.drawRoundedRect(botChip, 4, 4);
        p.setPen(clickInjectMode_
            ? tierColor(CollabEventTier::CoLocatedOnly, theme_)
            : (nightRed ? QColor(215, 95, 85) : QColor(185, 204, 226)));
        p.drawText(botChip.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, bottomText);
    }

    p.restore();
}

void CollabMoonMapWidget::mouseMoveEvent(QMouseEvent* event)
{
    const DiskGeometry geom = computeDiskGeometry();
    const QPointF pos = event->position();
    hoveredCoord_ = geom.view.unproject(pos.x(), pos.y());
    const QString hitId = hitTestEvent(pos, geom);
    if (hitId != hoveredEventId_)
    {
        hoveredEventId_ = hitId;
        if (!hitId.isEmpty())
        {
            const int idx = snapshot_.findEventIndex(hitId);
            if (idx >= 0)
            {
                const CollabEvent& ev = snapshot_.events[idx];
                QStringList sites;
                for (const QString& s : ev.distinctReportingSites()) sites << s;
                sites.sort();
                const QString tip = QStringLiteral(
                    "Event #%1 — %2\n"
                    "Position: %3 (±%4 km)\n"
                    "Reports: %5 (%6) · Max %7σ\n"
                    "Checks: +%8 recovered, %9 negative, %10 inconclusive, %11 unable to check%12")
                    .arg(ev.eventId, ev.tierLabel(),
                        formatSelenographicCoord({ev.meanLatitudeDeg(), ev.meanLongitudeDeg()}))
                    .arg(ev.representativeErrorKm(), 0, 'f', 1)
                    .arg(ev.reports.size())
                    .arg(sites.join(QStringLiteral(", ")))
                    .arg(ev.maxPeakSigma(), 0, 'f', 1)
                    .arg(ev.effectivePositiveChecks())
                    .arg(ev.effectiveNegativeChecks())
                    .arg(ev.effectiveInconclusiveChecks())
                    .arg(ev.effectiveUnableChecks())
                    .arg(ev.ambiguous ? QStringLiteral("\nAmbiguous proximity link to: ") + ev.relatedEventIds.join(QStringLiteral(", ")) : QString());
                QToolTip::showText(event->globalPosition().toPoint(), tip, this);
            }
        }
        else
        {
            QToolTip::hideText();
        }
    }
    update();
}

void CollabMoonMapWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
    {
        QWidget::mousePressEvent(event);
        return;
    }
    const DiskGeometry geom = computeDiskGeometry();
    const QPointF pos = event->position();
    if (clickInjectMode_)
    {
        const auto coord = geom.view.unproject(pos.x(), pos.y());
        if (coord)
        {
            emit coordinateClicked(coord->latDeg, coord->lonDeg);
            return;
        }
    }
    const QString hitId = hitTestEvent(pos, geom);
    if (!hitId.isEmpty())
    {
        selectedEventId_ = hitId;
        emit eventSelected(hitId);
        update();
    }
}

void CollabMoonMapWidget::leaveEvent(QEvent* event)
{
    hoveredEventId_.clear();
    hoveredCoord_.reset();
    update();
    QWidget::leaveEvent(event);
}
