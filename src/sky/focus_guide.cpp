#include "sky/focus_guide.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

using std::chrono::milliseconds;

// The exposures of the search, in seconds.
constexpr double kTrials[] = {0.03, 0.1, 0.2};
constexpr double kShorter = 0.4, kLonger = 2.5;
// A star this clear needs no longer exposure.
constexpr double kClearEnough = 40;
// Below this its own noise can spoil the readings.
constexpr double kFaint = 15;
// The exposure for a star is such that it still stands out like this while it is wide, and no
// longer than it takes to fill the camera's range when it is as sharp as this, in blocks.
constexpr double kStandsOutWide = 40, kSharp = 2;
// Noise alone scatters the width by this share, divided by how clear the star is. Measured on
// drawn stars 2 to 13 pixels wide.
constexpr double kScatter = 0.65;
// Readings whose mean is less certain than this share of the width say nothing.
constexpr double kUncertain = 0.12;
// Widths that differ by more than this share are never called the same.
constexpr double kSame = 0.1;
// Advice needs so many readings over so long a time.
constexpr size_t kReadings = 5;
constexpr milliseconds kTime{750};

double distance(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

double middle(std::vector<double> values)
{
    std::ranges::nth_element(values, values.begin() + ptrdiff_t(values.size() / 2));
    return values[values.size() / 2];
}

} // namespace

void FocusGuide::forgetReadings()
{
    readings_.clear();
    missed_ = 0;
    restless_ = kRestless;
}

void FocusGuide::forgetStar()
{
    forgetReadings();
    last_.reset();
    others_.clear();
    fitted_ = false;
    seenTimes_ = 0;
    forgetWidths();
}

void FocusGuide::forgetWidths()
{
    rest_.reset();
    bestBefore_.reset();
    widest_ = 0;
    sharpened_ = false;
    widened_ = 0;
}

void FocusGuide::stop() { *this = {}; }

void FocusGuide::search(const Exposure& exposure)
{
    stop();
    exposure_ = exposure;
    phase_ = Phase::Searching;
    say_ = Say::Searching;
    if (exposure_.canChange())
        for (const double wanted : kTrials)
        {
            const double seconds = std::clamp(wanted, exposure_.shortest, exposure_.longest);
            // The present exposure needs no change.
            const double trial = std::abs(std::log(seconds / exposure_.now)) < 0.25 ? exposure_.now : seconds;
            if (trials_.empty() || trial > 1.1 * trials_.back()) trials_.push_back(trial);
        }
    else trials_ = {exposure_.now};
    nextTrial();
}

void FocusGuide::nextTrial()
{
    firstLook_.reset();
    if (!trials_.empty())
    {
        want(trials_.front());
        return;
    }
    if (!chosen_)
    {
        // The longest exposure stays: it shows the observer the most while the lens is turned.
        phase_ = Phase::Idle;
        say_ = Say::NoStar;
        return;
    }
    forgetStar();
    place_ = chosen_->star.place;
    phase_ = Phase::Following;
    say_ = Say::Wait;
    want(chosen_->exposure);
}

bool FocusGuide::want(double seconds)
{
    if (!exposure_.canChange()) return false;
    seconds = std::clamp(seconds, exposure_.shortest, exposure_.longest);
    if (std::abs(seconds - exposure_.now) <= 0.01 * exposure_.now) return false;
    wanted_ = seconds;
    if (phase_ != Phase::Searching) say_ = Say::SettingExposure;
    return true;
}

bool FocusGuide::wantLonger()
{
    const double longer = std::min(kLonger * exposure_.now, kLongest);
    return mayChangeExposure() && longer > 1.05 * exposure_.now && want(longer);
}

// Once for a star, before the lens is turned.
void FocusGuide::fitExposure(const StarWidth& star)
{
    if (!mayChangeExposure() || ++seenTimes_ < 2) return;
    // How much light there is cannot be seen then.
    if (star.overexposed && want(kShorter * exposure_.now)) return;
    if (star.clear < kFaint && wantLonger()) return;
    fitted_ = true;
    if (star.overexposed) return;
    const double brightest = 4 * std::numbers::ln2 / std::numbers::pi * star.light / (kSharp * kSharp);
    const double times = std::max(1 / brightest, kStandsOutWide / star.clear);
    if (times < 0.75) want(times * exposure_.now);
}

