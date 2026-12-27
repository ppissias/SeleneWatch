#pragma once

#include "core/blip.h"
#include "core/memory_budget.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// Byte layout of the delivered pixels. Frame also records sample depth and alignment.
enum class PixelFormat
{
    Mono8,

    // One little-endian uint16_t per pixel. Also holds 10-, 12-, and 14-bit
    // data, exactly as the source delivered it; significantBits and
    // alignment say where the data sits in the word.
    Mono16,

    RGB888
};

// Where the significant bits of a Mono16 sample sit in its 16-bit word.
// A verified source may put 12-bit data in high or low bits. Unverified camera
// packing uses all 16 delivered bits; sampled zeros alone do not prove padding.
enum class BitAlignment
{
    Low,
    High
};

// The colour filter of a raw colour sensor, named by its top-left 2x2 cell.
// None for a mono sensor and for data that is already RGB.
enum class BayerPattern
{
    None,
    RGGB,
    GRBG,
    GBRG,
    BGGR
};

// Everything known about a frame except its pixels.
struct FrameInfo
{
    int width = 0;
    int height = 0;
    PixelFormat format = PixelFormat::Mono8;

    // Interpreted sample width: 8 for Mono8 and RGB888, up to 16
    // for Mono16. Sources with verified packing can declare 12 high/low;
    // an unverified camera conservatively interprets all 16 delivered bits.
    // Its separate sensor ADC depth and packing policy are in StreamInfo.
    int significantBits = 8;
    BitAlignment alignment = BitAlignment::Low;
    BayerPattern bayer = BayerPattern::None;

    uint64_t frameIndex = 0;

    std::chrono::system_clock::time_point timestamp{};
    // True when timestamp is an absolute UTC time from a live camera,
    // synthetic stream, or dated recording. False when an undated recording
    // counts relative offsets from the Unix epoch.
    bool timestampKnown = true;
    std::chrono::steady_clock::time_point steadyTimestamp{};
    bool fallbackTiming{false}; // Source timing was estimated from the configured fallback rate.
    bool replayed{false}; // The steady stamp on replay measures delivery, not source cadence.

    // Only differences within one source are meaningful. A test or imported frame
    // without a steady stamp uses its source times as its interval clock.
    [[nodiscard]] std::chrono::nanoseconds intervalTime() const
    {
        if (!replayed && steadyTimestamp != std::chrono::steady_clock::time_point{})
            return std::chrono::duration_cast<std::chrono::nanoseconds>(steadyTimestamp.time_since_epoch());
        return std::chrono::duration_cast<std::chrono::nanoseconds>(timestamp.time_since_epoch());
    }

    // Present only on frames to which the Session applied a test blip.
    std::optional<BlipMark> blip;

    // The synthetic source's original fixed flash, kept as a pipeline check.
    bool syntheticFlash{false};

    // An explicitly marked TEST source or replayed TEST SER. For a replay,
    // individual injection details remain in the original clip's sidecar.
    bool testSource{false};
    // SDK cumulative loss observed when this camera frame was delivered.
    // Not a hardware exposure counter; absent for recordings/synthetic data,
    // or when telemetry failed (the live source then ends visibly).
    std::optional<uint64_t> sourceDroppedFrames;
};

// Represents a single image frame acquired from a camera or test source.
//
// A frame from a pool keeps whatever its previous user left in every field,
// so a source sets all of them for each frame it fills.
struct Frame : FrameInfo
{
    explicit Frame(MemoryBudget budget = {}) : data(BudgetAllocator<uint8_t>(std::move(budget))) {}

    // The samples as delivered, row by row from the top.
    BudgetVector<uint8_t> data;
};

// A published frame. A source fills a frame while it is the only owner.
// Once the frame is held as a FramePtr, nobody writes it again, so the
// ring, the clips, and the preview can share it without copying pixels.
using FramePtr = std::shared_ptr<const Frame>;

