#include "detection/noise_level.h"

#include "detection/faint_flash_search.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

namespace {

// Where nothing reaches this K, the noise counts as this high: lower values
// need not be told apart, because the suggested K never goes down to them.
constexpr float kLowestSigma = 1.8f;
// The strongest pixels of a frame are enough: patches form among them first.
constexpr size_t kMostPixels = 200'000;
// How far above the noise level K stays, for bursts of moving air that a short
// measurement does not see. On the worse of two real nights, 0.4 would have
// let noise trigger several times a minute (docs/noise-level.md).
constexpr double kMargin = 1.0;
// No K below this was tested on real recordings.
constexpr double kLeastSuggestedSigma = 3.5;

// What the strongest noise of a frame passes once in framesPerMinute frames.
// The values must be in order.
double oncePerMinute(std::span<const float> values, double framesPerMinute)
{
    const auto quantile = [&](double share) { return static_cast<double>(values[static_cast<size_t>(share * static_cast<double>(values.size() - 1))]); };
    // Gumbel's law: the quartiles lie 1.5725 scales apart, the median 0.3665
    // above the mode, and one value in n passes the mode by ln(n) scales.
    const double scale = (quantile(0.75) - quantile(0.25)) / 1.5725;
    const double mode = quantile(0.5) - 0.3665 * scale;
    return mode + scale * std::log(framesPerMinute);
}

} // namespace

NoiseLevelMeter::NoiseLevelMeter(const DetectionSettings& settings)
    : falls_(settings.darkening), maxPixels_(settings.patchMaxPixels()), maxBoxRatio_(settings.patchMaxBoxRatio())
{
    for (int size = kSmallestPatch; size <= kLargestPatch; ++size) sizes_.push_back(size);
    sizes_.push_back(settings.minPixels);
    std::sort(sizes_.begin(), sizes_.end());
    sizes_.erase(std::unique(sizes_.begin(), sizes_.end()), sizes_.end());
    std::erase_if(sizes_, [&](int size) { return size > maxPixels_; });
    reached_.resize(sizes_.size());
}

size_t NoiseLevelMeter::workingBytes(size_t pixels)
{
    return pixels * (sizeof(float) + sizeof(uint32_t) + sizeof(Pixel)) + kMostPixels * sizeof(Patch);
}

uint32_t NoiseLevelMeter::patchOf(uint32_t rank)
{
    while (patches_[rank].parent != rank)
        rank = patches_[rank].parent = patches_[patches_[rank].parent].parent;
    return rank;
}

