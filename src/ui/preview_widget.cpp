#include "ui/preview_widget.h"

#include "display/lunar_atlas_painter.h"
#include "display/star_mark.h"

#include <QtGui/QHelpEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QResizeEvent>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QToolTip>

#include <algorithm>
#include <cmath>
#include <utility>

PreviewWidget::PreviewWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(320, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::CrossCursor);
    updateToolTip();
}

void PreviewWidget::setImage(QImage image)
{
    const bool sizeChanged = image.size() != image_.size();
    if (sizeChanged)
    {
        selected_.reset();
        pan_ = {0.0, 0.0};
    }
    image_ = std::move(image);
    if (sizeChanged)
    {
        updateIdleCursor();
        emit zoomChanged(zoom(), fitMode_);
    }
    update();
}

void PreviewWidget::clear()
{
    image_ = {};
    overlay_ = {};
    detectionBox_ = {};
    selected_.reset();
    lockBox_.reset();
    foundBox_.reset();
    autoStabilizeBox_.reset();
    autoStabilizeLabel_.clear();
    controlPoints_.clear();
    controlPointsLabel_.clear();
    controlPointNotes_.clear();
    hoveredPoint_ = -1;
    exclusionZones_.clear();
    exportCropBox_.reset();
    guidingLockLabel_ = QStringLiteral("Guiding lock");
    stabilizedBorderShift_ = {0.0, 0.0};
    stabilizationLegend_ = false;
    pressPosition_.reset();
    dragging_ = false;
    leftPanning_ = false;
    pan_ = {0.0, 0.0};
    displayShift_ = {0.0, 0.0};
    panning_ = false;
    hoveringAtlasFeature_ = false;
    atlasHitTargets_.clear();
    updateIdleCursor();
    update();
}

void PreviewWidget::setEmptyText(QString text)
{
    if (emptyText_ == text) return;
    emptyText_ = std::move(text);
    if (image_.isNull()) update();
}

void PreviewWidget::setDragMode(DragMode mode)
{
    if (dragMode_ == mode) return;
    dragMode_ = mode;
    pressPosition_.reset();
    dragging_ = false;
    leftPanning_ = false;
    updateIdleCursor();
    update();
}

void PreviewWidget::setPixelSelectionEnabled(bool enabled)
{
    pixelSelectionEnabled_ = enabled;
    if (!enabled) selected_.reset();
    updateIdleCursor();
    update();
}

void PreviewWidget::setAtlasInspectMode(bool enabled)
{
    if (atlasInspectMode_ == enabled) return;
    atlasInspectMode_ = enabled;
    if (enabled)
        selected_.reset();
    else
        hoveringAtlasFeature_ = false;
    updateToolTip();
    updateIdleCursor();
    update();
}

void PreviewWidget::setTestingToolsHint(bool enabled)
{
    if (testingToolsHint_ == enabled) return;
    testingToolsHint_ = enabled;
    updateToolTip();
}

void PreviewWidget::updateToolTip()
{
    if (atlasInspectMode_)
    {
        setToolTip(
            "Click a labeled lunar feature (marker, crater ring, or name)\n"
            "to inspect topography and details; click elsewhere to dismiss.\n"
            "Mouse wheel: zoom · Drag: pan");
        return;
    }
    if (testingToolsHint_)
    {
        setToolTip(
            "Click: select a pixel for a test flash or guiding lock\n"
            "Mouse wheel: zoom · Drag: pan while zoomed\n"
            "Draw tools: left-drag draws a box · right- or middle-drag pans\n"
            "Coordinates refer to the original frame.");
        return;
    }
    setToolTip(
        "Mouse wheel: zoom · Drag: pan while zoomed\n"
        "Click: select a pixel (noise readout or guiding lock)\n"
        "Draw tools: left-drag draws a box · right- or middle-drag pans\n"
        "Coordinates refer to the original frame.");
}

void PreviewWidget::setShowGuidingLock(bool show)
{
    if (showGuidingLock_ == show) return;
    showGuidingLock_ = show;
    update();
}

void PreviewWidget::setFitToWindow()
{
    fitMode_ = true;
    pan_ = {0.0, 0.0};
    panning_ = false;
    leftPanning_ = false;
    updateIdleCursor();
    update();
    const double z = zoom();
    emit zoomChanged(z, true);
    emit viewChanged(true, z, pan_);
}

void PreviewWidget::setZoom(double factor)
{
    setZoomAndPan(factor, pan_);
}

void PreviewWidget::setZoomAndPan(double factor, QPointF panOffset)
{
    zoom_ = std::clamp(factor, kMinZoom, kMaxZoom);
    fitMode_ = false;
    if (!image_.isNull())
    {
        const QRect area = contentsRect().adjusted(1, 1, -1, -1);
        const int w = std::max(1, static_cast<int>(std::lround(image_.width() * layoutScale())));
        const int h = std::max(1, static_cast<int>(std::lround(image_.height() * layoutScale())));
        pan_ = clampedPanOffset(area, w, h, panOffset);
    }
    else
    {
        pan_ = {0.0, 0.0};
    }
    updateIdleCursor();
    update();
    emit zoomChanged(zoom_, false);
    emit viewChanged(false, zoom_, pan_);
}

double PreviewWidget::zoom() const
{
    if (!fitMode_) return zoom_;
    if (image_.isNull() || image_.width() <= 0) return 1.0;
    const QRect r = imageRect();
    return r.isEmpty() ? 1.0 : r.width() * pixelRatio() / static_cast<double>(image_.width());
}

double PreviewWidget::pixelRatio() const
{
    const double ratio = devicePixelRatioF();
    return ratio > 0.0 ? ratio : 1.0;
}

double PreviewWidget::layoutScale() const
{
    return zoom_ / pixelRatio();
}

void PreviewWidget::setLockBoxes(std::optional<QRect> locked, std::optional<QRectF> found, bool foundValid)
{
    lockBox_ = locked;
    foundBox_ = found;
    foundValid_ = foundValid;
    update();
}