[[nodiscard]] constexpr int bytesPerPixel(PixelFormat format)
{
    switch (format)
    {
    case PixelFormat::Mono8:
        return 1;
    case PixelFormat::Mono16:
        return 2;
    case PixelFormat::RGB888:
        return 3;
    }
    return 0;
}

// The bytes a frame of this size and format holds.
[[nodiscard]] constexpr size_t frameBytes(int width, int height, PixelFormat format)
{
    return static_cast<size_t>(width) * static_cast<size_t>(height)
        * static_cast<size_t>(bytesPerPixel(format));
}

[[nodiscard]] inline bool isRawBayer(const FrameInfo& frame)
{
    return frame.format != PixelFormat::RGB888 && frame.bayer != BayerPattern::None;
}

// A flash was drawn into this frame, by Inject blip or by a synthetic scene.
// It is never sent to a group and never counts as evidence for a partner. A
// recording or camera that is a test as a whole can still be used to try
// Watch together, so testSource is not part of this.
[[nodiscard]] inline bool hasTestFlash(const FrameInfo& frame)
{
    return frame.syntheticFlash || frame.blip.has_value();
}

// The recording that is played holds this frame unchanged (Feature-106).
[[nodiscard]] inline bool isInRecording(const FrameInfo& frame)
{
    return frame.replayed && !hasTestFlash(frame);
}

[[nodiscard]] inline bool isTestFrame(const Frame& frame)
{
    return frame.testSource || hasTestFlash(frame);
}

[[nodiscard]] constexpr int frameMaxCode(PixelFormat format, int bits)
{
    return format == PixelFormat::Mono16 ? (1 << std::clamp(bits, 1, 16)) - 1 : 255;
}

[[nodiscard]] inline int frameMaxCode(const Frame& frame)
{
    return frameMaxCode(frame.format, frame.significantBits);
}

// The lowest code that counts as burnt out. A camera that stretches 10, 12 or 14 bits over
// 16 stops a little below the highest code: at 65,472, 65,520 or 65,532.
[[nodiscard]] inline int frameBurntOutCode(const Frame& frame)
{
    const int highest = frameMaxCode(frame);
    return highest == 65535 ? 65472 : highest;
}

[[nodiscard]] constexpr int frameBitShift(PixelFormat format, BitAlignment alignment, int bits)
{
    return format == PixelFormat::Mono16 && alignment == BitAlignment::High ? 16 - std::clamp(bits, 1, 16) : 0;
}

[[nodiscard]] inline int frameBitShift(const Frame& frame)
{
    return frameBitShift(frame.format, frame.alignment, frame.significantBits);
}

[[nodiscard]] inline bool frameIsWhole(const Frame& frame)
{
    return frame.width > 0 && frame.height > 0 && bytesPerPixel(frame.format) > 0
        && frame.data.size() == frameBytes(frame.width, frame.height, frame.format);
}

[[nodiscard]] inline bool sameFrameLayout(const Frame& a, const Frame& b)
{
    return a.width == b.width && a.height == b.height && a.format == b.format && a.significantBits == b.significantBits
        && a.alignment == b.alignment && a.bayer == b.bayer && a.data.size() == b.data.size();
}

[[nodiscard]] constexpr const char* pixelFormatName(PixelFormat format)
{
    switch (format)
    {
    case PixelFormat::Mono8:
        return "Mono8";
    case PixelFormat::Mono16:
        return "Mono16";
    case PixelFormat::RGB888:
        return "RGB888";
    }
    return "unknown";
}

[[nodiscard]] constexpr const char* bayerPatternName(BayerPattern pattern)
{
    switch (pattern)
    {
    case BayerPattern::None:
        return "none";
    case BayerPattern::RGGB:
        return "RGGB";
    case BayerPattern::GRBG:
        return "GRBG";
    case BayerPattern::GBRG:
        return "GBRG";
    case BayerPattern::BGGR:
        return "BGGR";
    }
    return "unknown";
}
