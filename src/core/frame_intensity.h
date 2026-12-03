#pragma once

#include "core/frame.h"

// Reads one scalar intensity in native ADU from an immutable frame. RGB uses
// the same channel average as the detector. A Bayer sample is left as delivered.
[[nodiscard]] inline float frameIntensitySample(const uint8_t* data, PixelFormat format, int bitShift, size_t i)
{
    switch (format)
    {
    case PixelFormat::Mono8: return data[i];
    case PixelFormat::Mono16:
        return static_cast<float>((data[2 * i] | (static_cast<unsigned>(data[2 * i + 1]) << 8)) >> bitShift);
    case PixelFormat::RGB888: return (data[3 * i] + data[3 * i + 1] + data[3 * i + 2]) / 3.0f;
    }
    return 0;
}

[[nodiscard]] inline float frameIntensity(const Frame& frame, int x, int y)
{
    const int shift = frame.format == PixelFormat::Mono16 && frame.alignment == BitAlignment::High
        ? 16 - frame.significantBits : 0;
    return frameIntensitySample(frame.data.data(), frame.format, shift, static_cast<size_t>(y) * frame.width + x);
}
