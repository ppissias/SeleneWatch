#include "core/frame_intensity.h"
#include "core/statistics.h"
#include "core/sample_grid.h"
#include "recording/clip_overview.h"

#include "display/preview_image.h"

#include <QtGui/QFont>
#include <QtGui/QFontMetrics>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace {

constexpr int kMaxMainWidth = 1280;
constexpr int kMinMainWidth = 640;
constexpr int kStripSlots = 6;
constexpr int kGap = 8;
constexpr double kLearningSeconds = 1.0;
// Active frames this close together belong to one run of activity, when
// their activity is within kLinkPixels (or four times its spread) of the
// frame before.
constexpr double kRunGapSeconds = 0.5;
constexpr double kLinkPixels = 48;
// A frame's centre and spread are measured within this distance of its
// strongest change, so a stray pixel elsewhere does not pull them.
constexpr int kWindowRadius = 128;
constexpr int kMinCrop = 32;
// A trigger mark is at least this many picture pixels across, with ticks
// this long, so it can be found in a thumbnail.
constexpr int kMinMark = 28;
constexpr int kTick = 14;
// Activity that moves less than this stays in place.
constexpr double kMinMovePixels = 3;
// Samples taken to set the strip's levels.
constexpr size_t kLevelSamples = 65536;

const QColor kRise(255, 140, 0);
const QColor kFall(40, 150, 255);
const QColor kMark(255, 220, 0);
const QColor kFaintMark(92, 214, 255);
const QColor kBackground(20, 20, 24);
const QColor kText(230, 230, 230);
const QColor kDimText(160, 160, 170);

// A value for the strip. A Bayer mosaic is averaged over its 2x2 cell, so
// the filter pattern does not show when the crop is enlarged.
float displaySample(const Frame& frame, int x, int y, int shift)
{
    if (!isRawBayer(frame))
        return frameIntensitySample(frame.data.data(), frame.format, shift, static_cast<size_t>(y) * frame.width + x);
    const int x0 = std::min(x & ~1, frame.width - 2), y0 = std::min(y & ~1, frame.height - 2);
    if (x0 < 0 || y0 < 0) return frameIntensitySample(frame.data.data(), frame.format, shift, static_cast<size_t>(y) * frame.width + x);
    float sum = 0;
    for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) sum += frameIntensitySample(frame.data.data(), frame.format, shift, static_cast<size_t>(y0 + dy) * frame.width + x0 + dx);
    return sum / 4;
}


double seconds(auto duration)
{
    return std::chrono::duration<double>(duration).count();
}

// What one frame showed.
struct FrameActivity
{
    uint64_t index{0};
    std::chrono::nanoseconds time{};
    // Learning frames are not measured.
    bool learning{true};
    // Pixels that changed by K.
    int changed{0};
    // The strongest change, signed, in units of the noise, and where it is.
    double peak{0};
    int peakX{0}, peakY{0};
    // Centre and spread (root mean square distance per axis) of the changed
    // pixels near the strongest one, weighted by their change.
    double centreX{0}, centreY{0}, spread{0};
};

// What the whole clip showed.
struct Activity
{
    int width{0}, height{0};
    // The largest rise and the largest fall of each pixel over the clip, in
    // units of its noise. Zero where it never changed by K.
    BudgetVector<float> rise, fall;
    std::vector<FrameActivity> frames;
    // Time from the first frame to the first measured one.
    double learnedSeconds{0};
};

