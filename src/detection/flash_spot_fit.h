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
[[nodiscard]] FlashFit fitFlashSpot(
    std::array<double, kFlashSpotCount> data,
    const std::array<double, kFlashSpotCount>& background,
    const std::array<double, kFlashSpotCount>& weight);
