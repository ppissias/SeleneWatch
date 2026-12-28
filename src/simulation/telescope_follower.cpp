#include "simulation/telescope_follower.h"

#include "mounts/ascom_mount.h"
#include "sky/moon_position.h"

#include <cmath>
#include <condition_variable>
#include <numbers>
#include <stdexcept>

namespace {

constexpr double kArcsec = 3600.0;
constexpr double kRadians = std::numbers::pi / 180.0;
// A telescope that moves farther than this has slewed. Guide pulses stay below it.
constexpr double kSlewArcsec = 60;

} // namespace

TelescopeFollower::TelescopeFollower(std::string progId, std::optional<double> latitudeDeg, std::optional<double> longitudeDeg)
    : progId_(std::move(progId))
    , latitudeDeg_(latitudeDeg)
    , longitudeDeg_(longitudeDeg)
{
    if (!isAscomSimulator(progId_)) throw std::invalid_argument("The simulated camera follows only telescope simulators, not " + progId_);
    thread_ = std::jthread([this](std::stop_token stop) { run(stop); });
}

TelescopeFollower::~TelescopeFollower() = default;

MoonOffset TelescopeFollower::offset() const
{
    std::lock_guard lock(mutex_);
    return offset_;
}

std::optional<MountStance> TelescopeFollower::stance() const
{
    std::lock_guard lock(mutex_);
    return stance_;
}

void TelescopeFollower::centre()
{
    std::lock_guard lock(mutex_);
    centre_ = true;
}

void TelescopeFollower::toPoleHome()
{
    std::lock_guard lock(mutex_);
    home_ = latitudeDeg_ && longitudeDeg_;
    homeProblem_.clear();
}

std::string TelescopeFollower::homeProblem() const
{
    std::lock_guard lock(mutex_);
    return homeProblem_;
}

std::string TelescopeFollower::problem() const
{
    std::lock_guard lock(mutex_);
    return problem_;
}

void TelescopeFollower::run(std::stop_token stop)
{
    std::mutex sleeping;
    std::condition_variable_any wake;
    const auto pause = [&](std::chrono::milliseconds time) {
        std::unique_lock lock(sleeping);
        wake.wait_for(lock, stop, time, [] { return false; });
    };
    const auto moon = [this] {
        const TopocentricMoon seen = topocentricMoon(geocentricMoon(std::chrono::system_clock::now()),
            latitudeDeg_.value_or(0), longitudeDeg_.value_or(0));
        return AscomSimulator::Position{seen.rightAscensionDeg, seen.declinationDeg};
    };
    AscomSimulator::Position telescopeThen{}, moonThen{};
    const auto along = [](double from, double to) { return std::remainder(to - from, 360.0); };
    AscomSimulator::Position stood{}; // Where the last slew ended.
    while (!stop.stop_requested())
    {
        try
        {
            AscomSimulator telescope(progId_);
            while (!stop.stop_requested())
            {
                bool home = false;
                {
                    std::lock_guard lock(mutex_);
                    home = std::exchange(home_, false);
                }
                // A simulator that refuses this is still followed.
                if (home)
                    try { telescope.toPoleHome(*latitudeDeg_, *longitudeDeg_); }
                    catch (const std::exception& error)
                    {
                        std::lock_guard lock(mutex_);
                        homeProblem_ = error.what();
                    }
                const auto asked = std::chrono::system_clock::now();
                const auto points = telescope.read();
                const auto at = moon();
                MountStance stands{points.raDeg, points.decDeg, along(greenwichSiderealDeg(asked), points.siderealDeg), points.beyondPole, std::chrono::steady_clock::now()};
                {
                    std::lock_guard lock(mutex_);
                    if (std::exchange(centre_, false))
                    {
                        telescopeThen = points;
                        moonThen = at;
                    }
                    offset_.east = kArcsec * (along(moonThen.raDeg, at.raDeg) * std::cos(at.decDeg * kRadians)
                        - along(telescopeThen.raDeg, points.raDeg) * std::cos(points.decDeg * kRadians));
                    offset_.north = kArcsec * ((at.decDeg - moonThen.decDeg) - (points.decDeg - telescopeThen.decDeg));
                    problem_.clear();

                    const double moved = kArcsec * std::hypot(along(stood.raDeg, points.raDeg) * std::cos(points.decDeg * kRadians), points.decDeg - stood.decDeg);
                    if (stance_ && moved < kSlewArcsec && stance_->flipped == stands.flipped) stands.since = stance_->since;
                    else stood = points;
                    // Its clock runs evenly, but it answers a few milliseconds sooner or later.
                    const double step = stance_ ? along(stance_->longitudeDeg, stands.longitudeDeg) : 0;
                    if (stance_ && std::abs(step) * kArcsec < 10) stands.longitudeDeg = stance_->longitudeDeg + 0.05 * step;
                    stance_ = stands;
                }
                pause(std::chrono::milliseconds(20));
            }
        }
        catch (const std::exception& error)
        {
            {
                std::lock_guard lock(mutex_);
                problem_ = error.what();
                stance_.reset();
            }
            pause(std::chrono::seconds(2));
        }
    }
}