Activity measure(const std::vector<FramePtr>& frames, const OverviewRequest& request, const MemoryBudget& budget)
{
    const Frame& first = *frames.front();
    const size_t pixels = static_cast<size_t>(first.width) * first.height;
    const int shift = frameBitShift(first);
    Activity activity{first.width, first.height,
        BudgetVector<float>(BudgetAllocator<float>(budget)), BudgetVector<float>(BudgetAllocator<float>(budget)), {}, 0};
    activity.rise.assign(pixels, 0.0f);
    activity.fall.assign(pixels, 0.0f);
    BudgetVector<float> mean(pixels, 0.0f, BudgetAllocator<float>(budget));
    BudgetVector<float> variance(pixels, 0.0f, BudgetAllocator<float>(budget));
    BudgetVector<float> grid{BudgetAllocator<float>(budget)};
    grid.reserve(4096);
    // The current frame's changed pixels, for its centre and spread.
    BudgetVector<size_t> changedAt{BudgetAllocator<size_t>(budget)};
    BudgetVector<float> changedSigma{BudgetAllocator<float>(budget)};
    // The detector's mask: those pixels are neither measured nor in the noise floor.
    BudgetVector<uint8_t> masked{BudgetAllocator<uint8_t>(budget)};
    if (!request.mask.empty())
    {
        masked.assign(pixels, 0);
        request.mask.fill(first.width, first.height, masked.data());
    }
    const auto isMasked = [&masked](size_t i) { return !masked.empty() && masked[i]; };

    for (size_t i = 0; i < pixels; ++i) mean[i] = frameIntensitySample(first.data.data(), first.format, shift, i);
    size_t learned = 1;
    const auto learningEnd = first.intervalTime()
        + std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<double>(kLearningSeconds));
    auto previous = first.intervalTime();
    activity.frames.push_back({first.frameIndex, first.intervalTime()});
    const float k = static_cast<float>(request.sigma);
    bool measuring = false;

    for (size_t n = 1; n < frames.size(); ++n)
    {
        const Frame& frame = *frames[n];
        FrameActivity record{frame.frameIndex, frame.intervalTime()};
        if (!sameFrameLayout(frame, first))
        {
            activity.frames.push_back(record);
            continue;
        }
        const bool atOnset = request.onsetFrameIndex && frame.frameIndex >= *request.onsetFrameIndex;
        record.learning = record.time < learningEnd && !atOnset;
        if (!record.learning && !measuring)
        {
            measuring = true;
            activity.learnedSeconds = seconds(record.time - first.intervalTime());
        }
        double interval = seconds(record.time - previous);
        if (!(interval > 0) || !std::isfinite(interval)) interval = 1.0 / 30;
        interval = std::min(interval, 10.0);
        previous = record.time;

        // The detector's noise floor: a robust scale of the difference on a
        // bounded grid, with the median difference removed.
        grid.clear();
        sampleGrid(frame.width, frame.height, 4096, [&](int x, int y) {
            const size_t i = static_cast<size_t>(y) * frame.width + x;
            if (isMasked(i)) return false;
            grid.push_back(frameIntensitySample(frame.data.data(), frame.format, shift, i) - mean[i]);
            return true;
        });
        const float centre = upperMedian(grid);
        for (float& value : grid) value = std::abs(value - centre);
        const double floor = std::max(request.minNoiseAdu, 1.4826 * upperMedian(grid));
        const float floorVariance = static_cast<float>(floor * floor);
        // The detector's learning rate.
        const float alpha = static_cast<float>(std::max(1.0 / static_cast<double>(learned + 1),
            -std::expm1(-interval / request.referenceTimeConstantSeconds)));

        changedAt.clear();
        changedSigma.clear();
        float strongest = 0;
        for (size_t i = 0; i < pixels; ++i)
        {
            const float delta = frameIntensitySample(frame.data.data(), frame.format, shift, i) - mean[i];
            bool hold = false;
            if (!record.learning && !isMasked(i))
            {
                const float noiseVariance = std::max(variance[i], floorVariance);
                const bool directionMatches = !request.darkening
                    || (*request.darkening ? delta < 0.0f : delta > 0.0f);
                if (directionMatches && delta * delta >= k * k * noiseVariance)
                {
                    // A changed pixel is held from learning, as the detector
                    // holds a firing patch: a slow light would otherwise raise
                    // its own noise and fade within a few frames.
                    hold = true;
                    const float sigma = delta / std::sqrt(noiseVariance);
                    if (sigma > 0) activity.rise[i] = std::max(activity.rise[i], sigma);
                    else activity.fall[i] = std::max(activity.fall[i], -sigma);
                    changedAt.push_back(i);
                    changedSigma.push_back(sigma);
                    if (std::abs(sigma) > strongest)
                    {
                        strongest = std::abs(sigma);
                        record.peak = sigma;
                        record.peakX = static_cast<int>(i % static_cast<size_t>(first.width));
                        record.peakY = static_cast<int>(i / static_cast<size_t>(first.width));
                    }
                }
            }
            if (hold) continue;
            mean[i] += alpha * delta;
            variance[i] = (1 - alpha) * (variance[i] + alpha * delta * delta);
        }
        if (learned < 1'000'000) ++learned;

        record.changed = static_cast<int>(changedAt.size());
        const bool anchored = request.peakFrameIndex && request.peakPoint
            && frame.frameIndex == *request.peakFrameIndex;
        const int anchorX = anchored ? std::clamp(request.peakPoint->x(), 0, first.width - 1) : record.peakX;
        const int anchorY = anchored ? std::clamp(request.peakPoint->y(), 0, first.height - 1) : record.peakY;
        double weight = 0, sumX = 0, sumY = 0, sumXX = 0, sumYY = 0;
        float localStrongest = 0;
        for (size_t c = 0; c < changedAt.size(); ++c)
        {
            const int ix = static_cast<int>(changedAt[c] % static_cast<size_t>(first.width));
            const int iy = static_cast<int>(changedAt[c] / static_cast<size_t>(first.width));
            const double x = static_cast<double>(ix);
            const double y = static_cast<double>(iy);
            if (std::abs(x - anchorX) > kWindowRadius || std::abs(y - anchorY) > kWindowRadius) continue;
            const double w = std::abs(changedSigma[c]);
            weight += w; sumX += w * x; sumY += w * y; sumXX += w * x * x; sumYY += w * y * y;
            if (anchored && std::abs(changedSigma[c]) > localStrongest)
            {
                localStrongest = std::abs(changedSigma[c]);
                record.peak = changedSigma[c];
                record.peakX = ix;
                record.peakY = iy;
            }
        }
        if (weight > 0)
        {
            record.centreX = sumX / weight;
            record.centreY = sumY / weight;
            const double varianceX = std::max(0.0, sumXX / weight - record.centreX * record.centreX);
            const double varianceY = std::max(0.0, sumYY / weight - record.centreY * record.centreY);
            record.spread = std::sqrt((varianceX + varianceY) / 2);
        }
        else if (anchored)
        {
            record.centreX = anchorX;
            record.centreY = anchorY;
            record.peakX = anchorX;
            record.peakY = anchorY;
            record.spread = 0;
        }
        activity.frames.push_back(record);
    }
    if (!measuring) activity.learnedSeconds = seconds(frames.back()->intervalTime() - first.intervalTime());
    return activity;
}

bool isActive(const FrameActivity& frame, int minPixels)
{
    return !frame.learning && frame.changed >= std::max(1, minPixels);
}

