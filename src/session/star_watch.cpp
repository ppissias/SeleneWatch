#include "session/star_watch.h"

#include "sky/star_lookup.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace {
constexpr size_t kReadings = 20;
// The star stands out in a frame when its light is this many times the noise of the sky there.
constexpr double kSeen = 5;
}

StarWatch::StarWatch() : thread_([this](std::stop_token stop) { work(stop); }) {}

StarWatch::~StarWatch()
{
    thread_.request_stop();
    wake_.notify_all();
}

void StarWatch::mark(const KnownStar& star, Solved solved, const std::filesystem::path& database)
{
    std::lock_guard lock(mutex_);
    ++run_;
    newest_.reset();
    view_ = {};
    view_.marking = true;
    order_ = Order{star, std::move(solved), database};
    wake_.notify_all();
}

void StarWatch::forget()
{
    std::lock_guard lock(mutex_);
    ++run_;
    order_.reset();
    newest_.reset();
    view_ = {};
}

void StarWatch::addFrame(FramePtr frame, const QString& settings)
{
    std::lock_guard lock(mutex_);
    if (!view_.marking && !view_.mark) return;
    newest_ = std::move(frame);
    newestSettings_ = settings;
    wake_.notify_all();
}

StarWatch::View StarWatch::view() const
{
    std::lock_guard lock(mutex_);
    return view_;
}

StarWatch::Light StarWatch::summary(const std::deque<Reading>& readings)
{
    Light light;
    light.frames = static_cast<int>(readings.size());
    if (readings.empty()) return light;
    std::vector<double> values;
    double steps = 0;
    for (size_t i = 0; i < readings.size(); ++i)
    {
        const Reading& r = readings[i];
        values.push_back(r.light);
        light.notSeen += !r.seen;
        light.overexposed += r.overexposed;
        light.peak = std::max(light.peak, r.peak);
        if (i) steps += (r.light - readings[i - 1].light) * (r.light - readings[i - 1].light);
    }
    std::ranges::nth_element(values, values.begin() + static_cast<ptrdiff_t>(values.size() / 2));
    // From one frame to the next, so that a slow drift of the light does not count.
    const double scatter = readings.size() > 1 ? std::sqrt(steps / static_cast<double>(readings.size() - 1) / 2) : 0;
    if (readings.size() >= 5 && scatter > 0) light.ratio = std::max(0.0, values[values.size() / 2] / scatter);
    return light;
}

void StarWatch::work(std::stop_token stop)
{
    std::optional<StarFollower> follower; // Of the run in hand.
    std::deque<Reading> readings;
    QString settings;
    uint64_t run = 0;
    std::unique_lock lock(mutex_);
    while (wake_.wait(lock, stop, [this] { return order_ || newest_; }))
    {
        if (run != run_)
        {
            run = run_;
            follower.reset();
            readings.clear();
        }
        if (order_)
        {
            const Order order = *std::exchange(order_, std::nullopt);
            lock.unlock();
            const Frame& frame = *order.solved.frame;
            // The whole picture and a little more.
            const double radius = std::hypot(frame.width, frame.height) / 2 * order.solved.solution.arcsecPerPixel / 3600 * 1.1;
            // Without ASTAP's database the star cannot be checked. Its place is marked all the same.
            std::vector<CatalogueStar> around;
            try { around = StarCatalogue(order.database).around(vectorTo({order.solved.solution.raDeg, order.solved.solution.decDeg}), radius); }
            catch (const std::exception&) {}
            StarMark mark = markStar(frame, order.star, order.solved.solution, order.solved.utc, around);
            lock.lock();
            if (run != run_) continue;
            view_.marking = false;
            view_.mark = mark;
            view_.solved = order.solved;
            view_.width = frame.width;
            view_.height = frame.height;
            if (!mark.inPicture) continue;
            view_.place = mark.place;
            view_.by = StarFollower::By::Memory;
            follower.emplace(std::move(mark), StarFollower::Clock::time_point(std::chrono::duration_cast<StarFollower::Clock::duration>(frame.intervalTime())));
            settings.clear();
            continue;
        }
        const FramePtr frame = std::exchange(newest_, nullptr);
        const QString now = newestSettings_;
        if (!follower) continue;
        const bool otherRegion = frame->width != view_.width || frame->height != view_.height;
        lock.unlock();
        if (otherRegion)
        {
            follower->regionChanged(frame->width, frame->height);
            readings.clear();
        }
        if (now != settings)
        {
            // The first frame can have the exposure of the solved picture or another one.
            follower->lightChanged();
            readings.clear();
            settings = now;
        }
        follower->update(*frame, StarFollower::Clock::time_point(std::chrono::duration_cast<StarFollower::Clock::duration>(frame->intervalTime())));
        const auto place = follower->place();
        const auto star = place ? lightAt(*frame, *place) : std::nullopt;
        if (star)
        {
            readings.push_back({star->light, star->peak, star->light > kSeen * star->noise, star->overexposed});
            if (readings.size() > kReadings) readings.pop_front();
        }
        lock.lock();
        if (run != run_) continue;
        view_.width = frame->width;
        view_.height = frame->height;
        view_.place = place;
        view_.by = follower->by();
        view_.others = follower->others();
        view_.frame = frame->frameIndex;
        view_.time = frame->timestampKnown ? std::optional(frame->timestamp) : std::nullopt;
        view_.light = summary(readings);
    }
}
