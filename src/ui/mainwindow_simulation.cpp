// Feature-118: the simulated camera in the window. It is offered with the testing
// tools only, and its picture follows the mount that is chosen under Guiding.

#include "ui/mainwindow.h"

#include "display/local_lunar_solver.h"
#include "mounts/ascom_mount.h"
#include "mounts/simulated_mount.h"
#include "simulation/telescope_follower.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/guiding_panel.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtWidgets/QToolButton>

#include <cmath>

void MainWindow::setupSimulatedCamera()
{
    auto sky = std::make_shared<SimulatedSky>(lunarAtlasLocalSolver_);
    simulatedCamera_ = new SimulatedCameraPanel(std::make_shared<SimulatedCameraApi>(sky), site_.apertureMm, site_.focalLengthMm, this);
    addCameraFamily(simulatedCamera_, "Simulated camera", "simulatedCameraDock");
    const auto moveAsSet = [this] {
        const auto mount = simulatedCamera_->mount();
        simulatedPointing_->setMotion(mount.driftRa, mount.driftDec, mount.backlash, SimulatedPointing::Clock::now());
    };
    moveAsSet();
    connect(simulatedCamera_, &SimulatedCameraPanel::mountChanged, this, moveAsSet);
    connect(simulatedCamera_, &SimulatedCameraPanel::centreRequested, this, [this] {
        simulatedPointing_->centre(SimulatedPointing::Clock::now());
        if (telescopeFollower_) telescopeFollower_->centre();
    });
    simulatedMountTimer_ = new QTimer(this);
    simulatedMountTimer_->setInterval(1000);
    connect(simulatedMountTimer_, &QTimer::timeout, this, &MainWindow::followMountInSimulation);
}

// The sky holds the follower too: without this its thread would go on asking the
// simulator while another camera is in use.
void MainWindow::forgetTelescopeSimulator()
{
    simulatedCamera_->sky().setPointing({});
    simulatedCamera_->sky().setStance({});
    telescopeFollower_.reset();
}

// What the picture of the stars shows, or why there are none.
QString MainWindow::starNote() const
{
    if (!site_.latitudeDeg || !site_.longitudeDeg) return "The picture shows sky without stars. They need your place: Settings, Site & instrument.";
    if (const std::string problem = simulatedCamera_->sky().problem(); !problem.empty()) return QString::fromStdString(problem);
    const auto stance = telescopeFollower_->stance();
    if (!stance) return "The picture shows sky without stars until the simulator answers.";
    if (!skyPose(*stance, simulatedCamera_->skySettings().axis, *site_.latitudeDeg, *site_.longitudeDeg, std::chrono::system_clock::now()))
        return QString("%1 points below the horizon: the picture shows no stars.").arg(ascomDriver_);
    QString note = QString("The picture shows the stars where %1 points.").arg(ascomDriver_);
    if (simulatedCamera_->skySettings().axis != AxisError{}) note = QString("%1 stands crooked as set above. The picture shows the stars where the telescope really looks.").arg(ascomDriver_);
    if (const double wrong = std::remainder(stance->longitudeDeg - *site_.longitudeDeg, 360.0); std::abs(wrong) > 0.25)
        note += QString(" Its longitude or its clock differs from yours by %1°, so the right ascension that it shows is wrong by as much.").arg(std::abs(wrong), 0, 'f', 1);
    return note;
}

bool MainWindow::polarPractice() const
{
    return kPolarSimulationEnabled && testingTools_ && selectedCamera() == simulatedCamera_
        && simulatedCamera_->skySettings().picture == SimulatedPicture::Stars
        && guidingPanel_->mountKind() == GuidingPanel::MountKind::Ascom && isAscomSimulator(ascomDriver_.toStdString());
}

