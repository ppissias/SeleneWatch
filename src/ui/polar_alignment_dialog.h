#pragma once

#include "ui/plate_solve_dialog.h"
#include "mounts/mount.h"

#include <vector>

class QSpinBox;
class PolarProjection;

// Manual measurement or adjustment after a supervised live sequence.
// The owner checks the original Preview
// and provides one blocking capture on the GUI thread. The projection
// keeps a reduced display copy. There is no mount command interface.
class PolarAlignmentDialog final : public QDialog
{
public:
    // The setup owner keeps these callbacks alive until exec() returns.
    struct Input
    {
        std::function<QString()> unavailable;
        std::function<void(PolarCapture&)> capture;
        std::function<void()> discardCalibration;
        // Optional read-only access via the existing guider connection.
        QString mountName;
        std::function<std::future<MountPointing>()> pointing;
        std::function<QString()> watchProblem;
        std::function<std::chrono::system_clock::time_point()> utc = std::chrono::system_clock::now;
        std::function<std::chrono::steady_clock::time_point()> steady = std::chrono::steady_clock::now;
    };
    PolarAlignmentDialog(PolarPlan plan, Input input, QWidget* parent);
    void beginAdjustment(const std::vector<PolarSample>& samples, const PolarCapture& last);
    void reject() override;

private:
    void updateStep();
    void measure(bool settledTurn);
    void watchTurn();
    void reset();
    void verifyElsewhere();
    void pauseFeedback();
    void showCorrection(PolarCorrection error);
    PolarPlan plan_;
    Input input_;
    std::vector<PolarSample> samples_;
    std::optional<double> previousError_;
    std::optional<PolarCorrection> initial_, last_;
    double altitudeSign_ = 0, azimuthSign_ = 0;
    int settled_ = 0;
    QTimer* refresh_;
    QSpinBox* tolerance_;
    QLabel* age_;
    PolarProjection* projection_;
    QLabel *step_, *target_, *history_, *status_, *feedback_, *details_;
    QCheckBox *confirm_, *nearby_;
    QPushButton *solve_, *reset_, *watch_, *different_;
    bool busy_ = false, stale_ = false;
    bool continuous_ = false, closing_ = false, restart_ = false;
    bool exposureUnknown_ = false;
    bool adjustmentOnly_ = false;
    QString error_;
};