std::optional<size_t> positionOf(const Activity& activity, uint64_t index)
{
    for (size_t p = 0; p < activity.frames.size(); ++p)
        if (activity.frames[p].index == index) return p;
    return {};
}

// The detector's peak frame, else the frame with the strongest change, else
// the onset frame, else the last frame.
size_t mainPosition(const Activity& activity, const OverviewRequest& request)
{
    if (request.peakFrameIndex)
        if (const auto position = positionOf(activity, *request.peakFrameIndex)) return *position;
    std::optional<size_t> best;
    for (size_t p = 0; p < activity.frames.size(); ++p)
        if (isActive(activity.frames[p], request.minPixels)
            && (!best || std::abs(activity.frames[p].peak) > std::abs(activity.frames[*best].peak))) best = p;
    if (best) return *best;
    if (request.onsetFrameIndex)
        if (const auto position = positionOf(activity, *request.onsetFrameIndex)) return *position;
    return activity.frames.size() - 1;
}

// Whether activity on two frames is one thing: near enough to have moved
// from one place to the other. Seeing lights a different edge on each frame;
// those are not linked.
bool linked(const FrameActivity& a, const FrameActivity& b)
{
    const double reach = std::max<double>(kLinkPixels, 4 * std::max(a.spread, b.spread));
    return std::hypot(a.centreX - b.centreX, a.centreY - b.centreY) <= reach;
}

// The run of activity around the main frame, in clip order: linked active
// frames no more than kRunGapSeconds apart. Activity elsewhere in between is
// passed over. Empty when no activity is that close to the main frame.
// anchored: the main frame is the detector's peak frame, with its peak pixel.
// The run then starts there even when this model, which learns only from the
// clip, does not count it as active: the detector saw the patch, and activity
// elsewhere in the frame within kRunGapSeconds is not this event.
std::vector<size_t> runAround(const Activity& activity, size_t main, int minPixels, bool anchored)
{
    const auto& frames = activity.frames;
    std::optional<size_t> seed;
    if (anchored || isActive(frames[main], minPixels)) seed = main;
    else
        for (size_t p = 0; p < frames.size(); ++p)
        {
            if (!isActive(frames[p], minPixels)) continue;
            const double distance = std::abs(seconds(frames[p].time - frames[main].time));
            if (distance > kRunGapSeconds) continue;
            if (!seed || distance < std::abs(seconds(frames[*seed].time - frames[main].time))) seed = p;
        }
    if (!seed) return {};
    std::vector<size_t> run{*seed};
    for (size_t p = *seed; p-- > 0;)
    {
        if (seconds(frames[run.front()].time - frames[p].time) > kRunGapSeconds) break;
        if (isActive(frames[p], minPixels) && linked(frames[p], frames[run.front()])) run.insert(run.begin(), p);
    }
    for (size_t p = *seed + 1; p < frames.size(); ++p)
    {
        if (seconds(frames[p].time - frames[run.back()].time) > kRunGapSeconds) break;
        if (isActive(frames[p], minPixels) && linked(frames[p], frames[run.back()])) run.push_back(p);
    }
    return run;
}

// The frames of a find of the faint search, with the main frame, which is the find's.
std::vector<size_t> framesOfFind(const Activity& activity, size_t main, const OverviewRequest::FaintSpot& find)
{
    std::vector<size_t> positions;
    for (size_t p = 0; p < activity.frames.size(); ++p)
        if (p == main || (activity.frames[p].index >= find.firstLitFrame && activity.frames[p].index <= find.lastLitFrame))
            positions.push_back(p);
    return positions;
}

// The colour for a pixel's change, and how strongly it covers the frame.
// False when the pixel did not change by K.
bool changeColour(float rise, float fall, double k, QColor& colour, double& opacity)
{
    if (rise <= 0 && fall <= 0) return false;
    const double strength = std::max(rise, fall);
    colour = rise >= fall ? kRise : kFall;
    opacity = 0.45 + 0.45 * std::min(1.0, (strength - k) / (2 * k));
    return true;
}

QRgb blend(QRgb base, const QColor& colour, double opacity)
{
    const auto mix = [opacity](int under, int over) {
        return static_cast<int>(std::lround(under * (1 - opacity) + over * opacity));
    };
    return qRgb(mix(qRed(base), colour.red()), mix(qGreen(base), colour.green()), mix(qBlue(base), colour.blue()));
}

// Colours the changed pixels over the picture area. Each picture pixel takes
// the strongest change in the block of frame pixels it covers, so a one-pixel
// flash survives a reduction.
void paintChange(QImage& canvas, const QRect& area, const Activity& activity, const QRect& source, double k, double dim = 1.0)
{
    for (int oy = 0; oy < area.height(); ++oy)
    {
        auto* row = reinterpret_cast<QRgb*>(canvas.scanLine(area.top() + oy));
        const int y0 = source.top() + oy * source.height() / area.height();
        const int y1 = std::max(y0 + 1, source.top() + (oy + 1) * source.height() / area.height());
        for (int ox = 0; ox < area.width(); ++ox)
        {
            const int x0 = source.left() + ox * source.width() / area.width();
            const int x1 = std::max(x0 + 1, source.left() + (ox + 1) * source.width() / area.width());
            float rise = 0, fall = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                {
                    const size_t i = static_cast<size_t>(y) * activity.width + x;
                    rise = std::max(rise, activity.rise[i]);
                    fall = std::max(fall, activity.fall[i]);
                }
            QRgb& pixel = row[area.left() + ox];
            if (dim < 1.0)
                pixel = qRgb(static_cast<int>(qRed(pixel) * dim), static_cast<int>(qGreen(pixel) * dim), static_cast<int>(qBlue(pixel) * dim));
            QColor colour;
            double opacity = 0;
            if (changeColour(rise, fall, k, colour, opacity)) pixel = blend(pixel, colour, opacity);
        }
    }
}

