#pragma once

#include "session/polar_sequence.h"
#include <QtWidgets/QDialog>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;

// One desktop run on a dedicated simulator connection. The owner keeps
// the guider and availability check alive through exec(). All polling and
// synthetic exposures run on the GUI thread. Driver calls stay in Guiding.
class PolarSequenceDialog final : public QDialog
{
public:
    PolarSequenceDialog(PolarPlan plan, Guider& guider, Guider::MountFactory simulator,
        std::function<QString()> unavailable, QWidget* parent = nullptr);
    void reject() override;

private:
    void advance();
    void poll();
    void preflight(const GuideStatus& guide);
    void updateRun(const GuideStatus& guide);
    void stop();
    void finish(QString text, bool unknown = false);
    void release();
    void record(const QString& text);
    void describe(const MountPointing& p);
    const PolarPlan plan_;
    Guider& guider_;
    Guider::MountFactory simulator_;
    std::function<QString()> unavailable_;
    std::optional<PolarSequence> run_;
    std::optional<PolarSequence::State> last_;
    std::future<QString> link_;
    std::future<MountPointing> reading_;
    std::uint64_t connection_ = 0;
    bool closing_ = false, releasing_ = false, ready_ = false, done_ = false;
    std::chrono::steady_clock::time_point nextRead_{}, exposure_{};
    QLabel *status_, *position_, *tracking_, *clock_;
    std::vector<QLabel*> rows_;
    QPlainTextEdit* log_;
    QPushButton *action_, *stop_, *back_;
    QCheckBox *confirm_, *each_, *miss_;
    QTimer* timer_;
};
