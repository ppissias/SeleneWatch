#include "ui/focus_run.h"

#include "core/frame_intensity.h"
#include "session/session.h"

#include <QtCore/QTimer>

#include <algorithm>
#include <cmath>

using namespace std::chrono_literals;

namespace {

// Dark is the middle brightness around the star, white its brightest pixel.
QImage pictureOf(const Frame& frame, QPointF place)
{
    constexpr int side = FocusRun::kPicture;
    const int left = static_cast<int>(std::lround(place.x())) - side / 2, top = static_cast<int>(std::lround(place.y())) - side / 2;
    std::vector<float> values(size_t(side) * side, -1.0f), seen;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            if (left + x >= 0 && top + y >= 0 && left + x < frame.width && top + y < frame.height)
            {
                values[size_t(y) * side + x] = static_cast<float>(frameIntensity(frame, left + x, top + y));
                seen.push_back(values[size_t(y) * side + x]);
            }
    QImage image(side, side, QImage::Format_Grayscale8);
    image.fill(0);
    if (seen.empty()) return image;
    std::ranges::nth_element(seen, seen.begin() + ptrdiff_t(seen.size() / 2));
    const float dark = seen[seen.size() / 2], bright = std::max(dark + 1, std::ranges::max(seen));
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            image.scanLine(y)[x] = static_cast<uchar>(std::clamp(30 + 225 * (values[size_t(y) * side + x] - dark) / (bright - dark), 0.0f, 255.0f));
    return image;
}

} // namespace

FocusRun::FocusRun(Session& session, QObject* parent) : QObject(parent), session_(session), timer_(new QTimer(this))
{
    timer_->setInterval(25);
    connect(timer_, &QTimer::timeout, this, &FocusRun::takeResult);
}

FocusRun::~FocusRun() = default; // Waits for the worker.

void FocusRun::begin()
{
    active_ = true;
    problem_.clear();
    if (job_) job_->stale = true;
    timer_->start();
}

static FocusGuide::Exposure exposureOf(const Session& session, const FocusRun::Range& range)
{
    const double now = session.streamInfo().liveExposureSeconds;
    if (!range || now <= 0) return {now, 0, 0};
    return {now, range->first, range->second};
}

void FocusRun::find(const Range& range, const DetectionMask& mask)
{
    begin();
    mask_ = mask;
    picture_ = {};
    guide_.search(exposureOf(session_, range));
    askCamera();
    emit changed();
}

void FocusRun::choose(QPointF place, double reach, const Range& range)
{
    begin();
    guide_.choose(place, reach, exposureOf(session_, range));
    askCamera();
    emit changed();
}

void FocusRun::stop()
{
    if (!active_) return;
    active_ = byHand_ = false;
    asked_.reset();
    if (job_) job_->stale = true;
    guide_.stop();
    picture_ = {};
    problem_.clear();
    session_.returnExposure();
    emit changed();
}

void FocusRun::observerChangedCamera()
{
    if (!active_) return;
    byHand_ = true;
    answer_.setRemainingTime(10000 + int(4000 * session_.observersExposure()));
    asked_.reset();
    if (job_) job_->stale = true;
    session_.keepExposure();
    guide_.observerChangedCamera(session_.streamInfo().liveExposureSeconds);
    emit changed();
}

void FocusRun::cameraReadBack(double exposureSeconds)
{
    if (!active_) return;
    // The answer to an earlier request.
    if (!byHand_ && asked_ && std::abs(exposureSeconds - *asked_) > 0.05 * *asked_) return;
    if (job_) job_->stale = true;
    if (byHand_) guide_.observerChangedCamera(exposureSeconds);
    else guide_.exposureIs(exposureSeconds);
    byHand_ = false;
    asked_.reset();
    emit changed();
}

void FocusRun::askCamera()
{
    const auto wanted = guide_.wantedExposure();
    if (!wanted || asked_) return;
    if (!session_.borrowExposure(*wanted))
    {
        stop();
        problem_ = "The camera did not take another exposure. Try again, or set one by hand and click a star.";
        return;
    }
    asked_ = wanted;
    // A camera may finish an exposure first.
    answer_.setRemainingTime(10000 + int(4000 * std::max(*wanted, session_.observersExposure())));
}

void FocusRun::addFrame(const FramePtr& frame, bool settling)
{
    if (!active_ || byHand_ || settling || job_ || !frame || hasTestFlash(*frame) || frame->frameIndex == lastFrame_) return;
    const FocusGuide::Work work = guide_.work();
    if (work == FocusGuide::Work::None) return;
    lastFrame_ = frame->frameIndex;
    auto read = [frame, work, place = guide_.place(), mask = mask_]() -> Found {
        if (work == FocusGuide::Work::Search) return {starsToFocus(*frame, mask), {}};
        return {starsNear(*frame, place, FocusGuide::kSurroundings), pictureOf(*frame, place)};
    };
    job_ = Job{std::async(std::launch::async, std::move(read)), work, std::chrono::steady_clock::now(), frame->width, frame->height};
}

void FocusRun::takeResult()
{
    if (asked_ && answer_.hasExpired())
    {
        stop();
        problem_ = "The camera did not confirm the exposure. Try again.";
        emit changed();
    }
    // The observer's change may have been none for the camera, which then reports nothing.
    if (byHand_ && answer_.hasExpired()) byHand_ = false;
    if (!job_)
    {
        if (!active_) timer_->stop();
        return;
    }
    if (job_->result.wait_for(0s) != std::future_status::ready) return;
    Job job = std::move(*job_);
    job_.reset();
    Found found;
    try { found = job.result.get(); }
    catch (const std::exception& ex)
    {
        if (job.stale) return;
        stop();
        problem_ = QString("The picture could not be read: %1.").arg(QString::fromUtf8(ex.what()));
        emit changed();
        return;
    }
    if (job.stale || !active_) return;
    lastReading_ = job.taken;
    if (job.work == FocusGuide::Work::Search) guide_.found(std::move(found.stars), job.width, job.height, job.taken);
    else
    {
        guide_.measured(found.stars, job.taken);
        picture_ = std::move(found.picture);
    }
    askCamera();
    emit changed();
}

FocusRun::View FocusRun::view() const
{
    View view{guide_.view(), picture_, problem_};
    // What was read stays true for a moment only.
    if (view.guide.steady && std::chrono::steady_clock::now() - lastReading_ > 1500ms)
    {
        view.guide.steady = false;
        view.guide.say = FocusGuide::Say::Wait;
    }
    return view;
}