// Display levels shared by every crop of the strip, so their brightness can
// be compared. A dark crop is brightened until its median is at a quarter of
// the range; a bright one is left linear.
struct Levels
{
    double black{0}, white{1}, m{0.5};
};

Levels stripLevels(const std::vector<const Frame*>& frames, const std::vector<QRect>& crops, int shift, const MemoryBudget& budget)
{
    size_t total = 0;
    for (const QRect& crop : crops) total += static_cast<size_t>(crop.width()) * crop.height();
    const size_t step = std::max(size_t{1}, total / kLevelSamples);
    BudgetVector<float> values{BudgetAllocator<float>(budget)};
    values.reserve(std::min(total, kLevelSamples + crops.size()));
    size_t counter = 0;
    for (size_t c = 0; c < frames.size(); ++c)
        for (int y = crops[c].top(); y <= crops[c].bottom(); ++y)
            for (int x = crops[c].left(); x <= crops[c].right(); ++x)
                if (counter++ % step == 0) values.push_back(displaySample(*frames[c], x, y, shift));
    Levels levels;
    if (values.empty()) return levels;
    std::sort(values.begin(), values.end());
    levels.black = values[values.size() / 100];
    levels.white = values.back();
    if (levels.white <= levels.black) levels.white = levels.black + 1;
    const double centre = (values[values.size() / 2] - levels.black) / (levels.white - levels.black);
    if (centre > 0 && centre < 0.25) levels.m = std::clamp(midtones(0.25, centre), 0.000001, 0.999999);
    return levels;
}

// Draws one crop of a frame into the cell, enlarged without smoothing.
void paintCrop(QImage& canvas, const QRect& cell, const Frame& frame, const QRect& crop, const Levels& levels, int shift)
{
    for (int oy = 0; oy < cell.height(); ++oy)
    {
        auto* row = reinterpret_cast<QRgb*>(canvas.scanLine(cell.top() + oy));
        const int y = crop.top() + oy * crop.height() / cell.height();
        for (int ox = 0; ox < cell.width(); ++ox)
        {
            const int x = crop.left() + ox * crop.width() / cell.width();
            const double value = (displaySample(frame, x, y, shift) - levels.black) / (levels.white - levels.black);
            const int grey = static_cast<int>(std::lround(255 * midtones(levels.m, std::clamp(value, 0.0, 1.0))));
            row[cell.left() + ox] = qRgb(grey, grey, grey);
        }
    }
}

// A square crop of the given side around a centre, inside the frame.
QRect cropAround(double centreX, double centreY, int side, int width, int height)
{
    const int x = std::clamp(static_cast<int>(std::lround(centreX - side / 2.0)), 0, width - side);
    const int y = std::clamp(static_cast<int>(std::lround(centreY - side / 2.0)), 0, height - side);
    return {x, y, side, side};
}

QString signedSeconds(double value)
{
    return QString("%1%2 s").arg(value >= 0 ? "+" : "−").arg(std::abs(value), 0, 'f', 3);
}

// Draws a trigger mark: a box with a margin around the patch and four ticks
// pointing at it, over a dark outline so it shows on any background.
void drawMark(QPainter& painter, const QRectF& patch, const QString& label, const QColor& colour, bool dashed)
{
    const double width = std::max<double>(kMinMark, patch.width() + 12);
    const double height = std::max<double>(kMinMark, patch.height() + 12);
    const QRectF box(patch.center().x() - width / 2, patch.center().y() - height / 2, width, height);
    const QPointF centre = box.center();
    const QLineF ticks[] = {
        {centre.x(), box.top(), centre.x(), box.top() - kTick},
        {centre.x(), box.bottom(), centre.x(), box.bottom() + kTick},
        {box.left(), centre.y(), box.left() - kTick, centre.y()},
        {box.right(), centre.y(), box.right() + kTick, centre.y()},
    };
    const Qt::PenStyle style = dashed ? Qt::DashLine : Qt::SolidLine;
    for (const auto& [penColour, penWidth] : {std::pair{QColor(0, 0, 0), 5}, std::pair{colour, 3}})
    {
        painter.setPen(QPen(penColour, penWidth, style));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(box);
        for (const QLineF& tick : ticks) painter.drawLine(tick);
    }
    if (!label.isEmpty())
    {
        const QPointF at(box.right() + 4, box.top() - 4);
        painter.setPen(QColor(0, 0, 0));
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) painter.drawText(at + QPointF(dx, dy), label);
        painter.setPen(colour);
        painter.drawText(at, label);
    }
}

struct Mark
{
    QRect box;
    bool faint{false};
    QString name; // As the event page names it: the trigger's number, or F or M and the number of the faint find.
};

// Feature-148: what the detector followed and traced is marked already, and a find of the
// same light would only draw more boxes over it.
bool isMarkedAsTrace(const TriggerPoint& find, const std::vector<StreakTrace>& traces)
{
    constexpr double kSameLight = 24; // Pixels. A mark is about so large.
    return std::any_of(traces.begin(), traces.end(), [&](const StreakTrace& trace) {
        return std::any_of(trace.points.begin(), trace.points.end(), [&](const TracePoint& point) {
            return std::min(QLineF(point.place, find.path.from).length(), QLineF(point.place, find.path.to).length()) < kSameLight;
        });
    });
}

