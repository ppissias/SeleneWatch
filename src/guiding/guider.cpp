#include "guiding/guider.h"
#include "mounts/polar_turn.h"

#include "recording/event_writer.h"
#include "recording/metadata_text.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <exception>
#include <utility>
#include <vector>

namespace {

QString hostTime()
{
    return utcText(std::chrono::system_clock::now());
}

QString quotedText(const std::string& text)
{
    return '"' + QString::fromStdString(text).replace('"', '\'') + '"';
}

QString signedValue(double value, int decimals)
{
    return (value >= 0 ? "+" : "") + QString::number(value, 'f', decimals);
}

QString vectorText(ImageVector vector, double scale, int decimals)
{
    return QString("%1,%2").arg(vector.x * scale, 0, 'f', decimals).arg(vector.y * scale, 0, 'f', decimals);
}

QString yesNo(bool value)
{
    return value ? "yes" : "no";
}

QString mountFields(const MountState& state)
{
    return QString(" tracking=%1 slewing=%2 parked=%3 pier=%4")
        .arg(yesNo(state.tracking), yesNo(state.slewing), yesNo(state.parked), pierSideName(state.pierSide));
}

int64_t steadyTicks()
{
    return std::chrono::steady_clock::now().time_since_epoch().count();
}

} // namespace

const char* guideModeName(GuideMode mode)
{
    switch (mode)
    {
    case GuideMode::Idle:
        return "idle";
    case GuideMode::Calibrating:
        return "calibrating";
    case GuideMode::Guiding:
        return "guiding";
    }
    return "unknown";
}

Guider::Guider(EventWriter& writer, std::function<void()> statusChanged, std::function<void(const QString&)> logOutsideWatch)
    : writer_(writer)
    , statusChanged_(std::move(statusChanged))
    , logOutsideWatch_(std::move(logOutsideWatch))
    , thread_([this](std::stop_token stopToken) { run(stopToken); })
{
}

Guider::~Guider()
{
    shutdown();
}

void Guider::shutdown()
{
    if (!thread_.joinable()) return;
    {
        std::lock_guard lock(mutex_);
        shuttingDown_ = true;
        if (requests_.setup)
        {
            requests_.setup->reply.set_value({SetupResult::State::Refused,"Shutting down."});
            requests_.setup.reset();
        }
    }
    thread_.request_stop();
    wake_.notify_all();
    thread_.join();
}

void Guider::offer(const FramePtr& frame, bool recording)
{
    monitoring_.store(recording,std::memory_order_relaxed);
    if (!wanted_.load(std::memory_order_relaxed)) return;
    FramePtr replaced;
    {
        std::lock_guard lock(mutex_);
        if (std::chrono::steady_clock::now() < pausedUntil_) return;
        replaced = std::exchange(pending_, frame);
        recording_ = recording;
    }
    wake_.notify_one();
}

void Guider::discontinuity()
{
    {
        std::lock_guard lock(mutex_);
        requests_.discontinuity = true;
    }
    wake_.notify_one();
}

void Guider::exposureChanged(double seconds, std::chrono::duration<double> settling)
{
    const double before = liveExposure_.exchange(seconds);
    if (std::abs(seconds - before) < 1.5e-6) return; // Cameras round to a microsecond.
    FramePtr dropped;
    {
        std::lock_guard lock(mutex_);
        pausedUntil_ = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(settling);
        dropped = std::exchange(pending_, nullptr);
        requests_.exposureChanged = true;
    }
    wake_.notify_one();
}

void Guider::requestLock(LockRegion region)
{
    {
        std::lock_guard lock(mutex_);
        requests_.lock = Requests::Lock{region};
        requests_.unlock = false;
        wanted_.store(true);
    }
    wake_.notify_one();
}

void Guider::requestAutomaticLock()
{
    {
        std::lock_guard lock(mutex_);
        requests_.lock = Requests::Lock{};
        requests_.unlock = false;
        wanted_.store(true);
    }
    wake_.notify_one();
}

void Guider::requestUnlock()
{
    {
        std::lock_guard lock(mutex_);
        requests_.lock.reset();
        requests_.unlock = true;
    }
    wake_.notify_one();
}

void Guider::requestConnect(MountFactory factory)
{
    {
        std::lock_guard lock(mutex_);
        requests_.connect = std::move(factory);
        requests_.disconnect = false;
    }
    wake_.notify_one();
}

void Guider::requestDisconnect()
{
    {
        std::lock_guard lock(mutex_);
        requests_.connect.reset();
        requests_.disconnect = true;
    }
    wake_.notify_one();
}

void Guider::requestCalibration()
{
    {
        std::lock_guard lock(mutex_);
        requests_.calibrate = true;
        requests_.guide.reset();
        wanted_.store(true);
    }
    wake_.notify_one();
}

std::future<MountPointing> Guider::requestPointing(std::optional<SetupPrediction> prediction)
{
    return submitPointing(prediction, {});
}

std::future<MountPointing> Guider::requestPointing(SlewTarget target)
{
    return submitPointing({}, target);
}

std::future<MountPointing> Guider::submitPointing(std::optional<SetupPrediction> prediction, std::optional<SlewTarget> target)
{
    std::lock_guard lock(mutex_);
    requests_.prediction = prediction;
    requests_.destination = target;
    auto result = requests_.pointing.emplace().get_future();
    wake_.notify_one();
    return result;
}

bool Guider::Requests::conflictsWithSetup() const
{
    return connect || disconnect || calibrate || guide || lock || unlock || end || stopTracking ||
        watchSnapshot || discontinuity || discardCalibration || pointing;
}

std::future<SetupResult> Guider::requestSetupTurn(MountPointing approved, double westDeg)
{
    return submitSetup({approved,westDeg,{},{},{},std::chrono::steady_clock::now(),{}});
}

std::future<SetupResult> Guider::requestSetupDeparture(MountPointing home, double westDeg, double targetDecDeg,
    std::optional<MountPointing> verifiedHome)
{
    return submitSetup({home,westDeg,targetDecDeg,std::move(verifiedHome),{},std::chrono::steady_clock::now(),{}});
}

std::future<SetupResult> Guider::requestSlew(MountPointing approved, SlewTarget target)
{
    return submitSetup({approved,0,{},{},target,std::chrono::steady_clock::now(),{}});
}

std::future<SetupResult> Guider::requestSync(MountPointing approved, SlewTarget place)
{
    return submitSetup({approved,0,{},{},place,std::chrono::steady_clock::now(),{},true});
}

std::future<SetupResult> Guider::submitSetup(SetupRequest request)
{
    auto reply = request.reply.get_future();
    std::lock_guard lock(mutex_);
    if (shuttingDown_ || setupBusy_ || requests_.conflictsWithSetup() || monitoring_.load())
    {
        request.reply.set_value({SetupResult::State::Refused,"Setup unavailable or a command is pending."});
        return reply;
    }
    setupCancelled_ = false;
    setupBusy_ = true;
    requests_.setup.emplace(std::move(request));
    wake_.notify_one();
    return reply;
}

