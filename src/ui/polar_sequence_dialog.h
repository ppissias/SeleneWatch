#pragma once

#include "session/polar_sequence.h"
#include "ui/polar_alignment_dialog.h"
#include <QtWidgets/QDialog>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;

// One run on the live connection in Guiding, with a real mount or for practice
// with a telescope simulator (PolarPlan::simulated). The owner keeps the
// callbacks alive through exec(). The guide thread owns the driver.
class PolarSequenceDialog final : public QDialog
{
public:
    // unavailable also allows a mount that moves; live.unavailable asks for standstill.
    PolarSequenceDialog(PolarPlan plan, Guider& guider, std::function<QString()> unavailable,
        PolarAlignmentDialog::Input live, std::optional<MountPointing> verifiedHome = {}, QWidget* parent = nullptr);
    void reject() override;
    [[nodiscard]] bool completed() const;
    [[nodiscard]] const std::vector<PolarSample>& samples() const { return run_->samples(); }
    [[nodiscard]] const PolarCapture& lastCapture() const { return capture_; }

private:
    void advance();
    void poll();
    void preflight(const GuideStatus& guide);
    void updateRun(const GuideStatus& guide);
    void captureLive();
    void stop();
    void finish(QString text, bool unknown = false);
    void record(const QString& text);
    void describe(const MountPointing& p);
    // The solved centre, its distance from where the mount pointed, and a thumbnail.
    void checkHomeAgain(bool forgetHome);
    void showResult(size_t index, const PolarSample& sample, StarPosition expected, const QImage& image);
    const PolarPlan plan_;
    Guider& guider_;
    std::function<QString()> unavailable_;
    PolarAlignmentDialog::Input live_;
    PolarCapture capture_;
    bool capturing_ = false, cancelCapture_ = false;
    QString failure_;
    std::optional<PolarSequence> run_;
    std::optional<PolarSequence::State> last_;
    std::future<MountPointing> reading_;
    std::optional<SetupPrediction> prediction_;
    std::optional<MountPointing> goodHome_;
    bool discardReading_ = false, loggedHome_ = false, loggedDrift_ = false, predicted_ = false;
    const std::uint64_t connection_;
    bool closing_ = false, ready_ = false, done_ = false;
    std::chrono::steady_clock::time_point nextRead_{};
    QLabel *status_, *position_, *tracking_, *clock_, *banner_, *steps_;
    std::vector<QLabel*> rows_, thumbs_, results_;
    QPlainTextEdit* log_;
    QPushButton *action_, *stop_, *back_;
    QCheckBox *confirm_, *homeConfirm_;
    QPushButton* recheck_;
    QList<QWidget*> checklist_; // Only before the run. Then the views need the room.
    QPushButton* prepare_ = nullptr; // Practice only.
    QCheckBox* miss_ = nullptr;      // Practice only.
    PolarCameraBox* camera_ = nullptr;
    QTimer* timer_;
};
