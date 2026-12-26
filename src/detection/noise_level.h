#pragma once

#include "detection/flash_detector.h"

#include <cstdint>
#include <optional>
#include <vector>

// Feature-109: how high the noise reaches with patches of this many pixels.
// Even noise passes this K about once a minute. Moving air is not even: on one
// of two measured nights, short bursts went up to 1 higher.
struct NoiseLevel
{
    int pixels{0};
    double sigma{0};
    bool operator==(const NoiseLevel&) const = default;
};

// Feature-109: measures how high the noise reaches, so that K can be set just
// above it.
//
// On every frame some pixels stand out by chance, and some of them touch. For
// each patch size the meter notes the highest K at which such a patch still
// holds together. The noise gives nearly the same K on every frame. A flash, a
// satellite or a plane gives a much higher one, but on few frames, so the
// middle half of the frames describes the noise and leaves them out. The step
// from there to "once a minute" uses the usual law for the largest of many
// chance values (Gumbel's).
//
// It runs on a detector's own change and noise, so masks, the brightness limit
// and stabilization count exactly as they do for a trigger.
class NoiseLevelMeter
{
public:
    // The patch sizes offered for flashes. A smaller patch lets single sensor
    // hits through; a larger one loses faint flashes.
    static constexpr int kSmallestPatch = 4, kLargestPatch = 8;
    // Fewer frames do not show the spread of the noise well enough.
    static constexpr int kLeastFrames = 100;
    // Every measurement runs at the same K, whatever K is set, so that the
    // result does not depend on it.
    static constexpr double kMeasuringSigma = 6;

    // Also measures the settings' own minimum patch.
    explicit NoiseLevelMeter(const DetectionSettings& settings);
    // One frame, between the detector's analyze and updateReference.
    void add(const FlashDetector& detector, const Frame& frame);
    [[nodiscard]] int frames() const { return static_cast<int>(reached_.empty() ? 0 : reached_.front().size()); }
    // Empty with fewer than kLeastFrames frames.
    [[nodiscard]] std::vector<NoiseLevel> levels(double framesPerSecond) const;
    // What one meter holds for a frame of this many pixels.
    [[nodiscard]] static size_t workingBytes(size_t pixels);

private:
    struct Pixel
    {
        float sigma;
        uint32_t index;
    };
    // Pixels already joined, in the order of their sigma: their patch, its size and its box.
    struct Patch
    {
        uint32_t parent;
        int pixels, left, right, top, bottom;
    };
    uint32_t patchOf(uint32_t rank);

    bool falls_;
    int maxPixels_;
    double maxBoxRatio_;
    std::vector<int> sizes_;                  // Ascending.
    std::vector<std::vector<float>> reached_; // For each size, one K per frame.
    // Work space, kept between frames.
    BudgetVector<float> change_;
    std::vector<Pixel> strongest_;
    std::vector<Patch> patches_;
    std::vector<uint32_t> rankAt_; // One plus the pixel's place in strongest_, 0 for the others.
};

// Feature-109: settings that go close to the noise and stay just above it.
struct NoiseSuggestion
{
    double sigma{0};
    int minPixels{0};
    double noiseSigma{0}; // The noise level for that patch size.
    bool operator==(const NoiseSuggestion&) const = default;
};
// K for a patch size that stays as it is. None when that size was not measured.
[[nodiscard]] std::optional<NoiseSuggestion> suggestSigma(const std::vector<NoiseLevel>& levels, int minPixels);
// K and the minimum patch that together let the faintest flash trigger, for a
// point of light of this width (full width at half height, in pixels). A width
// of zero or less means that it is not known; the faint search's own assumption
// then stands in.
[[nodiscard]] std::optional<NoiseSuggestion> suggestSigmaAndPatch(const std::vector<NoiseLevel>& levels, double pointWidth);
