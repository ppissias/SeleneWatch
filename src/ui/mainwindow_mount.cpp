// What moves the telescope from the main window, apart from guiding: the entries of the
// polar alignment and of Go to… (Features 129 and 143), and the conditions they share.

#include "ui/mainwindow.h"
#include "ui/occultation_watch.h"

#include "ui/cameras/camera_family_panel.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/guiding_panel.h"
#include "ui/goto_dialog.h"
#include "ui/plate_solve_settings_dialog.h"

#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QToolButton>

#include <utility>

namespace {

// A crescent inside the corners of a camera's field.
QIcon goToMark()
{
    QPixmap mark(64, 64);
    mark.fill(Qt::transparent);
    QPainter pen(&mark);
    pen.setRenderHint(QPainter::Antialiasing);
    const bool red = currentUiTheme() == UiTheme::NightRed;
    QPainterPath disk, shade;
    disk.addEllipse(15, 15, 34, 34);
    shade.addEllipse(25, 11, 34, 34);
    pen.fillPath(disk.subtracted(shade), QColor(red ? "#ff8176" : "#ffbc57"));
    pen.setPen(QPen(QColor(red ? "#e45a50" : "#55bfcf"), 5));
    for (int i = 0; i < 4; ++i)
    {
        pen.drawPolyline(QPolygonF{{4, 18}, {4, 4}, {18, 4}});
        pen.translate(32, 32);
        pen.rotate(90);
        pen.translate(-32, -32);
    }
    return QIcon(mark);
}

} // namespace

void MainWindow::updateMountTools()
{
    if (!toolPolarButton_ || !polarAction_ || !toolGoToButton_ || !goToAction_) return; // The window is still being built.
    const bool practice = polarPractice();
    const auto offer = [](QToolButton* button, QAction* action, bool enabled, const QString& tip) {
        button->setToolTip(tip);
        button->setWhatsThis(tip);
        button->setEnabled(enabled);
        action->setToolTip(tip);
        action->setWhatsThis(tip);
        action->setEnabled(enabled);
    };
    const QString how = kPolarSimulationEnabled && testingTools_ && !practice
        ? " To practise it, choose the simulated camera with Picture: Stars, and under Guiding a simulator of ASCOM or EQMOD." : "";
    offer(toolPolarButton_, polarAction_, kPolarAlignmentEnabled || practice,
        (practice ? "Practise the polar alignment with the simulated stars and the mount simulator. No real mount moves."
            : kPolarAlignmentEnabled ? "Polar alignment assistant: check the camera, plate solver and mount, mark obstructions, "
              "plan three views and turn the knobs until the mount's axis points at the pole."
            : kPolarAlignmentDisabledTip) + how);
    offer(toolGoToButton_, goToAction_, kGoToEnabled || practice,
        (practice ? "Practise a slew to the Moon, a planet or a star with the simulated stars and the mount simulator. No real mount moves."
            : kGoToEnabled ? "Go to the Moon, Jupiter, Saturn, Uranus or Neptune, or to the star of an occultation: solves the stars where the telescope looks now, tells the mount, "
              "and after your approval slews and corrects. Needs Preview, a plate solver and an equatorial ASCOM mount."
            : kGoToDisabledTip) + how);
}

void MainWindow::updateMountMarks()
{
    if (toolGoToButton_) toolGoToButton_->setIcon(goToMark());
    if (goToAction_) goToAction_->setIcon(goToMark());
}

MainWindow::MountRun MainWindow::mountRun(bool simulated, bool enabled) const
{
    return {session_->runId(), activeCamera(), plateSolveSettings_, session_->guider().status().guide, site_,
        latestFrame_ ? QSize(latestFrame_->width, latestFrame_->height) : QSize{}, simulated, enabled};
}

