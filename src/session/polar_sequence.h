#pragma once

#include "guiding/guider.h"
#include "sky/polar_alignment.h"

// One immutable polar plan. The caller owns the Guider and polls on
// one thread. approve() starts one move or approves the whole remaining
// plan. Supply one fresh exposure per solve request, in degrees and UTC.
class PolarSequence
{
public:
    enum class State { Approval, Checking, Moving, Solve, Retry, Complete, Stopping, Stopped, Failed, Unknown };
    PolarSequence(Guider& guider, PolarPlan plan, bool askEach = true, std::uint64_t liveConnection = 0,
        bool atFirstField = false);
    ~PolarSequence();
    void approve();
    void poll();
    void stop();
    void retry();
    void solved(unsigned attempt, std::optional<PolarSample> sample);

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] unsigned attempt() const { return attempt_; }
    [[nodiscard]] const QString& message() const { return message_; }
    [[nodiscard]] const PolarReport& report() const { return report_; }
    [[nodiscard]] const std::vector<PolarSample>& samples() const { return samples_; }
    [[nodiscard]] const std::optional<MountPointing>& field() const { return field_; }
private:
    void fail(QString problem);
    void read();
    void checked(const MountPointing& p);
    void arrived(SetupResult result);
    void requestSolve();
    Guider& guider_;
    const PolarPlan plan_;
    const bool askEach_;
    const std::uint64_t liveConnection_;
    const bool atFirstField_;
    State state_ = State::Approval;
    QString message_;
    std::future<MountPointing> reading_;
    std::future<SetupResult> move_;
    std::optional<MountPointing> field_;
    std::optional<PolarSample> pending_;
    std::optional<MountPointing> origin_;
    std::vector<PolarSample> samples_;
    PolarReport report_;
    bool retrying_ = false;
    unsigned attempt_ = 0;
    std::uint64_t connection_ = 0;
    std::chrono::steady_clock::time_point started_{}, exposureAfter_{};
    std::chrono::system_clock::time_point approvedUtc_{};
    SkyDirection destination_{};
};