// The boxes marked on the picture: each patch trigger's (Feature-46) and each
// find's of a faint search.
std::vector<Mark> marksOf(const OverviewRequest& request)
{
    std::vector<Mark> marks;
    for (size_t i = 0; i < request.triggers.size(); ++i)
    {
        const TriggerPoint& trigger = request.triggers[i];
        const bool streak = trigger.change == TriggerPoint::Change::Streak;
        const bool faint = streak || trigger.change == TriggerPoint::Change::Faint;
        if (streak && isMarkedAsTrace(trigger, request.traces)) continue;
        if ((trigger.change == TriggerPoint::Change::Rise || trigger.change == TriggerPoint::Change::Fall || faint) && trigger.box.isValid())
            marks.push_back({trigger.box, faint, faint && trigger.faintId > 0
                ? QString(streak ? "M%1" : "F%1").arg(trigger.faintId, 3, 10, QChar('0')) : QString::number(i + 1)});
    }
    return marks;
}

} // namespace

OverviewLayout overviewLayout(int width, int height)
{
    int viewWidth = width, viewHeight = height;
    if (width > kMaxMainWidth)
    {
        viewWidth = kMaxMainWidth;
        viewHeight = std::max(1, static_cast<int>(std::lround(static_cast<double>(height) * kMaxMainWidth / width)));
    }
    else if (width < kMinMainWidth)
    {
        const int factor = (kMinMainWidth + width - 1) / width;
        viewWidth = width * factor;
        viewHeight = height * factor;
    }
    const int cellSide = (viewWidth - (kStripSlots + 1) * kGap) / kStripSlots;
    return {QSize(viewWidth, viewHeight), QRect(0, viewHeight + kGap, viewWidth, cellSide)};
}