void Guider::abortSetupTurn()
{
    std::lock_guard lock(mutex_);
    if (setupBusy_) setupCancelled_ = true;
    else requests_.abortAgain = true;
    wake_.notify_all();
}

void Guider::discardForSlews()
{
    {
        std::lock_guard lock(mutex_);
        requests_.discardCalibration = true;
        requests_.unlock = true;
        requests_.lock.reset();
        requests_.calibrate = false;
        requests_.guide.reset();
    }
    wake_.notify_one();
}

void Guider::requestGuiding(bool on)
{
    {
        std::lock_guard lock(mutex_);
        requests_.guide = on;
        requests_.calibrate = false;
    }
    wake_.notify_one();
}

void Guider::setTolerance(double pixels)
{
    {
        std::lock_guard lock(mutex_);
        requests_.tolerance = pixels;
    }
    wake_.notify_one();
}

void Guider::setGiveUpTolerance(double pixels)
{
    {
        std::lock_guard lock(mutex_);
        requests_.giveUpTolerance = pixels;
    }
    wake_.notify_one();
}

void Guider::setCorrectionTuning(double gain, int maxPulseMs)
{
    {
        std::lock_guard lock(mutex_);
        requests_.gain = std::clamp(gain, 0.3, 1.0);
        requests_.maxPulseMs = std::clamp(maxPulseMs, 250, 5000);
    }
    wake_.notify_one();
}

void Guider::setLostAfter(double seconds)
{
    {
        std::lock_guard lock(mutex_);
        requests_.lostAfter = seconds;
    }
    wake_.notify_one();
}

void Guider::requestStopTracking()
{
    {
        std::lock_guard lock(mutex_);
        requests_.stopTracking = true;
        requests_.calibrate = false;
        requests_.guide.reset();
    }
    wake_.notify_one();
}

void Guider::endGuiding(std::string reason)
{
    {
        std::lock_guard lock(mutex_);
        monitoring_ = false;
        requests_.end = std::move(reason);
        requests_.calibrate = false;
        requests_.guide.reset();
    }
    wake_.notify_one();
}

void Guider::requestWatchSnapshot()
{
    {
        std::lock_guard lock(mutex_);
        requests_.watchSnapshot = true;
    }
    wake_.notify_one();
}

GuiderStatus Guider::status() const
{
    notifyPending_.store(false);
    GuiderStatus copy;
    {
        std::lock_guard lock(statusMutex_);
        copy = status_;
    }
    const int64_t started = callStarted_.load();
    if (started != 0)
    {
        const auto running = std::chrono::steady_clock::duration{steadyTicks() - started};
        copy.guide.mountNotResponding = std::chrono::duration<double>(running).count() > kMountCallLimitSeconds;
    }
    return copy;
}

void Guider::publish()
{
    {
        std::lock_guard lock(statusMutex_);
        status_.lock = tracker_.status();
        GuideStatus& guide = status_.guide;
        guide.mountName = mount_ ? mount_->name() : std::string{};
        guide.mountConnected = mount_ != nullptr;
        guide.mountIsSimulator = mount_ && mount_->simulator();
        guide.mount = mountState_;
        guide.setupPosition = setupPosition_;
        guide.liveConnection = mount_ && mount_->liveMotion() ? setupConnection_ : 0;
        guide.mountError = mountError_;
        guide.mode = mode_;
        guide.calibrationProgress = calibrator_ ? calibrator_->progress() : std::string{};
        guide.calibration = calibration_;
        guide.guideSpeedPixelsPerFrame = calibration_ ? GuideController::guideSpeedPixelsPerFrame(*calibration_, frameInterval_) : 0.0;
        guide.tolerancePixels = tolerance_;
        guide.frameInterval = frameInterval_;
        guide.raErrorPixels = controller_ ? controller_->raErrorPixels() : 0.0;
        guide.decErrorPixels = controller_ ? controller_->decErrorPixels() : 0.0;
        guide.driftEstimateValid = controller_ && controller_->hasDriftEstimate();
        guide.driftRaPxPerSec = controller_ ? controller_->driftRaPxPerSec() : 0.0;
        guide.driftDecPxPerSec = controller_ ? controller_->driftDecPxPerSec() : 0.0;
        guide.pulses = pulses_;
        guide.lastPulse = lastPulse_;
        guide.lastPulseTime = lastPulseTime_;
        guide.message = message_;
        guide.unplannedStops = unplannedStops_;
        guide.trackingStops = trackingStops_;
        guide.trackingStopResult = trackingStopResult_;
        guide.trackingStopConfirmed = trackingStopConfirmed_;
        const auto now = std::chrono::steady_clock::now();
        guide.framesStale = lastFrame_.has_value() && !freshFrames(now);
        guide.lastFrameAge = lastFrame_ ? std::chrono::duration<double>(now - lastFrameArrival_).count() : 0;
        guide.pulseInFlight = pulseInFlight_;
    }
    if (statusChanged_ && !notifyPending_.exchange(true)) statusChanged_();
}

template <typename Call>
auto Guider::mountCall(Call&& call)
{
    struct Watch
    {
        std::atomic<int64_t>& started;
        explicit Watch(std::atomic<int64_t>& value) : started(value) { started.store(steadyTicks()); }
        ~Watch() { started.store(0); }
    } watch(callStarted_);
    return call();
}

QString Guider::stateLine() const
{
    const GuiderStatus now = status();
    if (!now.guide.mountConnected) return {};
    QString line = hostTime() + QString(" guide_status mode=%1 mount=%2 lock=\"%3\"")
        .arg(guideModeName(now.guide.mode), quotedText(now.guide.mountName), lockStateName(now.lock.state));
    if (const auto& pulse = now.guide.lastPulse)
        line += QString(" last_pulse=%1 direction=%2 ms=%3").arg(utcText(now.guide.lastPulseTime), guideDirectionName(pulse->direction))
            .arg(pulse->milliseconds);
    else line += " last_pulse=none";
    return line + "\n";
}

void Guider::log(const QString& lines, bool recording)
{
    if (lines.isEmpty()) return;
    if (recording) writer_.logGuiding(lines);
    else if (logOutsideWatch_) logOutsideWatch_(lines);
}

void Guider::noteFrame(const Frame& frame)
{
    lastFrameArrival_ = frame.steadyTimestamp == std::chrono::steady_clock::time_point{}
        ? std::chrono::steady_clock::now() : frame.steadyTimestamp;
    const auto time = frame.intervalTime();
    if (lastFrame_ && frame.frameIndex > lastFrame_->first && time > lastFrame_->second
        && !staleSince_)
    {
        const double seconds = std::chrono::duration<double>(time - lastFrame_->second).count();
        frameIntervals_.push_back(seconds / static_cast<double>(frame.frameIndex - lastFrame_->first));
        while (frameIntervals_.size() > 15) frameIntervals_.pop_front();
        std::vector<double> sorted(frameIntervals_.begin(), frameIntervals_.end());
        std::sort(sorted.begin(), sorted.end());
        frameInterval_ = sorted[sorted.size() / 2];
    }
    lastFrame_ = std::pair{frame.frameIndex, time};
}

