// Measure → Focus (Feature-147). The window says when the lens can be focused, gives the
// frames to FocusRun and shows what it says, in the tab and on the preview.

#include "ui/mainwindow.h"
#include "ui_mainwindow.h"
#include "ui/focus_run.h"
#include "ui/focus_tab.h"
#include "ui/detection_panel.h"
#include "ui/occultation_dialog.h"
#include "ui/occultation_watch.h"
#include "ui/cameras/camera_family_panel.h"
#include "ui/cameras/camera_settings_editor.h"

#include <QtCore/QTimer>
#include <QtWidgets/QDialog>

#include <algorithm>

void MainWindow::setupLensFocus()
{
    focusRun_ = new FocusRun(*session_, this);
    setupFocusMeter();
    // The answers stop when the frames do; the tab must say so.
    focusTimer_ = new QTimer(this);
    focusTimer_->setInterval(250);
    connect(focusTimer_, &QTimer::timeout, this, &MainWindow::updateLensFocus);
    connect(focusRun_, &FocusRun::changed, this, &MainWindow::showLensFocus);
    FocusTab* tab = measurePanel_->focusTab();
    connect(tab, &FocusTab::findRequested, this, [this] {
        if (lensFocusProblem().isEmpty() && !cameraBusy()) focusRun_->find(exposureRange(), detectionPanel_->settings().mask);
    });
    connect(tab, &FocusTab::doneRequested, this, [this] { measureWindow_->close(); });
    connect(ui_->previewWidget, &PreviewWidget::pointClicked, this, [this](QPoint place, int reach) {
        if (meter_.active && meterProblem().isEmpty())
        {
            meter_.stale = true;
            meter_.readings.click(QPointF(place) + QPointF(0.5, 0.5), reach);
            return;
        }
        if (!lensFocusOpen() || !lensFocusProblem().isEmpty() || cameraBusy()) return;
        focusRun_->choose(QPointF(place) + QPointF(0.5, 0.5), std::max(reach, 6), exposureRange());
    });
}

bool MainWindow::lensFocusOpen() const
{
    return measureWindow_ && measureWindow_->isVisible() && measurePanel_->tab() == MeasurePanel::Tab::Focus;
}

// The observer's own change has not reached the camera yet.
bool MainWindow::cameraBusy() const
{
    const CameraFamilyPanel* camera = activeCamera();
    return camera && (camera->controls()->liveEditPending() || !cameraAnswer_.hasExpired());
}

std::optional<std::pair<double, double>> MainWindow::exposureRange() const
{
    const CameraFamilyPanel* camera = activeCamera();
    const auto range = camera && camera->controls()->canChange(0) ? camera->controls()->controlRange(0) : std::nullopt;
    if (!range) return {};
    return std::pair(std::max(1e-6, range->first / 1e6), range->second / 1e6);
}

QString MainWindow::lensFocusProblem() const
{
    if (!session_->isRunning() || !latestFrame_) return "Start Preview first.";
    if (session_->sourceFinished()) return "The recording has ended. Start it again.";
    if (session_->mode() != Session::Mode::Preview || session_->modeChangePending()) return "Focus the lens in Preview. Stop monitoring first.";
    if (session_->recordingStatus().active || session_->recordingStartPending()) return "Stop the recording first.";
    if (session_->schedule()) return "A recording is planned. Cancel it first.";
    if (plateSolve_ || mountDialog_) return "Finish the star-field setup first.";
    if (occultation_->locked() || (occultationDialog_ && occultationDialog_->isVisible())) return "Close the window of the occultation first.";
    if (session_->autoTuneBusy()) return "Wait until the noise level is measured.";
    return {};
}

void MainWindow::updateLensFocus()
{
    if (!focusRun_ || !occultation_) return;
    const bool telescope = workspace_ == Workspace::Flashes || workspace_ == Workspace::Shadows || workspace_ == Workspace::TimeLapse;
    measurePanel_->setFocusOffered(workspace_ == Workspace::Sky, telescope);
    const bool open = lensFocusOpen();
    if (open && !focusTimer_->isActive()) focusTimer_->start();
    if (focusRun_->active() && (!open || !lensFocusProblem().isEmpty())) focusRun_->stop();
    updateFocusMeter();
    ui_->previewWidget->setPointEditing(meter_.active || (open && lensFocusProblem().isEmpty()));
    if (!open && focusTimer_->isActive())
    {
        focusTimer_->stop();
        // Whoever set it: a meteor watch needs short ones.
        if (const double own = session_->observersExposure(); watch_ == Watch::Sky && session_->isRunning() && own > 0.0401)
            showMessage(QString("The exposure is %1 ms. For meteors, set 40 ms or less before you start monitoring.").arg(1000 * own, 0, 'g', 3), 10000);
    }
    if (open) showLensFocus();
}

void MainWindow::showLensFocus()
{
    FocusTab::State state;
    state.problem = lensFocusProblem();
    state.active = focusRun_->active();
    state.cameraBusy = cameraBusy();
    state.run = focusRun_->view();
    if (session_->isRunning() && activeCamera())
    {
        state.exposure = session_->streamInfo().liveExposureSeconds;
        if (session_->exposureBorrowed()) state.own = session_->observersExposure();
    }
    measurePanel_->focusTab()->setState(state);
    showStarMark();
}
