#include "meteor_filter.h"
#include "recording/event_metadata.h"
#include "recording/ser_reader.h"
#include "core/frame_intensity.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <limits>

namespace {
using Decision = MeteorReview::Decision;

MeteorReview uncertain(const QString& why) { return {Decision::Review, why}; }

// Separate the two speed bands on the December sky replay. The gap between
// them is deliberately inconclusive. Require both measures to agree before
// rejecting a slow track when a calibrated scale is available.
struct SpeedLimits
{
    double slow, fast; // pixels per second
    SpeedLimits(int width, std::optional<double> scale)
        : slow(width * 0.02), fast(width * 0.05)
    {
        if (scale)
        {
            slow = std::min(slow, 3600.0 / *scale);
            fast = std::min(fast, 10800.0 / *scale);
        }
    }
};

double distance(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

// A straight path alone could also be a blinking aircraft. Require a real
// advance between consecutive source frames, not consecutive detections.
bool fastPair(const PatchPoint& a, const PatchPoint& b, const SpeedLimits& limits)
{
    const double dt = std::chrono::duration<double>(b.time - a.time).count();
    const double step = distance(a.centre, b.centre);
    return b.frameIndex == a.frameIndex + 1 && dt > 0 && step >= 2.0 && step / dt >= limits.fast;
}

bool fastTrack(const std::vector<PatchPoint>& points, const SpeedLimits& limits)
{
    if (points.size() == 2)
    {
        const auto& a = points.front();
        const auto& b = points.back();
        return fastPair(a, b, limits) && a.track && a.track == b.track
            && std::max(a.elongation, b.elongation) >= 1.5
            && distance(a.centre, b.centre) <= 4 * std::max(a.length, b.length) + 4;
    }
    // Each path is judged by its own points, whatever else was lit on the
    // same frames.
    for (const SkyPath& path : skyPaths(points))
    {
        if (path.pixelsPerSecond < limits.fast) continue;
        for (size_t i = 1; i < path.points.size(); ++i)
        {
            const auto& a = points[path.points[i - 1]];
            const auto& b = points[path.points[i]];
            if (!fastPair(a, b, limits)) continue;
            // The step between the two frames must suit the speed of the whole path.
            const double dt = std::chrono::duration<double>(b.time - a.time).count();
            if (distance(a.centre, b.centre) <= 3 * path.pixelsPerSecond * dt) return true;
        }
    }
    return false;
}

// The light that was traced through the clip's frames when it was saved.
bool fastTrace(const StreakTrace& trace, const SpeedLimits& limits)
{
    std::vector<PatchPoint> points;
    for (const TracePoint& traced : trace.points)
    {
        PatchPoint point;
        point.frameIndex = traced.frameIndex;
        point.time = traced.time;
        point.centre = traced.centre;
        point.pixels = traced.pixels;
        point.sigma = traced.sigma;
        points.push_back(point);
    }
    return fastTrack(points, limits);
}

// Only discard a slow crossing if every patch agrees with the same motion.
// Separate triggers and a faster object sharing the clip must survive.
bool slowCrossing(const std::vector<TriggerPoint>& triggers, const std::vector<PatchPoint>& points,
    const SpeedLimits& limits)
{
    auto paths = skyPaths(triggers);
    const size_t all = paths.empty() ? points.size() : triggers.size();
    if (paths.empty()) paths = skyPaths(points);
    if (paths.empty() || paths.front().seconds < 1 || paths.front().pixelsPerSecond > limits.slow
        || paths.front().points.size() != all) return false;
    const auto& first = points.front();
    const auto& last = points.back();
    const double seconds = std::chrono::duration<double>(last.time - first.time).count();
    if (seconds < 1 || distance(first.centre, last.centre) > seconds * limits.slow) return false;
    for (size_t i = 0; i < points.size(); ++i)
    {
        const auto& p = points[i];
        const double t = std::chrono::duration<double>(p.time - first.time).count() / seconds;
        if (distance(p.centre, first.centre + t * (last.centre - first.centre)) > 6
            || (i && fastPair(points[i - 1], p, limits))) return false;
    }
    return true;
}

// Small native-ADU crop around a single detection. Only one full SER frame
// is held at a time. Background is estimated on both sides of the event.
constexpr int radius = 64;
constexpr int side = 2 * radius + 1;
// Each one reads five frames. The busiest of 855 clips of a noisy night had 8.
constexpr size_t kMostHits = 32;
struct Tile
{
    std::vector<float> data = std::vector<float>(side * side);
    float& at(int x, int y) { return data[(y + radius) * side + x + radius]; }
    float at(int x, int y) const { return data[(y + radius) * side + x + radius]; }
};

double median(std::vector<float>& values)
{
    auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

// Normalize against local residual noise, robust to stars and the streak.
// What lies outside the picture stays zero: no light and no noise. Returns
// the noise in ADU.
double normalize(Tile& tile, const Tile& background, const QRect& inPicture)
{
    std::vector<float> residual;
    residual.reserve(tile.data.size());
    const auto each = [&](const auto& change) {
        for (int y = inPicture.top(); y <= inPicture.bottom(); ++y)
            for (int x = inPicture.left(); x <= inPicture.right(); ++x) change(tile.at(x, y), background.at(x, y));
    };
    each([&](float& value, float base) { residual.push_back(value -= base); });
    const double centre = median(residual);
    for (float& value : residual) value = static_cast<float>(std::abs(value - centre));
    const double noise = std::max(1.0, 1.4826 * median(residual));
    each([&](float& value, float) { value = static_cast<float>((value - centre) / noise); });
    return noise;
}

// Estimate the undirected streak axis from the positive difference image.
// event.txt records elongation and length but not the sign of the slope.
QPointF streakAxis(const Tile& peak, const QRect& box)
{
    double xx = 0, yy = 0, xy = 0, sx = 0, sy = 0, weight = 0;
    for (int y = box.top(); y <= box.bottom(); ++y)
        for (int x = box.left(); x <= box.right(); ++x)
        {
            const double w = std::clamp(peak.at(x, y) - 3.0, 0.0, 12.0);
            sx += w * x;
            sy += w * y;
            xx += w * x * x;
            yy += w * y * y;
            xy += w * x * y;
            weight += w;
        }
    if (!weight) return {};
    const double angle = 0.5 * std::atan2(2 * (xy - sx * sy / weight),
        xx - yy - (sx * sx - sy * sy) / weight);
    return {std::cos(angle), std::sin(angle)};
}

// Integrate short line segments along both possible directions of travel.
// Clip individual samples and require several positive pixels so one hot
// pixel cannot confirm a track. A weaker match only changes the reason.
double lineScore(const Tile& tile, QPointF axis, int start, int end)
{
    double best = 0;
    const QPointF across(-axis.y(), axis.x());
    for (int sign : {-1, 1})
        for (int offset = -3; offset <= 3; ++offset)
        {
            double sum = 0;
            int samples = 0, above = 0;
            QPoint last(side, side);
            for (int d = start; d <= end; ++d)
            {
                const QPoint p = (axis * (sign * d) + across * offset).toPoint();
                if (p == last) continue;
                last = p;
                const double z = tile.at(p.x(), p.y());
                sum += std::clamp(z, -3.0, 5.0);
                ++samples;
                if (z >= 2) ++above;
                if (above >= 3) best = std::max(best, sum / std::sqrt(samples));
                if (sum < 0 || samples >= 12) { sum = 0; samples = 0; above = 0; }
            }
        }
    return best;
}

bool isStreak(const PatchPoint& patch) { return patch.elongation >= 1.6 && patch.length >= 4; }

// A star that twinkles and an aircraft's light stay where they are. A streak
// that goes on in the next frame has left its place.
bool staysInPlace(const Tile& neighbour)
{
    double sum = 0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) sum += std::min(5.0f, neighbour.at(x, y));
    return sum >= 2 * 9;
}

// Three frames earlier and later a meteor's place is as dark as the sky around
// it. A star or an aircraft is still there, perhaps one pixel further on.
bool litThreeFramesAway(const Tile& background, double noise, const QRect& inPicture)
{
    std::vector<float> around;
    for (int y = -12; y <= 12; ++y)
        for (int x = -12; x <= 12; ++x)
            if (std::max(std::abs(x), std::abs(y)) >= 9 && inPicture.contains(x, y)) around.push_back(background.at(x, y));
    if (around.empty()) return false;
    const double sky = median(around);
    for (int cy = -1; cy <= 1; ++cy)
        for (int cx = -1; cx <= 1; ++cx)
        {
            double sum = 0;
            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x) sum += background.at(cx + x, cy + y);
            if (sum / 9 - sky > noise) return true;
        }
    return false;
}

// The clip's video, opened once for all of its lights.
bool openVideo(SerReader& reader, const QDir& dir, const std::vector<uint64_t>& ledger)
{
    std::string error;
    return reader.open(std::filesystem::path(dir.filePath("event.ser").toStdWString()), 30, error)
        && reader.frameCount() == static_cast<int>(ledger.size()) && reader.headerFrameCount() == reader.frameCount()
        && reader.hasFrameTimes() && reader.frameBytes() <= 64 * 1024 * 1024;
}

// A light that was detected on one frame only: does it go on as a streak on
// the frame before or after?
MeteorReview checkNeighbours(SerReader& reader, const std::vector<uint64_t>& ledger, const PatchPoint& patch,
    const SpeedLimits& limits, int width, int height, MemoryBudget budget)
{
    const auto index = static_cast<int>(patch.frameIndex - ledger.front());
    const auto exists = [&](int offset) { return index + offset >= 0 && index + offset < static_cast<int>(ledger.size()); };
    const QPoint centre = patch.box.center();
    const QRect area(centre.x() - radius, centre.y() - radius, side, side);
    const QRect picture(0, 0, width, height);
    // At the start or the end of a clip the frames on one side have to do.
    const int bases = exists(-3) + exists(3);
    if (!bases || !(exists(-1) || exists(1)) || !area.contains(patch.box) || patch.length > 32)
        return uncertain("Too few frames, or too long a streak, to check");
    double shortest = std::numeric_limits<double>::max(), dt = 0;
    for (const int offset : {-1, 0})
    {
        if (!exists(offset) || !exists(offset + 1)) continue;
        const double step = std::chrono::duration<double>(reader.frameTime(index + offset + 1) - reader.frameTime(index + offset)).count();
        shortest = std::min(shortest, step);
        dt = std::max(dt, step);
    }
    if (shortest <= 0 || dt > 1.5 * shortest || dt > 0.2 || limits.fast * dt > 30)
        return uncertain("Uncertain frame cadence");
    const QRect inPicture = area.intersected(picture).translated(-centre);
    std::string error;
    Frame frame(budget);
    frame.data.resize(reader.frameBytes());
    Tile background;
    std::array<Tile, 3> samples;
    double noise = 1;
    for (int offset : {-3, 3, -1, 0, 1})
    {
        if (!exists(offset)) continue;
        if (!reader.readFrame(index + offset, frame, error) || frame.width != width || frame.height != height)
            return uncertain("Could not read surrounding frames");
        const bool base = std::abs(offset) == 3;
        Tile& tile = base ? background : samples[offset + 1];
        for (int y = inPicture.top(); y <= inPicture.bottom(); ++y)
            for (int x = inPicture.left(); x <= inPicture.right(); ++x)
                tile.at(x, y) += frameIntensity(frame, centre.x() + x, centre.y() + y) * (base ? 1.0f / bases : 1.0f);
        if (!base) noise = normalize(tile, background, inPicture);
    }
    const QRect box = patch.box.translated(-centre);
    const auto axis = streakAxis(samples[1], box);
    const int start = std::max({3, static_cast<int>(std::ceil(limits.fast * dt)), static_cast<int>(patch.length / 2) + 1});
    const int end = std::clamp(static_cast<int>(3 * patch.length + 8), 36, 58);
    const bool occupied = litThreeFramesAway(background, noise, inPicture);
    // Hardly brighter than three frames away, because it was there then too.
    if (axis.isNull() && occupied) return {Decision::Reject, "Light that was there three frames away", true};
    if (axis.isNull()) return uncertain("Trigger not found in video");
    bool weak = false;
    for (const int which : {0, 2})
    {
        if (!exists(which - 1)) continue;
        const auto& neighbour = samples[which];
        if (isStreak(patch))
        {
            const double score = lineScore(neighbour, axis, start, end);
            if (score >= 7 && !occupied && !staysInPlace(neighbour)) return {Decision::Likely, "Streak continues in an adjacent frame", true};
            weak |= score >= 5;
        }
        // A compact hit has no reliable slope. Look for a coherent nearby
        // change, but never promote a chance neighbour to a meteor.
        for (int y = -end; y <= end && !weak; ++y)
            for (int x = -end; x <= end; ++x)
            {
                if (neighbour.at(x, y) < 2) continue;
                double sum = 0;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i)
                        sum += std::min(5.0f, neighbour.at(x + i, y + j));
                if (sum >= 16) { weak = true; break; }
            }
    }
    if (!picture.contains(area)) return {Decision::Reject, "Single hit at the edge of the picture", true};
    if (weak) return {Decision::Reject, "Possible adjacent signal", true};
    return {Decision::Reject, "Isolated single-frame hit", true};
}