double Guider::frameStaleAfter(double normalInterval)
{
    return std::max(2.0, 3 * normalInterval);
}

bool Guider::freshFrames(std::chrono::steady_clock::time_point now) const
{
    const auto since = std::max(lastFrameArrival_, framesAgainAt_);
    return lastFrame_ && std::chrono::duration<double>(now - since).count() < frameStaleAfter(std::max(frameInterval_, liveExposure_.load()));
}

GuideObservation Guider::observation(const MountState& state) const
{
    const LockStatus& lock = tracker_.status();
    GuideObservation o;
    o.now = std::chrono::steady_clock::now();
    o.locked = lock.state == LockState::Locked;
    o.foundDx = lock.foundDx;
    o.foundDy = lock.foundDy;
    o.estimateValid = lock.estimateValid;
    o.estimateSamples = lock.estimateSamples;
    o.estimateDx = lock.estimateDx;
    o.estimateDy = lock.estimateDy;
    o.driftRateValid = lock.driftRateValid;
    o.driftRateDx = lock.driftRateDx;
    o.driftRateDy = lock.driftRateDy;
    o.driftRateSpanSeconds = lock.driftRateSpanSeconds;
    o.mount = state;
    o.frameInterval = frameInterval_;
    return o;
}

void Guider::stopActivity(const std::string& reason, bool recording, bool unplanned)
{
    if (mode_ == GuideMode::Idle) return;
    if (unplanned && mode_ == GuideMode::Guiding) ++unplannedStops_;
    const char* what = mode_ == GuideMode::Calibrating ? " guide_calibration_stopped" : " guide_stop";
    mode_ = GuideMode::Idle;
    calibrator_.reset();
    controller_.reset();
    message_ = reason;
    log(hostTime() + what + " reason=" + quotedText(reason) + "\n", recording);
}

void Guider::connectMount(const MountFactory& factory, bool recording)
{
    disconnectMount(recording);
    mountError_.clear();
    message_.clear();
    try
    {
        std::unique_ptr<Mount> mount = factory();
        mountCall([&] { mount->connect(); });
        mountState_ = mountCall([&] { return mount->state(); });
        lastStateRead_ = std::chrono::steady_clock::now();
        mount_ = std::move(mount);
        ++setupConnection_;
        motionUnknown_ = false;
        log(hostTime() + " guide_mount_connect name=" + quotedText(mount_->name()) + mountFields(mountState_)
                + QString(" can_pulse_guide=%1 alt_azimuth=%2\n").arg(yesNo(mountState_.canPulseGuide), yesNo(mountState_.altAzimuth)),
            recording);
    }
    catch (const std::exception& error)
    {
        mountError_ = std::string("Could not connect: ") + error.what();
        mountState_ = {};
        log(hostTime() + " guide_mount_error reason=" + quotedText(mountError_) + "\n", recording);
    }
}

void Guider::disconnectMount(bool recording)
{
    if (!mount_) return;
    stopActivity("The mount was disconnected.", recording);
    if (pulseInFlight_)
    {
        pulseInFlight_ = false;
        log(hostTime() + " guide_pulse_completion_unknown\n", recording);
    }
    const std::string name = mount_->name();
    try
    {
        mountCall([&] { mount_->disconnect(); });
    }
    catch (const std::exception& error)
    {
        mountError_ = std::string("Disconnecting: ") + error.what();
    }
    mount_.reset();
    mountState_ = {};
    calibration_.reset();
    log(hostTime() + " guide_mount_disconnect name=" + quotedText(name) + "\n", recording);
}

void Guider::stopTracking(bool recording)
{
    stopActivity("The session ended.", recording);
    std::string result;
    trackingStopConfirmed_ = false;
    if (!mount_)
    {
        result = "no mount is connected";
    }
    else
    {
        try
        {
            mountState_ = mountCall([&] { return mount_->state(); });
            if (!mountState_.tracking)
            {
                result = "the mount was already not tracking";
                trackingStopConfirmed_ = true;
            }
            else if (!mountState_.canSetTracking)
            {
                result = "the mount cannot stop its tracking from SeleneWatch; it is still tracking";
            }
            else
            {
                mountCall([&] { mount_->stopTracking(); });
                mountState_ = mountCall([&] { return mount_->state(); });
                trackingStopConfirmed_ = !mountState_.tracking;
                result = mountState_.tracking ? "the mount still reports tracking" : "tracking stopped";
            }
            mountError_.clear();
        }
        catch (const std::exception& error)
        {
            mountError_ = error.what();
            result = std::string("the mount did not answer (") + error.what() + "); it may still be tracking";
        }
        lastStateRead_ = std::chrono::steady_clock::now();
    }
    trackingStopResult_ = result;
    ++trackingStops_;
    log(hostTime() + " guide_tracking_stop result=" + quotedText(result) + "\n", recording);
}

MountPointing Guider::readPointing(bool updateState)
{
    auto value = mountCall([&] { return mount_->pointing(); });
    if (!value) throw std::runtime_error("This mount does not report a position.");
    const auto state = mountCall([&] { return mount_->state(); });
    if (!state.connected || state.parked || state.altAzimuth || state.pulseGuiding ||
        (!state.tracking && !state.slewing) || !value->sidereal)
        throw std::runtime_error("Use an unparked, settled equatorial mount with sidereal tracking.");
    value->pier = state.nonGermanEquatorial ? PierSide::NotApplicable : state.pierSide;
    value->slewing = state.slewing;
    if (mount_->liveMotion()) value->setupConnection = setupConnection_;
    if (updateState)
    {
        mountState_ = state;
        lastStateRead_ = std::chrono::steady_clock::now();
    }
    return *value;
}

PierSide Guider::predictedSide(SetupMotion& motion, SlewTarget target)
{
    try
    {
        return mountCall([&] { return motion.destinationSide(target.raDeg, target.decDeg); });
    }
    catch (const std::exception&)
    {
        return PierSide::Unknown; // Many drivers do not have it.
    }
}

SetupResult Guider::performSync(const SetupRequest& request)
{
    using namespace std::chrono;
    using State = SetupResult::State;
    const MountPointing& approved = request.approved;
    const SlewTarget place = *request.target;
    if (!approved.setupConnection || approved.setupConnection != setupConnection_)
        return {State::Refused,"The connection of the mount changed."};
    auto* motion = mount_ ? mount_->liveMotion() : nullptr;
    if (!motion || motionUnknown_ || mode_ != GuideMode::Idle || pulseInFlight_ || tracker_.active() || !mountError_.empty())
        return {State::Refused,"Check the mount, release any guide lock and stop guiding."};
    const auto apart = [](const MountPointing& p, double raDeg, double decDeg) { return mountDistance(p.raDeg,p.decDeg,raDeg,decDeg); };
    try
    {
        const auto before = readPointing(true);
        if (before.slewing || apart(before,approved.raDeg,approved.decDeg) > 0.02)
            return {State::Refused,"The mount moved after the picture was taken."};
        {
            std::lock_guard lock(mutex_);
            if (setupCancelled_ || shuttingDown_ || monitoring_.load() || steady_clock::now()-request.submitted > 10s)
                return {State::Refused,"Cancelled before the Sync."};
        }
        calibration_.reset();
        mountCall([&] { motion->sync(place.raDeg,place.decDeg); });
        // Some drivers show the new position only after their next look at the mount.
        double off = 0;
        for (int i = 0; i < 6; ++i)
        {
            const auto after = readPointing(true);
            off = apart(after,place.raDeg,place.decDeg);
            if (!after.slewing && off <= 0.1) return {State::Arrived,"Synced.",after};
            std::this_thread::sleep_for(500ms);
        }
        return {State::Refused,"The mount took the Sync, but it still gives a position "+QString::number(off,'f',1).toStdString()
            +"° away. Clear the alignment points in its driver and try again."};
    }
    catch (const std::exception& error)
    {
        return {State::Refused,std::string("The mount refused the Sync: ")+error.what()};
    }
}

