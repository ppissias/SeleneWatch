#pragma once

#include "timelapse/fits_io.h"

#include <QtCore/QRect>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/core.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// Image steps shared by the stacker, the re-alignment and the tile alignment:
// conversion between a FITS stack and an OpenCV image, luminance, the lit and
// the valid area, and the shift between two images. Only for the .cpp files of
// this folder and the probes; every other header stays free of OpenCV.

// Half the width of the Lanczos-4 kernel: how far from an edge an interpolated
// pixel still depends on pixels beyond it.
inline constexpr int kLanczosRadius = 4;

// r inside a w x h image, or the whole image when less than 8 px of it remains.
[[nodiscard]] QRect clampRect(const QRect& r, int w, int h);

[[nodiscard]] cv::Mat fitsToMat(const FitsImage& img);
[[nodiscard]] FitsImage matToFits(const cv::Mat& m, const FitsMetadata& meta = {});

[[nodiscard]] QRect largestInscribedRect(const cv::Mat& mask);

[[nodiscard]] cv::Mat matLuminance(const cv::Mat& m);
[[nodiscard]] cv::Mat targetForegroundMask(const cv::Mat& lum, double* outTargetMean = nullptr);
// The largest connected area of a mask: the planet without its moons. Empty
// when nothing is marked or the area has fewer than minPixels.
[[nodiscard]] cv::Mat largestConnectedArea(const cv::Mat& mask, int minPixels = 1);
[[nodiscard]] cv::Point2d estimateShiftPhase(const cv::Mat& refLum, const cv::Mat& movLum,
    const cv::Mat& hann, double* outResponse = nullptr);
[[nodiscard]] cv::Mat buildSourceValidMask(const cv::Mat& lum);
// The same for a saved stack: the valid area its header names, or else the black
// borders that can be seen, or, when a dark sky hides them, the borders its
// recorded shift and rotation must have left.
[[nodiscard]] cv::Mat stackValidMask(const cv::Mat& lum, const FitsMetadata& meta);
