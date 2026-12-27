#include "recording/spot_checks.h"
#include "core/statistics.h"

#include "core/frame_intensity.h"

#include <QtCore/QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace {

constexpr int kBox = 2;          // 5 x 5 box for the light
constexpr int kShape = 3;        // 7 x 7 window for the shape
constexpr int kBackground = 10;  // frames for the background
constexpr double kLitSigma = 5;  // the box sum's noise multiple that counts as lit
constexpr double kShapeSigma = 2;


} // namespace

SpotCheck checkSpot(const std::vector<FramePtr>& frames, uint64_t triggerFrameIndex, int x, int y, double ceilingShare)
{
    SpotCheck check;
    const auto at = std::find_if(frames.begin(), frames.end(),
        [triggerFrameIndex](const FramePtr& f) { return f && f->frameIndex == triggerFrameIndex; });
    if (at == frames.end()) { check.unmeasured = "the trigger frame is not in the clip"; return check; }
    const Frame& trigger = **at;
    if (!frameIsWhole(trigger))
    {
        check.unmeasured = "the trigger frame is incomplete";
        return check;
    }
    if ((trigger.format != PixelFormat::Mono8 && trigger.format != PixelFormat::Mono16) || trigger.bayer != BayerPattern::None)
    {
        check.unmeasured = "not a mono frame";
        return check;
    }
    const int r = kShape;
    if (x - r < 0 || y - r < 0 || x + r >= trigger.width || y + r >= trigger.height)
    {
        check.unmeasured = "too close to the frame's edge";
        return check;
    }
    const auto k = static_cast<size_t>(at - frames.begin());
    // A validated trigger fixes both layout and expected byte count.
    // Stop at a missing frame, layout change or gap in the sequence.
    const auto follows = [&](size_t later) {
        const auto& a = frames[later - 1];
        const auto& b = frames[later];
        return a && b && sameFrameLayout(*a, trigger) && sameFrameLayout(*b, trigger)
            && b->frameIndex == a->frameIndex + 1;
    };
    std::vector<const Frame*> background;
    // The frames before the one just before the trigger, which is itself
    // tested, so a flash that began a frame early does not hide in it.
    for (size_t j = k; j > 0 && background.size() < kBackground; --j)
    {
        if (!follows(j)) break;
        if (j == k) continue;
        background.push_back(frames[j - 1].get());
    }
    if (background.size() < 3)
    {
        check.unmeasured = "fewer than three frames before it";
        return check;
    }
    const int side = 2 * r + 1;
    std::vector<double> base(static_cast<size_t>(side * side)), deviations;
    std::vector<double> column(background.size());
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx)
        {
            for (size_t b = 0; b < background.size(); ++b) column[b] = frameIntensity(*background[b], x + dx, y + dy);
            const double m = upperMedian(column);
            base[static_cast<size_t>((dy + r) * side + dx + r)] = m;
            for (double v : column) deviations.push_back(std::abs(v - m));
        }
    const double sigma = std::max(0.5, 1.4826 * upperMedian(deviations));
    const auto excess = [&](const Frame& f, int dx, int dy) {
        return frameIntensity(f, x + dx, y + dy) - base[static_cast<size_t>((dy + r) * side + dx + r)];
    };
    const auto light = [&](const Frame& f) {
        double sum = 0;
        for (int dy = -kBox; dy <= kBox; ++dy)
            for (int dx = -kBox; dx <= kBox; ++dx) sum += excess(f, dx, dy);
        return sum;
    };
    const double boxNoise = sigma * (2 * kBox + 1);
    check.thresholdAdu = kLitSigma * boxNoise;
    check.netAdu = light(trigger);
    check.adjacentFramesAvailable = k > 0 && k + 1 < frames.size() && follows(k) && follows(k + 1);
    const auto lit = [&](size_t j) { return light(*frames[j]) > check.thresholdAdu; };

    size_t first = k, last = k;
    if (check.netAdu > check.thresholdAdu)
    {
        while (first > 0 && follows(first) && lit(first - 1)) --first;
        while (last + 1 < frames.size() && follows(last + 1) && lit(last + 1)) ++last;
        check.litBefore = first < k;
        check.litAfter = last > k;
        check.framesLit = static_cast<int>(last - first + 1);
        for (size_t j = first; j <= last; ++j) check.light.push_back(light(*frames[j]));
    }

    // The shape on the trigger frame, from pixels clearly above the noise.
    double total = 0, peak = 0, sx = 0, sy = 0;
    std::vector<std::array<double, 3>> points;
    const double fullScale = frameBurntOutCode(trigger);
    for (int dy = -kBox; dy <= kBox; ++dy)
        for (int dx = -kBox; dx <= kBox; ++dx)
        {
            if (frameIntensity(trigger, x + dx, y + dy) >= fullScale) ++check.saturatedPixels;
            const double e = excess(trigger, dx, dy);
            if (e <= 0) continue;
            total += e;
            peak = std::max(peak, e);
        }
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx)
        {
            const double e = excess(trigger, dx, dy);
            if (e < kShapeSigma * sigma) continue;
            points.push_back({static_cast<double>(dx), static_cast<double>(dy), e});
            sx += e * dx; sy += e * dy;
        }
    check.positiveAdu = total;
    check.peakShare = total > 0 ? peak / total : 0;

    // Where the light's centre is on each lit frame with at least half the
    // peak light, and on the two brightest at least: a fading flash's faint
    // tail wanders in the noise (about 2 px over the NASA flash's 25 frames),
    // while a passing object moves while it is bright. On 13 December the
    // object crossing at 16:47:16 gave 132 then 706 ADU.
    std::vector<std::pair<double, double>> centres;
    std::vector<double> sorted = check.light;
    std::sort(sorted.begin(), sorted.end(), std::greater<>());
    const double least = sorted.empty() ? 0 : std::min(sorted.front() / 2, sorted[std::min<size_t>(1, sorted.size() - 1)]);
    for (size_t j = first; !sorted.empty() && j <= last; ++j)
    {
        if (check.light[j - first] < least) continue;
        double w = 0, cx = 0, cy = 0;
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                if (const double e = excess(*frames[j], dx, dy); e >= kShapeSigma * sigma)
                {
                    w += e; cx += e * dx; cy += e * dy;
                }
        if (w > 0) centres.emplace_back(cx / w, cy / w);
    }
    for (const auto& a : centres)
        for (const auto& b : centres) check.drift = std::max(check.drift, std::hypot(a.first - b.first, a.second - b.second));

    // The glare: background pixels above the ceiling nearby.
    if (ceilingShare > 0)
    {
        const double full = frameMaxCode(trigger);
        const double ceiling = ceilingShare * full;
        std::vector<double> values(background.size());
        for (int dy = -kGlareMarginPixels; dy <= kGlareMarginPixels; ++dy)
            for (int dx = -kGlareMarginPixels; dx <= kGlareMarginPixels; ++dx)
            {
                const int px = x + dx, py = y + dy, distance = std::max(std::abs(dx), std::abs(dy));
                if (px < 0 || py < 0 || px >= trigger.width || py >= trigger.height) continue;
                if (check.glareDistance && *check.glareDistance <= distance) continue;
                for (size_t b = 0; b < background.size(); ++b) values[b] = frameIntensity(*background[b], px, py);
                if (upperMedian(values) > ceiling) check.glareDistance = distance;
            }
    }
    double weight = 0;
    for (const auto& p : points) weight += p[2];
    if (points.size() >= 3 && weight > 0)
    {
        const double mx = sx / weight, my = sy / weight;
        double xx = 0, yy = 0, xy = 0;
        for (const auto& p : points)
        {
            xx += p[2] * (p[0] - mx) * (p[0] - mx);
            yy += p[2] * (p[1] - my) * (p[1] - my);
            xy += p[2] * (p[0] - mx) * (p[1] - my);
        }
        xx /= weight; yy /= weight; xy /= weight;
        const double mean = (xx + yy) / 2, spread = std::sqrt(std::max(0.0, (xx - yy) * (xx - yy) / 4 + xy * xy));
        const double longAxis = mean + spread, shortAxis = std::max(mean - spread, 1.0 / 12);
        check.elongation = std::sqrt(longAxis / shortAxis);
    }
    check.measured = true;
    return check;
}

