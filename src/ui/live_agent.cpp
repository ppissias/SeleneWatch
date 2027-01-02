#include "ui/live_agent.h"

#include "autotune/auto_tune.h"
#include "display/local_lunar_solver.h"
#include "selenewatch_version.h"
#include "settings/watch_settings.h"
#include "sky/moon_position.h"
#include "ui/cameras/camera_family_panel.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/collab_dialog.h"
#include "ui/detection_panel.h"
#include "ui/guiding_panel.h"
#include "ui/live_agent_tools.h"
#include "ui/live_picture.h"
#include "ui/mainwindow.h"
#include "ui/timelapse_panel.h"
#include "ui_mainwindow.h"

#include <QtCore/QDir>
#include <QtCore/QStorageInfo>
#include <QtCore/QTimer>

#include <chrono>
#include <future>

using namespace std::chrono_literals;

namespace {

// Some agents stop a command after two minutes, so an answer comes before that.
constexpr qint64 kLongestAnswerMs = 90000;
// Frames of a mean or a measurement keep at most this much memory from the camera.
constexpr size_t kMostFrameBytes = size_t{96} * 1024 * 1024;

} // namespace

LivePoll liveOnWorker(std::function<QJsonObject()> work)
{
    auto job = std::make_shared<std::future<QJsonObject>>(std::async(std::launch::async, std::move(work)));
    return [job]() -> std::optional<QJsonObject> {
        if (job->wait_for(0s) != std::future_status::ready) return std::nullopt;
        return job->get();
    };
}

LivePoll liveChain(LivePoll first, std::function<LivePoll(QJsonObject)> next)
{
    auto now = std::make_shared<LivePoll>(std::move(first));
    auto then = std::make_shared<std::function<LivePoll(QJsonObject)>>(std::move(next));
    return [now, then]() -> std::optional<QJsonObject> {
        auto answer = (*now)();
        if (!answer || !*then) return answer;
        const auto make = std::exchange(*then, {});
        *now = make(*answer);
        return std::nullopt;
    };
}

LiveAgent::LiveAgent(MainWindow& window)
    : window_(window)
    , link_([this](const QStringList& args, const Reply& reply) { ask(args, reply); })
    , timer_(new QTimer(this))
{
    timer_->setInterval(20);
    connect(timer_, &QTimer::timeout, this, &LiveAgent::step);
}

LiveAgent::~LiveAgent() = default;

bool LiveAgent::open(QString& error)
{
    close("The observer copied a new prompt.");
    asked_ = false;
    lastStep_.clear();
    changes_.clear();
    const bool ok = link_.open(error);
    emit changed();
    return ok;
}

void LiveAgent::close(const QString& why)
{
    if (!link_.isOpen()) return;
    endJobs(why);
    finished_.reset();
    link_.close();
    lastStep_ = "ended";
    emit changed();
}

QString LiveAgent::folder() const { return QDir(window_.session_->outputRoot()).filePath("agent"); }

// ---------------------------------------------------------------- questions and jobs