QString MainWindow::mountRunProblem(const MountRun& run, bool moving) const
{
    if (!run.camera || !latestFrame_ || session_->runId() != run.run || activeCamera() != run.camera)
        return "Close this window, start Preview with a live camera and open it again.";
    // Drawn stars never move a real mount, and no real mount goes by them.
    if (run.simulated ? !polarPractice() : !run.enabled)
        return "The simulation needs the testing tools, the simulated camera with the stars, and a simulator of ASCOM or EQMOD under Guiding.";
    const GuideStatus now = session_->guider().status().guide;
    if (run.simulated && !now.mountIsSimulator) return "The connected mount is not a simulator of ASCOM or EQMOD. The simulation moves nothing else.";
    if (startWhenRead_ || session_->recordingStartPending() || mountStartBlocked() || !session_->finishingWork().isEmpty()
        || run.solver != plateSolveSettings_)
        return "Check solver settings and finish pending session work before starting again.";
    if (session_->schedule()) return "Cancel the scheduled recording first.";
    if (!session_->cameraSettingsEditable()) return "Stop recording or monitoring and use live camera Preview.";
    if (latestFrame_->testSource != run.simulated || latestFrame_->replayed || !latestFrame_->timestampKnown
        || latestFrame_->fallbackTiming || latestFrame_->blip || session_->blipBusy())
        return "Use live Preview with UTC timestamps and no test flashes.";
    if (run.site != site_ || QSize(latestFrame_->width, latestFrame_->height) != run.frame)
        return "Your place or the size of the frames changed. Close this window and start again.";
    if ((run.solver.useWatney ? run.solver.watney : run.solver.astap).isEmpty()
        && (!run.solver.fallback || (run.solver.astap.isEmpty() && run.solver.watney.isEmpty())))
        return "Choose a solver in Settings → Configure plate solving.";
    if (!run.guide.liveConnection || now.liveConnection != run.guide.liveConnection)
        return "Connect an ASCOM equatorial mount in Guiding, then open this window again.";
    if (now.mode != GuideMode::Idle || now.pulseInFlight || now.mountNotResponding)
        return "Wait for guiding, calibration and guide pulses to stop.";
    if (now.mountConnected != run.guide.mountConnected || now.mountName != run.guide.mountName)
        return "The connection of the mount changed. Close this window and start again.";
    if (now.mountConnected)
    {
        if (!now.mount.connected || !now.mountError.empty()) return "Check the connection of the mount and open this window again.";
        if (now.mount.altAzimuth) return "This needs an equatorial mount.";
        if (now.mount.parked) return "The mount is parked. Check the surroundings before unparking at the controller.";
        if (now.mount.pulseGuiding) return "Wait for the guide pulse to finish.";
        if (now.mount.slewing) return moving ? QString{} : "Wait for the mount to stop moving and settle.";
        if (!now.mount.tracking) return "Start sidereal tracking at the mount controller.";
    }
    return {};
}

bool MainWindow::solverReady(const MountRun& run) const
{
    const auto installed = [&](bool watney) {
        const auto files = inspectSolver(watney ? run.solver.watney : run.solver.astap, watney);
        return files.executable && (files.database || (testedSettings_ && *testedSettings_ == run.solver && testedRun_ == run.run && testPassed_));
    };
    return installed(run.solver.useWatney) || (run.solver.fallback && installed(!run.solver.useWatney));
}

PolarAlignmentDialog::Input MainWindow::mountRunInput(const MountRun& run)
{
    PolarAlignmentDialog::Input input;
    input.unavailable = [this, run] { return mountRunProblem(run, false); };
    input.capture = [this, solver = run.solver](PolarCapture& capture) { solvePreview(solver, mountDialog_, &capture); };
    input.discardCalibration = [this] { session_->guider().discardForSlews(); };
    if (run.camera) input.camera = PolarCameraBox::Camera{run.camera->controls(), [this] { return !cameraAnswer_.hasExpired(); }};
    if (run.simulated)
        input.simulation = PolarAlignmentDialog::Simulation{
            [this](double up, double east) { simulatedCamera_->turnKnobs(up, east); },
            [this](bool hidden) { simulatedCamera_->sky().hideStars(hidden); }, [this] { simulatorToPoleHome(); },
            [this] { return simulatorHomeProblem(); }};
    return input;
}

std::function<QString()> MainWindow::mountRunWatch(const MountRun& run) const
{
    return [this, run, ready = solverReady(run)] {
        const QString problem = mountRunProblem(run, true);
        return !problem.isEmpty() || ready ? problem
            : QString("Configure ASTAP or Watney and its catalogue, or pass a test solve in this Preview.");
    };
}

void MainWindow::openGoTo(bool toStar)
{
    const bool practice = polarPractice();
    if ((!kGoToEnabled && !practice) || mountDialog_ || plateSolve_) return;
    if (!site_.hasPosition())
    {
        QMessageBox::information(this, "Go to…", "Enter your place first, in Settings → Site and instrument…. Where the Moon and the planets stand depends on it.");
        return;
    }
    const MountRun run = mountRun(practice, kGoToEnabled);
    GotoDialog dialog({*site_.latitudeDeg, *site_.longitudeDeg, practice}, session_->guider(), mountRunWatch(run), mountRunInput(run), this);
    if (occultation_->star()) dialog.offerStar(occultationTarget(), toStar);
    mountDialog_ = &dialog;
    dialog.exec();
    mountDialog_ = nullptr;
    // The picture that was solved last shows where the star is, also after a slew to it.
    if (const auto& solved = dialog.lastSolved(); solved && solved->frame && occultation_->star()) markOccultationStar(solved->frame, solved->sample);
}
