// Feature-118: the simulated camera in the window. It is offered with the testing
// tools only, and its picture follows the mount that is chosen under Guiding.

#include "ui/mainwindow.h"

#include "display/local_lunar_solver.h"
#include "mounts/ascom_mount.h"
#include "mounts/simulated_mount.h"
#include "simulation/telescope_follower.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/guiding_panel.h"

#include <QtCore/QTimer>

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

// Called when a source is chosen or started, and then every second while it is the
// simulated camera, so that a change of the mount under Guiding is followed as well.
void MainWindow::followMountInSimulation()
{
    if (selectedCamera() != simulatedCamera_)
    {
        simulatedMountTimer_->stop();
        telescopeFollower_.reset();
        return;
    }
    if (!simulatedMountTimer_->isActive()) simulatedMountTimer_->start();
    const bool ascom = guidingPanel_->mountKind() == GuidingPanel::MountKind::Ascom;
    const std::string driver = ascom ? ascomDriver_.toStdString() : std::string();
    SimulatedSky& sky = simulatedCamera_->sky();
    sky.setPlace(site_.latitudeDeg, site_.longitudeDeg);
    if (!isAscomSimulator(driver))
    {
        telescopeFollower_.reset();
        if (ascom)
        {
            sky.setPointing({});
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
    }
    const std::string problem = telescopeFollower_->problem();
    simulatedCamera_->setMountNote(problem.empty()
        ? QString("The picture follows %1. While it tracks the stars, the Moon drifts at its true speed, about half an arcsecond per second.").arg(ascomDriver_)
        : QString("The picture does not follow %1 yet: %2").arg(ascomDriver_, QString::fromStdString(problem)));
}