void PreviewWidget::setGuidingLockLabel(QString label)
{
    if (label.isEmpty()) label = QStringLiteral("Guiding lock");
    if (guidingLockLabel_ == label) return;
    guidingLockLabel_ = std::move(label);
    update();
}

void PreviewWidget::setAutoStabilizeBox(std::optional<QRectF> box, QString label)
{
    if (autoStabilizeBox_ == box && autoStabilizeLabel_ == label) return;
    autoStabilizeBox_ = box;
    autoStabilizeLabel_ = std::move(label);
    update();
}

void PreviewWidget::setStabilizedBorderShift(QPointF frameShift)
{
    if (stabilizedBorderShift_ == frameShift) return;
    stabilizedBorderShift_ = frameShift;
    update();
}

void PreviewWidget::setStabilizationLegend(bool shown)
{
    if (stabilizationLegend_ == shown) return;
    stabilizationLegend_ = shown;
    update();
}

void PreviewWidget::setAnchorBox(std::optional<QRect> anchor, QString label)
{
    anchorBox_ = anchor;
    anchorBoxLabel_ = std::move(label);
    update();
}

void PreviewWidget::setControlPoints(std::vector<QRect> points, QString label, std::vector<PointNote> notes)
{
    controlPoints_ = std::move(points);
    controlPointsLabel_ = std::move(label);
    controlPointNotes_ = notes.size() == controlPoints_.size() ? std::move(notes) : std::vector<PointNote>{};
    hoveredPoint_ = -1;
    if (!controlPointNotes_.empty()) setMouseTracking(true);
    update();
}

int PreviewWidget::controlPointAt(QPointF widgetPosition) const
{
    constexpr double kNear = 8.0;
    int nearest = -1;
    double best = kNear * kNear;
    if (image_.isNull()) return nearest;
    for (size_t i = 0; i < controlPoints_.size(); ++i)
    {
        const QPointF d = toWidget(QRectF(controlPoints_[i])).center() - widgetPosition;
        const double distance = d.x() * d.x() + d.y() * d.y();
        if (distance > best) continue;
        best = distance;
        nearest = static_cast<int>(i);
    }
    return nearest;
}

void PreviewWidget::setPointEditing(bool on)
{
    if (pointEditing_ == on) return;
    pointEditing_ = on;
    updateIdleCursor();
}

void PreviewWidget::setExclusionZones(std::vector<QRect> zones)
{
    exclusionZones_ = std::move(zones);
    update();
}

bool PreviewWidget::event(QEvent* event)
{
    if (event->type() == QEvent::ToolTip && !controlPointNotes_.empty())
    {
        const auto* help = static_cast<QHelpEvent*>(event);
        if (const int i = controlPointAt(help->pos()); i >= 0)
        {
            QToolTip::showText(help->globalPos(), controlPointNotes_[static_cast<size_t>(i)].text, this);
            return true;
        }
    }
    return QWidget::event(event);
}

void PreviewWidget::setMask(std::vector<QPolygon> mask)
{
    mask_ = std::move(mask);
    update();
}

void PreviewWidget::setPendingShape(std::vector<QPoint> corners)
{
    pending_ = std::move(corners);
    update();
}

namespace {

// A small label at a box's top-left corner, so boxes of different jobs are told apart.
void drawBoxLabel(QPainter& painter, const QRectF& box, const QString& text, const QColor& colour)
{
    const QFontMetrics metrics(painter.font());
    const QRectF label(box.left(), box.top() - metrics.height() - 2, metrics.horizontalAdvance(text) + 8, metrics.height() + 2);
    painter.fillRect(label, QColor(0, 0, 0, 160));
    painter.setPen(colour);
    painter.drawText(label, Qt::AlignCenter, text);
}

} // namespace

void PreviewWidget::setDragColour(QColor colour)
{
    dragColour_ = colour;
}

void PreviewWidget::setMeasureArea(QPolygon corners)
{
    measureArea_ = std::move(corners);
    update();
}

void PreviewWidget::setLimbMarks(std::optional<QRect> box, std::vector<QPointF> places)
{
    limbBox_ = box;
    limbPlaces_ = std::move(places);
    update();
}

void PreviewWidget::setLunarAtlasOverlay(std::optional<LunarAtlasOverlay> overlay)
{
    const bool active = overlay.has_value() && overlay->view.valid;
    lunarAtlasOverlay_ = std::move(overlay);
    if (!active)
    {
        atlasHitTargets_.clear();
        if (hoveringAtlasFeature_)
        {
            hoveringAtlasFeature_ = false;
            updateIdleCursor();
        }
    }
    setMouseTracking(active);
    update();
}

