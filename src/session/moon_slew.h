#pragma once

#include "guiding/guider.h"
#include "sky/moon_aim.h"
#include "sky/polar_alignment.h"

// Feature-129, Go to the Moon: solve the stars where the telescope looks, show what a slew
// to the Moon would do, and slew after an approval. The caller owns the Guider, polls on
// one thread and supplies the solved exposure. Each approval counts for one slew on the
// named connection. After an arrival, a stop or a problem the next slew needs a new solve.
class MoonSlew
{
public:
    enum class State
    {
        Idle,     // Nothing runs. message() tells how the last step ended.
        Checking, // Reading the mount.
        Solve,    // Waiting for solved().
        Approval, // aim() and reading() say what the slew would do.
        Moving,
        Stopping,
        Unknown   // The mount may still move. Final for this connection.
    };
    // Kept from the last solve until the next one.
    struct Plan
    {
        MoonAim aim;
        MountPointing mount;  // With MountPointing::destination.
        double travel = 0;    // By the mount's own positions, degrees.
        [[nodiscard]] bool flips() const;
        // The driver does not say on which side the mount arrives.
        [[nodiscard]] bool mayFlip() const;
    };

    MoonSlew(Guider& guider, MoonPlace place, std::uint64_t connection);
    ~MoonSlew();

    void look();
    // Empty when no stars were found.
    void solved(std::optional<PolarSample> sample, const QString& problem = {});
    void approve();
    // At any time. While nothing moves it only ends the present step.
    void stop();
    void poll();

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] bool busy() const { return state_ != State::Idle && state_ != State::Unknown; }
    // The last slew arrived, and nothing was started since.
    [[nodiscard]] bool arrived() const { return arrived_; }
    [[nodiscard]] const QString& message() const { return message_; }
    [[nodiscard]] const std::optional<Plan>& plan() const { return plan_; }
    // Where the mount looks, to help the solver. J2000.
    [[nodiscard]] std::optional<StarPosition> hint() const;

private:
    enum class Reading { BeforeSolve, AfterSolve, Destination, BeforeSlew };
    void end(QString message);
    void read(Reading reading);
    void checked(const MountPointing& mount);
    void finished(const SetupResult& result);
    [[nodiscard]] QString mountProblem(const MountPointing& mount) const;

    Guider& guider_;
    const MoonPlace place_;
    const std::uint64_t connection_;
    State state_ = State::Idle;
    Reading reads_ = Reading::BeforeSolve;
    bool arrived_ = false;
    QString message_;
    std::future<MountPointing> reading_;
    std::future<SetupResult> move_;
    std::optional<MountPointing> before_; // The solve belongs to this place of the mount.
    std::optional<StarPosition> solvedAt_;
    std::optional<Plan> plan_;
    std::chrono::steady_clock::time_point exposureAfter_{};
};
