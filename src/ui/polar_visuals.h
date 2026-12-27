#pragma once

#include <QtGui/QColor>
#include <QtWidgets/QLabel>

class QPainter;
class QPalette;

// Shared look of the polar alignment windows: one colour per stage of the
// run, the Home → View → Adjust strip and the side view of pole home. The
// "How it works" pictures use the same colours as the live windows.

// What the run is doing now. Each stage has one colour in every window.
enum class PolarStage
{
    Moving,     // slewing to a view or settling (blue)
    Imaging,    // taking an image (amber)
    Solving,    // plate solving (purple)
    Measuring,  // computing the axis or a refresh (teal)
    Adjust,     // turn the knobs (green)
    Attention,  // needs the observer (red)
    Waiting     // checks before the run or between approvals (grey)
};

[[nodiscard]] QColor polarStageColour(PolarStage stage);

// A large rounded label in the stage colour, with white text.
[[nodiscard]] QLabel* makePolarBanner(const char* objectName);
void showPolarStage(QLabel* banner, PolarStage stage, const QString& text);

// Step names in a row. Those before current get a tick, and current is bold.
[[nodiscard]] QString polarStepsText(const QStringList& names, int current);

// Home → View 1 … View n → Adjust. Steps before current get a tick;
// current is 0 for Home, 1..views for a view and views+1 for Adjust.
[[nodiscard]] QString polarProgressText(int views, int current);

// Side view of pole home: counterweight bar down and the tube along the
// polar axis, raised by the site latitude toward the visible celestial
// pole, drawn to fit area. A drawing only. It reads no mount state.
void drawPoleHome(QPainter& painter, const QRectF& area, double latitude, const QPalette& palette);

// The same drawing as a fixed-size widget for the live checklist.
class PoleHomePicture final : public QWidget
{
public:
    explicit PoleHomePicture(double latitude, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    double latitude_;
};
