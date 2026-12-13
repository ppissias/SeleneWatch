#pragma once

#include "sky/plate_solve.h"

#include <QtCore/QDeadlineTimer>
#include <QtWidgets/QDialog>
#include <functional>
#include <future>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;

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
    };
    PlateSolveDialog(Input input, QWidget* parent);
    ~PlateSolveDialog() override;
    void readback(double seconds);
    void preview(const FramePtr& frame, bool settling);
    void reject() override;

private:
    void start();
    void poll();
    void request(double seconds);
    void finish(QString text);
    void ready();
    void saveOptions();
    Input input_;
    SolveOptions options_;
    ExposureTrial trial_;
    QComboBox* solver_;
    QLineEdit* path_;
    QDoubleSpinBox *height_, *limit_, *ra_, *dec_;
    QCheckBox *automatic_, *nearby_, *full_;
    QLabel *progress_, *result_;
    QPushButton *solve_, *browse_;
    QTimer* timer_;
    QString paths_[2];
    QString frameText_;
    std::future<SolveResult> work_;
    std::atomic_bool cancel_{false};
    QDeadlineTimer deadline_;
    double expected_ = 0;
    bool changed_ = false, restoring_ = false, waitingReadback_ = false;
};