int PreviewWidget::hitTestAtlasFeatureAtWidgetPos(QPointF widgetPos) const
{
    if (!lunarAtlasOverlay_ || !lunarAtlasOverlay_->view.valid || image_.isNull() || atlasHitTargets_.empty())
        return -1;
    const QRect viewport = contentsRect().adjusted(1, 1, -1, -1);
    const QRect visibleImage = viewport.intersected(imageRect());
    if (!visibleImage.contains(QPoint(static_cast<int>(std::floor(widgetPos.x())),
            static_cast<int>(std::floor(widgetPos.y())))))
    {
        return -1;
    }

    const auto resolveIndex = [&](const LunarFeature* feat) -> int {
        return findProjectedLunarFeatureIndex(lunarAtlasOverlay_->features, feat);
    };

    // 1. Check actually painted label pills first (topmost drawn pill wins).
    // If a label's original feature was removed between paint and click, return -1
    // rather than opening an unrelated feature underneath the stale pill.
    for (auto it = atlasHitTargets_.rbegin(); it != atlasHitTargets_.rend(); ++it)
    {
        if (it->hasLabel && it->labelPill.adjusted(-2.0, -2.0, 2.0, 2.0).contains(widgetPos))
            return resolveIndex(it->feature);
    }

    // 2. Check actually painted point markers and landing-site diamonds in screen space.
    int bestMarkerIdx = -1;
    double bestMarkerDist = 1e9;
    for (const LunarAtlasHitTarget& t : atlasHitTargets_)
    {
        if (!t.hasMarker)
            continue;
        const double dist = std::hypot(widgetPos.x() - t.center.x(), widgetPos.y() - t.center.y());
        const double tol = std::max(12.0, t.markerRadius + 6.0);
        if (dist <= tol && dist < bestMarkerDist)
        {
            const int idx = resolveIndex(t.feature);
            if (idx >= 0)
            {
                bestMarkerDist = dist;
                bestMarkerIdx = idx;
            }
        }
    }
    if (bestMarkerIdx >= 0)
        return bestMarkerIdx;

    // 3. Check actually painted rotated foreshortened crater ellipses in screen space.
    // Prefer clicks directly on a drawn rim; otherwise accept clicks inside the smallest
    // enclosing drawn crater ring. Hidden/decluttered craters are never in atlasHitTargets_.
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    constexpr double kRimTolerancePx = 11.0;
    int bestRimIdx = -1;
    double bestRimDist = kRimTolerancePx;
    int bestInteriorIdx = -1;
    double bestInteriorRx = 1e9;

    for (const LunarAtlasHitTarget& t : atlasHitTargets_)
    {
        if (!t.isCraterRing || t.rx <= 0.0 || t.ry <= 0.0)
            continue;
        const double dx = widgetPos.x() - t.center.x();
        const double dy = widgetPos.y() - t.center.y();
        const double rad = -t.angleDeg * kDegToRad;
        const double c = std::cos(rad);
        const double s = std::sin(rad);
        const double lx = dx * c - dy * s;
        const double ly = dx * s + dy * c;

        const double u = std::hypot(lx / t.rx, ly / t.ry);
        const double grad = (u > 1e-6)
            ? (std::hypot(lx / (t.rx * t.rx), ly / (t.ry * t.ry)) / u)
            : (1.0 / std::max(1.0, std::min(t.rx, t.ry)));
        const double rimDistPx = std::abs(u - 1.0) / std::max(1e-6, grad);

        if (rimDistPx <= bestRimDist)
        {
            const int idx = resolveIndex(t.feature);
            if (idx >= 0)
            {
                bestRimDist = rimDistPx;
                bestRimIdx = idx;
            }
        }
        else if (u <= 1.0 && t.rx < bestInteriorRx)
        {
            const int idx = resolveIndex(t.feature);
            if (idx >= 0)
            {
                bestInteriorRx = t.rx;
                bestInteriorIdx = idx;
            }
        }
    }
    if (bestRimIdx >= 0)
        return bestRimIdx;
    return bestInteriorIdx;
}

void PreviewWidget::setStarMark(std::optional<StarMarkShown> mark)
{
    if (mark == starMark_) return;
    starMark_ = std::move(mark);
    update();
}

std::optional<QPointF> PreviewWidget::frameToWidget(QPointF framePos) const
{
    if (image_.isNull() || image_.width() <= 0 || image_.height() <= 0)
        return std::nullopt;
    const QRectF display = displayImageRect();
    if (display.isEmpty())
        return std::nullopt;
    const double sx = display.width() / static_cast<double>(image_.width());
    const double sy = display.height() / static_cast<double>(image_.height());
    return QPointF(display.x() + framePos.x() * sx, display.y() + framePos.y() * sy);
}

void PreviewWidget::leaveEvent(QEvent* event)
{
    if (hoveringAtlasFeature_)
    {
        hoveringAtlasFeature_ = false;
        updateIdleCursor();
    }
    if (lunarAtlasOverlay_)
    {
        emit atlasFeatureHovered(-1);
        emit cursorFrameMoved(std::nullopt);
    }
    QWidget::leaveEvent(event);
}

void PreviewWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && framePosition(event->position())) emit shapeClosed();
}

QRectF PreviewWidget::exactImageRect() const
{
    const QRect base = imageRect();
    if (base.isEmpty() || image_.isNull() || fitMode_) return QRectF(base);
    // The exact scaled size, with its top-left on the screen-pixel grid, so that
    // 100% gives each image pixel one screen pixel even when 1 / ratio is fractional.
    const double ratio = pixelRatio();
    return QRectF(std::round(base.x() * ratio) / ratio, std::round(base.y() * ratio) / ratio,
        image_.width() * layoutScale(), image_.height() * layoutScale());
}

QRectF PreviewWidget::displayImageRect() const
{
    const QRectF exact = exactImageRect();
    if (exact.isEmpty() || image_.isNull() || displayShift_.isNull()) return exact;
    const double sx = exact.width() / static_cast<double>(image_.width());
    const double sy = exact.height() / static_cast<double>(image_.height());
    return exact.translated(-displayShift_.x() * sx, -displayShift_.y() * sy);
}

QRectF PreviewWidget::toWidget(const QRectF& frameRect) const
{
    const QRectF image = displayImageRect();
    const double sx = image.width() / static_cast<double>(image_.width());
    const double sy = image.height() / static_cast<double>(image_.height());
    return QRectF(image.x() + frameRect.x() * sx, image.y() + frameRect.y() * sy,
        frameRect.width() * sx, frameRect.height() * sy);
}

QRect PreviewWidget::dragRegion(QPointF from, QPointF to) const
{
    const QRect area = contentsRect().adjusted(1, 1, -1, -1);
    const QRectF visible = QRectF(imageRect()).intersected(QRectF(area)).intersected(displayImageRect());
    if (visible.isEmpty()) return {};
    // The visible image's right and bottom edges belong to the next pixel, outside it.
    auto clamp = [&](QPointF point) {
        return QPointF(std::clamp(point.x(), visible.left(), visible.right() - 0.01),
            std::clamp(point.y(), visible.top(), visible.bottom() - 0.01));
    };
    const auto a = framePosition(clamp(from));
    const auto b = framePosition(clamp(to));
    if (!a || !b) return {};
    return QRect(QPoint(std::min(a->x(), b->x()), std::min(a->y(), b->y())),
        QPoint(std::max(a->x(), b->x()), std::max(a->y(), b->y())));
}

void PreviewWidget::setExportCropBox(std::optional<QRect> box)
{
    if (exportCropBox_ == box) return;
    exportCropBox_ = box;
    update();
}