void MainWindow::updatePolarEntry()
{
    if (!toolPolarButton_ || !polarAction_) return; // The window is still being built.
    const bool practice = polarPractice();
    QString tip = practice ? "Practise the polar alignment with the simulated stars and the telescope simulator. No real mount moves."
        : kPolarAlignmentEnabled ? "Polar alignment assistant: check the camera, plate solver and mount, mark obstructions, "
          "plan three views and turn the knobs until the mount's axis points at the pole."
        : kPolarAlignmentDisabledTip;
    if (kPolarSimulationEnabled && testingTools_ && !practice)
        tip += " To practise it, choose the simulated camera with Picture: Stars, and under Guiding a telescope simulator of ASCOM or EQMOD.";
    toolPolarButton_->setToolTip(tip);
    toolPolarButton_->setWhatsThis(tip);
    toolPolarButton_->setEnabled(kPolarAlignmentEnabled || practice);
    polarAction_->setToolTip(tip);
    polarAction_->setWhatsThis(tip);
    polarAction_->setEnabled(kPolarAlignmentEnabled || practice);
}

void MainWindow::simulatorToPoleHome()
{
    if (polarPractice() && telescopeFollower_) telescopeFollower_->toPoleHome();
}

QString MainWindow::simulatorHomeProblem() const
{
    return polarPractice() && telescopeFollower_ ? QString::fromStdString(telescopeFollower_->homeProblem()) : QString();
}

// Called when a source is chosen or started, and then every second while it is the
// simulated camera, so that a change of the mount under Guiding is followed as well.
void MainWindow::followMountInSimulation()
{
    updatePolarEntry();
    if (selectedCamera() != simulatedCamera_)
    {
        simulatedMountTimer_->stop();
        forgetTelescopeSimulator();
        return;
    }
    if (!simulatedMountTimer_->isActive()) simulatedMountTimer_->start();
    const bool ascom = guidingPanel_->mountKind() == GuidingPanel::MountKind::Ascom;
    const std::string driver = ascom ? ascomDriver_.toStdString() : std::string();
    SimulatedSky& sky = simulatedCamera_->sky();
    sky.setPlace(site_.latitudeDeg, site_.longitudeDeg);
    const bool stars = sky.settings().picture == SimulatedPicture::Stars;
    if (stars) sky.setCatalogue(QFileInfo(plateSolveSettings_.astap).dir().filesystemAbsolutePath());
    if (!isAscomSimulator(driver))
    {
        forgetTelescopeSimulator();
        if (stars)
        {
            simulatedCamera_->setMountNote("The picture shows sky without stars. For the stars, choose under Guiding a telescope simulator of ASCOM or EQMOD. "
                "The simulated camera never reads a real mount.");
            return;
        }
        if (ascom)
        {
            simulatedCamera_->setMountNote(driver.empty() ? QString("No ASCOM driver is chosen under Guiding: the picture stands still.")
                : QString("%1 is not a simulator that SeleneWatch knows: the picture stands still. The simulated camera never reads a real mount.").arg(ascomDriver_));
            return;
        }
        // East is left when north is up; the simulated mount counts to the right.
        sky.setPointing([pointing = simulatedPointing_] {
            const auto offset = pointing->skyOffset(SimulatedPointing::Clock::now());
            return MoonOffset{-offset.x, offset.y};
        });
        simulatedCamera_->setMountNote("The picture follows the simulated mount of Guiding, once that is connected.");
        return;
    }
    if (!telescopeFollower_ || telescopeFollower_->progId() != driver)
    {
        telescopeFollower_ = std::make_shared<TelescopeFollower>(driver, site_.latitudeDeg, site_.longitudeDeg);
        sky.setPointing([follower = telescopeFollower_] { return follower->offset(); });
        sky.setStance([follower = telescopeFollower_] { return follower->stance(); });
    }
    const std::string problem = telescopeFollower_->problem();
    if (stars && problem.empty())
    {
        simulatedCamera_->setMountNote(starNote());
        return;
    }
    simulatedCamera_->setMountNote(problem.empty()
        ? QString("The picture follows %1. While it tracks the stars, the Moon drifts at its true speed, about half an arcsecond per second.").arg(ascomDriver_)
        : QString("The picture does not follow %1 yet: %2").arg(ascomDriver_, QString::fromStdString(problem)));
}