MeteorReview classify(const QDir& dir, MemoryBudget budget)
{
    using namespace EventMetadata;
    const auto clip = inspect(dir, ".", "event.txt", true);
    const auto& info = clip.info;
    const auto& ledger = clip.frameIndices;
    if (info.value("mode") != "sky" || info.value("complete") != "yes"
        || info.value("contains_test_signal") != "no" || !QFileInfo(dir.filePath("event.ser")).isFile())
        return uncertain("Not a complete, unmarked sky recording");
    // Feature-148: three pictures in a row show such a light. It may be too faint on any
    // single frame, so the frames are not asked again.
    if (std::any_of(clip.triggers.begin(), clip.triggers.end(), [](const QString& t) { return field(" " + t, "kind") == "streak"; }))
        return {Decision::Likely, "Fast light found by the search for faint meteors"};
    // A clip that goes on from the one before it can start on the frame after
    // its trigger, which is then the last frame of that clip. Nothing is missing.
    const auto framesAfter = info.value("frames_after").toULongLong();
    const bool startsAfterTrigger = info.contains("continues_clip") && ledger.size() == framesAfter
        && info.value("frames_before") == "0";
    if (info.contains("gap") || info.contains("invalid_ledger") || ledger.empty()
        || (!startsAfterTrigger && ledger.size() != info.value("frames_before").toULongLong() + 1 + framesAfter)
        || std::adjacent_find(ledger.begin(), ledger.end(), [](auto a, auto b) { return b <= a || b - a != 1; }) != ledger.end())
        return uncertain("Gap in recorded frames");
    const auto span = spanOf(clip);
    const QString record = " " + info.value("patch_records").section(';', 0, 0);
    const auto patches = patchesOf(clip, span);
    if (!patches || patches->empty() || patches->size() > 1024 || span.triggers.empty()
        || span.triggers.size() > 256 || clip.triggers.size() != info.value("triggers").toInt()
        || field(record, "omitted") != "0" || field(record, "patches").toULongLong() != patches->size())
        return uncertain("Incomplete or complex patch record");
    const int width = info.value("frame_size").section('x', 0, 0).toInt();
    const int height = info.value("frame_size").section('x', 1, 1).toInt();
    if (width <= 0 || height <= 0) return uncertain("Missing frame size");
    const SpeedLimits limits(width, arcsecPerPixelOf(clip));
    for (const auto& p : *patches)
        if (!p.box.isValid() || !QRect(0, 0, width, height).contains(p.box) || !p.box.contains(p.peak)
            || p.frameIndex < ledger.front() || p.frameIndex > ledger.back() || p.pixels <= 0
            || !(p.length > 0) || !(p.elongation > 0) || !p.track)
            return uncertain("Invalid patch measurement");
    for (const auto& trigger : span.triggers)
    {
        if (trigger.change != TriggerPoint::Change::Rise || !trigger.track)
            return uncertain("Manual, wide or untracked event");
        if (startsAfterTrigger && trigger.frameIndex < ledger.front()) continue;
        if (std::none_of(patches->begin(), patches->end(), [&](const PatchPoint& p) {
            return p.frameIndex == trigger.frameIndex && p.track == trigger.track && p.peak == trigger.peak;
        })) return uncertain("Unmatched trigger");
    }

    // Test the whole record as well as individual tracks. A meteor can
    // separate into several track IDs or share a clip with another object.
    if (fastTrack(*patches, limits)) return {Decision::Likely, "Fast motion on successive frames"};
    for (const auto& trigger : span.triggers)
    {
        const auto track = followedTrack(*patches, trigger.frameIndex, trigger.peak, trigger.track);
        if (fastTrack(track, limits)) return {Decision::Likely, "Fast track within a mixed clip"};
    }
    for (const StreakTrace& trace : tracesOf(clip, span))
        if (fastTrace(trace, limits)) return {Decision::Likely, "Fast streak traced through the clip"};
    const auto end = info.value("collection_end");
    if (end != "post-event interval complete" && end != "maximum post-event interval")
        return uncertain("Capture ended early");
    if (slowCrossing(span.triggers, *patches, limits)) return {Decision::Reject, "Slow continuous path"};

    // A meteor can be bright enough for the detector on one frame only, and its
    // streaks on successive frames get separate track IDs. So every streak
    // that was detected on one frame is compared with the frames beside it,
    // whatever else the clip holds. A hit alone in its clip always is.
    const bool alone = patches->size() == 1 && span.triggers.size() == 1 && !span.cut;
    std::vector<const PatchPoint*> hits;
    for (const auto& p : *patches)
        if (alone || (isStreak(p) && std::count_if(patches->begin(), patches->end(), [&](const auto& other) { return other.track == p.track; }) == 1))
            hits.push_back(&p);
    MeteorReview result{Decision::Reject, "No fast motion found"};
    if (hits.empty()) return result;
    if (hits.size() > kMostHits) return uncertain("Too many separate streaks to check");
    SerReader reader;
    if (!openVideo(reader, dir, ledger)) return uncertain("Incomplete video or missing timing");
    for (const PatchPoint* hit : hits)
    {
        const auto review = checkNeighbours(reader, ledger, *hit, limits, width, height, budget);
        if (alone || review.decision == Decision::Likely) return review;
        if (review.decision == Decision::Review) result = review;
        result.examinedFrames = true;
    }
    return result;
}
} // namespace

QString MeteorReview::label() const
{
    if (decision == Decision::Likely) return "Likely meteor";
    if (decision == Decision::Reject) return "Reject";
    return "Review";
}

MeteorReview reviewMeteorClip(const QString& folder, MemoryBudget budget)
{
    try { return classify(QDir(folder), budget); }
    catch (const MemoryLimitError&) { return uncertain("Memory limit during review"); }
    catch (const std::exception&) { return uncertain("Analysis failed"); }
}