void FocusGuide::choose(QPointF place, double reach, const Exposure& exposure)
{
    if (phase_ == Phase::Idle) exposure_ = exposure;
    // After Lost, also when the first click was not answered yet.
    const bool sameOne = phase_ == Phase::Lost || (phase_ == Phase::Clicked && rest_);
    if (!sameOne) forgetStar();
    forgetReadings();
    last_.reset();
    wanted_.reset();
    notSeen_ = 0;
    phase_ = Phase::Clicked;
    say_ = Say::Wait;
    place_ = place;
    clickReach_ = reach;
}

FocusGuide::Work FocusGuide::work() const
{
    if (wanted_ || phase_ == Phase::Idle) return Work::None;
    return phase_ == Phase::Searching ? Work::Search : Work::Measure;
}

void FocusGuide::exposureIs(double seconds)
{
    exposure_.now = seconds;
    wanted_.reset();
    firstLook_.reset();
    forgetReadings();
    notSeen_ = seenTimes_ = 0;
    if (last_) last_->light = 0; // It sends another amount of light in another time.
}

void FocusGuide::observerChangedCamera(double seconds)
{
    exposureIs(seconds);
    forgetWidths();
    if (phase_ == Phase::Following) say_ = Say::Wait;
    exposure_.shortest = exposure_.longest = 0;
    if (phase_ == Phase::Searching) trials_ = {seconds};
}

void FocusGuide::found(std::vector<StarWidth> stars, int frameWidth, int frameHeight, Time)
{
    if (phase_ != Phase::Searching || wanted_ || trials_.empty()) return;
    if (!firstLook_)
    {
        firstLook_ = std::move(stars);
        return;
    }
    // A star is there in both frames, a satellite or a hit on the sensor is not.
    std::erase_if(stars, [this](const StarWidth& star) {
        return std::ranges::none_of(*firstLook_, [&](const StarWidth& s) { return distance(s.place, star.place) < 5; });
    });
    // A very sharp one could still be something else.
    if (std::ranges::any_of(stars, [](const StarWidth& star) { return !star.tiny(); }))
        std::erase_if(stars, [](const StarWidth& star) { return star.tiny(); });
    if (!stars.empty())
    {
        // Of those that are about as clear, the one nearest to the middle of the picture.
        const double clear = std::ranges::max(stars, {}, &StarWidth::clear).clear;
        std::erase_if(stars, [clear](const StarWidth& star) { return star.clear < 0.7 * clear; });
        const QPointF centre(frameWidth / 2.0, frameHeight / 2.0);
        const StarWidth star = std::ranges::min(stars, {}, [centre](const StarWidth& s) { return distance(s.place, centre); });
        // A longer exposure has to be worth it.
        if (!chosen_ || star.clear > 1.15 * chosen_->star.clear) chosen_ = Trial{star, exposure_.now};
    }
    trials_.erase(trials_.begin());
    if (chosen_ && chosen_->star.clear >= kClearEnough) trials_.clear();
    nextTrial();
}

// Twinkling changes the light of a star a little, and so does a thin cloud.
bool FocusGuide::alike(const StarWidth& star) const
{
    if (!last_ || last_->light <= 0 || star.overexposed) return true;
    // Overexposed, it showed less light than it has.
    return star.light > 0.35 * last_->light && (last_->overexposed || star.light < 3 * last_->light);
}