void LiveAgent::ask(const QStringList& args, const Reply& reply)
{
    const QString command = args.value(0);
    asked_ = true;
    if (command != "wait") lastStep_ = args.mid(0, 4).join(' ');
    emit changed();
    const auto refuse = [&](const QString& why) {
        reply({{"schemaVersion", 1}, {"command", command}, {"ok", false}, {"problem", why}});
    };
    try
    {
        const QStringList rest = args.mid(1);
        const auto now = [&](QJsonObject answer) {
            answer["schemaVersion"] = 1;
            answer["command"] = command;
            answer["ok"] = true;
            reply(answer);
        };
        if (command.isEmpty() || command == "help") now(help(rest));
        else if (command == "status") now(status());
        else if (command == "look") startJob(command, false, reply, look(rest));
        else if (command == "measure") startJob(command, false, reply, measure(rest));
        else if (command == "wait")
        {
            if (finished_)
            {
                reply(*std::exchange(finished_, std::nullopt));
                return;
            }
            const auto job = std::find_if(jobs_.begin(), jobs_.end(), [](const auto& j) { return j->exclusive; });
            if (job == jobs_.end()) throw Refusal{"Nothing is running."};
            if ((*job)->reply) throw Refusal{"Another command waits for this answer already."};
            (*job)->reply = reply;
            (*job)->waiting.start();
        }
        else
        {
            static const QStringList known{"preview", "camera", "lock", "guide", "mask", "detect", "timelapse", "noise", "trial"};
            if (!known.contains(command)) throw Refusal{"Unknown command: " + command + ". \"live help\" lists them all."};
            const auto busy = std::find_if(jobs_.begin(), jobs_.end(), [](const auto& j) { return j->exclusive; });
            if (busy != jobs_.end())
                throw Refusal{QString("\"%1\" is still running. \"live wait\" waits for it.").arg((*busy)->command)};
            finished_.reset();
            if (command == "preview") startJob(command, true, reply, preview());
            else if (command == "camera") startJob(command, true, reply, camera(rest));
            else if (command == "lock") startJob(command, true, reply, lock(rest));
            else if (command == "guide")
                startJob(command, true, reply, guide(rest), [this] {
                    // No more pulses of a calibration that nobody waits for. Guiding that is on stays on.
                    Guider& guider = window_.session_->guider();
                    if (guider.status().guide.mode == GuideMode::Calibrating) guider.requestGuiding(false);
                });
            else if (command == "noise")
                startJob(command, true, reply, noise(rest), [this] { window_.session_->cancelAutoTune("The agent was stopped."); });
            else if (command == "trial") startJob(command, true, reply, trial(rest), [this] { endTrial(); });
            else if (command == "mask") now(mask(rest));
            else if (command == "detect") now(detect(rest));
            else now(timelapse(rest));
        }
    }
    catch (const Refusal& refusal) { refuse(refusal.why); }
    catch (const std::exception& ex) { refuse(QString::fromUtf8(ex.what())); }
}

void LiveAgent::startJob(const QString& command, bool exclusive, const Reply& reply, Poll poll, std::function<void()> stop)
{
    auto job = std::make_unique<Job>();
    job->command = command;
    job->exclusive = exclusive;
    job->poll = std::move(poll);
    job->stop = std::move(stop);
    job->reply = reply;
    job->waiting.start();
    job->running.start();
    jobs_.push_back(std::move(job));
    timer_->start();
}

void LiveAgent::step()
{
    // A step can close the way in, which ends all jobs, so work on a copy of the list.
    std::vector<Job*> now;
    for (const auto& job : jobs_) now.push_back(job.get());
    for (Job* job : now)
    {
        const auto alive = [&] { return std::any_of(jobs_.begin(), jobs_.end(), [&](const auto& j) { return j.get() == job; }); };
        if (!alive()) continue;
        std::optional<QJsonObject> answer;
        bool ok = true;
        try { answer = job->poll(); }
        catch (const Refusal& refusal) { answer = QJsonObject{{"problem", refusal.why}}; ok = false; }
        catch (const std::exception& ex) { answer = QJsonObject{{"problem", QString::fromUtf8(ex.what())}}; ok = false; }
        if (!alive()) continue;
        if (answer)
        {
            if (!ok && job->stop) job->stop();
            (*answer)["ok"] = ok;
            finish(*job, *answer);
        }
        else if (job->reply && job->waiting.elapsed() > kLongestAnswerMs)
        {
            std::exchange(job->reply, {})({{"schemaVersion", 1}, {"command", job->command}, {"ok", true}, {"stillRunning", true},
                {"secondsSoFar", static_cast<int>(job->running.elapsed() / 1000)}, {"next", "live wait"}});
        }
    }
    stepWatchGuiding();
    if (jobs_.empty() && !watchGuiding_) timer_->stop();
}

void LiveAgent::finish(Job& job, QJsonObject answer)
{
    answer["schemaVersion"] = 1;
    answer["command"] = job.command;
    if (job.reply) job.reply(answer);
    else finished_ = answer;
    std::erase_if(jobs_, [&](const auto& j) { return j.get() == &job; });
}

