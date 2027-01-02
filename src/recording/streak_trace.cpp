#include "recording/streak_trace.h"

#include "core/frame_intensity.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace {

// A spot that was seen on one frame only could be anything. It is looked for on
// the frames beside it between these distances.
constexpr double kMinStep = 3.5, kMaxStep = 35;
// A light is the pixels this far above the sky around it, in sigma. Their sum,
// divided by the square root of their number, decides whether it counts.
constexpr double kPixelSigma = 2.5, kMinSummedSigma = 7.5;
constexpr int kMinPixels = 3;
// A faint streak breaks into pieces. Gaps of up to this many pixels along the
// path are closed.
constexpr int kMaxGap = 4;
// How far from the expected place it may be, to the side and along the path.
constexpr double kMaxAcross = 3.5, kMaxAlong = 5, kMaxAlongShare = 0.45;
// The sky of a frame comes from the frames this far before and after it, every
// second one. Nearer ones can hold the light itself.
constexpr int kNearestSky = 12, kFarthestSky = 42, kMinSkyFrames = 8;
// Beyond each end of what the detector saw, at most this many frames.
constexpr int kMaxFramesBeyond = 30;
// A meteor can nearly go out for a moment. When this many frames in a row hold no light that
// counts, a path that is long enough goes on only if they show some when they are laid over each
// other along it, in sigma. Empty sky beside 50 such places reached 3.3 at most.
constexpr size_t kMissedTogether = 3;
constexpr double kStillLit = 4;
// A light followed for longer is an aircraft or a satellite, and its path is known.
constexpr double kMaxFollowedSeconds = 2;
// A path of single spots passes this far and stays this close to a steady motion.
constexpr size_t kMinFrames = 3;
constexpr double kMinPathPixels = 10, kMaxScatter = 4.5, kMaxScatterAcross = 2.5;
// With longer exposures a meteor is on one frame.
constexpr double kMaxFrameSeconds = 0.2;
// Each one needs the light around it on about forty frames.
constexpr size_t kMostSpots = 32;

double length(QPointF v) { return std::hypot(v.x(), v.y()); }
double dot(QPointF a, QPointF b) { return a.x() * b.x() + a.y() * b.y(); }
double cross(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }

