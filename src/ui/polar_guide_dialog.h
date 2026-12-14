#pragma once

#include <QtWidgets/QDialog>

class QLabel;
class QPushButton;
class QTimer;
class PolarGuidePicture;

// "How it works": the automatic polar alignment in five pictures, from pole
// home to the knob adjustment. Back, Next and Play step through them. A
// drawing only. It reads no equipment and changes no plan.
class PolarGuideDialog final : public QDialog
{
public:
    explicit PolarGuideDialog(double latitude, QWidget* parent = nullptr);
    static constexpr int kSteps = 5;
    [[nodiscard]] int step() const { return step_; }

private:
    void showStep(int step);
    void tick();
    PolarGuidePicture* picture_;
    QLabel *heading_, *text_, *counter_;
    QPushButton *back_, *next_, *play_;
    QTimer* timer_;
    int step_ = 0;
    int hold_ = 0;
    bool north_;
};