void LiveAgent::endJobs(const QString& why)
{
    const auto ended = std::exchange(jobs_, {});
    for (const auto& job : ended)
    {
        if (job->stop) job->stop();
        if (job->reply) job->reply({{"schemaVersion", 1}, {"command", job->command}, {"ok", false}, {"problem", "Ended: " + why}});
    }
    if (excludedWanted_ > 0)
    {
        excludedWanted_ = 0;
        window_.updateDetectionDisplay();
    }
}

void LiveAgent::record(const QString& what, const QString& before, const QString& after)
{
    if (before == after) return;
    changes_.push_back({QDateTime::currentDateTime(), what, before, after});
    emit changed();
}

void LiveAgent::requirePicture() const
{
    if (!window_.session_->isRunning())
        throw Refusal{"There is no live picture. The observer chooses the camera; \"live preview\" then starts its picture."};
    if (!window_.latestFrame_) throw Refusal{"The first frame has not arrived yet. Try again in a few seconds."};
    if (window_.target() == Target::Sky || window_.workspace_ == WorkspaceMode::LunarAtlas)
        throw Refusal{"This works in the modes Flashes, Shadows / crossings and Time-lapse. Ask the observer to choose one at the top of the window."};
}

void LiveAgent::requireChangesAllowed() const
{
    requirePicture();
    const Session& session = *window_.session_;
    if (session.mode() == Session::Mode::Monitoring) throw Refusal{"A watch is running. While it runs you can only look and measure."};
    if (session.mode() == Session::Mode::TimeLapse || session.timeLapseFinalizing())
        throw Refusal{"A time-lapse is running. While it runs you can only look and measure."};
    if (session.recordingStatus().active || session.recordingStartPending())
        throw Refusal{"A recording is running. While it runs you can only look and measure."};
    if (const QString work = session.finishingWork(); !work.isEmpty() || session.modeChangePending())
        throw Refusal{"The window is still finishing something. Try again in a few seconds. " + work};
}

void LiveAgent::onView(const DetectionView& view)
{
    if (excludedWanted_ > 0 && view.map && view.map->kind == DetectionOverlay::Mask) excluded_ = view.map;
    settling_ = view.settling;
}

// ---------------------------------------------------------------- status

