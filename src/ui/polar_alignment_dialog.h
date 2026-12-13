#pragma once

#include "ui/plate_solve_dialog.h"
#include "mounts/mount.h"

#include <vector>

// One manual, desktop-only sequence. The owner checks the original Preview
// and provides a blocking modal capture on the GUI thread. Only solved
// numbers survive a capture. There is no mount command interface.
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

private:
    void updateStep();
    void measure(bool settledTurn);
    void watchTurn();
    void reset();
    PolarPlan plan_;
    Input input_;
    std::vector<PolarSample> samples_;
    std::optional<double> previousError_;
    QLabel *step_, *target_, *history_, *status_, *feedback_, *details_;
    QCheckBox *confirm_, *nearby_;
    QPushButton *solve_, *reset_, *watch_;
    bool busy_ = false, stale_ = false;
    QString error_;
};