void NoiseLevelMeter::add(const FlashDetector& detector, const Frame& frame)
{
    detector.difference(frame, change_);
    const float direction = falls_ ? -1.0f : 1.0f;
    // No pixel's noise is below the frame's floor, so most pixels need no further look.
    const auto least = static_cast<float>(kLowestSigma * detector.summary().noiseFloor);
    strongest_.clear();
    for (size_t i = 0; i < change_.size(); ++i)
    {
        const float change = direction * change_[i];
        if (change < least) continue;
        const double noise = detector.pixelNoise(i);
        if (noise > 0 && change >= kLowestSigma * noise)
            strongest_.push_back({static_cast<float>(change / noise), static_cast<uint32_t>(i)});
    }
    const auto stronger = [](const Pixel& a, const Pixel& b) { return a.sigma > b.sigma; };
    if (strongest_.size() > kMostPixels)
    {
        std::nth_element(strongest_.begin(), strongest_.begin() + kMostPixels, strongest_.end(), stronger);
        strongest_.resize(kMostPixels);
    }
    std::sort(strongest_.begin(), strongest_.end(), stronger);

    // Lower K from the strongest pixel down. Each pixel joins the patches it
    // touches; the first time a patch of a size passes, K is that size's.
    patches_.clear();
    rankAt_.assign(change_.size(), 0);
    size_t next = 0;
    for (const Pixel& pixel : strongest_)
    {
        const int x = static_cast<int>(pixel.index % static_cast<uint32_t>(frame.width));
        const int y = static_cast<int>(pixel.index / static_cast<uint32_t>(frame.width));
        const auto rank = static_cast<uint32_t>(patches_.size());
        patches_.push_back({rank, 1, x, x, y, y});
        rankAt_[pixel.index] = rank + 1;
        for (int v = std::max(0, y - 1); v <= std::min(frame.height - 1, y + 1); ++v)
            for (int u = std::max(0, x - 1); u <= std::min(frame.width - 1, x + 1); ++u)
            {
                const uint32_t other = rankAt_[static_cast<size_t>(v) * frame.width + u];
                if (other == 0) continue;
                uint32_t large = patchOf(rank), small = patchOf(other - 1);
                if (large == small) continue;
                if (patches_[large].pixels < patches_[small].pixels) std::swap(large, small);
                Patch& into = patches_[large];
                const Patch& from = patches_[small];
                into.pixels += from.pixels;
                into.left = std::min(into.left, from.left);
                into.right = std::max(into.right, from.right);
                into.top = std::min(into.top, from.top);
                into.bottom = std::max(into.bottom, from.bottom);
                patches_[small].parent = large;
            }
        const Patch& patch = patches_[patchOf(rank)];
        const double box = static_cast<double>(patch.right - patch.left + 1) * (patch.bottom - patch.top + 1);
        if (patch.pixels > maxPixels_ || box > maxBoxRatio_ * patch.pixels) continue;
        for (; next < sizes_.size() && sizes_[next] <= patch.pixels; ++next) reached_[next].push_back(pixel.sigma);
        if (next == sizes_.size()) break;
    }
    for (; next < sizes_.size(); ++next) reached_[next].push_back(kLowestSigma);
}

std::vector<NoiseLevel> NoiseLevelMeter::levels(double framesPerSecond) const
{
    std::vector<NoiseLevel> result;
    if (frames() < kLeastFrames || !(framesPerSecond > 0)) return result;
    const double framesPerMinute = std::max(2.0, 60 * framesPerSecond);
    for (size_t i = 0; i < sizes_.size(); ++i)
    {
        std::vector<float> values = reached_[i];
        std::sort(values.begin(), values.end());
        const double first = oncePerMinute(values, framesPerMinute);
        // Noise alone hardly ever comes above this. The frames that do hold a
        // flash or another event, and with many of them the quartiles are too
        // high. So the noise is judged once more without them.
        const auto events = std::upper_bound(values.begin(), values.end(), first);
        result.push_back({sizes_[i], oncePerMinute({values.begin(), events}, framesPerMinute)});
    }
    return result;
}

std::optional<NoiseSuggestion> suggestSigma(const std::vector<NoiseLevel>& levels, int minPixels)
{
    const auto level = std::find_if(levels.begin(), levels.end(), [&](const NoiseLevel& l) { return l.pixels == minPixels; });
    if (level == levels.end()) return std::nullopt;
    // In the steps of the control, rounded up.
    const double sigma = std::ceil(10 * (level->sigma + kMargin) - 1e-6) / 10;
    return NoiseSuggestion{std::max(kLeastSuggestedSigma, sigma), minPixels, level->sigma};
}

std::optional<NoiseSuggestion> suggestSigmaAndPatch(const std::vector<NoiseLevel>& levels, double pointWidth)
{
    const double width = pointWidth > 0 ? pointWidth : FaintSearchSettings{}.pointWidthPixels;
    std::optional<NoiseSuggestion> best;
    double faintest = 0;
    for (int pixels = NoiseLevelMeter::kSmallestPatch; pixels <= NoiseLevelMeter::kLargestPatch; ++pixels)
    {
        const auto candidate = suggestSigma(levels, pixels);
        if (!candidate) continue;
        // A round spot covers this many pixels at K when its peak is this high.
        const double peak = candidate->sigma * std::exp(4 * std::numbers::ln2 * pixels / (std::numbers::pi * width * width));
        if (best && peak >= faintest) continue;
        best = candidate;
        faintest = peak;
    }
    return best;
}