SetupResult Guider::performSetupTurn(const SetupRequest& request, std::stop_token shutdown)
{
    using namespace std::chrono;
    using State = SetupResult::State;
    if (!request.approved.setupConnection || request.approved.setupConnection != setupConnection_)
        return {State::Refused,"Live ASCOM connection changed. Review the plan again."};
    auto* motion = mount_ ? mount_->liveMotion() : nullptr;
    if (!motion || motionUnknown_ || mode_ != GuideMode::Idle || pulseInFlight_ || tracker_.active()
        || !mountError_.empty() || steady_clock::now() < pulseSettledAt_)
        return {State::Refused,"Check the mount, release any guide lock and stop guiding. Reconnect if motion was unknown."};
    const auto& approved = request.approved;
    const auto step = request.westDeg;
    const auto departure = request.departureDec;
    const auto& free = request.target;
    const auto validOrigin = [&](const MountPointing& p) {
        if (p.equatorialSystem < 0 || p.equatorialSystem > 4) return false;
        if (free) return free->raDeg >= 0 && free->raDeg < 360 && std::abs(free->decDeg) <= 90;
        if (!departure) return std::abs(p.decDeg) <= 85 && std::abs(step) >= 5 && std::abs(step) <= 45;
        return homeProblem(p,request.verifiedHome ? &*request.verifiedHome : nullptr).isEmpty() &&
            std::abs(p.altitude-std::abs(p.latitude)) <= 0.5 &&
            std::abs(*departure) <= 85 && std::abs(step) <= 80 && step*p.hourAngleDeg.value() <= 0;
    };
    if (!validOrigin(approved) || approved.slewing || !approved.canSlewAsync ||
        (free ? !approved.destination : approved.pier == PierSide::Unknown) ||
        !pointingProblem(approved,approved.latitude,approved.longitude,system_clock::now()).isEmpty())
        return {State::Refused,"Invalid or expired setup approval."};

    // The guide thread owns the connection throughout. Never hold the
    // request mutex across a driver call, including an abort.
    const auto cancelled = [&] {
        return shutdown.stop_requested() || shuttingDown_ || setupCancelled_ ||
            requests_.conflictsWithSetup() || monitoring_.load();
    };
    auto interrupted = [&](milliseconds wait) {
        std::unique_lock lock(mutex_);
        return wake_.wait_for(lock,wait,cancelled);
    };
    auto position = [&] {
        const auto p = readPointing(true);
        const auto issue = pointingProblem(p,approved.latitude,approved.longitude,system_clock::now());
        if (!issue.isEmpty()) throw std::runtime_error(issue.toStdString());
        if (!mount_->liveMotion() || p.equatorialSystem != approved.equatorialSystem || (!free && p.pier != approved.pier))
            throw std::runtime_error("Pier side or coordinate system changed.");
        setupPosition_ = p;
        publish();
        return p;
    };

    bool issued = false;
    std::string reason;
    try
    {
        if (interrupted(0ms)) return {State::Refused,"Cancelled before dispatch."};
        const auto atOrigin = [&](const MountPointing& p) {
            return p.setupConnection == approved.setupConnection && validOrigin(p) &&
                p.canSlewAsync && !p.slewing && mountState_.tracking &&
                std::abs(std::remainder(p.raDeg-approved.raDeg,360.)) <= 0.02 &&
                std::abs(p.decDeg-approved.decDeg) <= 0.02;
        };
        // Some drivers report plausible but changing values on startup.
        // Require two consistent readings and a progressing device clock.
        const auto first = position();
        if (!atOrigin(first) || interrupted(1100ms))
            return {State::Refused,"Setup cancelled or starting position unavailable."};
        const auto origin = position();
        if (!atOrigin(origin) || origin.utc <= first.utc || interrupted(0ms))
            return {State::Refused,"Setup cancelled or starting position unstable."};
        const double target = free ? free->raDeg : std::fmod(origin.raDeg-step+360.,360.);
        const double targetDec = free ? free->decDeg : departure.value_or(origin.decDeg);
        if (free)
        {
            if (origin.pier != approved.pier || predictedSide(*motion,*free) != *approved.destination)
                return {State::Refused,"The side of the pier is another one than you approved. Look at the warning again."};
        }
        else
        {
            const auto side = mountCall([&] { return motion->destinationSide(target,targetDec); });
            if (side == PierSide::Unknown) return {State::Refused,"Destination pier prediction unavailable. Check the driver."};
            if (side != origin.pier) return {State::Refused,"Driver predicts a meridian flip. Review the plan again."};
        }
        const auto start = steady_clock::now();
        // Preflight includes a mandatory 1.1 s stability wait plus ~44 ASCOM COM
        // property reads across two position() checks and destinationSide(), which
        // can exceed 3 s on serial mounts; check the fresh origin reading here.
        if (start-request.submitted > 10s || interrupted(0ms) ||
            !pointingProblem(origin,approved.latitude,approved.longitude,system_clock::now()).isEmpty())
            return {State::Refused,"Cancelled or expired before dispatch."};
        const std::unique_ptr<SlewWatch> watch = free
            ? std::unique_ptr<SlewWatch>(std::make_unique<GotoWatch>(origin,target,targetDec,start,request.submitted))
            : std::make_unique<PolarTurn>(origin,step,start,departure,request.submitted);
        calibration_.reset();
        // An exception from the call does not prove the driver ignored it.
        issued = true;
        mountCall([&] { motion->slewAsync(target,targetDec); });
        while (!interrupted(100ms))
        {
            const auto current = position();
            if (interrupted(0ms)) break;
            const auto problem = watch->observe(current,steady_clock::now());
            if (!problem.isEmpty()) throw std::runtime_error(problem.toStdString());
            if (watch->settled()) return {State::Arrived,"Target settled.",current};
            if (steady_clock::now()-start > 5s && !current.slewing && !watch->atTarget(current))
                throw std::runtime_error("The mount stopped short of the target.");
        }
        reason = free ? "The slew was stopped." : "Setup cancelled.";
    }
    catch (const std::exception& error)
    {
        if (!issued) return {State::Refused,error.what()};
        reason = error.what();
    }

    // One abort attempt. After that only fresh readings can establish
    // standstill, even if AbortSlew itself returned successfully.
    const auto deadline = steady_clock::now()+6s;
    try
    {
        mountCall([&] { motion->abortSlew(); });
        std::optional<MountPointing> still;
        steady_clock::time_point since;
        while (steady_clock::now() < deadline)
        {
            const auto current = position();
            const auto now = steady_clock::now();
            if (now >= deadline) break;
            if (current.slewing) still.reset();
            else if (!still || std::abs(std::remainder(current.raDeg-still->raDeg,360.)) > 0.02 ||
                std::abs(current.decDeg-still->decDeg) > 0.02)
            {
                still = current;
                since = now;
            }
            else if (now-since >= 1s && current.utc > still->utc)
                return {State::Stopped,reason+" Standstill confirmed.",current};
            std::this_thread::sleep_for(100ms);
        }
    }
    catch (const std::exception& error)
    {
        reason += std::string(" ")+error.what();
    }
    return {State::Unknown,reason+" Motion unknown — stop at the mount."};
}