double median(BudgetVector<float> values)
{
    if (values.empty()) return 0;
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

// A piece of one frame, in sigma above the sky of the frames around it.
// Places are in the detector's reference coordinates.
struct Tile
{
    QRect area;
    BudgetVector<float> sigma;
    float at(QPoint p) const
    {
        return area.contains(p) ? sigma[static_cast<size_t>(p.y() - area.top()) * area.width() + p.x() - area.left()] : 0;
    }
};

// One light on one frame: its pixels, its place and its shape.
struct Spot
{
    QPointF centre;
    int pixels{0};
    double peak{0}, summed{0};
    double length{1}, elongation{1};
    QPointF axis;
    std::vector<QPoint> places;
};

// Follows the lights of one clip. It lives for one call of traceStreaks.
class Tracer
{
public:
    Tracer(const std::vector<FramePtr>& frames, const StreakTraceRequest& request, double frameSeconds)
        : frames_(frames), request_(request), frameSeconds_(frameSeconds)
        , picture_(0, 0, frames.front()->width, frames.front()->height)
        , budget_(frames.front()->data.get_allocator().budget), masked_(BudgetAllocator<uint8_t>(budget_))
    {
        if (!request.mask.empty())
        {
            masked_.assign(static_cast<size_t>(picture_.width()) * picture_.height(), 0);
            request.mask.fill(picture_.width(), picture_.height(), masked_.data());
        }
        for (const FramePtr& frame : frames)
        {
            const auto offset = request.offsets.find(frame->frameIndex);
            offsets_.push_back(offset == request.offsets.end() ? QPoint() : offset->second);
        }
    }

    StreakTraces run()
    {
        StreakTraces result;
        const std::vector<PatchPoint>& patches = request_.patches;
        std::vector<bool> known(patches.size(), false);
        const auto keep = [&](Path path) {
            StreakTrace trace = traceOf(path);
            for (size_t i = 0; i < patches.size(); ++i)
                if (std::any_of(trace.points.begin(), trace.points.end(), [&](const TracePoint& p) { return isSameLight(p, patches[i]); }))
                    known[i] = true;
            const bool again = std::any_of(result.paths.begin(), result.paths.end(), [&](const StreakTrace& other) { return sameTrace(other, trace); });
            if (!again && std::any_of(trace.points.begin(), trace.points.end(), [](const TracePoint& p) { return !p.detected; }))
                result.paths.push_back(std::move(trace));
        };

        for (const SkyPath& followed : skyPaths(patches))
        {
            for (size_t i : followed.points) known[i] = true;
            if (followed.seconds > kMaxFollowedSeconds || followed.pixelsPerSecond * frameSeconds_ < kMinStep) continue;
            ++result.tried;
            if (auto path = beyond(followed)) keep(std::move(*path));
        }

        std::vector<size_t> alone;
        for (size_t i = 0; i < patches.size(); ++i)
            if (!known[i]) alone.push_back(i);
        std::stable_sort(alone.begin(), alone.end(), [&](size_t a, size_t b) { return patches[a].sigma > patches[b].sigma; });
        size_t spots = 0;
        for (size_t i : alone)
        {
            if (known[i]) continue;
            if (spots++ >= kMostSpots) { ++result.leftOut; continue; }
            ++result.tried;
            if (auto path = fromOneSpot(patches[i])) keep(std::move(*path));
        }
        return result;
    }

private:
    // Positions in the clip, with the light found there.
    using Path = std::map<size_t, Spot>;
    struct Motion
    {
        QPointF middle, perSecond;
        double seconds{0};
        QPointF at(double t) const { return middle + perSecond * (t - seconds); }
    };

    double secondsAt(size_t f) const { return std::chrono::duration<double>(frames_[f]->timestamp - frames_.front()->timestamp).count(); }

    std::optional<size_t> positionOf(uint64_t frameIndex) const
    {
        const auto at = std::lower_bound(frames_.begin(), frames_.end(), frameIndex,
            [](const FramePtr& frame, uint64_t index) { return frame->frameIndex < index; });
        if (at == frames_.end() || (*at)->frameIndex != frameIndex) return std::nullopt;
        return static_cast<size_t>(at - frames_.begin());
    }

    // The frame after f follows it without a gap and in time.
    bool goesOn(size_t f) const
    {
        if (f + 1 >= frames_.size() || frames_[f + 1]->frameIndex != frames_[f]->frameIndex + 1) return false;
        const double step = secondsAt(f + 1) - secondsAt(f);
        return step > 0.5 * frameSeconds_ && step < 1.5 * frameSeconds_;
    }

    std::optional<size_t> beside(size_t f, int direction) const
    {
        if (direction > 0) return goesOn(f) ? std::optional(f + 1) : std::nullopt;
        return f > 0 && goesOn(f - 1) ? std::optional(f - 1) : std::nullopt;
    }

    std::optional<Tile> lightAround(size_t f, QPointF centre, int radius) const
    {
        const std::vector<size_t> sky = framesOfSky(frames_.size(), f);
        if (sky.empty()) return std::nullopt;
        const QPoint middle = centre.toPoint();
        QRect area(middle.x() - radius, middle.y() - radius, 2 * radius + 1, 2 * radius + 1);
        area &= picture_.translated(-offsets_[f]);
        for (size_t k : sky) area &= picture_.translated(-offsets_[k]);
        if (area.width() < 5 || area.height() < 5) return std::nullopt;

        const size_t pixels = static_cast<size_t>(area.width()) * area.height();
        BudgetVector<double> sum(pixels, 0.0, BudgetAllocator<double>(budget_)), squares(sum);
        const auto each = [&](size_t k, const auto& use) {
            const Frame& frame = *frames_[k];
            size_t i = 0;
            for (int y = area.top(); y <= area.bottom(); ++y)
                for (int x = area.left(); x <= area.right(); ++x) use(i++, x + offsets_[k].x(), y + offsets_[k].y(), frame);
        };
        for (size_t k : sky)
            each(k, [&](size_t i, int x, int y, const Frame& frame) {
                const double value = frameIntensity(frame, x, y);
                sum[i] += value;
                squares[i] += value * value;
            });
        const BudgetAllocator<float> charged(budget_);
        Tile tile{area, BudgetVector<float>(pixels, 0.0f, charged)};
        BudgetVector<float> noise(pixels, 0.0f, charged), rise(charged), usual(charged);
        rise.reserve(pixels);
        usual.reserve(pixels);
        std::vector<bool> seen(pixels, true);
        each(f, [&](size_t i, int x, int y, const Frame& frame) {
            const double n = static_cast<double>(sky.size()), mean = sum[i] / n;
            noise[i] = static_cast<float>(std::sqrt(std::max(0.0, squares[i] / n - mean * mean)));
            tile.sigma[i] = static_cast<float>(frameIntensity(frame, x, y) - mean);
            seen[i] = masked_.empty() || !masked_[static_cast<size_t>(y) * picture_.width() + x];
            if (!seen[i]) return;
            rise.push_back(tile.sigma[i]);
            usual.push_back(noise[i]);
        });
        const double level = median(std::move(rise));
        const double least = std::max(request_.minNoiseAdu, 0.8 * median(std::move(usual)));
        for (size_t i = 0; i < pixels; ++i)
            tile.sigma[i] = seen[i] ? static_cast<float>((tile.sigma[i] - level) / std::max<double>(noise[i], least)) : 0;
        return tile;
    }

    // The lights in a tile. With the direction of the path, pieces of one
    // streak that lie behind each other are one light.
    std::vector<Spot> spotsIn(const Tile& tile, std::optional<QPointF> direction) const
    {
        std::vector<QPoint> reach;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) reach.emplace_back(x, y);
        if (direction)
            for (int step = 2; step <= kMaxGap; ++step)
            {
                reach.push_back((*direction * step).toPoint());
                reach.push_back((*direction * -step).toPoint());
            }
        std::vector<bool> taken(tile.sigma.size(), false);
        const auto take = [&](QPoint p) {
            if (tile.at(p) < kPixelSigma) return false;
            const size_t i = static_cast<size_t>(p.y() - tile.area.top()) * tile.area.width() + p.x() - tile.area.left();
            if (taken[i]) return false;
            taken[i] = true;
            return true;
        };
        std::vector<Spot> spots;
        for (int y = tile.area.top(); y <= tile.area.bottom(); ++y)
            for (int x = tile.area.left(); x <= tile.area.right(); ++x)
            {
                if (!take({x, y})) continue;
                Spot spot;
                spot.places.emplace_back(x, y);
                for (size_t next = 0; next < spot.places.size(); ++next)
                    for (const QPoint& step : reach)
                        if (const QPoint p = spot.places[next] + step; take(p)) spot.places.push_back(p);
                spot.pixels = static_cast<int>(spot.places.size());
                if (spot.pixels < kMinPixels) continue;
                measure(tile, spot);
                spots.push_back(std::move(spot));
            }
        return spots;
    }

    static void measure(const Tile& tile, Spot& spot)
    {
        double light = 0;
        for (const QPoint& p : spot.places)
        {
            const double sigma = tile.at(p);
            light += sigma;
            spot.peak = std::max(spot.peak, sigma);
            spot.centre += QPointF(p) * sigma;
        }
        spot.centre /= light;
        spot.summed = light / std::sqrt(static_cast<double>(spot.pixels));
        // A pixel has a width of its own, a twelfth of a square pixel.
        double xx = 1.0 / 12, yy = 1.0 / 12, xy = 0;
        for (const QPoint& p : spot.places)
        {
            const QPointF off = QPointF(p) - spot.centre;
            const double share = tile.at(p) / light;
            xx += share * off.x() * off.x();
            yy += share * off.y() * off.y();
            xy += share * off.x() * off.y();
        }
        const double angle = 0.5 * std::atan2(2 * xy, xx - yy), root = std::hypot((xx - yy) / 2, xy);
        spot.axis = {std::cos(angle), std::sin(angle)};
        spot.elongation = std::sqrt(((xx + yy) / 2 + root) / std::max(1.0 / 12, (xx + yy) / 2 - root));
        double from = 0, to = 0;
        for (const QPoint& p : spot.places)
        {
            const double along = dot(QPointF(p) - spot.centre, spot.axis);
            from = std::min(from, along);
            to = std::max(to, along);
        }
        spot.length = to - from + 1;
    }

    // Whether there is light at this place on that frame.
    bool isLit(size_t f, QPointF place) const
    {
        const auto tile = lightAround(f, place, 8);
        if (!tile) return false;
        double sum = 0;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) sum += std::min(5.0f, tile->at(place.toPoint() + QPoint(x, y)));
        return sum >= 2 * 9;
    }

    // Ignore brighter than, with its margin, as the detector applies it.
    bool isBesideGlare(size_t f, QPointF place) const
    {
        if (request_.ignoreAboveShare <= 0) return false;
        const double ceiling = request_.ignoreAboveShare * frameMaxCode(*frames_[f]);
        const QPoint middle = place.toPoint() + offsets_[f];
        const int margin = request_.ignoreMarginPixels;
        const QRect around = QRect(middle.x() - margin, middle.y() - margin, 2 * margin + 1, 2 * margin + 1) & picture_;
        for (int y = around.top(); y <= around.bottom(); ++y)
            for (int x = around.left(); x <= around.right(); ++x)
                if (frameIntensity(*frames_[f], x, y) > ceiling) return true;
        return false;
    }

    // Three frames earlier the light was elsewhere, so its place was dark.
    bool wasThereBefore(size_t f, QPointF place) const
    {
        return f >= 3 && (isLit(f - 3, place) || isBesideGlare(f - 3, place));
    }

    bool counts(const Spot& spot) const { return spot.summed >= kMinSummedSigma; }

    Motion motionOf(const Path& path, size_t nearest, size_t most) const
    {
        std::vector<std::pair<double, QPointF>> points;
        for (const auto& [f, spot] : path) points.emplace_back(secondsAt(f), spot.centre);
        // The end that is being followed counts: a light can slow down.
        if (points.size() > most)
        {
            if (nearest == path.begin()->first) points.resize(most);
            else points.erase(points.begin(), points.end() - static_cast<std::ptrdiff_t>(most));
        }
        Motion motion;
        for (const auto& [t, place] : points)
        {
            motion.seconds += t / static_cast<double>(points.size());
            motion.middle += place / static_cast<double>(points.size());
        }
        double spread = 0;
        for (const auto& [t, place] : points)
        {
            motion.perSecond += (place - motion.middle) * (t - motion.seconds);
            spread += (t - motion.seconds) * (t - motion.seconds);
        }
        motion.perSecond /= spread;
        return motion;
    }

    // The light where the motion puts it on this frame.
    std::optional<Spot> expectedAt(size_t f, const Motion& motion) const
    {
        const double speed = length(motion.perSecond), step = speed * frameSeconds_;
        if (!(speed > 0)) return std::nullopt;
        const QPointF expected = motion.at(secondsAt(f)), direction = motion.perSecond / speed;
        const auto tile = lightAround(f, expected, static_cast<int>(std::clamp(step + 8, 12.0, 60.0)));
        if (!tile) return std::nullopt;
        std::optional<Spot> best;
        for (Spot& spot : spotsIn(*tile, direction))
        {
            const QPointF off = spot.centre - expected;
            if (!counts(spot) || std::abs(cross(off, direction)) > kMaxAcross
                || std::abs(dot(off, direction)) > std::max(kMaxAlong, kMaxAlongShare * step)) continue;
            if (!best || spot.summed > best->summed) best = std::move(spot);
        }
        return best;
    }

    // Whether these frames together show light where the motion puts it, too faint to count
    // on any one of them. No single pixel can make it.
    bool isLitTogether(std::span<const size_t> positions, const Motion& motion) const
    {
        const double speed = length(motion.perSecond), reach = speed * frameSeconds_ / 2 + 1.5;
        const QPointF direction = motion.perSecond / speed;
        double light = 0;
        int pixels = 0;
        for (size_t f : positions)
        {
            const QPointF expected = motion.at(secondsAt(f));
            const auto tile = lightAround(f, expected, static_cast<int>(reach) + 3);
            if (!tile) return false;
            for (int y = tile->area.top(); y <= tile->area.bottom(); ++y)
                for (int x = tile->area.left(); x <= tile->area.right(); ++x)
                {
                    const QPointF off = QPointF(x, y) - expected;
                    if (std::abs(dot(off, direction)) > reach || std::abs(cross(off, direction)) > 2) continue;
                    light += std::clamp(tile->at({x, y}), -3.0f, 5.0f);
                    ++pixels;
                }
        }
        return pixels > 0 && light / std::sqrt(static_cast<double>(pixels)) >= kStillLit;
    }

    // Goes on from one end of the path, frame by frame, until the light is gone.
    void follow(Path& path, int direction) const
    {
        size_t f = direction > 0 ? path.rbegin()->first : path.begin()->first;
        std::vector<size_t> missed;
        for (int step = 0; step < kMaxFramesBeyond; ++step)
        {
            const auto next = beside(f, direction);
            if (!next) return;
            f = *next;
            const Motion motion = motionOf(path, direction > 0 ? path.rbegin()->first : path.begin()->first, 8);
            const auto spot = expectedAt(f, motion);
            if (spot && !wasThereBefore(f, spot->centre)) { path[f] = *spot; missed.clear(); continue; }
            if (path.size() <= kMinFrames) return;
            missed.push_back(f);
            if (missed.size() >= kMissedTogether && !isLitTogether(std::span(missed).last(kMissedTogether), motion)) return;
        }
    }

    // What the detector followed, with the faint frames between, before and after.
    std::optional<Path> beyond(const SkyPath& followed) const
    {
        Path path;
        for (size_t i : followed.points)
        {
            const PatchPoint& patch = request_.patches[i];
            const auto f = positionOf(patch.frameIndex);
            if (!f || (path.count(*f) && path[*f].peak >= patch.sigma)) continue;
            Spot spot;
            spot.centre = patch.centre;
            spot.pixels = patch.pixels;
            spot.peak = patch.sigma;
            spot.length = patch.length;
            path[*f] = spot;
        }
        if (path.size() < kMinFrames) return std::nullopt;
        // All frames are measured in the same way, also those of the detector.
        const Path seen = path;
        const Motion motion = motionOf(seen, seen.begin()->first, seen.size());
        for (size_t f = seen.begin()->first; f <= seen.rbegin()->first; ++f)
        {
            Motion here = motion;
            if (const auto at = seen.find(f); at != seen.end())
            {
                here.middle = at->second.centre;
                here.seconds = secondsAt(f);
            }
            if (const auto spot = expectedAt(f, here)) path[f] = *spot;
        }
        follow(path, 1);
        follow(path, -1);
        return path;
    }

    // A spot that the detector saw on one frame: does it go on beside it?
    std::optional<Path> fromOneSpot(const PatchPoint& patch) const
    {
        const auto f = positionOf(patch.frameIndex);
        if (!f) return std::nullopt;
        const auto tile = lightAround(*f, patch.centre, static_cast<int>(kMaxStep) + 5);
        if (!tile) return std::nullopt;
        std::optional<Spot> seed;
        for (Spot& spot : spotsIn(*tile, std::nullopt))
            if ((!seed || spot.summed > seed->summed) && std::any_of(spot.places.begin(), spot.places.end(),
                    [&](QPoint p) { return length(QPointF(p) - patch.centre) <= kMinPixels; })) seed = std::move(spot);
        if (!seed || wasThereBefore(*f, seed->centre) || (*f + 3 < frames_.size() && isLit(*f + 3, seed->centre))) return std::nullopt;
        const bool streak = seed->elongation >= 1.8 && seed->length >= 4;

        std::optional<Path> best;
        for (const int direction : {-1, 1})
        {
            const auto neighbour = beside(*f, direction);
            if (!neighbour) continue;
            const auto around = lightAround(*neighbour, seed->centre, static_cast<int>(kMaxStep) + 5);
            if (!around) continue;
            for (const Spot& spot : spotsIn(*around, streak ? std::optional(seed->axis) : std::nullopt))
            {
                const QPointF step = spot.centre - seed->centre;
                if (!counts(spot) || length(step) < kMinStep || length(step) > kMaxStep
                    || (streak && std::abs(dot(step, seed->axis)) < std::cos(35 * 3.14159265 / 180) * length(step))
                    || isLit(*f, spot.centre) || wasThereBefore(*neighbour, spot.centre)) continue;
                Path path{{*f, *seed}, {*neighbour, spot}};
                follow(path, direction);
                follow(path, -direction);
                follow(path, direction); // A longer path may pass over frames that stopped a short one.
                if (path.size() >= kMinFrames && isSteady(path) && (!best || path.size() > best->size())) best = std::move(path);
            }
        }
        return best;
    }

    bool isSteady(const Path& path) const
    {
        const Motion motion = motionOf(path, path.begin()->first, path.size());
        const double speed = length(motion.perSecond);
        if (!(speed > 0) || length(path.rbegin()->second.centre - path.begin()->second.centre) < kMinPathPixels) return false;
        double across = 0, all = 0;
        for (const auto& [f, spot] : path)
        {
            const QPointF off = spot.centre - motion.at(secondsAt(f));
            across += std::pow(cross(off, motion.perSecond) / speed, 2);
            all += dot(off, off);
        }
        const double n = static_cast<double>(path.size());
        return std::sqrt(across / n) <= kMaxScatterAcross && std::sqrt(all / n) <= kMaxScatter;
    }

    // Rounded as event.txt keeps it, so that the report finds the same.
    StreakTrace traceOf(const Path& path) const
    {
        StreakTrace trace;
        const auto rounded = [](double value, double steps) { return std::round(value * steps) / steps; };
        for (const auto& [f, spot] : path)
        {
            TracePoint point;
            point.frameIndex = frames_[f]->frameIndex;
            point.time = frames_[f]->timestamp;
            point.centre = {rounded(spot.centre.x(), 100), rounded(spot.centre.y(), 100)};
            point.place = point.centre.toPoint() + offsets_[f];
            point.pixels = spot.pixels;
            point.length = rounded(spot.length, 10);
            point.sigma = rounded(spot.peak, 100);
            point.summedSigma = rounded(spot.summed, 100);
            point.detected = std::any_of(request_.patches.begin(), request_.patches.end(),
                [&](const PatchPoint& patch) { return isSameLight(point, patch); });
            trace.points.push_back(point);
        }
        return trace;
    }

    // Two spots of one streak lead to the same path.
    static bool sameTrace(const StreakTrace& a, const StreakTrace& b)
    {
        size_t shared = 0;
        for (const TracePoint& p : a.points)
            for (const TracePoint& q : b.points)
                if (p.frameIndex == q.frameIndex && length(p.centre - q.centre) <= std::max(p.length, q.length) / 2 + kMaxAcross) ++shared;
        return 2 * shared >= std::min(a.points.size(), b.points.size());
    }

    const std::vector<FramePtr>& frames_;
    const StreakTraceRequest& request_;
    double frameSeconds_;
    QRect picture_;
    MemoryBudget budget_; // The frames', for everything of the size of a picture.
    BudgetVector<uint8_t> masked_;
    std::vector<QPoint> offsets_;
};

} // namespace

std::vector<size_t> framesOfSky(size_t frames, size_t position)
{
    std::vector<size_t> sky;
    for (int away = kNearestSky; away <= kFarthestSky; away += 2)
    {
        if (position >= static_cast<size_t>(away)) sky.push_back(position - away);
        if (position + away < frames) sky.push_back(position + away);
    }
    if (sky.size() < kMinSkyFrames) sky.clear();
    return sky;
}

StreakTraces traceStreaks(const std::vector<FramePtr>& frames, const StreakTraceRequest& request)
{
    StreakTraces nothing;
    BudgetVector<float> steps;
    for (size_t f = 1; f < frames.size(); ++f)
        if (frames[f]->frameIndex == frames[f - 1]->frameIndex + 1)
            steps.push_back(std::chrono::duration<float>(frames[f]->timestamp - frames[f - 1]->timestamp).count());
    const double frameSeconds = median(steps);
    if (!(frameSeconds > 0)) nothing.notLookedFor = "the frame times are not known";
    else if (frameSeconds > kMaxFrameSeconds) nothing.notLookedFor = "the frames are more than 0.2 s apart";
    if (!nothing.notLookedFor.isEmpty() || request.patches.empty()) return nothing;
    return Tracer(frames, request, frameSeconds).run();
}