QJsonObject LiveAgent::status() const
{
    Session& session = *window_.session_;
    const bool running = session.isRunning();
    QJsonObject out{{"software", "SeleneWatch " SELENEWATCH_VERSION}, {"watch", watchName(window_.watch_)},
        {"modeInTheWindow", window_.workspace_ == WorkspaceMode::TimeLapse ? "time-lapse" : window_.detectionPanel_->watchTitle()}};
    const char* state = "stopped";
    switch (session.mode())
    {
    case Session::Mode::Stopped: break;
    case Session::Mode::Preview: state = "preview"; break;
    case Session::Mode::Monitoring: state = trialRunning() ? "trial" : "monitoring"; break;
    case Session::Mode::TimeLapse: state = trialRunning() ? "trial" : "time-lapse"; break;
    }
    out["state"] = state;
    try
    {
        requireChangesAllowed();
        out["changesAllowed"] = true;
    }
    catch (const Refusal& refusal)
    {
        out["changesAllowed"] = false;
        out["why"] = refusal.why;
    }
    out["source"] = window_.ui_->sourceComboBox->currentText();
    if (window_.latestFrame_)
    {
        const Frame& frame = *window_.latestFrame_;
        out["frame"] = QJsonObject{{"width", frame.width}, {"height", frame.height}, {"bitsPerSample", frame.significantBits},
            {"colour", frame.format == PixelFormat::RGB888 || frame.bayer != BayerPattern::None}, {"testSource", frame.testSource}};
    }
    if (running)
    {
        QJsonObject speed{{"framesPerSecond", liveRound(window_.currentFps_, 1)}, {"framesReceived", double(session.acquiredFrames())}};
        if (const auto lost = session.droppedFrames(); window_.activeCamera() && lost) speed["framesLost"] = double(*lost);
        const auto load = session.processing();
        if (load.level != ProcessingReading::Level::Measuring && load.level != ProcessingReading::Level::Unpaced)
            speed["processingLoadPercent"] = liveRound(load.loadPercent, 0);
        out["speed"] = speed;
    }
    out["camera"] = cameraStatus();
    const auto resolved = window_.resolvedObservingSite();
    QJsonObject telescope;
    if (resolved.site.apertureMm > 0) telescope["apertureMm"] = resolved.site.apertureMm;
    if (resolved.site.focalLengthMm > 0) telescope["focalLengthMm"] = resolved.site.focalLengthMm;
    if (const auto scale = resolved.arcsecPerPixel()) telescope["arcsecPerPixel"] = liveRound(*scale, 3);
    if (const PointWidth width = window_.currentPointWidth(); width.known())
        telescope["pointOfLightWidthPixels"] = liveRound(width.fwhmPixels, 1);
    out["telescope"] = telescope;

    // The exact direction of the Moon at a known time would give away the place.
    const auto utc = std::chrono::system_clock::now();
    const LunarEphemeris eph = computeLunarEphemeris(utc);
    QJsonObject moon{{"litPercent", static_cast<int>(std::lround(100 * eph.phaseFraction))}, {"waxing", eph.waxing}};
    if (window_.site_.hasPosition())
    {
        const double height = topocentricMoon(geocentricMoon(utc), *window_.site_.latitudeDeg, *window_.site_.longitudeDeg).direction.altitude;
        moon["height"] = height < 0 ? "below the horizon" : height < 20 ? "low, below 20 degrees" : height < 40 ? "20 to 40 degrees" : "above 40 degrees";
    }
    out["moonNow"] = moon;

    const QJsonObject guiding = guidingStatus();
    for (auto it = guiding.begin(); it != guiding.end(); ++it) out[it.key()] = it.value();

    const DetectionSettings settings = window_.detectionPanel_->settings();
    QJsonObject detection = QJsonObject::fromVariantMap(detectionFields(settings, window_.watch_));
    detection.remove("darkening");
    detection.remove("oneFrameSinceFeature49");
    if (window_.watch_ == Watch::MoonFlashes) detection["faintSearch"] = window_.detectionPanel_->faintSearch();
    if (window_.watch_ == Watch::Sky) detection["faintMeteors"] = window_.detectionPanel_->faintMeteors();
    out["detection"] = detection;
    out["maskShapes"] = settings.mask.count();
    if (settings.mask.count()) out["mask"] = QString::fromStdString(settings.mask.text());
    if (running && settings.stabilizeDetection)
        out["stabilization"] = stabilizationStateName(window_.latestDetection_.stabilizationState);
    if (window_.workspace_ == WorkspaceMode::TimeLapse) out["timelapse"] = timelapseStatus();

    const QStorageInfo drive(session.outputRoot());
    if (drive.isValid() && drive.isReady()) out["freeDiskGiB"] = liveRound(double(drive.bytesAvailable()) / (1024.0 * 1024 * 1024), 1);
    out["agentFolder"] = folder();
    if (area_.isValid()) out["areaMeasuredLast"] = liveBoxJson(area_);
    for (const auto& job : jobs_)
        if (job->exclusive) out["runningCommand"] = job->command;
    QJsonArray changes;
    for (const Change& change : changes_) changes << QJsonObject{{"what", change.what}, {"before", change.before}, {"after", change.after}};
    out["changes"] = changes;
    return out;
}