void Guider::handleMountRequests(Requests& requests, bool recording)
{
    if (requests.discardCalibration)
    {
        stopActivity("The telescope is slewed: calibrate again before guiding.", recording);
        calibration_.reset();
    }
    // Nothing confirmed the standstill, so another try can only help.
    if (requests.abortAgain && motionUnknown_ && mount_)
    {
        try
        {
            if (auto* motion = mount_->liveMotion()) mountCall([&] { motion->abortSlew(); });
        }
        catch (const std::exception& error)
        {
            mountError_ = error.what();
        }
    }
    if (requests.end) stopActivity(*requests.end, recording);
    if (requests.lostAfter) tracker_.setSearchSeconds(*requests.lostAfter);
    if (requests.stopTracking) stopTracking(recording);
    if (requests.disconnect) disconnectMount(recording);
    if (requests.connect) connectMount(*requests.connect, recording);
    if (requests.pointing)
    {
        try
        {
            if (!mount_ || recording || mode_ != GuideMode::Idle || pulseInFlight_ || requests.connect ||
                requests.disconnect || requests.calibrate || requests.guide || requests.stopTracking)
                throw std::runtime_error("Connect an idle mount and stop guiding first.");
            auto p = readPointing();
            if (requests.destination)
            {
                auto* motion = mount_->liveMotion();
                if (!motion || motionUnknown_) throw std::runtime_error("This mount cannot slew now. Reconnect it if its motion was unknown.");
                p.destination = predictedSide(*motion,*requests.destination);
                try { p.canSync = mountCall([&] { return motion->canSync(); }); }
                catch (const std::exception&) {} // An old driver. It is slewed without a Sync.
            }
            if (requests.prediction)
            {
                const auto& query = *requests.prediction;
                auto* motion = mount_->liveMotion();
                if (!motion || !query.connection || query.connection != p.setupConnection || p.slewing ||
                    motionUnknown_ || p.pier == PierSide::Unknown || !p.hourAngleDeg)
                    throw std::runtime_error("Cannot predict the move. Check the live connection and home readings.");
                if (p.pier != PierSide::NotApplicable)
                {
                    for (int i = 0; i < query.views; ++i)
                    {
                        const double target = std::fmod(p.raDeg+*p.hourAngleDeg-query.firstHour-i*query.westStep+720.,360.);
                        const auto side = mountCall([&] { return motion->destinationSide(target,query.declination); });
                        const auto view = "View "+std::to_string(i+1);
                        if (side == PierSide::Unknown)
                            throw std::runtime_error(view+" has no ASCOM pier prediction. Check the driver.");
                        if (side != p.pier) throw PredictedFlip(view+" would cause a meridian flip. Choose another plan.");
                    }
                }
            }
            requests.pointing->set_value(p);
        }
        catch (...)
        {
            requests.pointing->set_exception(std::current_exception());
        }
    }
    if (requests.tolerance)
    {
        tolerance_ = *requests.tolerance;
        if (controller_) controller_->setTolerance(tolerance_);
    }
    if (requests.giveUpTolerance)
    {
        giveUpTolerance_ = *requests.giveUpTolerance;
        if (controller_) controller_->setGiveUpPixels(giveUpTolerance_);
    }
    if (requests.gain)
    {
        gain_ = *requests.gain;
        if (controller_) controller_->setGain(gain_);
    }
    if (requests.maxPulseMs)
    {
        maxPulseMs_ = *requests.maxPulseMs;
        if (controller_) controller_->setMaxPulseMs(maxPulseMs_);
    }
    if (requests.watchSnapshot && (mount_ || tracker_.status().state != LockState::Off))
    {
        QString line = hostTime() + " guide_config mount=" + quotedText(mount_ ? mount_->name() : std::string("none"))
            + QString(" calibrated=%1").arg(calibration_ ? "yes" : "no");
        if (calibration_)
            line += " west_px_per_s=" + vectorText(calibration_->west, 1000, 3)
                + " north_px_per_s=" + vectorText(calibration_->north, 1000, 3);
        line += QString(" tolerance_px=%1 give_up_px=%2 gain=%3 max_pulse_ms=%4 settle_s=%5\n")
            .arg(tolerance_, 0, 'f', 1).arg(giveUpTolerance_, 0, 'f', 1)
            .arg(gain_, 0, 'g', 4).arg(maxPulseMs_).arg(GuideController::Settings{}.settleSeconds, 0, 'g', 4);
        writer_.logGuiding(line);
    }
    if (requests.guide && !*requests.guide) stopActivity("Guiding stopped by the observer.", recording);

    const bool wantsCalibration = requests.calibrate;
    const bool wantsGuiding = requests.guide && *requests.guide;
    if (!wantsCalibration && !wantsGuiding) return;
    if (!mount_)
    {
        message_ = "Connect a mount first.";
        return;
    }
    try
    {
        mountState_ = mountCall([&] { return mount_->state(); });
        lastStateRead_ = std::chrono::steady_clock::now();
    }
    catch (const std::exception& error)
    {
        mountError_ = error.what();
        message_ = std::string("The mount did not answer: ") + error.what();
        return;
    }
    const GuideObservation o = observation(mountState_);
    if (!freshFrames(o.now) || pulseInFlight_ || mountState_.pulseGuiding)
    {
        message_ = (pulseInFlight_ || mountState_.pulseGuiding) ? "Wait for the current mount pulse to finish." : "Waiting for fresh camera frames.";
        return;
    }

    if (wantsCalibration)
    {
        stopActivity("Calibration requested.", recording);
        std::string refusal = mountRefusal(mountState_);
        if (refusal.empty() && !o.locked)
        {
            const LockStatus& lock = tracker_.status();
            refusal = "There is no lock. " + (lock.state == LockState::Off && !lock.message.empty() ? lock.message : "Lock on a feature with clear detail first.");
        }
        if (!refusal.empty())
        {
            message_ = "Cannot calibrate: " + refusal;
            return;
        }
        calibrator_.emplace();
        calibration_.reset();
        mode_ = GuideMode::Calibrating;
        message_.clear();
        pulses_ = 0;
        lastPulse_.reset();
        log(hostTime() + " guide_calibration_start" + mountFields(mountState_) + "\n", recording);
        return;
    }

    if (mode_ == GuideMode::Guiding) return;
    if (!calibration_)
    {
        message_ = "Cannot guide: calibrate first.";
        return;
    }
    GuideController::Settings settings;
    settings.tolerancePixels = tolerance_;
    if (fastPulses_.load() && !recording) settings.maxGuideSpeedPixelsPerFrame = std::numeric_limits<double>::infinity();
    settings.giveUpPixels = giveUpTolerance_;
    settings.gain = gain_;
    settings.maxPulseMs = maxPulseMs_;
    if (std::string refusal = GuideController::refusal(*calibration_, settings, o); !refusal.empty())
    {
        message_ = "Cannot guide: " + refusal;
        return;
    }
    stopActivity("Guiding requested.", recording);
    const double sinceLockX = o.estimateValid ? o.estimateDx : o.foundDx, sinceLockY = o.estimateValid ? o.estimateDy : o.foundDy;
    tracker_.startHere();
    controller_.emplace(*calibration_, settings);
    mode_ = GuideMode::Guiding;
    message_.clear();
    pulses_ = 0;
    lastPulse_.reset();
    log(hostTime() + " guide_start mount=" + quotedText(mount_->name())
            + QString(" tolerance_px=%1 give_up_px=%2 speed_px_per_frame=%3 gain=%4 max_pulse_ms=%5 settle_s=%6")
                  .arg(tolerance_, 0, 'f', 1).arg(giveUpTolerance_, 0, 'f', 1)
                  .arg(GuideController::guideSpeedPixelsPerFrame(*calibration_, frameInterval_), 0, 'f', 3)
                  .arg(settings.gain).arg(settings.maxPulseMs).arg(settings.settleSeconds)
            + QString(" zero_moved_px=%1,%2\n").arg(sinceLockX, 0, 'f', 1).arg(sinceLockY, 0, 'f', 1),
        recording);
}