ClipOverview makeClipOverview(const std::vector<FramePtr>& frames, const OverviewRequest& request, MemoryBudget budget)
{
    if (frames.empty() || !frames.front() || !frameIsWhole(*frames.front()))
        throw std::invalid_argument("an overview needs frames");
    const Activity activity = measure(frames, request, budget);
    const Frame& first = *frames.front();
    const int width = first.width, height = first.height;
    const int shift = frameBitShift(first);
    const double k = request.sigma;
    const std::vector<Mark> marks = marksOf(request);
    const bool hasLiveTrigger = std::any_of(request.triggers.begin(), request.triggers.end(),
        [](const TriggerPoint& t) { return t.change != TriggerPoint::Change::Faint && t.change != TriggerPoint::Change::Streak; });
    ClipOverview result;

    // What changed anywhere in the clip.
    int left = width, top = height, right = -1, bottom = -1;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const size_t i = static_cast<size_t>(y) * width + x;
            if (activity.rise[i] <= 0 && activity.fall[i] <= 0) continue;
            ++result.changedPixels;
            left = std::min(left, x); top = std::min(top, y); right = std::max(right, x); bottom = std::max(bottom, y);
        }
    if (result.changedPixels) result.changedBounds = QRect(QPoint(left, top), QPoint(right, bottom));
    for (const FrameActivity& frame : activity.frames) result.activeFrames += isActive(frame, request.minPixels);

    const size_t main = mainPosition(activity, request);
    result.mainFrameIndex = activity.frames[main].index;
    result.mainPosition = main;
    const Frame& mainFrame = *frames[main];
    const auto reference = request.referenceTime.value_or(mainFrame.timestamp);

    // The strip: before, the run's first frame, the main frame, its last
    // frame, and after. Each crop follows the activity on its frame.
    struct Cell { size_t position; QString role; };
    std::vector<Cell> cells;
    const bool anchored = request.peakFrameIndex && request.peakPoint && activity.frames[main].index == *request.peakFrameIndex;
    const bool faintSpot = anchored && request.faintSpot;
    const std::vector<size_t> run = faintSpot ? framesOfFind(activity, main, *request.faintSpot)
        : runAround(activity, main, request.minPixels, anchored);

    // Feature-75: the light the detector followed through the peak, by its
    // positions in the clip and the middle of its box on each.
    std::vector<size_t> followed;
    std::map<size_t, QPoint> followedCentres;
    double followedExtent = 0;
    if (request.faintLight || (request.patches && request.peakFrameIndex && request.peakPoint && !faintSpot))
    {
        std::map<uint64_t, size_t> positions;
        for (size_t p = 0; p < activity.frames.size(); ++p) positions[activity.frames[p].index] = p;
        const auto follow = [&](uint64_t frameIndex, QPoint centre, double size) {
            const auto at = positions.find(frameIndex);
            if (at == positions.end() || followedCentres.count(at->second)) return;
            followed.push_back(at->second);
            followedCentres[at->second] = centre;
            followedExtent = std::max(followedExtent, size + 16);
        };
        const std::vector<PatchPoint> track = request.faintLight ? std::vector<PatchPoint>{}
            : followedTrack(*request.patches, *request.peakFrameIndex, *request.peakPoint);
        // The same light, traced further than the detector followed it.
        const auto trace = std::find_if(request.traces.begin(), request.traces.end(), [&](const StreakTrace& t) {
            return std::any_of(t.points.begin(), t.points.end(), [&](const TracePoint& p) {
                return std::any_of(track.begin(), track.end(), [&](const PatchPoint& patch) {
                    return patch.peak == *request.peakPoint && isSameLight(p, patch);
                });
            });
        });
        if (request.faintLight)
            for (const auto& [frameIndex, place] : request.faintLight->places) follow(frameIndex, place, request.faintLight->lengthPixels);
        else if (trace != request.traces.end())
            for (const TracePoint& point : trace->points) follow(point.frameIndex, point.place, point.length);
        else
            for (const PatchPoint& patch : track)
                follow(patch.frameIndex, patch.box.isValid() ? patch.box.center() : patch.peak, std::max(patch.box.width(), patch.box.height()));
    }
    const std::vector<size_t>& shown = followed.empty() ? run : followed;
    int crop = 0;
    if (!shown.empty())
    {
        const size_t firstActive = shown.front(), lastActive = shown.back();
        result.hasActiveRun = true;
        result.firstActivePosition = firstActive;
        result.lastActivePosition = lastActive;
        const bool mainInRun = std::find(shown.begin(), shown.end(), main) != shown.end();
        if (firstActive > 0) cells.push_back({firstActive - 1, "before"});
        cells.push_back({firstActive, firstActive == main ? "peak" : "first"});
        if (mainInRun && main != firstActive && main != lastActive) cells.push_back({main, "peak"});
        if (lastActive != firstActive) cells.push_back({lastActive, lastActive == main ? "peak" : "last"});
        if (lastActive + 1 < activity.frames.size()) cells.push_back({lastActive + 1, "after"});

        // A cell outside the run takes its crop from the run frame nearest to it.
        const auto nearestInRun = [&shown](size_t position) {
            size_t best = shown.front();
            for (size_t p : shown)
                if ((p > position ? p - position : position - p) < (best > position ? best - position : position - best)) best = p;
            return best;
        };
        const auto centreAt = [&](size_t position) {
            if (faintSpot) return *request.peakPoint;
            if (!followed.empty()) return followedCentres.at(position);
            const FrameActivity& at = activity.frames[position];
            return QPoint(static_cast<int>(std::lround(at.centreX)), static_cast<int>(std::lround(at.centreY)));
        };

        double extent = faintSpot ? 2 * request.faintSpot->widthPixels + 16 : followedExtent;
        if (followed.empty() && !faintSpot)
            for (size_t p : run) extent = std::max(extent, 4 * activity.frames[p].spread + 16);
        const QPoint centre = centreAt(mainInRun ? main : firstActive);
        for (const Mark& mark : marks)
            if (std::abs(mark.box.center().x() - centre.x()) <= kWindowRadius && std::abs(mark.box.center().y() - centre.y()) <= kWindowRadius)
                extent = std::max(extent, static_cast<double>(std::max(mark.box.width(), mark.box.height()) + 16));
        crop = std::clamp(static_cast<int>(std::ceil(extent)), std::min(kMinCrop, std::min(width, height)), std::min(width, height));

        for (const Cell& cell : cells)
        {
            result.stripFrames.push_back(activity.frames[cell.position].index);
            result.stripCentres.push_back(centreAt(nearestInRun(cell.position)));
        }
    }
    if (faintSpot)
        result.run = ActivityRun{static_cast<int>(run.size()),
            seconds(activity.frames[run.back()].time - activity.frames[run.front()].time), 0};
    else if (!run.empty())
    {
        const size_t firstActive = run.front(), lastActive = run.back();
        const FrameActivity& start = activity.frames[firstActive];
        const FrameActivity& end = activity.frames[lastActive];
        const double duration = seconds(end.time - start.time);
        const int runFrames = static_cast<int>(run.size());
        double strongest = 0;
        for (size_t p : run)
            if (std::abs(activity.frames[p].peak) > std::abs(strongest)) strongest = activity.frames[p].peak;
        result.activity = QString("Around the peak at K %1: %2 %3%4")
            .arg(k, 0, 'g', 4).arg(runFrames).arg(runFrames == 1 ? "frame" : "frames")
            .arg(runFrames > 1 ? QString(" over %1 s").arg(duration, 0, 'f', 3) : QString());
        // The overview learns from the clip alone, so a patch just above K for
        // the detector can stay below K here.
        if (strongest != 0)
            result.activity += QString(", strongest %1 %2 σ").arg(strongest >= 0 ? "rise" : "fall").arg(std::abs(strongest), 0, 'f', 1);
        else
            result.activity += QString(", the detector's frame; below K for this picture, which learns from the clip alone");
        // Motion needs three frames: two can be seeing on neighbouring edges.
        const double dx = end.centreX - start.centreX, dy = end.centreY - start.centreY;
        const bool apart = std::hypot(dx, dy) >= kMinMovePixels;
        if (apart && runFrames >= 3 && duration > 0)
        {
            result.movedX = dx;
            result.movedY = dy;
            result.speed = std::hypot(dx, dy) / duration;
            QStringList parts;
            if (std::abs(dx) >= 1) parts << QString("%1 px %2").arg(std::abs(dx), 0, 'f', 0).arg(dx > 0 ? "right" : "left");
            if (std::abs(dy) >= 1) parts << QString("%1 px %2").arg(std::abs(dy), 0, 'f', 0).arg(dy > 0 ? "down" : "up");
            result.activity += QString("; moved %1, %2 px/s").arg(parts.join(" and ")).arg(result.speed, 0, 'f', 0);
            if (request.arcsecPerPixel)
                result.activity += QString(" (%1°/s)").arg(result.speed * *request.arcsecPerPixel / 3600, 0, 'f', 3);
        }
        else if (!apart) result.activity += "; in place";

        // The run, for the clip's group (Feature-46).
        result.run = ActivityRun{runFrames, duration, apart && runFrames >= 3 && duration > 0 ? std::hypot(dx, dy) : 0.0};
    }
    else
    {
        result.activity = QString("No activity at K %1 after the first %2 s, which the overview uses to learn.")
            .arg(k, 0, 'g', 4).arg(activity.learnedSeconds, 0, 'f', 1);
    }
    result.description = describeClip(request.triggers, result.run, request.arcsecPerPixel, request.trackRules, request.patches, request.traces);

    // Layout: the main view, the strip, the caption.
    const OverviewLayout layout = overviewLayout(width, height);
    const int viewWidth = layout.view.width(), viewHeight = layout.view.height();
    const double scaleX = static_cast<double>(viewWidth) / width, scaleY = static_cast<double>(viewHeight) / height;
    const int cellSide = layout.crops.height();
    QFont labelFont;
    labelFont.setPixelSize(12);
    QFont captionFont;
    captionFont.setPixelSize(14);
    const int labelLine = QFontMetrics(labelFont).height();
    const int captionLine = QFontMetrics(captionFont).height() + 3;
    const int stripTop = layout.crops.top();
    const int stripHeight = cells.empty() ? 0 : cellSide + 2 * labelLine + 2 * kGap;
    QStringList caption = request.caption;
    // In a noisy sky this is active nearly all the time. With the detector's
    // record the last line says what moved (Feature-145).
    if (!result.activity.isEmpty() && !(request.trackRules == TrackRules::Sky && request.patches)) caption << result.activity;
    caption << QString("%1: %2").arg(groupTitle(result.description.group), result.description.facts);
    const int captionTop = stripTop + stripHeight;
    const int pictureHeight = captionTop + static_cast<int>(caption.size()) * captionLine + kGap;

    QImage canvas = makeBudgetImage(viewWidth, pictureHeight, QImage::Format_RGB32, budget);
    if (canvas.isNull()) throw MemoryLimitError();
    canvas.fill(kBackground);

    // The main view: the frame stretched as the display's automatic stretch
    // does, then the change over it.
    const QRect view(0, 0, viewWidth, viewHeight);
    {
        const QImage base = frameToPreviewImage(mainFrame, DisplaySettings{DisplayMode::Auto, 0, 1, false, true});
        QPainter painter(&canvas);
        if (viewWidth < width) painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (!base.isNull()) painter.drawImage(view, base);
    }
    paintChange(canvas, view, activity, QRect(0, 0, width, height), k);

    // The strip's crops, and the change around the main frame.
    std::vector<QRect> stripCrops;
    std::vector<const Frame*> stripSources;
    if (!cells.empty())
    {
        for (size_t c = 0; c < cells.size(); ++c)
        {
            stripCrops.push_back(cropAround(result.stripCentres[c].x(), result.stripCentres[c].y(), crop, width, height));
            stripSources.push_back(frames[cells[c].position].get());
        }
        const Levels levels = stripLevels(stripSources, stripCrops, shift, budget);
        for (size_t c = 0; c < cells.size(); ++c)
            paintCrop(canvas, QRect(kGap + static_cast<int>(c) * (cellSide + kGap), stripTop, cellSide, cellSide),
                *stripSources[c], stripCrops[c], levels, shift);
        // The last slot: the clip's change around the main frame, over that
        // frame at half brightness, in the crop of the cell nearest to it.
        size_t mainCell = 0;
        const auto distance = [main](size_t position) { return position > main ? position - main : main - position; };
        for (size_t c = 1; c < cells.size(); ++c)
            if (distance(cells[c].position) < distance(cells[mainCell].position)) mainCell = c;
        const QRect changeCell(kGap + (kStripSlots - 1) * (cellSide + kGap), stripTop, cellSide, cellSide);
        paintCrop(canvas, changeCell, mainFrame, stripCrops[mainCell], levels, shift);
        paintChange(canvas, changeCell, activity, stripCrops[mainCell], k, 0.5);
    }

    QPainter painter(&canvas);
    // The mask, hatched: the detector did not look there.
    for (const MaskShape& shape : request.mask.shapes())
    {
        QPolygonF area;
        for (const MaskPoint& point : shape) area << QPointF(point.x * scaleX, point.y * scaleY);
        QPainterPath path;
        path.addPolygon(area);
        path.closeSubpath();
        painter.fillPath(path, QColor(0, 0, 0, 110));
        painter.fillPath(path, QBrush(QColor(200, 60, 60, 150), Qt::BDiagPattern));
    }
    painter.setRenderHint(QPainter::Antialiasing);
    const auto faintMarks = std::count_if(marks.begin(), marks.end(), [](const Mark& mark) { return mark.faint; });
    const auto liveMarks = std::ssize(marks) - faintMarks;
    for (const Mark& mark : marks)
    {
        painter.setFont(labelFont);
        const QRectF scaled(mark.box.x() * scaleX, mark.box.y() * scaleY,
            mark.box.width() * scaleX, mark.box.height() * scaleY);
        const bool beside = mark.faint && hasLiveTrigger;
        const bool named = beside || (mark.faint ? faintMarks : liveMarks) > 1;
        result.markNames << (named ? mark.name : QString());
        drawMark(painter, scaled, result.markNames.back(), beside ? kFaintMark : kMark, beside);
    }
    for (const TriggerPoint& trigger : request.triggers)
        if (trigger.change == TriggerPoint::Change::Streak && !isMarkedAsTrace(trigger, request.traces))
            drawMark(painter, QRectF(trigger.path.to.x() * scaleX, trigger.path.to.y() * scaleY, scaleX, scaleY), "end",
                hasLiveTrigger ? kFaintMark : kMark, hasLiveTrigger);
    for (const StreakTrace& trace : request.traces)
        for (const TracePoint* end : {&trace.points.front(), &trace.points.back()})
            if (!end->detected)
                drawMark(painter, QRectF(end->place.x() * scaleX, end->place.y() * scaleY, scaleX, scaleY), "traced", kFaintMark, true);
    painter.setRenderHint(QPainter::Antialiasing, false);

    painter.setFont(labelFont);
    for (size_t c = 0; c < cells.size(); ++c)
    {
        const int x = kGap + static_cast<int>(c) * (cellSide + kGap);
        const Frame& frame = *stripSources[c];
        painter.setPen(QPen(kDimText, 1));
        painter.drawRect(QRect(x, stripTop, cellSide, cellSide).adjusted(-1, -1, 0, 0));
        painter.setPen(kText);
        painter.drawText(QRect(x, stripTop + cellSide + 2, cellSide, labelLine), Qt::AlignLeft | Qt::AlignVCenter,
            QString("%1  %2").arg(cells[c].role, signedSeconds(seconds(frame.timestamp - reference))));
        painter.setPen(kDimText);
        painter.drawText(QRect(x, stripTop + cellSide + 2 + labelLine, cellSide, labelLine), Qt::AlignLeft | Qt::AlignVCenter,
            QString("frame %1").arg(frame.frameIndex));
    }
    if (!cells.empty())
    {
        const int x = kGap + (kStripSlots - 1) * (cellSide + kGap);
        painter.setPen(QPen(kDimText, 1));
        painter.drawRect(QRect(x, stripTop, cellSide, cellSide).adjusted(-1, -1, 0, 0));
        painter.setPen(kText);
        painter.drawText(QRect(x, stripTop + cellSide + 2, cellSide, labelLine), Qt::AlignLeft | Qt::AlignVCenter, "change");
        painter.setPen(kDimText);
        painter.drawText(QRect(x, stripTop + cellSide + 2 + labelLine, cellSide, labelLine), Qt::AlignLeft | Qt::AlignVCenter,
            QString("%1 px around the peak").arg(crop));
    }

    painter.setFont(captionFont);
    const QFontMetrics captionMetrics(captionFont);
    for (int line = 0; line < caption.size(); ++line)
    {
        painter.setPen(line + 1 == caption.size() ? kRise.lighter(130) : kText);
        painter.drawText(QRect(kGap, captionTop + line * captionLine, viewWidth - 2 * kGap, captionLine), Qt::AlignLeft | Qt::AlignVCenter,
            captionMetrics.elidedText(caption[line], Qt::ElideRight, viewWidth - 2 * kGap));
    }
    painter.end();
    result.image = canvas;
    return result;
}

