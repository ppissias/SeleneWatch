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

void TelescopeFollower::centre()
{
    std::lock_guard lock(mutex_);
    centre_ = true;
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
        return AscomSimulatorPosition::Position{seen.rightAscensionDeg, seen.declinationDeg};
    };
    AscomSimulatorPosition::Position telescopeThen{}, moonThen{};
    while (!stop.stop_requested())
    {
        try
        {
            AscomSimulatorPosition telescope(progId_);
            while (!stop.stop_requested())
            {
                const auto points = telescope.read();
                const auto at = moon();
                {
                    std::lock_guard lock(mutex_);
                    if (std::exchange(centre_, false))
                    {
                        telescopeThen = points;
                        moonThen = at;
                    }
                    const auto along = [](double from, double to) { return std::remainder(to - from, 360.0); };
                    offset_.east = kArcsec * (along(moonThen.raDeg, at.raDeg) * std::cos(at.decDeg * kRadians)
                        - along(telescopeThen.raDeg, points.raDeg) * std::cos(points.decDeg * kRadians));
                    offset_.north = kArcsec * ((at.decDeg - moonThen.decDeg) - (points.decDeg - telescopeThen.decDeg));
                    problem_.clear();
                }
                pause(std::chrono::milliseconds(20));
            }
        }
        catch (const std::exception& error)
        {
            {
                std::lock_guard lock(mutex_);
                problem_ = error.what();
            }
            pause(std::chrono::seconds(2));
        }
    }
}
