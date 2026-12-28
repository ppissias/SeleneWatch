#pragma once

#include "session/moon_slew.h"
#include "ui/polar_alignment_dialog.h"
#include "ui/polar_visuals.h"

#include <QtWidgets/QDialog>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;

// Feature-129, Go to the Moon: solves the stars, warns, and slews after an approval, with
// STOP in reach the whole time. Modal, as the windows of a polar alignment: a click in the
// main window could end the slew. The owner keeps the callbacks alive through exec().
class MoonSlewDialog final : public QDialog
{
public:
    // unavailable also allows a mount that moves; live.unavailable asks for standstill.
    MoonSlewDialog(MoonPlace place, Guider& guider, std::function<QString()> unavailable,
        PolarAlignmentDialog::Input live, QWidget* parent = nullptr);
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
    [[nodiscard]] bool onTheMoon() const; // By the last solve.
    void record(const QString& text);

    const MoonPlace place_;
    Guider& guider_;
    std::function<QString()> unavailable_;
    PolarAlignmentDialog::Input live_;
    const std::uint64_t connection_;
    MoonSlew run_;
    MoonSlew::State last_ = MoonSlew::State::Unknown; // Shown last. Another one than at the start.
    bool capturing_ = false, cancelCapture_ = false, closing_ = false;
    bool stopPressed_ = false; // While nothing ran.
    QString ended_; // A reason that only a new window can clear.
    QLabel *banner_, *steps_, *moon_, *mount_, *off_, *way_, *side_, *status_;
    QCheckBox* confirm_;
    PolarCameraBox* camera_ = nullptr;
    QPlainTextEdit* log_;
    QPushButton *action_, *stop_, *close_, *prepare_ = nullptr;
    QTimer* timer_;
};
