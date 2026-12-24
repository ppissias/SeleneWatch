#include "detection/flash_detector.h"
#include "detection/flash_spot_fit.h"

#include "core/frame_intensity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace {

constexpr int radius = kFlashSpotRadius;
constexpr int side = kFlashSpotSide;
constexpr int count = kFlashSpotCount;
constexpr int centre = count / 2;
constexpr size_t maxFits = 128;
// Limits of the shape test in fitFlashSpot, measured with drawn flashes and
// with the ground alone, up to 0.8 pixels of leftover movement (Feature-97).
constexpr double kStandsOut = 2.5;       // Noise units, for one pixel.
constexpr double kCentreStandsOut = 3.0;
constexpr int kSpotPixels = 5;           // Of the nine in the middle.
constexpr int kPixelsBesideGround = 2;   // Also without the part that the ground could explain.
constexpr double kSpotOverMovement = 3.0;
using Samples = std::array<double, count>;

double dot(const Samples& a, const Samples& b)
{
    return std::inner_product(a.begin(), a.end(), b.begin(), 0.0);
}

// Remove the part explained by one unit-length nuisance vector.
void projectOut(Samples& values, const Samples& unit)
{
    const double scale = dot(values, unit);
    for (int i = 0; i < count; ++i) values[i] -= scale * unit[i];
}

const auto spots = [] {
    std::array<Samples, 3> templates{};
    for (int w = 2; w <= 4; ++w)
        for (int i = 0; i < count; ++i)
        {
            const int x = i % side - radius, y = i / side - radius;
            templates[w - 2][i] = std::exp(-4 * std::log(2.0) * (x * x + y * y) / (w * w));
        }
    return templates;
}();

} // namespace

// Weighted least squares over one camera neighbourhood. A constant, a slope
// in each axis and the two reference derivatives model local background and
// first-order registration error. Project them out of BOTH data and templates.
FlashFit fitFlashSpot(Samples data, const Samples& background, const Samples& weight, double expectedNoise)
{
    std::array<Samples, 5> nuisance{};
    for (int i = 0; i < count; ++i)
    {
        const int x = i % side - radius, y = i / side - radius;
        const int left = i - (x > -radius), right = i + (x < radius);
        const int top = i - side * (y > -radius), bottom = i + side * (y < radius);
        nuisance[0][i] = weight[i];
        nuisance[1][i] = weight[i] * x;
        nuisance[2][i] = weight[i] * y;
        nuisance[3][i] = weight[i] * (background[right] - background[left]) / (right - left);
        nuisance[4][i] = weight[i] * (background[bottom] - background[top]) * side / (bottom - top);
        data[i] *= weight[i];
    }
    std::array<double, 5> ground{}; // How much of the data each term explains.
    for (size_t j = 0; j < nuisance.size(); ++j)
    {
        auto& term = nuisance[j];
        for (size_t k = 0; k < j; ++k) projectOut(term, nuisance[k]);
        const double norm = std::sqrt(dot(term, term));
        if (norm < 1e-9) term.fill(0);
        else for (double& value : term) value /= norm;
        ground[j] = dot(data, term);
        projectOut(data, term);
    }

    const double energy = dot(data, data);
    // Compare the improvement in chi-square with a single-pixel impulse
    // fitted against the same nuisance terms.
    double impulseNorm = 1;
    for (const auto& term : nuisance) impulseNorm -= term[centre] * term[centre];
    if (impulseNorm < 1e-6) return {};
    const double impulseGain = data[centre] * data[centre] / impulseNorm;
    FlashFit best;
    for (int w = 2; w <= 4; ++w)
    {
        Samples spot = spots[w - 2];
        for (int i = 0; i < count; ++i) spot[i] *= weight[i];
        Samples model = spot;
        for (const auto& term : nuisance) projectOut(model, term);
        const double norm2 = dot(model, model);
        if (norm2 < 1e-12) continue;
        const double response = dot(data, model) / std::sqrt(norm2);
        const double gain = response * response;
        if (response <= 0 || gain < 0.60 * (energy - expectedNoise) || gain <= impulseGain) continue;

        // On a slope the ground's terms take a good part of a real flash, as if
        // the ground had moved. So they are judged with the spot in the fit.
        // The ground can move by a pixel, and what its terms then leave over
        // can look like a spot: the spot must be the larger part.
        const double height = response / std::sqrt(norm2);
        double movement = 0;
        for (size_t j = 3; j < nuisance.size(); ++j)
        {
            const double moved = ground[j] - height * dot(spot, nuisance[j]);
            movement += moved * moved;
        }
        if (gain < kSpotOverMovement * movement) continue;

        // Reject a lone spike and thin lines. Count distinct native pixels,
        // including support off both axes, before accepting any interpolated peak.
        const auto withSpot = [&](int i) { return data[i] + height * (spot[i] - model[i]); };
        int support = 0, besideGround = 0;
        bool horizontal = false, vertical = false;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
            {
                const int i = centre + y * side + x;
                if (data[i] >= kStandsOut) ++besideGround;
                if (withSpot(i) < kStandsOut) continue;
                ++support;
                horizontal |= x != 0 && y == 0;
                vertical |= y != 0 && x == 0;
            }
        if (support < kSpotPixels || besideGround < kPixelsBesideGround || !horizontal || !vertical
            || withSpot(centre) < kCentreStandsOut) continue;

        // Interpolation, seeing and compression can make the detector's
        // per-pixel variance optimistic. Penalize excess local residuals.
        const double score = response / std::sqrt(std::max(1.0, (energy - gain) / kFlashSpotNoise));
        if (score > best.score) best = {0, 0, w, support, score};
    }
    return best;
}

