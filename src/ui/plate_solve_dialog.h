#pragma once

#include "sky/polar_alignment.h"

#include <QtCore/QDeadlineTimer>
#include <QtWidgets/QDialog>
#include <QtGui/QImage>
#include <functional>
#include <future>

class QCheckBox;
struct PlateSolveSettings;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTimer;

// One automatic capture in the polar-alignment assistant. The result is
// published only after any temporary exposure has been restored.
struct PolarCapture
{
    std::optional<StarPosition> hint;
    // From the hint outwards. A mount up to 15° off can look much farther than that from it.
    double searchDeg = 30;
    std::optional<PolarSample> sample;
    QString message;
    std::function<QString()> unavailable;
    // Continuous feedback stays in the assistant. False requests cancellation.
    std::function<bool(const QString&)> progress;
    bool restorationFailed = false;
    bool cancelled = false;
    bool wantImage = false;
    // Practice solves drawn stars, and only those. A real run never takes them.
    bool simulated = false;
    QImage preview;
    QSize native;
    std::vector<QPointF> stars;
    FramePtr frame; // The one of the sample.
};

// Modal Preview tool. Camera requests stay on the GUI thread. One async
// worker at a time holds a settled frame until its temporary FITS is ready.
class PlateSolveDialog final : public QDialog
{
public:
    // The owner checks that this Preview still owns the camera. All times
    // are seconds, including the requested temporary exposure.
    struct Input
    {
        double heightDeg = 0;
        QString description;
        ExposureTrial exposure;
        std::function<bool()> available;
        std::function<void(double)> requestExposure;
        PolarCapture* polar = nullptr;
    };
    PlateSolveDialog(Input input, const PlateSolveSettings& settings, QWidget* parent);
    ~PlateSolveDialog() override;
    void run();
    void readback(double seconds);
    void preview(const FramePtr& frame, bool settling);
    void reject() override;
    [[nodiscard]] std::optional<bool> lastTest() const { return lastTest_; }

private:
    void start();
    void poll();
    void request(double seconds);
    void finish(QString text);
    void ready();
    Input input_;
    SolveOptions options_;
    ExposureTrial trial_;
    QDoubleSpinBox *height_, *limit_, *ra_, *dec_;
    QCheckBox *automatic_, *nearby_, *full_;
    QLabel *progress_, *result_;
    QPushButton* solve_;
    QTimer* timer_;
    QString frameText_;
    std::future<SolveResult> work_;
    std::atomic_bool cancel_{false};
    QDeadlineTimer deadline_;
    double expected_ = 0;
    PolarSample sample_{};
    std::chrono::steady_clock::time_point requested_{};
    bool solved_ = false;
    std::optional<bool> lastTest_;
    bool changed_ = false, restoring_ = false, waitingReadback_ = false;
};
