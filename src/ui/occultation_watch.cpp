#include "ui/occultation_watch.h"

#include <QtCore/QDir>

#include <utility>

using namespace std::chrono_literals;

namespace {

// The clock is compared this long before the start, so that the answer is there in time.
constexpr auto kClockBefore = 45s;
constexpr auto kClockLatest = 5s;
// And this long the comparison after the recording is waited for.
constexpr auto kClockPatience = 20s;

QString howFound(StarFollower::By by)
{
    switch (by)
    {
    case StarFollower::By::Others: return "the other stars";
    case StarFollower::By::Itself: return "the star itself";
    case StarFollower::By::Memory: return "its last place";
    case StarFollower::By::Nothing: break;
    }
    return {};
}

} // namespace

OccultationWatch::OccultationWatch(Session& session, QObject* parent) : QObject(parent), session_(session) {}

void OccultationWatch::setStar(const std::optional<KnownStar>& star)
{
    if (locked() || star == star_) return;
    star_ = star;
    stars_.forget();
    if (state_ == State::Done) state_ = State::Off;
}

void OccultationWatch::setTime(std::optional<Time> predicted, std::chrono::seconds before, std::chrono::seconds after)
{
    if (locked()) return;
    if (state_ == State::Done && predicted != predicted_) state_ = State::Off;
    predicted_ = predicted;
    before_ = before;
    after_ = after;
}

void OccultationWatch::setDelay(const std::optional<CameraDelay>& delay)
{
    if (state_ == State::Recording || state_ == State::Finishing || delay == note_.delay) return;
    note_.delay = delay;
    if (state_ == State::Waiting) send();
}

void OccultationWatch::mark(StarWatch::Solved solved, const std::filesystem::path& database)
{
    if (star_ && solved.frame) stars_.mark(*star_, std::move(solved), database);
}

void OccultationWatch::addFrame(const FramePtr& frame, bool settling, const Camera& camera)
{
    if (!frame) return;
    if (camera != camera_) mile_.reset(), rate_ = 0;
    camera_ = camera;
    test_ = isTestFrame(*frame);
    frameBytes_ = frame->data.size();
    const Mile now{frame->frameIndex, frame->intervalTime()};
    if (!mile_ || now.index <= mile_->index || now.time <= mile_->time) mile_ = now;
    else if (const double seconds = std::chrono::duration<double>(now.time - mile_->time).count(); seconds >= 2)
    {
        rate_ = static_cast<double>(now.index - mile_->index) / seconds;
        mile_ = now;
    }
    // While the camera takes over other settings, a frame can have the old ones.
    if (!settling) stars_.addFrame(frame, camera.settings);
}

QString OccultationWatch::recordProblem() const
{
    if (!star_) return "Choose the star first.";
    if (!predicted_) return "Enter the predicted time first.";
    if (until() <= std::chrono::system_clock::now()) return "This time has passed.";
    if (!session_.isRunning() || session_.sourceFinished()) return "Start Preview first.";
    if (session_.mode() != Session::Mode::Preview || session_.modeChangePending()) return "It is recorded in Preview. Stop the watch or the time-lapse first, and start Preview.";
    if (!camera_.live) return "It needs a camera. The time of a recording that is played has passed.";
    if (session_.recordingStatus().active || session_.recordingStartPending()) return "Another recording runs. End it first.";
    if (session_.schedule()) return "Another recording is scheduled. Clear it first in Session → Schedule a recording….";
    return {};
}

QString OccultationWatch::record()
{
    if (locked()) return {};
    if (const QString problem = recordProblem(); !problem.isEmpty()) return problem;
    const auto delay = note_.delay;
    const auto before = note_.after.record.empty() ? note_.before : note_.after;
    note_ = {};
    note_.delay = delay;
    note_.before = before;
    note_.star = *star_;
    note_.predicted = predicted_;
    note_.from = from();
    note_.until = until();
    result_.clear();
    folder_.clear();
    lastSeen_.reset();
    name_.clear();
    ended_ = {};
    afterDone_ = false;
    paused_ = false;
    state_ = State::Waiting;
    send();
    session_.scheduleRecording({from(), until(), true});
    if (from() - std::chrono::system_clock::now() > kClockLatest) ask(Asked::Before);
    return {};
}

void OccultationWatch::cancel()
{
    if (state_ == State::Recording) { session_.requestRecording(false); return; } // Its end is taken by tick().
    if (state_ != State::Waiting) return;
    stopWaiting({});
}

void OccultationWatch::stopWaiting(const QString& why)
{
    if (!paused_) session_.cancelSchedule();
    session_.setOccultation({});
    paused_ = false;
    sent_.reset();
    state_ = State::Off;
    result_ = why;
    if (!why.isEmpty()) emit message(why);
}

bool OccultationWatch::pause()
{
    if (state_ != State::Waiting || paused_) return false;
    session_.cancelSchedule();
    paused_ = true;
    return true;
}

void OccultationWatch::resume()
{
    if (!std::exchange(paused_, false) || state_ != State::Waiting) return;
    if (!session_.isRunning() || session_.mode() != Session::Mode::Preview)
    {
        paused_ = true; // Nothing to take back.
        stopWaiting("The recording of the occultation is off, because Preview ended. Start Preview and switch it on again.");
        return;
    }
    session_.scheduleRecording({from(), until(), true});
}

void OccultationWatch::ask(Asked which)
{
    if (asked_ == Asked::Nothing && session_.checkClock(server_.toStdString())) asked_ = which;
}

void OccultationWatch::compareClock()
{
    if (state_ == State::Off || state_ == State::Waiting || state_ == State::Done) ask(Asked::Before);
}

