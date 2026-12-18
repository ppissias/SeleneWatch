#pragma once

#include <QtCore/QRectF>
#include <QtWidgets/QWidget>

// Feature-89: timeline bar for the SER recording viewer. Draws the recording's
// frames as a horizontal track with the selected GIF frame range shaded, two
// draggable range handles, and the current playback position. Clicking or
// dragging on the track seeks; dragging a handle changes the range start or
// end. All frame numbers are zero-based positions.
class ClipTimeline final : public QWidget
{
    Q_OBJECT
public:
    explicit ClipTimeline(QWidget* parent = nullptr);
    [[nodiscard]] QSize sizeHint() const override { return {420, 38}; }

    void setFrameCount(int count);
    [[nodiscard]] int frameCount() const { return frameCount_; }
    void setCurrent(int frame);
    [[nodiscard]] int current() const { return current_; }
    void setRange(int first, int last);
    [[nodiscard]] int rangeStart() const { return rangeFirst_; }
    [[nodiscard]] int rangeEnd() const { return rangeLast_; }
    // Track area inside the widget, in widget coordinates.
    [[nodiscard]] QRectF timelineRect() const;

signals:
    void currentChanged(int frame);
    void rangeChanged(int first, int last);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    enum class Drag { None, Current, Start, End };
    [[nodiscard]] double xForFrame(int frame) const;
    [[nodiscard]] int frameAtX(double x) const;
    void dragTo(double x);

    int frameCount_{0};
    int current_{0};
    int rangeFirst_{0};
    int rangeLast_{-1};
    Drag drag_{Drag::None};
};