FlashFits FlashDetector::matchedFlashes(const Frame& frame, double minimumScore) const
{
    if (!awaitingUpdate_ || frame.frameIndex != summary_.frameIndex || frame.timestamp != summary_.time
        || frame.width != width_ || frame.height != height_ || frame.format != format_
        || frame.alignment != alignment_ || frame.significantBits != bits_ || frame.bayer != bayer_
        || frame.data.size() != frameBytes(width_, height_, format_))
        throw std::logic_error("Flash fits require the frame just analyzed.");
    if (!std::isfinite(minimumScore) || minimumScore <= 0 || settings_.darkening || !settings_.oneFrame
        || settings_.compensateStarDrift || settings_.brighteningShare > 0
        || bayer_ != BayerPattern::None)
        throw std::invalid_argument("Flash fits require one-frame Flashes, non-Bayer pixels and a positive score.");

    return fitFlashes(frame, minimumScore, true);
}

FlashFits FlashDetector::fitFlashes(const Frame& frame, double minimumScore, bool supplementalOnly) const
{
    FlashFits result;
    if (!summary_.ready || summary_.patchSearchLimited || thresholdPixels_.empty()) return result;
    if (!std::isfinite(lastShift_.dx) || !std::isfinite(lastShift_.dy)) return result;

    // The live pass runs before patch admission, the probe after it. Order
    // by significance, breaking ties in raster order, before spending work.
    const auto strongest = [&](size_t a, size_t b) {
        return thresholdSigma_[a] == thresholdSigma_[b] ? a < b : thresholdSigma_[a] > thresholdSigma_[b];
    };
    // Keep only the best seeds even when the observer allows huge patches.
    // The heap root is the weakest retained sample.
    std::array<size_t, maxFits> seeds;
    auto end = seeds.begin();
    for (size_t i = 0; i < thresholdPixels_.size(); ++i)
    {
        if (protected_[thresholdPixels_[i]]) continue;
        if (end == seeds.end())
        {
            result.limited = true;
            if (!strongest(i, seeds.front())) continue;
            std::pop_heap(seeds.begin(), end, strongest);
            --end;
        }
        *end++ = i;
        std::push_heap(seeds.begin(), end, strongest);
    }
    std::sort_heap(seeds.begin(), end, strongest);

    // Inverse mapping: interpolate only the learned background onto the
    // detector's native camera pixels. Never smooth the incoming evidence.
    const double dx = lastShift_.mode == ShiftMode::Subpixel ? nativeDx_ - lastShift_.dx : 0;
    const double dy = lastShift_.mode == ShiftMode::Subpixel ? nativeDy_ - lastShift_.dy : 0;
    const int sx = (dx > 0) - (dx < 0), sy = (dy > 0) - (dy < 0);
    const double ax = std::abs(dx), ay = std::abs(dy);
    for (auto next = seeds.begin(); next != end; ++next)
    {
        const size_t seed = *next;
        const size_t at = thresholdPixels_[seed];
        const int cx = static_cast<int>(at % width_), cy = static_cast<int>(at / width_);
        if (cx - radius - 1 < left_ || cx + radius + 1 >= right_
            || cy - radius - 1 < top_ || cy + radius + 1 >= bottom_) continue;
        const int nx = cx + nativeDx_, ny = cy + nativeDy_;
        // Only supplement sparse neighbourhoods. Do not retry a rejected
        // patch with enough above-K pixels in this window to pass the area cut.
        int above = 0;
        for (int row = -radius; supplementalOnly && row <= radius && above < settings_.minPixels; ++row)
        {
            const size_t first = static_cast<size_t>(cy + row) * width_ + cx - radius;
            auto it = std::lower_bound(thresholdPixels_.begin(), thresholdPixels_.end(), first);
            while (it != thresholdPixels_.end() && *it < first + side && above < settings_.minPixels)
            {
                ++above;
                ++it;
            }
        }
        if (above >= settings_.minPixels) continue;
        Samples data{}, background{}, weight{};
        bool valid = true;
        for (int i = 0; i < count; ++i)
        {
            const int x = i % side - radius, y = i / side - radius;
            const size_t a = static_cast<size_t>(cy + y) * width_ + cx + x;
            const size_t b = a + sx, c = a + sy * width_, d = c + sx;
            const size_t pixel = static_cast<size_t>(ny + y) * width_ + nx + x;
            const double noise = pixelNoise(pixel);
            const auto excluded = [&](size_t p) {
                return protected_[p] || aboveCeiling(p, ceiling_) || (trackSamples_ && referenceAge_[p] < kMinWarmupFrames);
            };
            if (noise <= 0 || excluded(a) || excluded(b) || excluded(c) || excluded(d)
                || (!masked_.empty() && masked_[pixel]))
            {
                valid = false;
                break;
            }
            background[i] = std::lerp(std::lerp(mean_[a], mean_[b], ax), std::lerp(mean_[c], mean_[d], ax), ay);
            data[i] = frameIntensity(frame, nx + x, ny + y) - background[i];
            weight[i] = 1.0 / noise;
            if (i != centre && std::abs(x) <= 1 && std::abs(y) <= 1)
            {
                const auto it = std::lower_bound(thresholdPixels_.begin(), thresholdPixels_.end(), a);
                if (it != thresholdPixels_.end() && *it == a && strongest(it - thresholdPixels_.begin(), seed))
                {
                    valid = false;
                    break;
                }
            }
        }
        if (!valid) continue;
        ++result.evaluated;
        auto fit = fitFlashSpot(data, background, weight);
        result.bestScore = std::max(result.bestScore, fit.score);
        if (fit.score < minimumScore) continue;
        fit.x = nx;
        fit.y = ny;
        result.peaks.push_back(fit);
    }
    std::sort(result.peaks.begin(), result.peaks.end(), [](const auto& a, const auto& b) { return a.score > b.score; });
    std::vector<FlashFit> distinct;
    for (const auto& hit : result.peaks)
    {
        if (std::none_of(distinct.begin(), distinct.end(), [&](const auto& other) {
            return std::hypot(other.x - hit.x, other.y - hit.y) <= std::max(hit.width, other.width);
        })) distinct.push_back(hit);
    }
    result.peaks = std::move(distinct);
    return result;
}
