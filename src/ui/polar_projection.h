#pragma once

#include "ui/plate_solve_dialog.h"

// A display-only copy of one solved frame and its candidate peaks. No
// access to live camera data between solves. The dialog owns the plan.
class PolarProjection final : public QWidget
{
public:
    PolarProjection(const PolarPlan& plan, QWidget* parent);
    QSize sizeHint() const override { return {480,180}; }
    void setField(const PolarCapture& capture, PolarCorrection correction);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* event) override;
private:
    void select(QPointF near);
    const PolarPlan& plan_;
    PolarSample shot_{};
    PolarCorrection correction_{};
    std::vector<QPointF> stars_;
    QImage image_;
    QRectF frame_, displayed_;
    QPointF star_;
    std::optional<PolarPath> path_;
};
