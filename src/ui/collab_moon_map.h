#pragma once

// Interactive orthographic live lunar map widget for Feature-93 collaborative
// lunar flash watching. Renders the offline NASA LRO/LOLA nearside Moon (real
// current phase with earthshine visibility or full albedo), selenographic
// graticule, prominent IAU/USGS landmarks, live grouped flash markers with
// 95% position uncertainty circles, ambiguous event links, animated hit
// ripples, hover tooltips, and optional click-to-inject test-flash targeting.

#include "collab/collab_types.h"
#include "display/local_lunar_solver.h"
#include "display/lunar_atlas.h"
#include "ui/widgets/theme.h"

#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QPointF>
#include <QtCore/QTimer>
#include <QtGui/QImage>
#include <QtWidgets/QWidget>

#include <future>
#include <memory>
#include <optional>

// Live static orthographic lunar map displaying collaborative flash reports,
// multi-site confirmations, recovery checks, active notice indicators, and
// interactive selenographic inspection.
class CollabMoonMapWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CollabMoonMapWidget(std::shared_ptr<LocalLunarSolver> sharedSolver = {}, QWidget* parent = nullptr);

    // Updates the displayed snapshot (events, active notices, roster counts).
    void setSnapshot(const CollabSnapshot& snapshot);
    // Highlights and scrolls focus to one event ID on the map.
    void setSelectedEventId(const QString& eventId);
    [[nodiscard]] QString selectedEventId() const { return selectedEventId_; }
    // Triggers a brief visual pulse ripple on an event marker.
    void pulseEvent(const QString& eventId, bool confirmed);

    // Map display toggles.
    void setPhaseShaded(bool shaded);
    [[nodiscard]] bool isPhaseShaded() const { return phaseShaded_; }
    void setShowGrid(bool show);
    void setShowLandmarks(bool show);
    void setShowErrorCircles(bool show);
    void setClickInjectMode(bool enabled);
    [[nodiscard]] bool isClickInjectMode() const { return clickInjectMode_; }

    void refreshTheme(UiTheme theme = currentUiTheme());

    [[nodiscard]] QSize sizeHint() const override { return QSize(480, 460); }
    [[nodiscard]] QSize minimumSizeHint() const override { return QSize(320, 300); }

signals:
    void eventSelected(const QString& eventId);
    void coordinateClicked(double latDeg, double lonDeg);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct DiskGeometry
    {
        QRectF rect;
        QPointF center;
        double radius{0.0};
        LunarView view;
    };

    void startDrawingBaseMoon();
    void takeBaseMoon();
    [[nodiscard]] DiskGeometry computeDiskGeometry() const;
    [[nodiscard]] QString hitTestEvent(const QPointF& widgetPos, const DiskGeometry& geom) const;
    void updateAnimationTimer();

    std::shared_ptr<LocalLunarSolver> solver_;
    UiTheme theme_{UiTheme::Dark};
    bool phaseShaded_{true};
    bool showGrid_{true};
    bool showLandmarks_{true};
    bool showErrorCircles_{true};
    bool clickInjectMode_{false};

    LunarEphemeris ephemeris_;
    QImage baseMoonImage_;
    bool baseMoonDirty_{true};
    std::future<QImage> baseMoonJob_;
    QTimer baseMoonTimer_;

    CollabSnapshot snapshot_;
    QString selectedEventId_;
    QString hoveredEventId_;
    std::optional<SelenographicCoord> hoveredCoord_;

    struct Ripple
    {
        QString eventId;
        qint64 startedMs{0};
        bool confirmed{false};
    };
    QList<Ripple> ripples_;
    QTimer animTimer_;
};
