#pragma once

#include "detection/detection_mask.h"

#include <cmath>

// Observer-configurable thresholds, patch geometry limits, background-learning
// constants, and watch-specific options copied by FlashDetector before each
// frame and recorded on every trigger.
struct DetectionSettings
{
    double sigma{6.0};
    int minPixels{8};
    int maxPixels{400};
    bool oneFrame{true};
    double maxPatchBoxRatio{4.0};
    double referenceTimeConstantSeconds{2.0};
    double minNoiseAdu{0.5};

    // Feature-11, used in Sky mode. Zero and empty leave the detector as it
    // is on the Moon.
    // A frame where at least this share of the unmasked pixels rises by K
    // fires as a large brightening (lightning, a fireball's flare).
    double brighteningShare{0};
    // A patch, or a large brightening, that keeps firing longer than this is
    // learned into the background, so a star drifting past a fixed camera
    // stops firing.
    double releaseSeconds{0};
    DetectionMask mask;

    // Feature-13 and Feature-45: the detector looks for pixels that fall by
    // at least K times their noise, and for nothing that rises. On only in
    // the shadows' watch. Dark patches have their own size and shape limits:
    // a plane or the ISS against the sunlit Moon is far larger than a flash.
    // Minimum patch and persistence are shared.
    bool darkening{false};
    int maxDarkPixels{20000};
    double maxDarkBoxRatio{10.0};
    // With darkening, a frame where at least this share of the unmasked
    // pixels falls by K at once fires as a large darkening. Zero is off.
    double darkeningShare{0};
    // Feature-64: reject newly exposed reference strips and matched limb motion
    // before patch admission. The default retains and labels those candidates.
    bool filterLunarArtifacts{false};

    // Feature-31, for flashes on the earthlit side: pixels whose learned
    // brightness is above this share of full scale (the sunlit side, the
    // glare by the terminator) are not tested. No flash can be seen there,
    // and seeing on sunlit terrain only makes false triggers. Zero is off.
    double ignoreAboveShare{0};
    // Feature-79: grow that left-out area by this many pixels (a square
    // around each pixel, in the Moon-fixed reference) so the glare edge,
    // the limb and the horns are not tested either. Drawn masks are not
    // grown. Zero keeps the area as learned.
    static constexpr int kMaxIgnoreMarginPixels = 30;
    int ignoreMarginPixels{0};

    // Feature-50: opt-in sub-pixel shift stabilization inside the detector
    // (off by default; always off on fixed-camera Sky watches). Raw saved
    // frames remain untouched.
    bool stabilizeDetection{false};
    bool compensateStarDrift{false}; // Sky only. Align the detector's reference to the star field.

    // Feature-76. Supplements are independent and specific to their watch.
    static constexpr double kMotionSigma = 6;
    static constexpr int kMotionMinPixels = 6;
    bool enhancedShadows{false}; // Three-frame paths with alignment locked.
    bool enhancedFlashes{false};
    double minFlashScore{20.0};

    // Feature-45: the patch limits of the change the detector looks for, the
    // dark ones with darkening.
    [[nodiscard]] int patchMaxPixels() const { return darkening ? maxDarkPixels : maxPixels; }
    [[nodiscard]] double patchMaxBoxRatio() const { return darkening ? maxDarkBoxRatio : maxPatchBoxRatio; }

    // Field ranges can be checked before applying overrides. Patch size limits
    // are compared after all settings layers have been applied.
    [[nodiscard]] const char* invalidSetting(bool checkPatchLimits = true) const
    {
        if (!std::isfinite(sigma) || sigma <= 0) return "sigma must be positive";
        if (!std::isfinite(minFlashScore) || minFlashScore < 0.01 || minFlashScore > 1000000)
            return "minFlashScore must be between 0.01 and 1000000";
        if (minPixels < 1) return "minPixels must be at least 1";
        if (maxPixels < 1) return "maxPixels must be at least 1";
        if (maxDarkPixels < 1) return "maxDarkPixels must be at least 1";
        if (checkPatchLimits && patchMaxPixels() < minPixels)
            return darkening ? "minPixels must not exceed maxDarkPixels" : "minPixels must not exceed maxPixels";
        if (!std::isfinite(maxPatchBoxRatio) || maxPatchBoxRatio < 1) return "maxPatchBoxRatio must be at least 1";
        if (!std::isfinite(maxDarkBoxRatio) || maxDarkBoxRatio < 1) return "maxDarkBoxRatio must be at least 1";
        if (!std::isfinite(referenceTimeConstantSeconds) || referenceTimeConstantSeconds <= 0)
            return "referenceTimeConstantSeconds must be positive";
        if (!std::isfinite(minNoiseAdu) || minNoiseAdu <= 0 || minNoiseAdu > 65535)
            return "minNoiseAdu must be greater than 0 and at most 65535";
        if (!std::isfinite(brighteningShare) || brighteningShare < 0 || brighteningShare > 1)
            return "brighteningShare must be between 0 and 1";
        if (!std::isfinite(darkeningShare) || darkeningShare < 0 || darkeningShare > 1)
            return "darkeningShare must be between 0 and 1";
        if (!std::isfinite(ignoreAboveShare) || ignoreAboveShare < 0 || ignoreAboveShare > 1)
            return "ignoreAboveShare must be between 0 and 1";
        if (ignoreMarginPixels < 0 || ignoreMarginPixels > kMaxIgnoreMarginPixels)
            return "ignoreMarginPixels must be between 0 and 30";
        if (!std::isfinite(releaseSeconds) || releaseSeconds < 0) return "releaseSeconds must be nonnegative";
        if (!mask.valid()) return "mask is invalid";
        return nullptr;
    }
    [[nodiscard]] bool valid() const { return invalidSetting() == nullptr; }
    bool operator==(const DetectionSettings&) const = default;
};
