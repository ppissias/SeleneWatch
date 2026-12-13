#pragma once

#include "mounts/mount.h"
#include "sky/polar_alignment.h"

#include <QtWidgets/QDialog>

class QLabel;
class QCheckBox;
class QPlainTextEdit;
class QPushButton;
class QTimer;

// Compare fresh driver readings to one planned RA-only turn. UI thread,
// angles in degrees. Relative RA needs no conversion to an absolute epoch.
class PolarTurn
{
public:
    using Time = std::chrono::steady_clock::time_point;
    PolarTurn(MountPointing origin, double step, Time start);
    [[nodiscard]] QString observe(const MountPointing& current, Time now);
    [[nodiscard]] bool settled() const { return settled_; }
    [[nodiscard]] double progress() const { return progress_; }
private:
    MountPointing origin_;
    double step_, progress_ = 0, arrivalAngle_ = 0;
    Time start_, last_;
    std::optional<Time> arrived_;
    bool settled_ = false;
};

// Validate site and UTC before trusting a read-only mount snapshot.
[[nodiscard]] QString pointingProblem(const MountPointing& mount, double latitude,
    double longitude, std::chrono::system_clock::time_point utc);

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