// The chosen star among everything that stands out near its last place. Out of focus it is
// wider, but its light stays the same. Empty when it is not there or when another one could
// be it.
std::optional<StarWidth> FocusGuide::sameStar(const std::vector<StarWidth>& near) const
{
    std::vector<StarWidth> possible;
    for (const StarWidth& star : near)
    {
        const double away = distance(star.place, place_);
        // A hot pixel is no star that has suddenly become sharp somewhere else.
        const bool hot = last_ && star.tiny() && star.width < 0.6 * last_->width && away > 4;
        if (away <= kFocusReach && !hot && alike(star)) possible.push_back(star);
    }
    if (possible.empty()) return {};
    std::ranges::sort(possible, {}, [this](const StarWidth& star) { return distance(star.place, place_); });
    const StarWidth& first = possible.front();
    const double jump = distance(first.place, place_);
    if (jump <= 4) return first;
    if (possible.size() > 1 && distance(possible[1].place, place_) < 2 * jump + 6) return {};
    // After a nudge a neighbour can stand here. Then the others do not stand around it as before.
    if (!others_.empty() && std::ranges::none_of(others_, [&](QPointF offset) {
            return std::ranges::any_of(near, [&](const StarWidth& s) { return distance(s.place, first.place + offset) < 4; }); }))
        return {};
    return first;
}

void FocusGuide::measured(const std::vector<StarWidth>& near, Time now)
{
    if (wanted_ || (phase_ != Phase::Clicked && phase_ != Phase::Following && phase_ != Phase::Lost)) return;
    if (phase_ == Phase::Clicked)
    {
        const auto star = std::ranges::min_element(near, {}, [this](const StarWidth& s) { return distance(s.place, place_); });
        if (star == near.end() || distance(star->place, place_) > clickReach_)
        {
            if (++missed_ < 3 || wantLonger()) return;
            say_ = Say::NoStarHere;
            // After a click beside the lost star its best width still counts.
            phase_ = rest_ ? Phase::Lost : Phase::Idle;
            return;
        }
        if (std::ranges::any_of(near, [&](const StarWidth& other) {
                return &other != &*star && !other.tiny() && other.light > 0.4 * star->light && distance(other.place, star->place) < kFocusReach; }))
        {
            phase_ = Phase::Idle;
            say_ = Say::NotAlone;
            return;
        }
        phase_ = Phase::Following;
        take(*star, near, now);
        return;
    }
    if (const auto star = sameStar(near))
    {
        if (phase_ == Phase::Lost) say_ = Say::Wait;
        phase_ = Phase::Following;
        take(*star, near, now);
    }
    // A faint star is there in some frames and not in others.
    else if (++notSeen_ >= 3 && phase_ == Phase::Following && last_ && last_->clear < kFaint && wantLonger()) return;
    else if (++missed_ >= 4 && now - seen_ > milliseconds{1000})
    {
        phase_ = Phase::Lost;
        say_ = Say::Lost;
        forgetReadings();
    }
}

void FocusGuide::take(const StarWidth& star, const std::vector<StarWidth>& near, Time now)
{
    if (missed_ > 1) forgetReadings();
    missed_ = 0;
    seen_ = now;
    place_ = star.place;
    const double light = last_ && last_->light > 0 ? 0.8 * last_->light + 0.2 * star.light : star.light;
    last_ = star;
    last_->light = light;
    others_.clear();
    for (const StarWidth& other : near)
        if (distance(other.place, star.place) > 4 && alike(other)) others_.push_back(other.place - star.place);

    fitExposure(star);
    if (wanted_) return;
    readings_.push_back({star, now});
    while (readings_.size() > kReadings && now - readings_[1].time >= kTime) readings_.pop_front();
    if (readings_.size() >= kReadings && now - readings_.front().time >= kTime) judge();
}