void Guider::execute(const GuideDecision& decision, bool calibration, bool recording)
{
    if (decision.restartEstimate) tracker_.restartEstimate();
    if (!decision.pulse) return;
    const GuidePulse pulse = *decision.pulse;
    const auto sent = std::chrono::steady_clock::now();
    {
        std::lock_guard lock(mutex_);
        if (requests_.end || requests_.stopTracking || requests_.disconnect || requests_.unlock
            || (requests_.guide && !*requests_.guide) || !freshFrames(sent)) return;
        // Claim the dispatch before releasing the request lock. A Stop after this
        // point can prevent further pulses while this self-ending pulse is tracked.
        pulseInFlight_ = true;
    }
    pulseEndsAt_ = sent + std::chrono::milliseconds{pulse.milliseconds};
    publish();
    const LockStatus& lock = tracker_.status();
    try
    {
        mountCall([&] { mount_->pulseGuide(pulse.direction, pulse.milliseconds); });
    }
    catch (const std::exception& error)
    {
        mountError_ = error.what();
        stopActivity(std::string("The mount refused a guide pulse: ") + error.what(), recording, true);
        return;
    }
    ++pulses_;
    lastPulse_ = pulse;
    lastPulseTime_ = std::chrono::system_clock::now();
    const double settle = calibration ? Calibrator::kSettleSeconds : GuideController::Settings{}.settleSeconds;
    pulseSettledAt_ = std::max(pulseEndsAt_, std::chrono::steady_clock::now())
        + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(settle));
    QString line = utcText(lastPulseTime_)
        + QString(" guide_pulse purpose=%1 direction=%2 ms=%3")
              .arg(calibration ? "calibration" : "guiding", guideDirectionName(pulse.direction)).arg(pulse.milliseconds)
        + " estimate=" + (lock.estimateValid ? signedValue(lock.estimateDx, 2) + "," + signedValue(lock.estimateDy, 2) : QString("none"))
        + " found=" + signedValue(lock.foundDx, 2) + "," + signedValue(lock.foundDy, 2);
    if (!calibration && controller_)
        line += " ra_error_px=" + signedValue(controller_->raErrorPixels(), 2) + " dec_error_px=" + signedValue(controller_->decErrorPixels(), 2);
    line += mountFields(mountState_) + "\n";
    GuidePulseRecord record;
    record.start = lastPulseTime_;
    record.milliseconds = pulse.milliseconds;
    record.settleSeconds = settle;
    record.direction = guideDirectionName(pulse.direction);
    record.calibration = calibration;
    // The pulse is always kept for the clips. Its line goes into the watch or into a recording in Preview.
    writer_.logGuiding(recording ? line : QString(), record);
    if (!recording)
    {
        // Published first: a recording that starts now finds the pulse in stateLine().
        publish();
        log(line, false);
    }
}

