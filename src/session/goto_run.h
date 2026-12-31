#pragma once

#include "guiding/guider.h"
#include "sky/polar_alignment.h"
#include "sky/target_aim.h"

// Features 129, 143 and 144, Go to…: solves the stars where the telescope looks, tells the
// mount, slews to the target after one approval, and solves and corrects again until the
// target is near the middle of the picture. The caller owns the Guider, polls on one
// thread and supplies each solved exposure. After an end nothing starts by itself.
class GotoRun
{
public:
    enum class State
    {
        Idle,     // Nothing runs. outcome() and message() tell how the last run ended.
        Checking, // Reading the mount.
        Solve,    // Waiting for solved().
        Approval, // plan() says what would happen.
        Syncing,
        Moving,
        Stopping,
        Unknown   // The mount may still move. Final for this connection.
    };
    enum class Outcome
    {
        None,
        Near,   // The stars show the target near the middle of the picture.
        Slewed  // The last slew arrived. The stars there were not solved.
    };
    // Kept from the last solve until the next one.
    struct Plan
    {
        TargetAim aim;
        MountPointing mount;  // With MountPointing::destination.
        double travel = 0;    // By the mount's own positions, degrees.
        bool sync = false;    // The mount is told its place before this slew.
        bool synced = false;  // It was told in this run.
        bool correction = false; // Not the first slew of the run.
        [[nodiscard]] bool flips() const;
        // The driver does not say on which side the mount arrives.
        [[nodiscard]] bool mayFlip() const;
        // The Sync may be refused, and the limits of the mount may be wrong.
        [[nodiscard]] bool farOff() const;
    };
    // Corrections that need no new approval, and how long each may be.
    static constexpr int kCorrections = 3;
    static constexpr double kShortWayDegrees = 8;

    GotoRun(Guider& guider, TargetSite site, std::uint64_t connection);
    ~GotoRun();

    void look(const GotoTarget& target);
    // Empty when no stars were found. nearEnoughDeg: the target counts as centred.
    void solved(std::optional<PolarSample> sample, const QString& problem = {}, double nearEnoughDeg = 0);
    void approve();
    // At any time. While nothing moves it only ends the present step.
    void stop();
    void poll();

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] bool busy() const { return state_ != State::Idle && state_ != State::Unknown; }
    [[nodiscard]] Outcome outcome() const { return outcome_; }
    [[nodiscard]] const GotoTarget& target() const { return target_; }
    [[nodiscard]] const QString& message() const { return message_; }
    [[nodiscard]] const std::optional<Plan>& plan() const { return plan_; }
    // Where the mount looks, to help the solver. J2000.
    [[nodiscard]] std::optional<StarPosition> hint() const;

private:
    enum class Reading { BeforeSolve, AfterSolve, Destination, Approved };
    void end(QString message, Outcome outcome = Outcome::None);
    void read(Reading reading);
    void checked(const MountPointing& mount);
    void finished(const SetupResult& result);
    void ask(QString message);
    [[nodiscard]] QString stoodStill() const;
    [[nodiscard]] Outcome soFar() const { return slews_ ? Outcome::Slewed : Outcome::None; }
    [[nodiscard]] TargetAim aimFrom(const MountPointing& mount) const;
    [[nodiscard]] QString mountProblem(const MountPointing& mount) const;

    Guider& guider_;
    const TargetSite site_;
    const std::uint64_t connection_;
    GotoTarget target_;
    State state_ = State::Idle;
    Outcome outcome_ = Outcome::None;
    Reading reads_ = Reading::BeforeSolve;
    int slews_ = 0;          // Of this run.
    bool synced_ = false;    // In this run, and never twice: a mount may keep each Sync as an alignment point.
    bool syncing_ = false;   // move_ is a Sync.
    double nearEnough_ = 0;
    QString message_;
    std::future<MountPointing> reading_;
    std::future<SetupResult> move_;
    std::optional<MountPointing> before_; // The solve belongs to this place of the mount.
    std::optional<StarPosition> solvedAt_;
    std::optional<Plan> plan_;
    std::chrono::steady_clock::time_point exposureAfter_{};
};
