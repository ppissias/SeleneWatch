#pragma once

// Shared PSF-matched 9x9 flash spot fitter used by both FlashDetector and the
// collaborative lunar flash recovery checker (Feature-93). Projects out local
// background offset, linear slopes, and sub-pixel shift derivatives before
// testing 2D Gaussian spot templates (FWHM 2..4 px) against single-pixel
// cosmic-ray / hot-pixel impulses.

#include "detection/flash_detector.h"

#include <array>

// Radius, side length, and pixel count of the 9x9 PSF spot-fitting stencil.
inline constexpr int kFlashSpotRadius = 4;
inline constexpr int kFlashSpotSide = 2 * kFlashSpotRadius + 1;
inline constexpr int kFlashSpotCount = kFlashSpotSide * kFlashSpotSide;

// Fits a 2D Gaussian spot (FWHM 2..4 px) to one 9x9 native-pixel difference
// neighbourhood against local background and per-pixel inverse-noise weights.
// The spot must explain most of what stands out in the square. Noise alone adds
// about one per pixel to that. Without expectedNoise, the noise counts against
// the spot, and none below about 10.6 sigma passes, whatever limit the caller
// applies to the score.
[[nodiscard]] FlashFit fitFlashSpot(
    std::array<double, kFlashSpotCount> data,
    const std::array<double, kFlashSpotCount>& background,
    const std::array<double, kFlashSpotCount>& weight,
    double expectedNoise = 0.0);

// What noise alone leaves over after a fit: one for each pixel, less the six
// numbers that are fitted.
inline constexpr double kFlashSpotNoise = kFlashSpotCount - 6;
