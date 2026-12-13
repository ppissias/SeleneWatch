#pragma once

#include "mounts/polar_turn.h"
#include "sky/polar_alignment.h"

#include <QtWidgets/QDialog>

class QLabel;
class QCheckBox;
class QPlainTextEdit;
class QPushButton;
class QTimer;

// Accelerated desktop rehearsal on a fixed plan. No driver, camera,
// session or observer settings. The clock advances only on timer ticks.
class PolarRehearsalDialog final : public QDialog
{
public:
    PolarRehearsalDialog(PolarPlan plan, std::chrono::system_clock::time_point start, QWidget* parent);
    void reject() override;
private:
    void advance();
    void startTurn();
    void stop();
    void record(const QString& message);
    PolarPlan plan_;
    std::chrono::system_clock::time_point start_;
    std::chrono::seconds elapsed_{};
    std::vector<PolarSample> samples_;
    std::optional<PolarTurn> turn_;
    QPlainTextEdit* log_;
    QLabel* state_;
    QPushButton *stop_, *approve_;
    QCheckBox *home_, *ask_;
    QTimer* timer_;
    int tick_ = 0;
    bool leavingHome_ = false, waiting_ = false;
};