std::vector<size_t> selectEventGifFramePositions(size_t frameCount,
    size_t firstActive, size_t peak, size_t lastActive,
    size_t paddingBefore, size_t paddingAfter, size_t maxFrames)
{
    if (frameCount == 0 || maxFrames == 0) return {};
    const size_t maxIdx = frameCount - 1;
    firstActive = std::min(firstActive, maxIdx);
    peak = std::min(peak, maxIdx);
    lastActive = std::clamp(lastActive, firstActive, maxIdx);

    const size_t lo = std::min(peak, firstActive >= paddingBefore ? firstActive - paddingBefore : 0);
    const size_t hi = std::max(peak, lastActive + std::min(maxIdx - lastActive, paddingAfter));
    const size_t span = hi - lo + 1;

    std::vector<size_t> out;
    if (span <= maxFrames)
    {
        out.reserve(span);
        for (size_t p = lo; p <= hi; ++p) out.push_back(p);
        return out;
    }
    if (maxFrames == 1) return {peak};

    out.reserve(maxFrames);
    const size_t intervals = maxFrames - 1;
    if (peak == lo || peak == hi)
    {
        for (size_t i = 0; i < maxFrames; ++i)
            out.push_back(lo + (i * (hi - lo)) / intervals);
        return out;
    }

    const size_t totalSpan = hi - lo;
    size_t leftIntervals = static_cast<size_t>(std::clamp<long>(
        std::lround(static_cast<double>(intervals) * static_cast<double>(peak - lo) / static_cast<double>(totalSpan)),
        1L, static_cast<long>(intervals - 1)));
    leftIntervals = std::min(leftIntervals, peak - lo);
    size_t rightIntervals = intervals - leftIntervals;
    if (rightIntervals > hi - peak)
    {
        rightIntervals = hi - peak;
        leftIntervals = std::min(intervals - rightIntervals, peak - lo);
    }

    for (size_t i = 0; i < leftIntervals; ++i)
        out.push_back(lo + (i * (peak - lo)) / leftIntervals);
    out.push_back(peak);
    for (size_t j = 1; j <= rightIntervals; ++j)
        out.push_back(peak + (j * (hi - peak)) / rightIntervals);
    return out;
}
