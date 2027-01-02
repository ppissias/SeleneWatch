#include "sky/focus_meter.h"

#include <algorithm>
#include <cmath>

using namespace std::chrono_literals;

namespace {
constexpr int kTries = 5, kNeeded = 3; // A few good edges before committing to the limb.
constexpr auto kGap = 1s;             // No line across a pause longer than this.
constexpr auto kWindow = 2500ms;      // Smooth the fluctuations of the air.
constexpr auto kSpan = 2s;            // A short glimpse cannot set Best.
constexpr int kReadings = 3;          // Enough for the median to ignore one bad width.
constexpr auto kRetry = 1s;           // Rest between unsuccessful rounds.
constexpr int kMisses = 3;            // Then search the whole picture.
constexpr auto kReplace = 3s;         // Give the original star time to return.
constexpr double kWidest = 16;         // Blocks. Beyond this a ring can look narrow.
constexpr double kMinimumReach = 6;   // Native pixels around a click.
constexpr double kSamePlace = 5;      // Confirm a new star at its place, as in FocusGuide.
constexpr double kMove = 0.125;       // Fraction of the short side for a change of scene.
constexpr auto kClickMessage = 2s;    // Keep a missed click visible as readings continue.

double distance(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

double median(std::vector<double>& values)
{
    std::ranges::sort(values);
    return (values[values.size() / 2] + values[(values.size() - 1) / 2]) / 2;
}

bool alike(const StarWidth& before, const StarWidth& star)
{
    // Allow for twinkling and thin cloud. A clipped measurement gives only a lower bound.
    constexpr double low = 0.35, high = 3;
    if (star.tiny() && !before.tiny()) return false;
    return star.overexposed || before.light <= 0 ||
        (star.light >= low * before.light && (before.overexposed || star.light <= high * before.light));
}
} // namespace

void FocusMeter::start(QSize size, bool colour)
{
    *this = FocusMeter{};
    size_ = size;
    view_.colour = colour;
}

void FocusMeter::edge(Time now)
{
    if (view_.colour) return;
    start(size_, false);
    view_.target = Target::Edge;
    lastSeen_ = now;
}

void FocusMeter::click(QPointF place, double reach)
{
    click_ = Work{Work::Near, place, std::max(kMinimumReach, reach)};
    view_.badClick = false;
}

void FocusMeter::settling(bool active, Time now)
{
    if (active && !settling_)
    {
        if (!view_.readings.empty()) view_.marks.push_back({now, Mark::CameraChanged});
        if (view_.star) view_.star->light = 0;
        confirm_.reset();
    }
    settling_ = active;
}

void FocusMeter::tick(Time now)
{
    while (!view_.readings.empty() && now - view_.readings.front().time > history) view_.readings.pop_front();
    while (!view_.marks.empty() && now - view_.marks.front().time > history) view_.marks.pop_front();
    if (now >= messageUntil_) view_.badClick = false;
    if (view_.target != Target::Looking && now - lastSeen_ > kGap)
    {
        view_.missing = true;
        view_.now.reset();
        view_.places.clear();
    }
}

FocusMeter::Work FocusMeter::work(Time now) const
{
    if (settling_) return {};
    if (click_) return *click_;
    if (confirm_) return {Work::Near, confirm_->place, kSamePlace};
    if (view_.target == Target::Star)
    {
        if (missed_ >= kMisses) return {Work::Search};
        return {Work::Near, view_.star->place, kFocusReach};
    }
    if (view_.target == Target::Edge) return {Work::Edge};
    if (view_.nothing && now < retryAt_) return {};
    return {view_.colour || tries_ >= kTries ? Work::Search : Work::Edge};
}

FocusMeter::Result FocusMeter::measure(const Frame& frame, Work task)
{
    Result result;
    if (task.kind == Work::Edge) result.edge = measureLimbWidth(frame);
    else if (task.kind == Work::Search)
        for (const auto& star : starsToFocus(frame, {}))
            result.spots.push_back({star, !star.tiny() && onPlainSky(frame, star)});
    else if (task.kind == Work::Near)
        for (const auto& star : starsNear(frame, task.place, task.reach)) result.spots.push_back({star});
    return result;
}

void FocusMeter::retry(Time now)
{
    view_.nothing = true;
    retryAt_ = now + kRetry;
    tries_ = 0;
    trial_.clear();
    view_.readings.clear();
    view_.places.clear();
}

void FocusMeter::lookForStar(const std::vector<Spot>& spots, Time now)
{
    const bool lost = view_.target == Target::Star;
    if (lost)
    {
        for (const auto& s : spots)
            if (alike(*view_.star, s.star))
            {
                follow(s.star, now, false);
                return;
            }
        if (now - lastSeen_ < kReplace) return;
    }
    int total = 0, plain = 0;
    std::optional<StarWidth> clearest;
    for (const auto& s : spots)
    {
        if (s.star.tiny()) continue;
        ++total;
        if (!s.plain) continue;
        ++plain;
        if (!clearest || s.star.clear > clearest->clear) clearest = s.star;
    }
    if (plain * 2 > total) confirm_ = clearest;
    else if (!lost) retry(now);
}

void FocusMeter::accept(const Result& result, Time now)
{
    tick(now);
    const Work task = work(now);
    if (task.kind == Work::None) return;
    if (task.kind == Work::Edge)
    {
        if (view_.nothing) view_.saturated = false;
        view_.saturated = result.edge.saturated > 0 || (view_.target == Target::Looking && view_.saturated);
        if (view_.target == Target::Looking) ++tries_;
        if (result.edge.fwhmPixels)
        {
            QPointF centre;
            for (const auto& place : result.edge.places) centre += place;
            if (!result.edge.places.empty()) centre /= double(result.edge.places.size());
            if (view_.target == Target::Looking)
            {
                trial_.push_back({now, *result.edge.fwhmPixels, {}, centre});
                if (trial_.size() == kNeeded)
                {
                    view_.target = Target::Edge;
                    for (const auto& dot : trial_) read(dot.width, dot.time, dot.centre);
                    trial_.clear();
                }
            }
            else read(*result.edge.fwhmPixels, now, centre);
            if (view_.target == Target::Edge) view_.places = result.edge.places;
        }
        view_.nothing = false;
        return;
    }
    if (task.kind == Work::Search)
    {
        lookForStar(result.spots, now);
        return;
    }

    const StarWidth* nearest = nullptr;
    for (const auto& s : result.spots)
    {
        if (!click_ && !alike(confirm_ ? *confirm_ : *view_.star, s.star)) continue;
        const double away = distance(s.star.place, task.place);
        if (away <= task.reach && (!nearest || away < distance(nearest->place, task.place))) nearest = &s.star;
    }
    const bool clicked = click_.has_value(), confirming = confirm_.has_value();
    click_.reset();
    if (!nearest && clicked)
    {
        view_.badClick = true;
        messageUntil_ = now + kClickMessage;
        return;
    }
    confirm_.reset();
    if (!nearest)
    {
        if (view_.target == Target::Looking) retry(now);
        else ++missed_;
        return;
    }
    const bool other = view_.star && ((!clicked && confirming) || distance(nearest->place, view_.star->place) > kSamePlace);
    follow(*nearest, now, (clicked || confirming) && other);
}

void FocusMeter::follow(StarWidth star, Time now, bool other)
{
    if (view_.target != Target::Star)
    {
        start(size_, view_.colour);
        view_.target = Target::Star;
        lastSeen_ = now;
    }
    if (other) view_.marks.push_back({now, Mark::OtherStar});
    else if (view_.star && view_.star->light > 0)
    {
        constexpr double weight = 0.2; // Learn the usual light gradually, as in FocusGuide.
        star.light = (1 - weight) * view_.star->light + weight * star.light;
    }
    view_.star = star;
    missed_ = 0;
    if (star.width <= kWidest * star.block) read(star.width, now);
}

void FocusMeter::read(double width, Time now, QPointF centre)
{
    view_.missing = false;
    lastSeen_ = now;
    view_.readings.push_back({now, width, {}, centre});
    std::vector<double> widths, xs, ys;
    Time oldest = now;
    for (auto it = view_.readings.rbegin(); it != view_.readings.rend(); ++it)
    {
        if (now - it->time > kWindow || oldest - it->time > kGap) break;
        oldest = it->time;
        widths.push_back(it->width);
        xs.push_back(it->centre.x());
        ys.push_back(it->centre.y());
    }
    if (view_.target == Target::Edge)
    {
        const QPointF middle(median(xs), median(ys));
        if (!reference_) reference_ = middle;
        if (distance(middle, *reference_) > kMove * std::min(size_.width(), size_.height()))
        {
            view_.marks.push_back({now, Mark::PictureMoved});
            reference_ = middle;
        }
    }
    view_.now.reset();
    if (widths.size() < kReadings || now - oldest < kSpan) return;
    view_.now = median(widths);
    view_.readings.back().median = view_.now;
    if (!view_.best || *view_.now < *view_.best) view_.best = view_.now;
}