QSize PreviewWidget::frameRegionScreenSize(const QRect& region) const
{
    if (image_.isNull() || region.isEmpty()) return {};
    return (toWidget(QRectF(region)).size() * pixelRatio()).toSize();
}

QPointF PreviewWidget::clampedPanOffset(const QRect& area, int scaledW, int scaledH, QPointF desired) const
{
    const double maxX = scaledW > area.width() ? (scaledW - area.width()) * 0.5 : 0.0;
    const double maxY = scaledH > area.height() ? (scaledH - area.height()) * 0.5 : 0.0;
    return QPointF(std::clamp(desired.x(), -maxX, maxX), std::clamp(desired.y(), -maxY, maxY));
}

bool PreviewWidget::canPan() const
{
    if (image_.isNull() || fitMode_) return false;
    const QRect area = contentsRect().adjusted(1, 1, -1, -1);
    const int w = std::max(1, static_cast<int>(std::lround(image_.width() * layoutScale())));
    const int h = std::max(1, static_cast<int>(std::lround(image_.height() * layoutScale())));
    return w > area.width() || h > area.height();
}

void PreviewWidget::updateIdleCursor()
{
    if (panning_ || leftPanning_) setCursor(Qt::ClosedHandCursor);
    else if (dragMode_ == DragMode::Region || pointEditing_) setCursor(Qt::CrossCursor);
    else if (atlasInspectMode_ && hoveringAtlasFeature_) setCursor(Qt::PointingHandCursor);
    else if (canPan()) setCursor(Qt::OpenHandCursor);
    else if (atlasInspectMode_) setCursor(Qt::ArrowCursor);
    else setCursor(pixelSelectionEnabled_ ? Qt::CrossCursor : Qt::ArrowCursor);
}

void PreviewWidget::setDetectionOverlay(QImage image, QRect frameBox)
{
    overlay_ = std::move(image);
    detectionBox_ = frameBox;
    update();
}

void PreviewWidget::setDisplayShift(QPointF frameShift)
{
    if (!std::isfinite(frameShift.x()) || !std::isfinite(frameShift.y())) frameShift = {0.0, 0.0};
    if (std::abs(frameShift.x() - displayShift_.x()) < 1e-6 && std::abs(frameShift.y() - displayShift_.y()) < 1e-6)
        return;
    displayShift_ = frameShift;
    update();
}

std::optional<QPoint> PreviewWidget::selectedPosition() const
{
    return selected_;
}

QRect PreviewWidget::imageRect() const
{
    if (image_.isNull())
    {
        return {};
    }
    const QRect area = contentsRect().adjusted(1, 1, -1, -1);
    if (fitMode_)
    {
        const QSize size = image_.size().scaled(area.size(), Qt::KeepAspectRatio);
        return QRect(area.x() + (area.width() - size.width()) / 2,
            area.y() + (area.height() - size.height()) / 2, size.width(), size.height());
    }
    const int w = std::max(1, static_cast<int>(std::lround(image_.width() * layoutScale())));
    const int h = std::max(1, static_cast<int>(std::lround(image_.height() * layoutScale())));
    const QPointF pan = clampedPanOffset(area, w, h, pan_);
    const int x = area.x() + static_cast<int>(std::lround((area.width() - w) * 0.5 + pan.x()));
    const int y = area.y() + static_cast<int>(std::lround((area.height() - h) * 0.5 + pan.y()));
    return QRect(x, y, w, h);
}

std::optional<QPoint> PreviewWidget::framePosition(QPointF position) const
{
    const QRect area = contentsRect().adjusted(1, 1, -1, -1);
    const QRect base = imageRect();
    const QRectF display = displayImageRect();
    if (base.isEmpty()
        || position.x() < area.x() || position.x() >= area.x() + area.width()
        || position.y() < area.y() || position.y() >= area.y() + area.height()
        || position.x() < base.x() || position.x() >= base.x() + base.width()
        || position.y() < base.y() || position.y() >= base.y() + base.height()
        || position.x() < display.x() || position.x() >= display.x() + display.width()
        || position.y() < display.y() || position.y() >= display.y() + display.height())
    {
        return std::nullopt;
    }
    const int fx = std::clamp(static_cast<int>(std::floor((position.x() - display.x()) * image_.width() / display.width())),
        0, image_.width() - 1);
    const int fy = std::clamp(static_cast<int>(std::floor((position.y() - display.y()) * image_.height() / display.height())),
        0, image_.height() - 1);
    return QPoint(fx, fy);
}