bool Guider::stepMount(bool recording)
{
    if (!mount_) return false;
    const auto now = std::chrono::steady_clock::now();
    if (mode_ == GuideMode::Idle && !pulseInFlight_ && std::chrono::duration<double>(now - lastStateRead_).count() < kIdleStateSeconds) return false;
    try
    {
        mountState_ = mountCall([&] { return mount_->state(); });
        lastStateRead_ = now;
        mountError_.clear();
        if (pulseInFlight_ && now >= pulseEndsAt_ && !mountState_.pulseGuiding)
        {
            pulseInFlight_ = false;
            log(hostTime() + " guide_pulse_finished\n", recording);
        }
        else if (pulseInFlight_ && std::chrono::duration<double>(now - pulseEndsAt_).count() > Calibrator::kPulseOverrunSeconds)
        {
            pulseInFlight_ = false;
            const std::string problem = "The mount still reports a pulse after its expected end.";
            log(hostTime() + " guide_pulse_completion_unknown\n", recording);
            if (mode_ == GuideMode::Idle) message_ = problem;
            else stopActivity(problem, recording, true);
        }
    }
    catch (const std::exception& error)
    {
        lastStateRead_ = now;
        mountError_ = error.what();
        if (pulseInFlight_ && now >= pulseEndsAt_)
        {
            pulseInFlight_ = false;
            log(hostTime() + " guide_pulse_completion_unknown\n", recording);
        }
        stopActivity(std::string("The mount did not answer: ") + error.what(), recording, true);
        return true;
    }

    // A pier change invalidates calibration even when no new camera measurement arrives.
    if (calibration_ && mountState_.pierSide != calibration_->pierSide)
    {
        calibration_.reset();
        const std::string reason = "The mount changed its side of pier. Calibrate again.";
        if (mode_ == GuideMode::Guiding) stopActivity(reason, recording, true);
        else message_ = reason;
        log(hostTime() + " guide_calibration_discarded reason=\"pier side changed\"\n", recording);
    }

    const GuideObservation o = observation(mountState_);
    if (mode_ == GuideMode::Idle)
    {
        if (o.locked && freshFrames(o.now)) staleSince_.reset();
        return true;
    }
    if (const auto refusal = mountRefusal(mountState_); !refusal.empty())
    {
        stopActivity(refusal, recording, true);
        return true;
    }
    if (!freshFrames(o.now))
    {
        if (!staleSince_)
        {
            staleSince_ = o.now;
            tracker_.reacquire();
            message_ = "Waiting for fresh camera frames.";
            log(hostTime() + " guide_frames_stale\n", recording);
        }
        if (mode_ == GuideMode::Calibrating)
            stopActivity("Calibration stopped: camera frames are stale. Calibrate again.", recording);
        else if (std::chrono::duration<double>(o.now - *staleSince_).count() >= tracker_.searchSeconds())
            stopActivity("Camera frames did not recover within the guiding grace period.", recording, true);
        return true;
    }
    if (mode_ == GuideMode::Calibrating && !o.locked)
    {
        stopActivity("Calibration stopped: the feature lock was lost. Lock again before calibrating.", recording);
        return true;
    }
    if (staleSince_)
    {
        if (std::chrono::duration<double>(o.now - *staleSince_).count() >= tracker_.searchSeconds())
        {
            stopActivity("Camera frames did not recover within the guiding grace period.", recording, true);
            return true;
        }
        if (!o.locked) return true;
        staleSince_.reset();
        message_.clear();
        log(hostTime() + " guide_frames_resumed\n", recording);
    }
    if (pulseInFlight_ || o.mount.pulseGuiding || measurementArrival_ <= steppedMeasurement_ || measurementArrival_ < pulseSettledAt_)
        return true;
    steppedMeasurement_ = measurementArrival_;
    if (mode_ == GuideMode::Calibrating)
    {
        execute(calibrator_->step(o), true, recording);
        if (mode_ == GuideMode::Calibrating && calibrator_->finished())
        {
            if (calibrator_->failed())
            {
                message_ = calibrator_->failure();
                const std::string& diag = calibrator_->failureDiagnostics();
                log(hostTime() + " guide_calibration_failed reason=" + quotedText(message_)
                        + (diag.empty() ? QString() : QString(" ") + QString::fromStdString(diag)) + "\n",
                    recording);
            }
            else
            {
                calibration_ = calibrator_->result();
                const GuideCalibration& c = *calibration_;
                message_ = c.orthogonalized
                    ? std::format("Calibrated (axes measured {:.0f}°; Dec orthogonalized to RA).", c.axisAngleDegrees)
                    : "Calibrated.";
                log(hostTime() + " guide_calibration west_px_per_s=" + vectorText(c.west, 1000, 3) + " north_px_per_s="
                        + vectorText(c.north, 1000, 3) + " drift_px_per_s=" + vectorText(c.drift, 1, 3)
                        + QString(" axis_angle_deg=%1 orthogonalized=%2 backlash_ms=%3 pier=%4 arcsec_per_px=%5\n")
                              .arg(c.axisAngleDegrees, 0, 'f', 1).arg(c.orthogonalized ? "yes" : "no")
                              .arg(c.backlashMs).arg(pierSideName(c.pierSide))
                              .arg(c.arcsecPerPixel ? QString::number(*c.arcsecPerPixel, 'f', 3) : QString("unknown")),
                    recording);
            }
            mode_ = GuideMode::Idle;
            calibrator_.reset();
        }
    }
    else if (mode_ == GuideMode::Guiding)
    {
        execute(controller_->step(o), false, recording);
        if (mode_ == GuideMode::Guiding && controller_->stopped())
        {
            if (controller_->calibrationInvalid()) calibration_.reset();
            const std::string reason = controller_->stopReason();
            stopActivity(reason, recording, true);
        }
    }
    return true;
}

void Guider::run(std::stop_token stopToken)
{
    for (;;)
    {
        FramePtr frame;
        bool recording = false;
        Requests requests;
        {
            std::unique_lock lock(mutex_);
            // A calibration without a lock waits for a frame to take the automatic one from.
            const auto lockFirst = [&] {
                return requests_.calibrate && mount_ && tracker_.status().state == LockState::Off
                    && !requests_.lock && !requests_.unlock && !requests_.disconnect;
            };
            auto ready = [&] {
                return pending_ != nullptr || requests_.unlock || requests_.discontinuity || requests_.exposureChanged || requests_.connect
                    || requests_.disconnect || (requests_.calibrate && !lockFirst()) || requests_.guide || requests_.tolerance
                    || requests_.giveUpTolerance || requests_.gain || requests_.maxPulseMs || requests_.end
                    || requests_.lostAfter || requests_.stopTracking || requests_.watchSnapshot || requests_.pointing
                    || requests_.setup || requests_.abortAgain;
            };
            // With a mount, the guider also wakes to follow pulses and read the mount's state.
            if (mount_) wake_.wait_for(lock, stopToken, std::chrono::milliseconds{100}, ready);
            else wake_.wait(lock, stopToken, ready);
            if (stopToken.stop_requested()) break;
            frame = std::exchange(pending_, nullptr);
            recording = recording_;
            const bool takeLock = lockFirst();
            if (frame && takeLock) requests_.lock = Requests::Lock{};
            requests.unlock = std::exchange(requests_.unlock, false);
            requests.discontinuity = std::exchange(requests_.discontinuity, false);
            requests.exposureChanged = std::exchange(requests_.exposureChanged, false);
            framesAgainAt_ = pausedUntil_;
            // A lock is taken from a frame, so the request waits for one.
            if (frame) requests.lock = std::exchange(requests_.lock, std::nullopt);
            requests.connect = std::exchange(requests_.connect, std::nullopt);
            requests.disconnect = std::exchange(requests_.disconnect, false);
            requests.pointing = std::exchange(requests_.pointing, std::nullopt);
            requests.prediction = std::exchange(requests_.prediction, std::nullopt);
            requests.destination = std::exchange(requests_.destination, std::nullopt);
            requests.abortAgain = std::exchange(requests_.abortAgain, false);
            requests.setup = std::exchange(requests_.setup, std::nullopt);
            if (frame || !takeLock) requests.calibrate = std::exchange(requests_.calibrate, false);
            requests.discardCalibration = std::exchange(requests_.discardCalibration, false);
            requests.guide = std::exchange(requests_.guide, std::nullopt);
            requests.tolerance = std::exchange(requests_.tolerance, std::nullopt);
            requests.giveUpTolerance = std::exchange(requests_.giveUpTolerance, std::nullopt);
            requests.gain = std::exchange(requests_.gain, std::nullopt);
            requests.maxPulseMs = std::exchange(requests_.maxPulseMs, std::nullopt);
            requests.end = std::exchange(requests_.end, std::nullopt);
            // Keep the copied recording flag for this final frame and end
            // message. Later setup does not inherit a finished recording.
            if (requests.end && !monitoring_.load()) recording_ = false;
            requests.lostAfter = std::exchange(requests_.lostAfter, std::nullopt);
            requests.stopTracking = std::exchange(requests_.stopTracking, false);
            requests.watchSnapshot = std::exchange(requests_.watchSnapshot, false);
        }

        const LockStatus before = tracker_.status();
        bool locked = false, unlocked = false, measured = false;
        try
        {
            if (requests.unlock && tracker_.status().state != LockState::Off)
            {
                tracker_.unlock("Released by the observer.");
                unlocked = true;
            }
            if (requests.discontinuity)
            {
                tracker_.discontinuity();
                lastFrame_.reset();
                measurementArrival_ = {};
                steppedMeasurement_ = {};
                staleSince_.reset();
                frameIntervals_.clear();
                frameInterval_ = 0;
            }
            if (requests.exposureChanged)
            {
                // A correction still under way ends. A measurement from before gives no new one.
                steppedMeasurement_ = measurementArrival_;
                if (lockExposure_ > 0) tracker_.exposureChanged(liveExposure_.load() / lockExposure_);
            }
            if (frame && (!lastFrame_ || frame->frameIndex > lastFrame_->first || requests.lock))
            {
                noteFrame(*frame);
                if (requests.lock)
                {
                    const auto& region = requests.lock->region;
                    if (region ? tracker_.lock(*frame, *region) : tracker_.lockAutomatically(*frame)) measurementArrival_ = lastFrameArrival_;
                    staleSince_.reset();
                    lockExposure_ = liveExposure_.load();
                    locked = true;
                }
                else
                {
                    const LockState state = tracker_.status().state;
                    measured = tracker_.step(*frame);
                    if (measured && tracker_.status().lastMatch && tracker_.status().lastMatch->valid)
                        measurementArrival_ = lastFrameArrival_;
                    // A layout change releases the lock inside step.
                    unlocked = unlocked || (state != LockState::Off && tracker_.status().state == LockState::Off);
                }
            }
        }
        catch (const std::exception& error)
        {
            tracker_.unlock(std::string("The lock failed: ") + error.what());
            unlocked = true;
        }
        frame.reset();
        // The observer's lock or unlock stops guiding as planned; a lock the
        // frame's layout released, or one lost for the search time, does not.
        if (locked || unlocked)
            stopActivity(locked ? "A new lock was taken." : "The lock was released.", recording, !locked && !requests.unlock);
        else if (before.state != LockState::Lost && tracker_.status().state == LockState::Lost)
            stopActivity("The lock was lost: " + tracker_.status().message, recording, true);
        {
            std::lock_guard lock(mutex_);
            wanted_.store(tracker_.active() || requests_.lock.has_value() || requests_.calibrate);
        }

        const LockStatus& after = tracker_.status();
        logLock(before, after, locked, unlocked, measured, recording);

        bool changed = locked || unlocked || measured;
        try
        {
            if (requests.setup)
            {
                SetupResult result{SetupResult::State::Refused,"Setup conflicts with another operation."};
                if (!recording && !requests.conflictsWithSetup())
                    result = requests.setup->sync ? performSync(*requests.setup) : performSetupTurn(*requests.setup,stopToken);
                setupPosition_.reset();
                if (result.state == SetupResult::State::Unknown) motionUnknown_ = true;
                {
                    std::lock_guard lock(mutex_);
                    setupBusy_ = false;
                }
                publish();
                requests.setup->reply.set_value(std::move(result));
                changed = true;
            }
            handleMountRequests(requests, recording);
            changed = stepMount(recording) || changed;
        }
        catch (const std::exception& error)
        {
            mountError_ = error.what();
            stopActivity(std::string("Guiding failed: ") + error.what(), recording, true);
        }
        if (changed || requests.connect || requests.disconnect || requests.calibrate || requests.discardCalibration || requests.guide || requests.tolerance
            || requests.end || requests.stopTracking)
            publish();
    }

    // Leaving: guiding ends, and the mount is released on the thread that made it.
    stopActivity("SeleneWatch is closing.", false);
    try
    {
        if (mount_) mountCall([&] { mount_->disconnect(); });
    }
    catch (...)
    {
    }
    mount_.reset();
}

