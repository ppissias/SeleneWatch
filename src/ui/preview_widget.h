#pragma once

#include "display/lunar_atlas.h"
#include "display/lunar_atlas_painter.h"

#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtGui/QImage>
#include <QtGui/QPolygon>
#include <QtWidgets/QWidget>

#include <optional>
#include <vector>

// Displays a frame fitted to the widget, with a selected pixel marked on
// the screen only. The same image rectangle controls painting and input,
// so a resize or a letterbox margin cannot move the selected frame pixel.
//
// In DragMode::Pan (default), a left-drag pans when zoomed in and draws no
// rectangle; right- and middle-drag also pan in every mode. In DragMode::Region
// (while an explicit draw tool is active), a left-drag selects a frame region
// and reports it via regionSelected. A short click selects a pixel when pixel
// selection is enabled. The lock and found boxes are drawn as given.
//
// Zoom counts screen (device) pixels per image pixel (Feature-84): at 100% each
// image pixel has one screen pixel whatever the display scaling. Widget
// positions, the pan offset and the image rectangle stay in Qt's logical pixels.
class PreviewWidget : public QWidget
{
    Q_OBJECT

public:
    enum class DragMode
    {
        Pan,
        Region
    };

    // A press that moves farther than this, in screen pixels, is a drag.
    static constexpr int kDragThreshold = 5;
    static constexpr double kMinZoom = 0.25;
    static constexpr double kMaxZoom = 8.0;

    explicit PreviewWidget(QWidget* parent = nullptr);

