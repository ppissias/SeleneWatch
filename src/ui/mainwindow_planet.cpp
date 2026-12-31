// Feature-141: the helper for the two exposures of a planet and its moons. What it asks of
// the camera and of the Time-lapse panel.

#include "ui/mainwindow.h"
#include "ui_mainwindow.h"

#include "ui/cameras/camera_family_panel.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/planet_exposure_dialog.h"
#include "ui/preview_widget.h"
#include "ui/timelapse_panel.h"

void MainWindow::findTheTwoExposures()
{
    if (planetExposure_ || plateSolve_ || mountDialog_) return;
    constexpr int kExposure = 0; // The same in every camera family.
    CameraFamilyPanel* camera = activeCamera();
    CameraSettingsEditor* controls = camera ? camera->controls() : nullptr;
    const uint64_t run = session_->runId();
    PlanetExposureDialog::Input input;
    input.available = [this, camera, run] {
        return session_->runId() == run && activeCamera() == camera && session_->cameraSettingsEditable() && !session_->schedule();
    };
    const auto range = controls ? controls->controlRange(kExposure) : std::nullopt;
    input.ownSeconds = session_->streamInfo().liveExposureSeconds;
    if (!range || !input.available() || !controls->canChange(kExposure) || controls->liveEditPending() || input.ownSeconds <= 0)
    {
        showMessage("Start Preview with a live camera first, without a recording or a planned start.", 6000);
        return;
    }
    input.shortest = range->first / 1e6;
    input.longest = range->second / 1e6;
    const TimelapseSettings settings = timelapsePanel_->settings();
    input.longSeconds = settings.longExposureSeconds;
    input.plan.windowSeconds = settings.longWindowSeconds;
    input.plan.longestExposureSeconds = std::min(TimelapseSettings::kMaxLongExposureSeconds, input.longest);
    input.plan.mostFrames = TimelapseSettings::kMaxFramesCap;
    if (measuredFps_ > 0.1) input.plan.fastestFramesPerSecond = measuredFps_;
    input.tryExposure = [camera](double seconds) { camera->requestExposure(seconds * 1e6); };
    input.setExposure = [controls](double seconds) { controls->setControlValue(kExposure, seconds * 1e6); };
    input.setLongExposure = [this](double seconds) { timelapsePanel_->setLongExposure(seconds); };

    setTimelapseViewMode(TimelapseViewMode::Live);
    PlanetExposureDialog dialog(std::move(input), this);
    dialog.setPicture(ui_->previewWidget->image());
    planetExposure_ = &dialog;
    dialog.exec();
    planetExposure_ = nullptr;
    if (dialog.previewEnded()) showMessage("Preview ended, so the window for the two exposures was closed.", 6000);
}
