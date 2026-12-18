#pragma once

#include <QtCore/QRectF>
#include <QtWidgets/QWidget>

#include <optional>
#include <utility>
#include <vector>

// Feature-87: plot of the saved time-lapse stack quality scores in time
// order. Kept stacks are filled, dropped stacks are open red, the
// highest-quality stack has a gold ring, manually overridden stacks a small
// diamond, and the stack under inspection an outline. When the absolute
// minimum filter is selected, a draggable horizontal threshold line shows the
// threshold and how many stacks it excludes. Clicking a stack emits
// stackClicked(); dragging the threshold emits thresholdDragged().
class StackQualityPlot final : public QWidget
{
    Q_OBJECT
public:
    explicit StackQualityPlot(QWidget* parent = nullptr);
    [[nodiscard]] QSize sizeHint() const override { return {300, 120}; }

    void setData(const std::vector<double>& qualities, const std::vector<bool>& kept,
        const std::vector<bool>& overridden, int selectedIndex, int bestIndex);
    void setSelectedIndex(int index);
    void setThreshold(double value, bool visible);
    [[nodiscard]] double threshold() const { return threshold_; }
    [[nodiscard]] bool thresholdVisible() const { return showThreshold_; }
    // Plot rectangle inside the widget, in widget coordinates.
    [[nodiscard]] QRectF plotArea() const;

signals:
    void thresholdDragged(double value);
    void stackClicked(int index);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    [[nodiscard]] std::pair<double, double> dataRange() const;
    [[nodiscard]] double valueAtY(double y) const;
    [[nodiscard]] double yForValue(double value) const;
    [[nodiscard]] int indexAtX(double x) const;
    void dragThresholdTo(double y);

    std::vector<double> qualities_;
    std::vector<bool> kept_;
    std::vector<bool> overridden_;
    int selected_{-1};
    int best_{-1};
    double threshold_{0.0};
    bool showThreshold_{false};
    bool draggingThreshold_{false};
    std::optional<int> pressedIndex_;
    std::optional<QPointF> pressPosition_;
};
