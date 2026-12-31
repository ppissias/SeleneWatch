#pragma once

#include "ui/plate_solve_dialog.h"
#include "ui/polar_camera_box.h"

#include <vector>

class QSpinBox;
class PolarProjection;

// The adjustment after a completed automatic run. It keeps taking and
// solving fresh images of the last view while the observer turns the
// altitude and azimuth knobs. If the run ended with a rough error, the whole
// tripod is turned instead, and Measure again leads to the knobs
// (Feature-125). The owner checks the original Preview and
// provides one blocking capture on the GUI thread. The projection keeps a
// reduced display copy. There is no mount command interface.
class PolarAlignmentDialog final : public QDialog
{
public:
    // done() result when the observer asked for a fresh measurement run.
    static constexpr int kMeasureAgain = 2;
    // The setup owner keeps these callbacks alive until exec() returns.
    // Feature-124: what only practice has, with a mount simulator and drawn stars.
    struct Simulation
    {
        std::function<void(double upArcmin, double eastArcmin)> turnKnobs;
        std::function<void(bool)> hideStars;
        std::function<void()> toPoleHome;
        std::function<QString()> homeProblem; // Why that failed.
    };
    struct Input
    {
        std::function<QString()> unavailable;
        std::function<void(PolarCapture&)> capture;
        std::function<void()> discardCalibration;
        std::function<std::chrono::system_clock::time_point()> utc = std::chrono::system_clock::now;
        std::function<std::chrono::steady_clock::time_point()> steady = std::chrono::steady_clock::now;
        std::optional<Simulation> simulation = {};
        std::optional<PolarCameraBox::Camera> camera = {};
    };
    // samples: the accepted views of the run; lastCapture: the capture of the final view.
    PolarAlignmentDialog(PolarPlan plan, Input input, std::vector<PolarSample> samples,
        const PolarCapture& lastCapture, QWidget* parent);
    void reject() override;

private:
    void updateStep();
    void refresh();
    void pauseFeedback();
    void showCorrection(PolarCorrection error);
    void showRough(PolarCorrection error);
    void fitContents();
    [[nodiscard]] QWidget* makeKnobs();
    PolarPlan plan_;
    Input input_;
    std::vector<PolarSample> samples_;
    const size_t runViews_; // Of samples_. One more is the latest image after the run.
    const PolarReport run_;
    const bool rough_;
    bool roughDone_ = false;
    std::optional<PolarCorrection> initial_, last_;
    double altitudeSign_ = 0, azimuthSign_ = 0;
    int settled_ = 0;
    QTimer* refresh_;
    QSpinBox* tolerance_;
    PolarProjection* projection_;
    QLabel *banner_, *steps_, *total_, *knobs_, *summary_;
    QLabel *step_, *target_, *history_, *status_, *feedback_, *details_, *age_;
    QPushButton *solve_, *again_;
    PolarCameraBox* camera_ = nullptr;
    bool busy_ = false, stale_ = false;
    bool continuous_ = false, closing_ = false, restart_ = false;
    bool exposureUnknown_ = false, measureAgain_ = false;
    std::chrono::steady_clock::time_point knobTurned_{};
    QString error_;
};
