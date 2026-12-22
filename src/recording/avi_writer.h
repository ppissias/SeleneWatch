#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QIODevice>
#include <QtCore/QSize>
#include <QtCore/QString>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// Feature-94: streams uncompressed 8-bit grey or 24-bit colour frames into an
// AVI file on a seekable device. Frames are stored as bottom-up DIBs with rows
// padded to four bytes, the layout most programs read; no value is changed.
//
// A file that fits in one RIFF part is plain AVI 1.0 with an idx1 index. A
// longer one continues in OpenDML "AVIX" parts with an OpenDML index, since
// AVI 1.0 cannot address more than about 2 GB; its first part keeps an idx1.
//
// The headers are complete only after finish succeeds, so the caller writes to
// a temporary file and keeps it only then. AVI stores a frame rate and no
// frame times. Used by one thread at a time.
class AviWriter
{
public:
    // What append takes and how it is stored. Windows' own media player does
    // not show 8-bit grey AVI; GreyAsRgb24 stores each grey value three times.
    enum class Pixels
    {
        Grey8,
        GreyAsRgb24,
        Rgb888
    };

    // The most bytes in one RIFF part. Tests pass a small value.
    static constexpr uint64_t kRiffPartBytes = 1'000'000'000;

    explicit AviWriter(QIODevice& output, uint64_t riffPartBytes = kRiffPartBytes);

    // software names the program that wrote the file (the INFO list's ISFT).
    bool start(QSize size, Pixels pixels, double framesPerSecond, const QByteArray& software, QString& error);
    // One frame, rows from the top without padding, in grey bytes, or R, G, B for Rgb888.
    bool append(std::span<const uint8_t> frame, QString& error);
    bool finish(QString& error);

    [[nodiscard]] uint32_t frames() const { return frames_; }

    // About how many bytes a file of this many frames takes.
    [[nodiscard]] static uint64_t estimatedBytes(QSize size, Pixels pixels, uint64_t frames);

private:
    // One RIFF part's OpenDML index chunk, as the super index lists it.
    struct IndexChunk
    {
        uint64_t at{0};
        uint32_t bytes{0};
        uint32_t frames{0};
    };

    [[nodiscard]] QByteArray header() const;
    [[nodiscard]] QByteArray format() const;
    bool write(const QByteArray& bytes, QString& error);
    bool patchSize(uint64_t sizeAt, uint64_t end, QString& error);
    bool startNextPart(QString& error);
    bool writePartIndex(QString& error);
    bool closePart(QString& error);

    QIODevice& output_;
    uint64_t riffPartBytes_;
    int width_{0};
    int height_{0};
    Pixels pixels_{Pixels::Grey8};
    size_t rowBytes_{0};
    size_t stride_{0};
    double framesPerSecond_{0};
    QByteArray software_;
    QByteArray stored_;

    uint32_t frames_{0};
    uint32_t framesInFirstPart_{0};
    std::vector<IndexChunk> indexes_;

    // The RIFF part being written: where it and its movi list start, and where
    // each of its frame chunks starts.
    bool firstPart_{true};
    uint64_t riffAt_{0};
    uint64_t moviAt_{0};
    std::vector<uint64_t> partFrames_;
};