    void setImage(QImage image);
    [[nodiscard]] QImage image() const { return image_; }
    void clear();
    void setEmptyText(QString text);
    void setDragMode(DragMode mode);
    [[nodiscard]] DragMode dragMode() const { return dragMode_; }
    void setPixelSelectionEnabled(bool enabled);
    // Lunar Atlas inspect mode: left-clicks inspect features (markers, rings, or
    // label pills) via atlasInspectClicked without leaving a test-flash crosshair.
    void setAtlasInspectMode(bool enabled);
    [[nodiscard]] bool atlasInspectMode() const { return atlasInspectMode_; }
    // Keeps the preview tooltip concise and mentions test-flash placement only
    // when Testing tools are enabled.
    void setTestingToolsHint(bool enabled);
    // Controls the guiding lock box and its tracked position on the preview.
    // The box being drawn is shown independently.
    void setShowGuidingLock(bool show);
    [[nodiscard]] bool showGuidingLock() const { return showGuidingLock_; }
    void setFitToWindow();
    void setZoom(double factor);
    void setZoomAndPan(double factor, QPointF panOffset);
    [[nodiscard]] bool isFitToWindow() const { return fitMode_; }
    [[nodiscard]] double zoom() const;
    [[nodiscard]] QPointF panOffset() const { return pan_; }
    void setDetectionOverlay(QImage image, QRect frameBox);
    // Display-only shift in frame pixels (matching detector stabilization): draws
    // the image shifted by (-dx, -dy) and maps clicks back to raw frame coordinates.
    void setDisplayShift(QPointF frameShift);
    [[nodiscard]] QPointF displayShift() const { return displayShift_; }
    // Frame coordinates. found is drawn green when valid, amber otherwise.
    void setLockBoxes(std::optional<QRect> locked, std::optional<QRectF> found, bool foundValid);
    // Label drawn on the guiding lock box (e.g. "Guiding lock" or "Guiding + Stabilize lock").
    void setGuidingLockLabel(QString label);
    [[nodiscard]] QString guidingLockLabel() const { return guidingLockLabel_; }
    // Frame coordinates. Automatic stabilization lock indicator shown when
    // Stabilize detection is active without an explicit Guiding lock box.
    void setAutoStabilizeBox(std::optional<QRectF> box, QString label = {});
    [[nodiscard]] std::optional<QRectF> autoStabilizeBox() const { return autoStabilizeBox_; }
    // Shifted edge strips excluded by detector stabilization (in frame pixels).
    // Zero disables border shading.
    void setStabilizedBorderShift(QPointF frameShift);
    [[nodiscard]] QPointF stabilizedBorderShift() const { return stabilizedBorderShift_; }
    // While the detection is stabilized, the legend keeps its entries for the
    // automatic box and the excluded edge, whether or not they are drawn right
    // now. The shift swings around the half pixel from which an edge is drawn,
    // and a legend that came and went with it would flicker (Feature-139).
    void setStabilizationLegend(bool shown);
    [[nodiscard]] bool stabilizationLegend() const { return stabilizationLegend_; }
    // Frame coordinates. Optional lunar constant anchor or re-align feature box.
    void setAnchorBox(std::optional<QRect> anchor, QString label = {});
    [[nodiscard]] QString anchorBoxLabel() const { return anchorBoxLabel_; }
    // Feature-91: square control-point patches in frame pixels for automatic
    // alignment, drawn on the preview and listed in its legend. Feature-96:
    // notes gives a text per point, shown while the mouse rests on it; a point
    // that is not used is drawn apart. Where squares are many, only the points'
    // centres are drawn, and the square of the one under the mouse.
    struct PointNote
    {
        bool used{true};
        QString text;
        [[nodiscard]] bool operator==(const PointNote&) const = default;
    };
    void setControlPoints(std::vector<QRect> points, QString label = {}, std::vector<PointNote> notes = {});
    [[nodiscard]] const std::vector<QRect>& controlPoints() const { return controlPoints_; }
    [[nodiscard]] const std::vector<PointNote>& controlPointNotes() const { return controlPointNotes_; }
    // The point whose centre is nearest to a place on the widget, within a few
    // screen pixels; -1 when there is none.
    [[nodiscard]] int controlPointAt(QPointF widgetPosition) const;
    // While on, a click on the image reports its place through pointClicked.
    void setPointEditing(bool on);
    [[nodiscard]] bool pointEditing() const { return pointEditing_; }
    // Feature-96: areas in which no alignment point may lie.
    void setExclusionZones(std::vector<QRect> zones);
    [[nodiscard]] const std::vector<QRect>& exclusionZones() const { return exclusionZones_; }
    // Display-only export crop in the coordinates of the displayed image.
    static constexpr const char* kExportCropColour = "#ffd36a";
    void setExportCropBox(std::optional<QRect> box);
    // Size of a frame rectangle as drawn, in screen (device) pixels.
    [[nodiscard]] QSize frameRegionScreenSize(const QRect& region) const;
    // Frame coordinates. The detection mask (Feature-11), drawn hatched, and
    // the corners of a shape being drawn (Feature-15), joined by a line.
    void setMask(std::vector<QPolygon> mask);
    void setPendingShape(std::vector<QPoint> corners);
    // Feature-28: the colours of the boxes the observer draws, and of the
    // rubber band while one is being drawn, so a guiding lock box is never
    // taken for a measurement area.
    static constexpr const char* kLockColour = "#65e5ff";
    static constexpr const char* kMeasureColour = "#c38cff";
    static constexpr const char* kCameraRoiColour = "#ffb84d";
    static constexpr const char* kLimbColour = "#7dffa0";
    void setDragColour(QColor colour);
    // Camera coordinates of the observer's display-only measurement.
    void setMeasureArea(QPolygon corners);
    // Feature-79: the box the limb is measured in, when the observer drew
    // one, and the stretches of limb the last measured frame used, in frame
    // pixels. No box and no places clear them.
    void setLimbMarks(std::optional<QRect> box, std::vector<QPointF> places);
    [[nodiscard]] std::optional<QRect> limbBox() const { return limbBox_; }
    [[nodiscard]] const std::vector<QPointF>& limbPlaces() const { return limbPlaces_; }
    // Live Lunar Atlas overlay (crater rings, labels, grid, limb) in native frame coordinates.
    void setLunarAtlasOverlay(std::optional<LunarAtlasOverlay> overlay);
    // Feature-144: the chosen star, in native frame coordinates (the middle of the first pixel is at 0.5).
    struct StarMarkShown
    {
        QPointF place;
        QString name;
        bool identified{false};
        QColor colour{0x65, 0xe5, 0xff};
        bool operator==(const StarMarkShown&) const = default;
    };
    void setStarMark(std::optional<StarMarkShown> mark);
    [[nodiscard]] const std::optional<StarMarkShown>& starMark() const { return starMark_; }
    [[nodiscard]] int hitTestAtlasFeatureAtWidgetPos(QPointF widgetPos) const;
    [[nodiscard]] std::optional<QPointF> frameToWidget(QPointF framePos) const;
    [[nodiscard]] std::optional<QPoint> selectedPosition() const;
    [[nodiscard]] std::optional<QPoint> framePosition(QPointF widgetPosition) const;
    [[nodiscard]] QRect imageRect() const;

signals:
    void positionSelected(QPoint position);
    void regionSelected(QRect frameRegion);
    // Point editing: the place clicked, and how many image pixels a few screen
    // pixels are, within which a click means the point that is there.
    void pointClicked(QPoint position, int reach);
    // A double-click on the image, which closes a mask shape being drawn.
    void shapeClosed();
    void zoomChanged(double effectiveZoom, bool fitToWindow);
    void viewChanged(bool fitToWindow, double zoom, QPointF panOffset);
    void cursorFrameMoved(std::optional<QPoint> framePosition);
    // Emitted on short left-clicks in Lunar Atlas inspect mode (never places selected_).
    void atlasInspectClicked(std::optional<QPoint> framePosition, QPointF widgetPosition, int featureIndex);
    // Emitted on hover changes over Lunar Atlas features (marker, crater ring, or label pill).
    void atlasFeatureHovered(int featureIndex);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    // Screen pixels per logical pixel, and logical pixels per image pixel.
    [[nodiscard]] double pixelRatio() const;
    [[nodiscard]] double layoutScale() const;
    // The image's exact rectangle before any display shift; imageRect rounded it.
    [[nodiscard]] QRectF exactImageRect() const;
    [[nodiscard]] QRectF displayImageRect() const;
    [[nodiscard]] QRectF toWidget(const QRectF& frameRect) const;
    // The frame pixels a drag between two widget points covers, clamped to the image.
    [[nodiscard]] QRect dragRegion(QPointF from, QPointF to) const;
    [[nodiscard]] QPointF clampedPanOffset(const QRect& area, int scaledW, int scaledH, QPointF desired) const;
    [[nodiscard]] bool canPan() const;
    void updateIdleCursor();
    void updateToolTip();