void PreviewWidget::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter(this);
    const QColor base = palette().color(QPalette::Base);
    const bool darkPalette = base.lightness() < 40;
    painter.fillRect(rect(), darkPalette ? base : QColor("#121212"));
    if (image_.isNull())
    {
        const QColor border = darkPalette ? palette().color(QPalette::Mid) : QColor("#333333");
        const QColor text = darkPalette ? palette().color(QPalette::WindowText) : QColor("#dddddd");
        painter.setPen(border);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
        painter.setPen(text);
        painter.drawText(rect(), Qt::AlignCenter, emptyText_);
        return;
    }

    const QRect viewport = contentsRect().adjusted(1, 1, -1, -1);
    const QRect image = imageRect();
    const QRectF display = displayImageRect();
    const QRect visibleImage = viewport.intersected(exactImageRect().toAlignedRect());

    painter.save();
    painter.setClipRect(visibleImage);
    // Compared in screen pixels: at 100% on a scaled display the logical rectangle
    // is smaller than the image, but each image pixel still has its own screen pixel.
    const bool downscaled = image.width() * pixelRatio() < image_.width() - 0.5
        || image.height() * pixelRatio() < image_.height() - 0.5;
    painter.setRenderHint(QPainter::SmoothPixmapTransform, downscaled || !displayShift_.isNull());
    painter.drawImage(display, image_);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    if (!overlay_.isNull())
    {
        painter.drawImage(display, overlay_);
        if (!detectionBox_.isEmpty())
        {
            painter.setPen(QPen(QColor("#ffdd66"), 1));
            painter.drawRect(toWidget(detectionBox_));
        }
    }
    // A frame corner (x, y) is the top-left of pixel (x, y) on the screen.
    const auto toScreen = [&](QPoint corner) {
        return QPointF(display.x() + corner.x() * display.width() / static_cast<double>(image_.width()),
            display.y() + corner.y() * display.height() / static_cast<double>(image_.height()));
    };
    if (!mask_.empty() || !pending_.empty())
    {
        painter.save();
        painter.setClipRect(visibleImage);
        for (const QPolygon& shape : mask_)
        {
            QPolygonF area;
            for (const QPoint& corner : shape) area << toScreen(corner);
            QPainterPath path;
            path.addPolygon(area);
            path.closeSubpath();
            painter.fillPath(path, QColor(0, 0, 0, 90));
            painter.fillPath(path, QBrush(QColor(220, 70, 70, 160), Qt::BDiagPattern));
            painter.setPen(QPen(QColor(220, 70, 70), 1));
            painter.drawPath(path);
        }
        if (!pending_.empty())
        {
            QPolygonF line;
            for (const QPoint& corner : pending_) line << toScreen(corner);
            painter.setPen(QPen(dragColour_, 1, Qt::DashLine));
            painter.drawPolyline(line);
            for (const QPointF& corner : line) painter.drawEllipse(corner, 3, 3);
        }
        painter.restore();
    }
    if (!measureArea_.isEmpty())
    {
        painter.save();
        painter.setClipRect(visibleImage);
        QPolygonF outline;
        for (const auto& corner : measureArea_) outline << toScreen(corner);
        painter.setPen(QPen(QColor(kMeasureColour), 1.5, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawPolygon(outline);
        drawBoxLabel(painter, outline.boundingRect(), "Measure", QColor(kMeasureColour));
        painter.restore();
    }
    // Feature-79: where the limb is measured, and the stretches it used.
    if (limbBox_ || !limbPlaces_.empty())
    {
        painter.save();
        painter.setClipRect(visibleImage);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QColor limb(kLimbColour);
        if (limbBox_)
        {
            painter.setPen(QPen(limb, 1.5, Qt::DashLine));
            painter.drawRect(toWidget(*limbBox_));
            drawBoxLabel(painter, toWidget(*limbBox_), "Limb", limb);
        }
        painter.setPen(QPen(limb, 1.5));
        painter.setBrush(Qt::NoBrush);
        // A place is a pixel's centre, half a pixel from its corner.
        for (const QPointF& place : limbPlaces_)
            painter.drawEllipse(QPointF(display.x() + (place.x() + 0.5) * display.width() / static_cast<double>(image_.width()),
                display.y() + (place.y() + 0.5) * display.height() / static_cast<double>(image_.height())), 4, 4);
        painter.restore();
    }
    const bool hasStabilizedBorders = !image_.isNull()
        && (std::abs(stabilizedBorderShift_.x()) > 0.5 || std::abs(stabilizedBorderShift_.y()) > 0.5);
    if (hasStabilizedBorders)
    {
        painter.save();
        painter.setClipRect(visibleImage);
        const double fw = static_cast<double>(image_.width());
        const double fh = static_cast<double>(image_.height());
        const double dx = stabilizedBorderShift_.x();
        const double dy = stabilizedBorderShift_.y();
        const double leftW = dx > 0.5 ? std::min(fw, std::ceil(dx)) : 0.0;
        const double rightW = dx < -0.5 ? std::min(fw, std::ceil(-dx)) : 0.0;
        const double topH = dy > 0.5 ? std::min(fh, std::ceil(dy)) : 0.0;
        const double bottomH = dy < -0.5 ? std::min(fh, std::ceil(-dy)) : 0.0;
        const double innerW = std::max(0.0, fw - leftW - rightW);

        const QColor fillCol(218, 160, 48, 95);
        const QPen edgePen(QColor(240, 192, 74, 215), 1.0, Qt::DashLine);
        if (leftW > 0.0)
        {
            const QRectF r = toWidget(QRectF(0.0, 0.0, leftW, fh));
            painter.fillRect(r, fillCol);
            painter.setPen(edgePen);
            painter.drawLine(r.topRight(), r.bottomRight());
        }
        if (rightW > 0.0)
        {
            const QRectF r = toWidget(QRectF(fw - rightW, 0.0, rightW, fh));
            painter.fillRect(r, fillCol);
            painter.setPen(edgePen);
            painter.drawLine(r.topLeft(), r.bottomLeft());
        }
        if (topH > 0.0 && innerW > 0.0)
        {
            const QRectF r = toWidget(QRectF(leftW, 0.0, innerW, topH));
            painter.fillRect(r, fillCol);
            painter.setPen(edgePen);
            painter.drawLine(r.bottomLeft(), r.bottomRight());
        }
        if (bottomH > 0.0 && innerW > 0.0)
        {
            const QRectF r = toWidget(QRectF(leftW, fh - bottomH, innerW, bottomH));
            painter.fillRect(r, fillCol);
            painter.setPen(edgePen);
            painter.drawLine(r.topLeft(), r.topRight());
        }
        painter.restore();
    }
    if (lockBox_ || foundBox_ || autoStabilizeBox_ || anchorBox_ || exportCropBox_ || dragging_
        || !controlPoints_.empty() || !exclusionZones_.empty())
    {
        painter.save();
        painter.setClipRect(visibleImage);
        if (!controlPoints_.empty())
        {
            const QColor usedColour("#9aff6b"), unusedColour("#ff8f5c");
            constexpr size_t kMostSquares = 120; // more would hide the picture
            const double dot = controlPoints_.size() > kMostSquares && layoutScale() < 1.0 ? 1.0 : 2.0;
            for (size_t i = 0; i < controlPoints_.size(); ++i)
            {
                const QRectF r = toWidget(QRectF(controlPoints_[i]));
                const bool used = controlPointNotes_.empty() || controlPointNotes_[i].used;
                const QColor colour = used ? usedColour : unusedColour;
                if (controlPoints_.size() <= kMostSquares || static_cast<int>(i) == hoveredPoint_)
                {
                    painter.setPen(QPen(QColor(0, 0, 0, 170), 2.6));
                    painter.drawRect(r);
                    painter.setPen(QPen(colour, 1.2));
                    painter.drawRect(r);
                }
                const QPointF center = r.center();
                if (used)
                {
                    painter.setBrush(colour);
                    painter.setPen(dot < 2.0 ? QPen(Qt::NoPen) : QPen(QColor(0, 0, 0, 170), 1.0));
                    painter.drawEllipse(center, dot, dot);
                    painter.setBrush(Qt::NoBrush);
                }
                else
                {
                    // A cross, so that the colour is not the only difference.
                    painter.setPen(QPen(QColor(0, 0, 0, 170), 3.0));
                    painter.drawLine(center - QPointF(3, 3), center + QPointF(3, 3));
                    painter.drawLine(center - QPointF(3, -3), center + QPointF(3, -3));
                    painter.setPen(QPen(colour, 1.4));
                    painter.drawLine(center - QPointF(3, 3), center + QPointF(3, 3));
                    painter.drawLine(center - QPointF(3, -3), center + QPointF(3, -3));
                }
            }
        }
        for (const QRect& zone : exclusionZones_)
        {
            const QRectF r = toWidget(QRectF(zone));
            painter.fillRect(r, QBrush(QColor(224, 122, 95, 90), Qt::BDiagPattern));
            painter.setPen(QPen(QColor("#e07a5f"), 1.5, Qt::DashDotLine));
            painter.drawRect(r);
        }
        if (anchorBox_ && anchorBox_->isValid())
        {
            painter.setPen(QPen(QColor("#ff99dd"), 1.5, Qt::DashDotLine));
            painter.drawRect(toWidget(*anchorBox_));
        }
        if (exportCropBox_ && exportCropBox_->isValid())
        {
            painter.setPen(QPen(QColor(kExportCropColour), 1.5, Qt::DashLine));
            painter.drawRect(toWidget(*exportCropBox_));
        }
        if (autoStabilizeBox_ && autoStabilizeBox_->isValid() && !lockBox_)
        {
            const QColor col("#f0c04a");
            const QRectF r = toWidget(*autoStabilizeBox_);
            painter.setPen(QPen(col, 1.5, Qt::DashLine));
            painter.drawRect(r);
            drawBoxLabel(painter, r, autoStabilizeLabel_.isEmpty() ? QString("Auto stabilize") : autoStabilizeLabel_, col);
        }
        if (showGuidingLock_)
        {
            if (lockBox_)
            {
                painter.setPen(QPen(QColor(kLockColour), 1, Qt::DashLine));
                painter.drawRect(toWidget(*lockBox_));
                drawBoxLabel(painter, toWidget(*lockBox_),
                    guidingLockLabel_.isEmpty() ? QString("Guiding lock") : guidingLockLabel_, QColor(kLockColour));
            }
            if (foundBox_)
            {
                painter.setPen(QPen(foundValid_ ? QColor("#66ff88") : QColor("#ffaa33"), 2));
                painter.drawRect(toWidget(*foundBox_));
            }
        }
        if (dragging_ && pressPosition_)
        {
            painter.setPen(QPen(dragColour_, 1));
            painter.drawRect(QRectF(*pressPosition_, dragPosition_).normalized());
        }
        painter.restore();
    }
    // Compact bottom-left overlay legend, shown while the detection is stabilized
    // or a lock or region indicator is drawn on the preview.
    if (visibleImage.width() >= 220 && visibleImage.height() >= 120)
    {
        enum class SwatchKind { DashedBox, SolidBox, DashDotBox, ShadedStrip };
        struct LegendEntry { QColor color; SwatchKind kind; QString text; };
        std::vector<LegendEntry> legend;
        if (showGuidingLock_ && lockBox_)
            legend.push_back({QColor(kLockColour), SwatchKind::DashedBox,
                guidingLockLabel_.isEmpty() ? QString("Guiding lock") : guidingLockLabel_});
        if (showGuidingLock_ && foundBox_)
            legend.push_back({foundValid_ ? QColor("#66ff88") : QColor("#ffaa33"), SwatchKind::SolidBox,
                foundValid_ ? QString("Tracked position") : QString("Track lost")});
        if ((stabilizationLegend_ || (autoStabilizeBox_ && autoStabilizeBox_->isValid())) && !lockBox_)
            legend.push_back({QColor("#f0c04a"), SwatchKind::DashedBox,
                autoStabilizeLabel_.isEmpty() ? QString("Auto stabilize lock") : autoStabilizeLabel_});
        if (stabilizationLegend_ || hasStabilizedBorders)
            legend.push_back({QColor(218, 160, 48), SwatchKind::ShadedStrip, QString("Stabilized edge (excluded)")});
        if (anchorBox_ && anchorBox_->isValid())
            legend.push_back({QColor("#ff99dd"), SwatchKind::DashDotBox,
                anchorBoxLabel_.isEmpty() ? QString("Lunar anchor") : anchorBoxLabel_});
        if (!controlPoints_.empty())
            legend.push_back({QColor("#9aff6b"), SwatchKind::SolidBox,
                controlPointsLabel_.isEmpty() ? QString("Alignment points") : controlPointsLabel_});
        if (!exclusionZones_.empty())
            legend.push_back({QColor("#e07a5f"), SwatchKind::DashDotBox,
                exclusionZones_.size() == 1 ? QString("Exclusion zone") : QString("Exclusion zones (%1)").arg(exclusionZones_.size())});
        if (exportCropBox_ && exportCropBox_->isValid())
            legend.push_back({QColor(kExportCropColour), SwatchKind::DashedBox, QString("Export crop")});
        if (!measureArea_.isEmpty())
            legend.push_back({QColor(kMeasureColour), SwatchKind::DashedBox, QString("Measured area")});
        if (limbBox_ || !limbPlaces_.empty())
            legend.push_back({QColor(kLimbColour), SwatchKind::DashedBox,
                limbPlaces_.empty() ? QString("Limb box") : QString("Limb measured (circles)")});

        if (!legend.empty())
        {
            painter.save();
            painter.setClipRect(visibleImage);
            painter.setRenderHint(QPainter::Antialiasing, true);
            QFont lf = painter.font();
            lf.setPointSizeF(std::max(7.5, lf.pointSizeF() - 1.0));
            painter.setFont(lf);
            const QFontMetrics fm(lf);
            const int rowH = std::max(15, fm.height() + 2);
            const int swatchW = 14;
            const int swatchH = 9;
            int maxTextW = 0;
            for (const auto& e : legend) maxTextW = std::max(maxTextW, fm.horizontalAdvance(e.text));
            const int padX = 8;
            const int padY = 5;
            const int boxW = std::min(visibleImage.width() - 16, padX * 2 + swatchW + 6 + maxTextW);
            const int boxH = padY * 2 + static_cast<int>(legend.size()) * rowH;
            const QRectF card(visibleImage.left() + 8, visibleImage.bottom() - 8 - boxH, boxW, boxH);
            painter.setPen(QPen(QColor(82, 96, 122, 195), 1.0));
            painter.setBrush(QColor(15, 19, 27, 205));
            painter.drawRoundedRect(card, 5.0, 5.0);

            qreal y = card.top() + padY;
            for (const auto& e : legend)
            {
                const QRectF sw(card.left() + padX, y + (rowH - swatchH) / 2.0, swatchW, swatchH);
                if (e.kind == SwatchKind::ShadedStrip)
                {
                    QColor fill = e.color;
                    fill.setAlpha(135);
                    painter.setBrush(fill);
                    painter.setPen(QPen(e.color.lighter(115), 1.0, Qt::DashLine));
                    painter.drawRect(sw);
                }
                else
                {
                    painter.setBrush(Qt::NoBrush);
                    const Qt::PenStyle ps = e.kind == SwatchKind::DashedBox ? Qt::DashLine
                        : (e.kind == SwatchKind::DashDotBox ? Qt::DashDotLine : Qt::SolidLine);
                    painter.setPen(QPen(e.color, e.kind == SwatchKind::SolidBox ? 1.8 : 1.3, ps));
                    painter.drawRect(sw);
                }
                painter.setPen(QColor(232, 238, 246));
                const QRectF tr(sw.right() + 6, y, std::max(0.0, card.right() - padX - (sw.right() + 6)), rowH);
                painter.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                    fm.elidedText(e.text, Qt::ElideRight, static_cast<int>(tr.width())));
                y += rowH;
            }
            painter.restore();
        }
    }
    if (lunarAtlasOverlay_ && lunarAtlasOverlay_->view.valid && !image_.isNull())
        paintLunarAtlasOverlay(painter, display, visibleImage, image_.size(), *lunarAtlasOverlay_, 0, &atlasHitTargets_);
    else
        atlasHitTargets_.clear();
    if (starMark_ && !image_.isNull())
    {
        const QPointF centre(display.x() + starMark_->place.x() * display.width() / image_.width(),
            display.y() + starMark_->place.y() * display.height() / image_.height());
        painter.save();
        painter.setClipRect(visibleImage);
        if (QRectF(visibleImage).contains(centre))
            paintStarMark(painter, centre, {starMark_->name, starMark_->identified, starMark_->colour}, visibleImage);
        painter.restore();
    }
    if (selected_ && !atlasInspectMode_)
    {
        const QPointF centre(display.x() + (selected_->x() + 0.5) * display.width() / image_.width(),
            display.y() + (selected_->y() + 0.5) * display.height() / image_.height());
        painter.save();
        painter.setClipRect(visibleImage);
        // A dark outline keeps the cross visible on bright lunar terrain.
        for (int pass = 0; pass < 2; ++pass)
        {
            painter.setPen(QPen(pass == 0 ? Qt::black : QColor("#65e5ff"), pass == 0 ? 3 : 1));
            painter.drawEllipse(centre, 5, 5);
            // Leave the centre clear so the marker does not hide a small blip.
            painter.drawLine(centre + QPointF(-10, 0), centre + QPointF(-6, 0));
            painter.drawLine(centre + QPointF(6, 0), centre + QPointF(10, 0));
            painter.drawLine(centre + QPointF(0, -10), centre + QPointF(0, -6));
            painter.drawLine(centre + QPointF(0, 6), centre + QPointF(0, 10));
        }
        painter.restore();
    }
    painter.restore();

    painter.setPen(QColor("#333333"));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

void PreviewWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (!image_.isNull())
    {
        if (!fitMode_)
        {
            const QRect area = contentsRect().adjusted(1, 1, -1, -1);
            const int w = std::max(1, static_cast<int>(std::lround(image_.width() * layoutScale())));
            const int h = std::max(1, static_cast<int>(std::lround(image_.height() * layoutScale())));
            pan_ = clampedPanOffset(area, w, h, pan_);
        }
        else
        {
            emit zoomChanged(zoom(), true);
        }
        updateIdleCursor();
    }
}

