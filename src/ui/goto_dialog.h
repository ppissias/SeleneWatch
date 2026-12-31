#pragma once

#include "session/goto_run.h"
#include "ui/polar_alignment_dialog.h"
#include "ui/polar_visuals.h"

#include <QtWidgets/QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;

// Features 129, 143 and 144, Go to…: solves the stars, warns, and after one approval slews to the
// Moon, a planet or the chosen star and corrects, with STOP in reach the whole time. Modal, as the windows of a polar alignment: a click in the
// main window could end the slew. The owner keeps the callbacks alive through exec().
class GotoDialog final : public QDialog
{
public:
    // unavailable also allows a mount that moves; live.unavailable asks for standstill.
    GotoDialog(TargetSite site, Guider& guider, std::function<QString()> unavailable,
        PolarAlignmentDialog::Input live, QWidget* parent = nullptr);
    // One more target, for an occultation. It is chosen when wanted.
    void offerStar(const GotoTarget& star, bool wanted);
    // The last picture whose stars were solved. Empty after a slew that followed it.
    struct Solved
    {
        FramePtr frame;
        PolarSample sample;
    };
    [[nodiscard]] const std::optional<Solved>& lastSolved() const { return solved_; }
    // While the telescope moves, this stops it first and closes afterwards.
    void reject() override;

private:
    void act();
    void stop();
    void poll();
    void capture();
    void tell(PolarStage stage, const QString& headline, const QString& text);
    void showPlan();
    void showSides();
    [[nodiscard]] GotoTarget chosen() const;
    [[nodiscard]] QString syncText() const;
    [[nodiscard]] QString confirmText() const;
    void record(const QString& text);

    const TargetSite site_;
    Guider& guider_;
    std::function<QString()> unavailable_;
    PolarAlignmentDialog::Input live_;
    const std::uint64_t connection_;
    GotoRun run_;
    GotoTarget star_; // Offered when it has a name.
    std::optional<Solved> solved_;
    GotoRun::State last_ = GotoRun::State::Unknown; // Shown last. Another one than at the start.
    bool capturing_ = false, cancelCapture_ = false, closing_ = false;
    bool stopPressed_ = false; // While nothing ran.
    QString blocked_; // Why nothing can start or go on at present.
    bool exposureLost_ = false; // Only a new window can clear this.
    QComboBox* target_;
    QLabel *banner_, *steps_, *where_, *mount_, *off_, *sync_, *way_, *side_, *status_;
    QCheckBox* confirm_;
    PolarCameraBox* camera_ = nullptr;
    QPlainTextEdit* log_;
    QPushButton *action_, *stop_, *close_, *prepare_ = nullptr;
    QTimer* timer_;
};
