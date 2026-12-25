#pragma once

#include "core/frame.h"

#include <QtCore/QRect>
#include <QtCore/QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>

// Feature-107: copies a range of frames of a SER recording, or an area of
// them, to a smaller SER. The copy holds the recording's own samples and frame
// times: nothing is stretched, scaled or converted. The source is only read.
struct ClipSerExportOptions
{
    int startFrame{0}; // Zero-based position in the SER, inclusive.
    int endFrame{-1};  // Zero-based position, inclusive; -1 means the last frame.
    // The area in frame pixels. Empty means the whole frame.
    std::optional<QRect> crop;
};

// The area that is copied. A colour camera's raw frames have one colour per
// pixel in cells of 2 x 2, so there the area grows to whole cells.
[[nodiscard]] QRect clipSerArea(const Frame& layout, const std::optional<QRect>& crop);

// The size of the copy in bytes.
[[nodiscard]] uint64_t clipSerBytes(const Frame& layout, const QRect& area, int frames);

// Outcome of exportSerClipSer.
struct ClipSerExportResult
{
    bool ok{false};
    bool cancelled{false};
    QString error;
    QString path;
    QRect area;
    int frames{0};
    // The source has no time for each frame, so those of the copy are counted.
    bool nominalTimes{false};
};

// Writes the copy, replacing a file of that name only when it is complete.
// progress receives (frames written, total) on the calling thread. cancel stops
// between frames and leaves no file.
[[nodiscard]] bool exportSerClipSer(const QString& serPath, const QString& outputPath,
    const ClipSerExportOptions& options, ClipSerExportResult& result,
    const std::function<void(int done, int total)>& progress = {},
    const std::atomic<bool>* cancel = nullptr);