void PreviewWidget::wheelEvent(QWheelEvent* event)
{
    if (image_.isNull())
    {
        event->ignore();
        return;
    }
    double delta = event->angleDelta().y();
    if (delta == 0.0) delta = event->pixelDelta().y();
    if (delta == 0.0)
    {
        event->ignore();
        return;
    }

    const QRect area = contentsRect().adjusted(1, 1, -1, -1);
    const QRectF oldRect = exactImageRect();
    const double oldScale = zoom();
    const double steps = delta / 120.0;
    const double newZoom = std::clamp(oldScale * std::pow(1.25, steps), kMinZoom, kMaxZoom);

    // Keep the frame point under the cursor fixed on screen as zoom changes.
    const QPointF cursor = event->position();
    const double fx = (cursor.x() - oldRect.x()) * image_.width() / std::max(1.0, oldRect.width());
    const double fy = (cursor.y() - oldRect.y()) * image_.height() / std::max(1.0, oldRect.height());
    const double newScale = newZoom / pixelRatio();
    const double newW = image_.width() * newScale;
    const double newH = image_.height() * newScale;
    const double newX = cursor.x() - fx * newScale;
    const double newY = cursor.y() - fy * newScale;
    const QPointF desiredPan(
        newX - area.x() - (area.width() - newW) * 0.5,
        newY - area.y() - (area.height() - newH) * 0.5);

    fitMode_ = false;
    zoom_ = newZoom;
    pan_ = clampedPanOffset(area, static_cast<int>(std::lround(newW)), static_cast<int>(std::lround(newH)), desiredPan);
    updateIdleCursor();
    update();
    emit zoomChanged(zoom_, false);
    emit viewChanged(false, zoom_, pan_);
    event->accept();
}