SpotVerdict judgeSpot(const SpotCheck& check, int spotsOnFrame, int earlierAtPixel, const SharpnessLimit& sharpness)
{
    SpotVerdict verdict;
    if (!check.measured)
    {
        verdict.facts = "not measured: " + check.unmeasured;
        return verdict;
    }
    // Feature-92: only the spot's shape says sensor hit. The rest is reported.
    QStringList facts, shape;
    // The lit frame with the most light, counted from the first lit frame.
    const auto brightest = std::max_element(check.light.begin(), check.light.end());
    const int risingFrames = check.light.empty() ? 0 : static_cast<int>(brightest - check.light.begin());
    if (!check.framesLit)
        facts << "the detector triggered but the net light did not exceed the spot threshold";
    else if (check.framesLit == 1)
        facts << (check.adjacentFramesAvailable ? "one frame above the box threshold, both neighbours below or at it"
                                                : "one measured frame, adjacent frame unavailable");
    else
    {
        QStringList curve;
        for (double v : check.light) curve << QString::number(std::lround(v));
        facts << QString("light at that place on %1 consecutive frames (%2 ADU)").arg(check.framesLit).arg(curve.join(", "));
        if (check.light.size() >= 2 && std::is_sorted(check.light.rbegin(), check.light.rend())
            && check.light.back() < check.light.front())
            facts << "fading from frame to frame";
        if (risingFrames > kMaxRisingFrames)
            facts << QString("brightening over %1 frames before its peak").arg(risingFrames);
    }
    facts << QString("5 × 5 box on the trigger frame, positive excess %1 ADU, net %2 ADU, threshold %3 ADU")
        .arg(check.positiveAdu).arg(check.netAdu).arg(check.thresholdAdu, 0, 'f', 1);
    facts << QString("%1% of its light in one pixel").arg(std::lround(100 * check.peakShare));
    if (check.saturatedPixels > 0)
        facts << QString("%1 %2 at full scale").arg(check.saturatedPixels).arg(check.saturatedPixels == 1 ? "pixel" : "pixels");
    if (check.elongation >= kStreakElongation)
        shape << QString("a streak, %1 times longer than wide").arg(check.elongation, 0, 'f', 1);
    const bool sharp = sharpness.share && check.peakShare > *sharpness.share;
    const QString limit = sharpness.share ? QString("at most %1% in one pixel").arg(std::lround(100 * *sharpness.share)) : QString();
    if (!sharpness.share) facts << "sharpness not tested";
    else if (sharpness.widthKnown)
    {
        if (sharp) shape << "sharper than a point of light tonight (" + limit + ")";
        else facts << "no sharper than a point of light tonight";
    }
    else if (sharpness.diffraction)
    {
        if (sharp) shape << "sharper than the telescope can focus a point of light (" + limit + "; no seeing width)";
        else facts << "no sharper than the telescope's focus allows (no seeing width)";
    }
    else if (sharp)
        shape << QString("sharper than any point of light %1 px wide or more (%2; no seeing width)").arg(kNarrowestPointPixels).arg(limit);
    else facts << QString("no sharper than a point of light %1 px wide (no seeing width)").arg(kNarrowestPointPixels);
    if (spotsOnFrame >= 2) facts << QString("%1 separate spots on the same frame").arg(spotsOnFrame);
    if (earlierAtPixel >= 1)
        facts << QString("the same sensor pixel fired %1 %2 earlier").arg(earlierAtPixel).arg(earlierAtPixel == 1 ? "time" : "times");
    const bool moved = check.framesLit >= 2 && check.drift > kMaxDriftPixels;
    if (moved) facts << QString("the light moved %1 px across its frames").arg(check.drift, 0, 'f', 1);
    if (check.glareDistance)
        facts << QString("%1 px from glare above Ignore brighter than").arg(*check.glareDistance);
    facts << shape;
    verdict.facts = facts.join("; ");
    if (check.framesLit == 1 && check.adjacentFramesAvailable && !shape.isEmpty()) verdict.label = SpotLabel::SensorHit;
    else if (check.framesLit >= 2 && risingFrames <= kMaxRisingFrames && spotsOnFrame <= 1 && !sharp
        && check.elongation < kStreakElongation && !moved && !check.glareDistance)
        verdict.label = SpotLabel::Strong;
    return verdict;
}

