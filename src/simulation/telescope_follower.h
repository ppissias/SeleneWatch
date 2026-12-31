#pragma once

#include "simulation/simulated_sky.h"

#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

// Feature-118: lets the simulated camera follow an ASCOM mount simulator. A
// thread of its own reads where the simulator points and works out where that leaves
// the Moon in the picture. The place where it points at first counts as the Moon's.
// From then on the picture follows guide pulses, slews and a tracking that is off,
// and the Moon moves on among the stars. For a picture of the stars it says how the
// mount stands (Feature-124). After a Sync the simulator gives another place, but its tube
// stands still, and so does the picture (Feature-143).
//
// It connects beside the program's own mount connection. It only reads, except for
// toPoleHome(), which the observer asks for. A simulator
// that does not answer is tried again every two seconds; the picture stands still.
class TelescopeFollower
{
public:
    // Throws when progId is not a simulator that is known by name.
    TelescopeFollower(std::string progId, std::optional<double> latitudeDeg, std::optional<double> longitudeDeg);
    ~TelescopeFollower();
    TelescopeFollower(const TelescopeFollower&) = delete;
    TelescopeFollower& operator=(const TelescopeFollower&) = delete;

    // Any thread.
    [[nodiscard]] MoonOffset offset() const;
    // Empty until the simulator has answered, and while it does not.
    [[nodiscard]] std::optional<MountStance> stance() const;
    // The telescope now points at the Moon.
    void centre();
    // Prepares the simulator for a polar alignment at this place: see AscomSimulator.
    void toPoleHome();
    // Why the last toPoleHome() failed; empty when it did not.
    [[nodiscard]] std::string homeProblem() const;
    // Why it does not follow; empty while it does.
    [[nodiscard]] std::string problem() const;
    [[nodiscard]] const std::string& progId() const { return progId_; }

private:
    void run(std::stop_token stop);

    const std::string progId_;
    const std::optional<double> latitudeDeg_, longitudeDeg_;
    mutable std::mutex mutex_;
    MoonOffset offset_;
    std::optional<MountStance> stance_;
    std::string problem_{"connecting"}, homeProblem_;
    bool centre_{true}, home_{false};
    std::jthread thread_;
};
