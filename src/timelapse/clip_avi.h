#pragma once

#include "core/frame.h"
#include "recording/avi_writer.h"

#include <QtCore/QString>

#include <atomic>
#include <cstdint>
#include <functional>

class SerReader;

// Feature-94: exports frames of a SER recording to one uncompressed AVI, for
// programs that read only AVI. The AVI is a derived copy: the SER is only read
// and stays the evidence, since AVI keeps neither the time of each frame nor
// more than 8 bits. The times go into a CSV beside the AVI.
struct ClipAviExportOptions
{
    int startFrame{0}; // Zero-based position in the SER, inclusive.
    int endFrame{-1};  // Zero-based position, inclusive; -1 means the last frame.
    // A colour camera's raw frames: false converts them to colour, true keeps
    // the Bayer mosaic as a grey picture.
    bool rawMosaic{false};
    // Grey pictures as 8-bit grey, a third of the size of 24-bit. Off, they
    // are stored as 24-bit with the same values, which more players show.
    bool compactGrey{false};
    // The levels, 0 to 1 of the sample range, that become 0 and 255 when
    // samples of more than 8 bits are reduced. The same for every frame.
    // 8-bit recordings do not use them.
    double blackLevel{0.0};
    double whiteLevel{1.0};
};

// What an export will write, shown before it starts and recorded in the CSV.
struct ClipAviPlan
{
    int firstFrame{0};
    int lastFrame{0};
    AviWriter::Pixels pixels{AviWriter::Pixels::Grey8};
    bool identical{false}; // Every pixel value is the recording's own.
    QString conversion;    // What is done to the pixels, in plain words.
    double framesPerSecond{0};
    uint64_t bytes{0};     // Estimated.

    [[nodiscard]] int frames() const { return lastFrame - firstFrame + 1; }
};

// The plan for an open recording. layout is any frame read from it. False,
// with the reason, when the range or the levels cannot be used.
[[nodiscard]] bool planClipAvi(const SerReader& reader, const Frame& layout,
    const ClipAviExportOptions& options, ClipAviPlan& plan, QString& error);

// Outcome of exportSerClipAvi.
struct ClipAviExportResult
{
    bool ok{false};
    bool cancelled{false};
    QString error;
    QString aviPath;
    QString timesPath;
    ClipAviPlan plan;
    int gaps{0}; // Intervals more than 1.5 times the median one.
};

// The CSV of frame times that belongs to an AVI: <name>_times.csv.
[[nodiscard]] QString clipAviTimesPath(const QString& aviPath);

// Writes the AVI and its CSV, replacing files of those names only when the AVI
// is complete. progress receives (frames written, total) on the calling
// thread. cancel stops between frames and leaves no AVI.
[[nodiscard]] bool exportSerClipAvi(const QString& serPath, const QString& aviPath,
    const ClipAviExportOptions& options, ClipAviExportResult& result,
    const std::function<void(int done, int total)>& progress = {},
    const std::atomic<bool>* cancel = nullptr);