void Guider::logLock(const LockStatus& before, const LockStatus& after, bool locked, bool unlocked, bool measured, bool recording)
{
    // Nothing is written in Preview; the first step after Monitoring starts writes an offset line at once.
    if (!recording)
    {
        lastLogTime_.reset();
        return;
    }
    const QString time = captureUtcText(after.frameTime, after.timestampKnown);
    QString frame = QString(" frame=%1").arg(after.frameIndex);
    if (!after.timestampKnown) frame += " relative_s=" + sourceOffsetText(after.frameTime);
    QString lines;
    if (unlocked && before.state != LockState::Off)
        lines += time + " guide_unlock" + frame + " reason=" + quotedText(after.message) + "\n";
    if (locked)
    {
        if (after.state == LockState::Locked)
        {
            lines += time + " guide_lock" + frame
                + QString(" method=%1 region=%2,%3,%4,%5 binning=%6 contrast=%7 structure=%8 saturated=%9\n")
                      .arg(lockMethodName(after.method))
                      .arg(after.region.x).arg(after.region.y).arg(after.region.width).arg(after.region.height)
                      .arg(after.binning).arg(after.quality.contrast, 0, 'f', 1)
                      .arg(after.quality.structureRatio, 0, 'f', 3).arg(after.quality.saturatedFraction, 0, 'f', 3);
        }
        else
        {
            lines += time + " guide_refused" + frame + " reason=" + quotedText(after.message) + "\n";
        }
        lastLogTime_ = after.intervalTime;
    }
    if (!measured)
    {
        log(lines, recording);
        return;
    }

    if (after.state != before.state)
    {
        lines += time + QString(" guide_state state=\"%1\"").arg(lockStateName(after.state)) + frame
            + " reason=" + quotedText(after.message) + "\n";
    }
    if (after.templateRefreshes > before.templateRefreshes)
    {
        lines += time + QString(" guide_template_refresh count=%1").arg(after.templateRefreshes) + frame + "\n";
    }
    const bool due = !lastLogTime_ || after.intervalTime < *lastLogTime_
        || after.intervalTime - *lastLogTime_ >= std::chrono::seconds{1};
    if (due && after.lastMatch)
    {
        const LockMatch& match = *after.lastMatch;
        lines += time + QString(" guide_offset state=\"%1\" mode=%2").arg(lockStateName(after.state), guideModeName(mode_)) + frame
            + QString(" region=%1,%2,%3,%4 binning=%5")
                  .arg(after.region.x).arg(after.region.y).arg(after.region.width).arg(after.region.height).arg(after.binning)
            + " dx=" + signedValue(match.dx, 2) + " dy=" + signedValue(match.dy, 2)
            + " score=" + QString::number(match.score, 'f', 3) + (match.valid ? " valid=yes" : " valid=no")
            + (after.estimateValid
                      ? " estimate_dx=" + signedValue(after.estimateDx, 2) + " estimate_dy=" + signedValue(after.estimateDy, 2)
                      : QString(" estimate=none"))
            + QString(" samples=%1\n").arg(after.estimateSamples);
        lastLogTime_ = after.intervalTime;
        if (after.timestampKnown)
        {
            // Kept by the writer so a clip can say what guiding was doing at its trigger.
            GuideStateRecord record;
            record.time = after.frameTime;
            record.state = std::string(lockStateName(after.state))
                + (mode_ == GuideMode::Idle ? "" : std::string(", ") + guideModeName(mode_));
            record.dx = after.foundDx;
            record.dy = after.foundDy;
            writer_.logGuiding(lines, std::nullopt, record);
            return;
        }
    }
    log(lines, recording);
}