QJsonObject LiveAgent::guidingStatus() const
{
    const GuiderStatus all = window_.session_->guider().status();
    QJsonObject lock{{"state", lockStateName(all.lock.state)}};
    if (all.lock.state != LockState::Off)
    {
        const LockRegion& r = all.lock.region;
        lock["box"] = QJsonArray{r.x, r.y, r.width, r.height};
        lock["automatic"] = all.lock.automatic;
        lock["method"] = lockMethodName(all.lock.method);
        lock["contrast"] = liveRound(all.lock.quality.contrast, 1);
        lock["structure"] = liveRound(all.lock.quality.structureRatio, 2);
        lock["burntOutPercent"] = livePercent(all.lock.quality.saturatedFraction);
        if (all.lock.lastMatch) lock["matchScore"] = liveRound(all.lock.lastMatch->score, 2);
        lock["offsetPixels"] = QJsonArray{liveRound(all.lock.foundDx, 1), liveRound(all.lock.foundDy, 1)};
        if (all.lock.driftRateValid)
            lock["driftPixelsPerMinute"] = QJsonArray{liveRound(60 * all.lock.driftRateDx, 1), liveRound(60 * all.lock.driftRateDy, 1)};
    }
    if (!all.lock.message.empty()) lock["message"] = QString::fromStdString(all.lock.message);

    const bool simulated = window_.guidingPanel_->mountKind() == GuidingPanel::MountKind::Simulated;
    QJsonObject mount{{"chosen", simulated ? QString("simulated mount")
        : window_.ascomDriver_.isEmpty() ? QString("none") : window_.ascomDriver_}, {"connected", all.guide.mountConnected}};
    if (all.guide.mountConnected)
    {
        mount["tracking"] = all.guide.mount.tracking;
        mount["parked"] = all.guide.mount.parked;
        mount["canPulseGuide"] = all.guide.mount.canPulseGuide;
        if (all.guide.mount.altAzimuth) mount["altAzimuth"] = true;
        if (all.guide.mount.guideRateRa) mount["guideRateArcsecPerSecond"] = liveRound(3600 * *all.guide.mount.guideRateRa, 2);
    }
    if (!all.guide.mountError.empty()) mount["problem"] = QString::fromStdString(all.guide.mountError);

    QJsonObject guiding{{"state", guideModeName(all.guide.mode)}, {"calibrated", all.guide.calibration.has_value()},
        {"tolerancePixels", liveRound(all.guide.tolerancePixels, 1)}};
    if (!all.guide.calibrationProgress.empty() && all.guide.mode == GuideMode::Calibrating)
        guiding["progress"] = QString::fromStdString(all.guide.calibrationProgress);
    if (all.guide.mode == GuideMode::Guiding)
    {
        guiding["errorPixels"] = QJsonArray{liveRound(all.guide.raErrorPixels, 1), liveRound(all.guide.decErrorPixels, 1)};
        guiding["pulses"] = all.guide.pulses;
    }
    if (!all.guide.message.empty()) guiding["message"] = QString::fromStdString(all.guide.message);
    return {{"lock", lock}, {"mount", mount}, {"guiding", guiding}};
}

// ---------------------------------------------------------------- look and measure

LiveAgent::Poll LiveAgent::collectFrames(int count, std::function<Poll(std::vector<FramePtr>)> then)
{
    struct State
    {
        std::vector<FramePtr> frames;
        QElapsedTimer clock;
        std::function<Poll(std::vector<FramePtr>)> then;
        Poll next;
    };
    auto state = std::make_shared<State>();
    state->clock.start();
    state->then = std::move(then);
    return [this, state, count]() -> std::optional<QJsonObject> {
        if (state->next) return state->next();
        requirePicture();
        const FramePtr& frame = window_.latestFrame_;
        const bool another = state->frames.empty() || state->frames.back()->frameIndex != frame->frameIndex;
        if (another && !settling_)
        {
            // A new format or size starts again.
            if (!state->frames.empty() && !sameFrameLayout(*state->frames.back(), *frame)) state->frames.clear();
            state->frames.push_back(frame);
        }
        const size_t most = std::max<size_t>(1, kMostFrameBytes / std::max<size_t>(1, frame->data.size()));
        if (state->frames.size() >= std::min(most, static_cast<size_t>(count)))
            state->next = state->then(std::exchange(state->frames, {}));
        else if (state->clock.elapsed() > 30000) throw Refusal{"The camera delivered too few frames in 30 seconds."};
        return std::nullopt;
    };
}