double sharpestShare(double fwhmPixels)
{
    const double sigma = std::max(fwhmPixels, 0.05) / 2.3548200450309493;
    const auto inside = [sigma](double half) { return std::erf(half / (sigma * std::sqrt(2.0))); };
    const double centre = inside(0.5), box = inside(kBox + 0.5);
    return centre * centre / (box * box);
}

std::optional<double> diffractionPixels(const ObservingSite& site)
{
    const auto scale = site.arcsecPerPixel();
    if (!scale || site.apertureMm <= 0) return std::nullopt;
    const double arcsec = 1.03 * 500e-9 / (site.apertureMm * 1e-3) * 206264.806;
    return arcsec / *scale;
}

SharpnessLimit sharpnessLimit(const PointWidth& width, const ObservingSite& site)
{
    SharpnessLimit limit;
    limit.widthKnown = width.known();
    limit.fwhmPixels = limit.widthKnown ? kWidthAllowance * width.fwhmPixels : kNarrowestPointPixels;
    if (const auto floor = diffractionPixels(site); floor && (!limit.widthKnown || *floor > limit.fwhmPixels))
    {
        limit.fwhmPixels = *floor;
        limit.diffraction = true;
    }
    limit.share = sharpestShare(limit.fwhmPixels);
    return limit;
}

QString spotLabelName(SpotLabel label)
{
    switch (label)
    {
    case SpotLabel::SensorHit: return "sensor_hit";
    case SpotLabel::Strong: return "strong";
    case SpotLabel::MovingTrack: return "moving_track";
    case SpotLabel::None: break;
    }
    return "none";
}
