#pragma once

#include "ui/plate_solve_dialog.h"

class QLabel;

// The last solved picture beside the knobs, with the way that a star takes while the
// two knobs are turned, what the lines mean, and a small map of the whole way. It
// keeps a copy of the picture and has no access to the camera. The dialog owns the plan.
class PolarProjection final : public QWidget
{
public:
    PolarProjection(const PolarPlan& plan, QWidget* parent);
    void setField(const PolarCapture& capture, PolarCorrection correction, bool directions);
    // The lines are no longer true. The picture stays, so that the window keeps its shape.
    void hideDirections();
    [[nodiscard]] bool showsDirections() const { return path_.has_value(); }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    class View;
    void select(QPointF near);
    void explain();
    const PolarPlan& plan_;
    PolarSample shot_{};
    PolarCorrection correction_{};
    std::vector<QPointF> stars_;
    QImage image_;
    QRectF frame_;
    QPointF star_;
    std::optional<PolarPath> path_;
    QLabel *meaning_, *whole_;
    View *picture_, *map_;
};