std::optional<std::chrono::seconds> OccultationWatch::clockAge() const
{
    if (!clockAt_) return {};
    return std::chrono::duration_cast<std::chrono::seconds>(Steady::now() - *clockAt_);
}

void OccultationWatch::takeClock()
{
    if (asked_ == Asked::Nothing || session_.clockCheckBusy()) return;
    OccultationNote::Clock clock{session_.clockRecord()};
    if (const auto answer = session_.clockComparison())
    {
        clock.offsetMs = answer->offsetMs;
        clock.roundTripMs = answer->roundTripMs;
    }
    const Asked which = std::exchange(asked_, Asked::Nothing);
    clockAt_ = Steady::now();
    if (which == Asked::After)
    {
        note_.after = clock;
        afterDone_ = true;
        return;
    }
    // One asked before the recording and answered in it is still the one before the event.
    note_.before = clock;
    if (state_ != State::Recording && state_ != State::Finishing) note_.after = {};
}

void OccultationWatch::takeMark()
{
    const auto view = stars_.view();
    if (!view.mark || !view.solved) return;
    note_.field = view.solved->frame;
    note_.solution = view.solved->solution;
    note_.solvedAt = view.solved->utc;
    note_.solvedExposure = view.solved->exposureSeconds;
    note_.place = view.mark->place;
    note_.identified = view.mark->identified;
    note_.compared = view.mark->compared;
    note_.remark = view.mark->reason;
    if (!view.mark->inPicture)
    {
        // Another part of the sky: its picture says nothing about this star.
        note_.field = nullptr;
        note_.solution.reset();
    }
    if (view.light.frames >= 5 && state_ == State::Waiting)
        note_.light = QString("%1 frames before the recording: the light of the star was %2 times its scatter from frame to frame, it did not stand out in %3 of them, "
            "and its brightest pixel was at %4 % of the range%5").arg(view.light.frames).arg(view.light.ratio, 0, 'f', 1).arg(view.light.notSeen)
            .arg(100 * view.light.peak, 0, 'f', 0).arg(view.light.overexposed ? ", overexposed" : "");
}

void OccultationWatch::send()
{
    takeMark();
    note_.camera = camera_.name;
    note_.settings = camera_.settings;
    // Not each time: a note on its way to the recording takes a place in its queue.
    const auto same = [&] {
        return sent_ && sent_->field == note_.field && sent_->before == note_.before && sent_->seen == note_.seen && sent_->delay == note_.delay
            && sent_->settings == note_.settings && sent_->place == note_.place && (state_ != State::Waiting || sent_->light == note_.light);
    };
    if (same()) return;
    sent_ = note_;
    session_.setOccultation(note_);
}

void OccultationWatch::tick(Time now)
{
    takeClock();
    const auto status = session_.recordingStatus();
    if (state_ == State::Waiting && !paused_)
    {
        if (status.active)
        {
            state_ = State::Recording;
            note_.exposureSeconds = session_.streamInfo().liveExposureSeconds;
            note_.test = test_;
        }
        else if (!session_.schedule() && !session_.recordingStartPending())
        {
            stopWaiting(now >= until() ? "The time of the occultation passed without a frame. Nothing was recorded."
                : "The recording of the occultation is off, because Preview ended or the schedule was cleared. Start Preview and switch it on again.");
            return;
        }
        else
        {
            if (now >= until() + 2s)
            {
                stopWaiting("The time of the occultation passed without a frame. Nothing was recorded.");
                return;
            }
            const auto left = from() - now;
            if (left < kClockBefore && left > kClockLatest && (!clockAt_ || Steady::now() - *clockAt_ > kClockBefore + 15s)) ask(Asked::Before);
            send();
            return;
        }
    }
    if (state_ == State::Recording)
    {
        // Where the star was near the start and near the end.
        const auto view = stars_.view();
        if (view.place && view.by != StarFollower::By::Nothing && view.time && status.firstTime && *view.time >= *status.firstTime)
        {
            const OccultationNote::Seen seen{view.frame, *view.place, howFound(view.by)};
            if (note_.seen.empty()) note_.seen.push_back(seen);
            if (status.active) lastSeen_ = seen;
        }
        // The writer has its last frames still to write until it says why it ended.
        const bool another = !name_.isEmpty() && !status.name.isEmpty() && status.name != name_;
        if (name_.isEmpty()) name_ = status.name;
        if (!another && (status.active || status.endReason.empty()))
        {
            if (status.active) send();
            return;
        }
        // The observer can have started another recording at once: its files are not ours.
        if (!another) ended_ = status;
        folder_ = ended_.name.isEmpty() ? QString() : QDir(ended_.parentFolder).filePath(ended_.name);
        if (lastSeen_ && lastSeen_->frame != note_.seen.front().frame) note_.seen.push_back(*lastSeen_);
        state_ = State::Finishing;
        endedAt_ = Steady::now();
        session_.setOccultation({});
        sent_.reset();
    }
    if (state_ != State::Finishing) return;
    if (!afterDone_ && Steady::now() - *endedAt_ < kClockPatience)
    {
        ask(Asked::After);
        return;
    }
    finish();
}

void OccultationWatch::finish()
{
    session_.completeOccultation(ended_, note_);
    const QString problem = coverageProblem(note_, recordedSpan(ended_));
    result_ = !name_.isEmpty() && ended_.name.isEmpty() ? QString("The recording ended when another one was started: %1.").arg(name_)
        : problem.isEmpty() ? QString("The whole time was recorded, %1 frames.").arg(ended_.frames)
        : ended_.name.isEmpty() ? QString("Nothing was recorded: %1.").arg(QString::fromStdString(ended_.endReason)) : "Look at the recording: " + problem;
    if (!ended_.occultationProblem.isEmpty()) result_ += ' ' + ended_.occultationProblem;
    state_ = State::Done;
    emit finished(result_);
}