LiveAgent::Poll LiveAgent::look(QStringList args)
{
    const LiveOptions options(args, {"--region", "--stretch", "--mean", "--show"});
    if (!options.rest.isEmpty()) throw Refusal{"\"look\" does not know " + options.rest.first() + "."};
    requirePicture();
    const QSize size(window_.latestFrame_->width, window_.latestFrame_->height);
    LivePictureRequest request;
    if (const auto region = options.text("--region")) request.region = liveBox(*region, size);
    const QString stretch = options.text("--stretch").value_or(window_.watch_ == Watch::MoonFlashes
        && window_.workspace_ != WorkspaceMode::TimeLapse ? "ground" : "sunlit");
    if (stretch == "sunlit") request.stretch = LivePictureRequest::Stretch::Sunlit;
    else if (stretch == "none") request.stretch = LivePictureRequest::Stretch::None;
    else if (stretch != "ground") throw Refusal{"--stretch is ground, sunlit or none."};
    // The dark side is drowned in noise on one frame.
    const int mean = static_cast<int>(options.number("--mean", 1, 64).value_or(stretch == "ground" ? 16 : 1));
    const QStringList show = options.text("--show").value_or("lock").split(',', Qt::SkipEmptyParts);
    for (const QString& one : show)
        if (!QStringList{"lock", "excluded", "triggers", "nothing"}.contains(one))
            throw Refusal{"--show takes lock, excluded, triggers or nothing, several with commas."};
    if (show.contains("lock"))
        if (const auto lock = window_.session_->guider().status().lock; lock.state != LockState::Off)
            request.lock = QRect(lock.region.x, lock.region.y, lock.region.width, lock.region.height)
                .translated(static_cast<int>(std::lround(lock.foundDx)), static_cast<int>(std::lround(lock.foundDy)));
    if (show.contains("triggers")) request.triggers = triggers_;
    const bool wantsExcluded = show.contains("excluded");
    if (wantsExcluded)
    {
        excluded_.reset();
        ++excludedWanted_;
        window_.session_->setDetectionDisplay(DetectionOverlay::Mask, -1, -1);
    }

    const QString path = QDir(folder()).filePath(QString("pictures/look-%1-%2.png")
        .arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")).arg(++pictures_, 3, 10, QChar('0')));
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    return collectFrames(mean, [this, request, path, stretch, size, wantsExcluded, clock](std::vector<FramePtr> frames) -> Poll {
        auto work = std::make_shared<Poll>();
        return [this, request, path, stretch, size, wantsExcluded, clock, frames, work]() mutable -> std::optional<QJsonObject> {
            if (!*work)
            {
                // The detector draws what it leaves out with one of the next frames.
                if (wantsExcluded && !excluded_ && clock->elapsed() < 6000) return std::nullopt;
                if (wantsExcluded)
                {
                    request.excluded = excluded_;
                    if (excludedWanted_ > 0 && --excludedWanted_ == 0) window_.updateDetectionDisplay();
                }
                *work = liveOnWorker([request, path, stretch, size, wantsExcluded, frames = std::exchange(frames, {})] {
                    const FramePtr mean = meanFrame(frames);
                    const LivePicture picture = drawLivePicture(*mean, request);
                    QDir().mkpath(QFileInfo(path).path());
                    if (!picture.image.save(path, "PNG")) throw Refusal{"The picture could not be saved: " + path};
                    QJsonObject out{{"picture", path}, {"region", liveBoxJson(picture.region)},
                        {"frame", QJsonArray{size.width(), size.height()}}, {"picturePixelsPerFramePixel", liveRound(picture.pixelsPerFramePixel, 3)},
                        {"stretch", stretch}, {"blackAtPercent", livePercent(picture.black)}, {"whiteAtPercent", livePercent(picture.white)},
                        {"framesAveraged", static_cast<int>(frames.size())},
                        {"note", "The numbers at the edges are frame pixels, as in every command."}};
                    if (request.lock) out["lockBox"] = "green";
                    if (!request.triggers.empty()) out["triggersOfTheLastTrial"] = "yellow circles";
                    if (wantsExcluded)
                    {
                        out["excluded"] = picture.excludedShare ? "red stripes: not searched for flashes or shadows"
                            : "not known yet: the detection is still learning the picture. Try again in a few seconds.";
                        if (picture.excludedShare) out["excludedPercentOfThisRegion"] = livePercent(*picture.excludedShare);
                    }
                    return out;
                });
            }
            return (*work)();
        };
    });
}

namespace {

// In time-lapse the sunlit Moon or the planet is what must be exposed well.
TuneWorkflow workflowOf(const DetectionSettings& settings, bool timelapse)
{
    return timelapse ? TuneWorkflow::MoonTransits : tuneWorkflow(Target::Moon, settings);
}

} // namespace

LiveAgent::Poll LiveAgent::measureArea(const QRect& area, bool limb)
{
    const TuneAim aim = tuneAim(workflowOf(window_.detectionPanel_->settings(), window_.workspace_ == WorkspaceMode::TimeLapse));
    Poll brightness = collectFrames(12, [area, aim](std::vector<FramePtr> frames) -> Poll {
        return liveOnWorker([area, aim, frames] {
            const Frame& frame = *frames.back();
            TuneArea pixels{frame.width, frame.height, {}};
            const QRect box = area.intersected(QRect(0, 0, frame.width, frame.height));
            if (!box.isEmpty())
            {
                pixels.inside.assign(static_cast<size_t>(frame.width) * frame.height, 0);
                for (int y = box.top(); y <= box.bottom(); ++y)
                    std::fill_n(pixels.inside.begin() + static_cast<ptrdiff_t>(y) * frame.width + box.x(), box.width(), uint8_t{1});
            }
            const auto histogram = areaHistogram(frame, pixels, aim.high, 32);
            if (!histogram) throw Refusal{"The area has no pixels."};
            TemporalNoise noise;
            for (const FramePtr& one : frames) noise.add(*one, pixels);
            const double level = aim.brightest ? histogram->bright : histogram->median;
            QJsonArray counts;
            for (const uint32_t count : histogram->bins) counts << double(count);
            QJsonObject out{{"area", box.isEmpty() ? QJsonArray{0, 0, frame.width, frame.height} : liveBoxJson(box)},
                {"medianPercent", livePercent(histogram->median)}, {"darkest5Percent", livePercent(histogram->low)},
                {"brightest5Percent", livePercent(histogram->high)}, {"brightestTenthPercent", livePercent(histogram->bright)},
                {"shareAtBlackPercent", livePercent(histogram->atZero)}, {"shareBurntOutPercent", livePercent(histogram->atMax)},
                {"fullScale", histogram->maxCode},
                {"wanted", QJsonObject{{"of", aim.brightest ? "brightestTenthPercent" : "medianPercent"},
                    {"lowPercent", livePercent(aim.low)}, {"highPercent", livePercent(aim.high)}, {"bestPercent", livePercent(aim.aim)}}},
                {"inTheWantedRange", level >= aim.low && level <= aim.high && histogram->atMax < 0.01},
                {"histogram", QJsonObject{{"fromPercent", 0}, {"toPercent", livePercent(histogram->top)}, {"counts", counts}}}};
            if (const auto spread = noise.median()) out["noiseFrameToFramePercent"] = livePercent(*spread);
            return out;
        });
    });
    if (!limb) return brightness;
    return liveChain(std::move(brightness), [this](QJsonObject measured) -> Poll {
        window_.startLimbMeasurement();
        return [this, measured]() mutable -> std::optional<QJsonObject> {
            if (window_.limbRun_) return std::nullopt;
            measured["limb"] = window_.limbResult_;
            if (const PointWidth width = window_.currentPointWidth(); width.known())
                measured["pointOfLightWidthPixels"] = liveRound(width.fwhmPixels, 1);
            return measured;
        };
    });
}

LiveAgent::Poll LiveAgent::measure(QStringList args)
{
    const LiveOptions options(args, {"--area"}, {"--limb"});
    if (!options.rest.isEmpty()) throw Refusal{"Write the area as --area X,Y,W,H."};
    requirePicture();
    QRect area;
    if (const auto text = options.text("--area"))
    {
        area = liveBox(*text, {window_.latestFrame_->width, window_.latestFrame_->height});
        area_ = area;
    }
    return measureArea(area, options.has("--limb"));
}