    QImage image_;
    QString emptyText_{"Choose a source and press Start"};
    QImage overlay_;
    QRect detectionBox_;
    std::optional<QPoint> selected_;
    std::optional<QRect> lockBox_;
    std::optional<QRectF> foundBox_;
    QString guidingLockLabel_{"Guiding lock"};
    std::optional<QRectF> autoStabilizeBox_;
    QString autoStabilizeLabel_;
    QPointF stabilizedBorderShift_{0.0, 0.0};
    bool stabilizationLegend_{false};
    std::optional<QRect> anchorBox_;
    QString anchorBoxLabel_;
    std::vector<QRect> controlPoints_;
    QString controlPointsLabel_;
    std::vector<PointNote> controlPointNotes_;
    int hoveredPoint_{-1};
    bool pointEditing_{false};
    std::vector<QRect> exclusionZones_;
    std::optional<QRect> exportCropBox_;
    bool foundValid_{false};
    std::vector<QPolygon> mask_;
    std::vector<QPoint> pending_;
    QPolygon measureArea_;
    std::optional<QRect> limbBox_;
    std::vector<QPointF> limbPlaces_;
    QColor dragColour_{kLockColour};
    DragMode dragMode_{DragMode::Pan};
    bool pixelSelectionEnabled_{true};
    bool atlasInspectMode_{false};
    bool testingToolsHint_{false};
    bool showGuidingLock_{true};
    bool hoveringAtlasFeature_{false};
    // A left press on the image, and whether it has become a region drag or pan.
    std::optional<QPointF> pressPosition_;
    QPointF dragPosition_;
    bool dragging_{false};
    bool leftPanning_{false};
    // Zoom and pan state. Fit mode scales to the widget; manual zoom uses zoom_
    // (screen pixels per image pixel) and pan_ (logical pixels).
    bool fitMode_{true};
    double zoom_{1.0};
    QPointF pan_{0.0, 0.0};
    QPointF displayShift_{0.0, 0.0};
    bool panning_{false};
    QPointF panLastPos_;
    std::optional<StarMarkShown> starMark_;
    std::optional<LunarAtlasOverlay> lunarAtlasOverlay_;
    mutable std::vector<LunarAtlasHitTarget> atlasHitTargets_;
};
