#pragma once

#include "timelapse/timelapse_settings.h"

#include <QtCore/QRect>
#include <QtCore/QSize>
#include <QtCore/QString>

#include <atomic>
#include <functional>
#include <optional>

// Feature-89: exports a selected range of frames from a SER recording to an
// animated GIF, applying the viewer's stretch and optional crop. The source
// SER is only read. The output path is written through FFmpeg.
struct ClipGifExportOptions
{
    int startFrame{0}; // Zero-based frame position in the SER, inclusive.
    int endFrame{-1};  // Zero-based position, inclusive; -1 means the last frame.
    int fps{10};       // 1 to 60.
    // Stretch settings: blackLevel, whiteLevel, stretchCurve, gamma and
    // asinhStretch are used; autoStretch and dual-region fields are ignored.
    VideoToneSettings tone;
    // Crop in SER frame pixels. Empty means the whole frame.
    std::optional<QRect> crop;
    // Size of a cropped GIF in pixels. Empty uses the crop's native size.
    // A cropped GIF keeps this size; a whole-frame GIF is limited to 800 px wide.
    QSize outputSize;
};

// Outcome of exportSerClipGif: success, written GIF path, frames and size.
struct ClipGifExportResult
{
    bool ok{false};
    QString error;
    QString path;
    int frames{0};
    QSize size;
};

// Exports the chosen frames of serPath to outputPath as a looping animated GIF.
// progress, when given, receives (frames produced, total frames). cancel stops
// the export between frames. Returns result.ok; false sets result.error.
[[nodiscard]] bool exportSerClipGif(const QString& serPath, const QString& outputPath,
    const ClipGifExportOptions& options, ClipGifExportResult& result,
    std::function<void(int done, int total)> progress = {},
    std::atomic<bool>* cancel = nullptr);
