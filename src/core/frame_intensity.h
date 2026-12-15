#pragma once

#include "core/frame.h"

[[nodiscard]] inline int mono16Sample(const uint8_t* data, int shift)
{
    return (data[0] | (data[1] << 8)) >> shift;
}

// Reads one scalar intensity in native ADU from an immutable frame. RGB uses
// the same channel average as the detector. A Bayer sample is left as delivered.
[[nodiscard]] inline float frameIntensitySample(const uint8_t* data, PixelFormat format, int bitShift, size_t i)
{
    switch (format)
    {
    case PixelFormat::Mono8: return data[i];
    case PixelFormat::Mono16:
        return static_cast<float>(mono16Sample(data + 2 * i, bitShift));
    case PixelFormat::RGB888: return (data[3 * i] + data[3 * i + 1] + data[3 * i + 2]) / 3.0f;
    }
    return 0;
}

[[nodiscard]] inline float frameIntensity(const Frame& frame, int x, int y)
{
    return frameIntensitySample(frame.data.data(), frame.format, frameBitShift(frame), static_cast<size_t>(y) * frame.width + x);
}
