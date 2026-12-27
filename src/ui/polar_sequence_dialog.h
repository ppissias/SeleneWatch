#pragma once

#include "session/polar_sequence.h"
#include "ui/polar_alignment_dialog.h"
#include <QtWidgets/QDialog>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;

// One run on the live connection in Guiding. The dedicated EQMOD simulator
// path has no button: only the automated tests open it. The owner keeps the
// callbacks alive through exec(). The guide thread owns the driver. Only
// the live capture path may return an adjustment result.
class PolarSequenceDialog final : public QDialog
{
public:
    PolarSequenceDialog(PolarPlan plan, Guider& guider, Guider::MountFactory simulator,
        std::function<QString()> unavailable, QWidget* parent = nullptr,
        std::optional<PolarAlignmentDialog::Input> live = {},
        std::optional<MountPointing> verifiedHome = {});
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
    void release();
    void record(const QString& text);
    void describe(const MountPointing& p);
    // The solved centre, its distance from where the mount pointed, and a thumbnail.
    void checkHomeAgain(bool forgetHome);
    void showResult(size_t index, const PolarSample& sample, StarPosition expected, const QImage& image);
    const PolarPlan plan_;
    Guider& guider_;
    Guider::MountFactory simulator_;
    std::function<QString()> unavailable_;
    std::optional<PolarAlignmentDialog::Input> live_;
    PolarCapture capture_;
    bool capturing_ = false, cancelCapture_ = false;
    QString failure_;
    std::optional<PolarSequence> run_;
    std::optional<PolarSequence::State> last_;
    std::future<QString> link_;
    std::future<MountPointing> reading_;
    std::optional<SetupPrediction> prediction_;
    std::optional<MountPointing> goodHome_;
    bool discardReading_ = false, loggedHome_ = false, loggedDrift_ = false, predicted_ = false;
    std::uint64_t connection_ = 0;
    bool closing_ = false, releasing_ = false, ready_ = false, done_ = false;
    std::chrono::steady_clock::time_point nextRead_{}, exposure_{};
    QLabel *status_, *position_, *tracking_, *clock_, *banner_, *steps_;
    std::vector<QLabel*> rows_, thumbs_, results_;
    QPlainTextEdit* log_;
    QPushButton *action_, *stop_, *back_;
    QCheckBox *confirm_, *each_, *miss_;
    QCheckBox* blindRetry_ = nullptr;
    QPushButton* recheck_ = nullptr;
    QPushButton* prepare_ = nullptr; // Practice only.
    QCheckBox* homeConfirm_ = nullptr;
    QTimer* timer_;
};