void FocusGuide::judge()
{
    const size_t count = readings_.size(), half = (count + 1) / 2;
    std::vector<double> widths, clears, steps, older, newer, olderX, olderY, newerX, newerY;
    for (size_t i = 0; i < count; ++i)
    {
        const StarWidth& star = readings_[i].star;
        widths.push_back(star.width);
        clears.push_back(star.clear);
        if (i > 0) steps.push_back(star.width - readings_[i - 1].star.width);
        if (i < half) { older.push_back(star.width); olderX.push_back(star.place.x()); olderY.push_back(star.place.y()); }
        if (i >= count - half) { newer.push_back(star.width); newerX.push_back(star.place.x()); newerY.push_back(star.place.y()); }
    }
    const double width = middle(widths), clear = middle(clears);
    const int block = readings_.back().star.block;
    // The scatter from one reading to the next. An even change, as of a lens that is turned,
    // does not count as scatter.
    const double step = middle(steps);
    for (double& s : steps) s = std::abs(s - step);
    // A few readings can agree by chance.
    const double scatter = std::max(1.4826 * middle(steps) / std::numbers::sqrt2, kScatter * width / clear);
    const double uncertain = 1.25 * scatter / std::sqrt(double(count));
    if (uncertain > kUncertain * width && clear < kFaint)
    {
        say_ = Say::TooFaint;
        return;
    }
    const double allowed = std::max(0.2 * block, 2.5 * 1.25 * scatter * std::sqrt(2.0 / half));
    const double moved = std::hypot(middle(newerX) - middle(olderX), middle(newerY) - middle(olderY));
    if (std::abs(middle(newer) - middle(older)) > allowed || moved > std::max(1.0 * block, 0.15 * width) || uncertain > kUncertain * width)
    {
        ++restless_;
        return;
    }
    restless_ = 0;
    // The width of a very sharp star jumps with its place on the pixels. An overexposed one
    // covers many of them, and its width changes less with the focus.
    const double least = width < 1.6 * block ? 0.4 * block : last_->overexposed ? 0.2 * block : 0.25 * block;
    rest(width, std::max(least, std::min(3.5 * uncertain, kSame * width)));
}

void FocusGuide::rest(double width, double margin)
{
    const bool problem = say_ == Say::SettingExposure || say_ == Say::TooFaint || say_ == Say::Wait;
    if (rest_ && std::abs(width - rest_->width()) <= std::max(margin, rest_->margin))
    {
        rest_->sum += width;
        ++rest_->count;
        rest_->margin = margin;
        if (!problem) return;
    }
    else
    {
        const std::optional<double> before = rest_ ? std::optional(rest_->width()) : std::nullopt;
        if (before) bestBefore_ = std::min(*before, bestBefore_.value_or(*before));
        rest_ = Rest{width, 1, margin};
        widest_ = std::max(widest_, width);
        if (bestBefore_ && width < *bestBefore_ - margin) { sharpened_ = true; widened_ = 0; }
        else if (bestBefore_ && width > *bestBefore_ + margin && *before <= *bestBefore_ + margin) ++widened_;
        if (before)
        {
            say_ = width < *before ? Say::Sharper : Say::Wider;
            // Back at the best. It was passed when the star had got sharper before it, or when
            // the observer has tried twice from there.
            if (width <= *bestBefore_ + margin && widened_ >= (sharpened_ ? 1 : 2)) say_ = Say::CloseToBest;
            return;
        }
    }
    const bool tiny = readings_.back().star.tiny() && widest_ < 1.5 * readings_.back().star.block;
    say_ = tiny ? Say::VerySmall : Say::TryATurn;
}

FocusGuide::View FocusGuide::view() const
{
    View view;
    view.say = say_;
    view.canChangeExposure = exposure_.canChange();
    view.widest = widest_;
    if (phase_ == Phase::Following || phase_ == Phase::Lost || phase_ == Phase::Clicked) view.star = place_;
    if (rest_) view.best = std::min(rest_->width(), bestBefore_.value_or(rest_->width()));
    else view.best = bestBefore_;
    if (phase_ != Phase::Following) return view;
    if (!readings_.empty())
    {
        std::vector<double> latest;
        for (size_t i = readings_.size() - std::min(readings_.size(), kReadings); i < readings_.size(); ++i) latest.push_back(readings_[i].star.width);
        view.now = middle(latest);
        view.widest = std::max(view.widest, *view.now);
    }
    view.overexposed = last_ && last_->overexposed;
    if (say_ == Say::SettingExposure || say_ == Say::TooFaint) return view;
    view.steady = rest_ && !wanted_ && restless_ < kRestless;
    if (!view.steady) view.say = Say::Wait;
    return view;
}
