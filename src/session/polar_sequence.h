#pragma once

#include "guiding/guider.h"
#include "sky/polar_alignment.h"

// Validate a fresh home reading and the full departure. With an earlier
// verified home reading, an hour angle that followed sidereal tracking
// since then is still home. On success the returned angles may also be
// used for a read-only driver prediction.
[[nodiscard]] PolarDeparture checkedPolarDeparture(const PolarPlan& plan, const MountPointing& home,
    std::chrono::system_clock::time_point now, const MountPointing* verifiedHome = nullptr);
[[nodiscard]] SetupPrediction polarPrediction(const PolarPlan& plan, const MountPointing& home,
    const PolarDeparture& departure);

// Whether a solved exposure began after that moment, is recent, and has consistent clocks.
[[nodiscard]] bool freshExposure(const PolarSample& sample, std::chrono::steady_clock::time_point after);

// One immutable polar plan. The caller owns the Guider and polls on
// one thread. approve() starts one move, and only on the named connection.
// Supply one fresh exposure per solve request, in degrees and UTC. The run
// is complete after the last view, or after the second one if that already
// shows an error for the rough step (PolarCorrection::rough).
class PolarSequence
{
public:
    enum class State { Approval, Checking, Moving, Solve, Retry, Complete, Stopping, Stopped, Failed, Unknown };
    PolarSequence(Guider& guider, PolarPlan plan, std::uint64_t connection,
        std::optional<MountPointing> verifiedHome = {});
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
    const std::uint64_t connection_;
    const std::optional<MountPointing> verifiedHome_;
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
    std::chrono::steady_clock::time_point started_{}, exposureAfter_{};
    std::chrono::system_clock::time_point approvedUtc_{};
    SkyDirection destination_{};
};