// In DragMode::Pan, a left-drag pans when zoomed (and a short click still selects
// a pixel when enabled). In DragMode::Region, a left-drag selects a frame box.
// Right- or middle-drag always pans when zoomed.
void PreviewWidget::mousePressEvent(QMouseEvent* event)
{
    if ((event->button() == Qt::MiddleButton || event->button() == Qt::RightButton) && !image_.isNull() && !fitMode_)
    {
        panning_ = true;
        panLastPos_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && (framePosition(event->position()) || (atlasInspectMode_ && dragMode_ == DragMode::Pan)))
    {
        if (dragMode_ == DragMode::Pan && !pixelSelectionEnabled_ && !atlasInspectMode_ && !pointEditing_ && canPan())
        {
            leftPanning_ = true;
            panLastPos_ = event->position();
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        pressPosition_ = event->position();
        dragPosition_ = event->position();
        dragging_ = false;
        leftPanning_ = false;
        return;
    }
    QWidget::mousePressEvent(event);
}

void PreviewWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!controlPoints_.empty() && !event->buttons())
    {
        const int under = controlPointAt(event->position());
        if (under != hoveredPoint_) { hoveredPoint_ = under; update(); }
    }
    const bool middleOrRightPan = panning_ && (event->buttons() & (Qt::MiddleButton | Qt::RightButton));
    const bool activeLeftPan = leftPanning_ && (event->buttons() & Qt::LeftButton);
    if (middleOrRightPan || activeLeftPan)
    {
        const QPointF delta = event->position() - panLastPos_;
        panLastPos_ = event->position();
        if (!image_.isNull())
        {
            const QRect area = contentsRect().adjusted(1, 1, -1, -1);
            const int w = std::max(1, static_cast<int>(std::lround(image_.width() * layoutScale())));
            const int h = std::max(1, static_cast<int>(std::lround(image_.height() * layoutScale())));
            pan_ = clampedPanOffset(area, w, h, pan_ + delta);
            update();
            emit viewChanged(false, zoom_, pan_);
        }
        event->accept();
        return;
    }
    if (pressPosition_ && (event->buttons() & Qt::LeftButton))
    {
        dragPosition_ = event->position();
        if ((dragPosition_ - *pressPosition_).manhattanLength() > kDragThreshold)
        {
            if (dragMode_ == DragMode::Region)
            {
                dragging_ = true;
                update();
            }
            else if (canPan())
            {
                const QPointF delta = event->position() - *pressPosition_;
                pressPosition_.reset();
                dragging_ = false;
                leftPanning_ = true;
                panLastPos_ = event->position();
                const QRect area = contentsRect().adjusted(1, 1, -1, -1);
                const int w = std::max(1, static_cast<int>(std::lround(image_.width() * layoutScale())));
                const int h = std::max(1, static_cast<int>(std::lround(image_.height() * layoutScale())));
                pan_ = clampedPanOffset(area, w, h, pan_ + delta);
                setCursor(Qt::ClosedHandCursor);
                update();
                emit viewChanged(false, zoom_, pan_);
            }
            else
            {
                dragging_ = true;
            }
        }
        else if (dragging_ && dragMode_ == DragMode::Region)
        {
            update();
        }
        return;
    }
    if (atlasInspectMode_ && lunarAtlasOverlay_ && lunarAtlasOverlay_->view.valid)
    {
        const int hit = hitTestAtlasFeatureAtWidgetPos(event->position());
        const bool overFeature = (hit >= 0);
        if (overFeature != hoveringAtlasFeature_)
        {
            hoveringAtlasFeature_ = overFeature;
            updateIdleCursor();
        }
        emit atlasFeatureHovered(hit);
        emit cursorFrameMoved(framePosition(event->position()));
    }
    QWidget::mouseMoveEvent(event);
}

void PreviewWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (panning_ && (event->button() == Qt::MiddleButton || event->button() == Qt::RightButton))
    {
        panning_ = false;
        updateIdleCursor();
        event->accept();
        return;
    }
    if (leftPanning_ && event->button() == Qt::LeftButton)
    {
        leftPanning_ = false;
        pressPosition_.reset();
        dragging_ = false;
        updateIdleCursor();
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton || !pressPosition_)
    {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const QPointF press = *pressPosition_;
    pressPosition_.reset();
    if ((event->position() - press).manhattanLength() > kDragThreshold) dragging_ = true;
    if (dragging_)
    {
        dragging_ = false;
        update();
        if (dragMode_ == DragMode::Region)
        {
            const QRect region = dragRegion(press, event->position());
            if (!region.isEmpty()) emit regionSelected(region);
        }
        return;
    }
    if (atlasInspectMode_ && dragMode_ == DragMode::Pan)
    {
        const int hit = hitTestAtlasFeatureAtWidgetPos(event->position());
        emit atlasInspectClicked(framePosition(event->position()), event->position(), hit);
        return;
    }
    if (pointEditing_ && dragMode_ == DragMode::Pan)
    {
        if (const auto place = framePosition(press))
            emit pointClicked(*place, std::max(1, static_cast<int>(std::lround(8.0 / std::max(0.01, layoutScale())))));
        return;
    }
    if (!pixelSelectionEnabled_ && dragMode_ == DragMode::Pan) return;
    const auto position = framePosition(press);
    if (position)
    {
        if (dragMode_ == DragMode::Pan) selected_ = position;
        update();
        emit positionSelected(*position);
    }
}
