#include "recording/avi_writer.h"

#include <QtCore/QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// Parts of the OpenDML super index reserved in the header: about 1 TB.
constexpr int kMaxParts = 1024;
constexpr uint32_t kRateScale = 100'000;
constexpr int kOdmlHeaderBytes = 248;
constexpr uint32_t kHasIndex = 0x10;  // AVIF_HASINDEX
constexpr uint32_t kKeyFrame = 0x10;  // AVIIF_KEYFRAME
constexpr uint64_t kChunkHeader = 8;
constexpr uint64_t kListHeader = 12;
constexpr char kFrameId[] = "00db";

template <typename T>
void put(QByteArray& out, T value)
{
    char bytes[sizeof(T)];
    qToLittleEndian(value, bytes);
    out.append(bytes, sizeof(T));
}

QByteArray chunk(const char* id, const QByteArray& data)
{
    QByteArray out(id, 4);
    put<uint32_t>(out, static_cast<uint32_t>(data.size()));
    out += data;
    if (data.size() % 2) out += '\0';
    return out;
}

QByteArray list(const char* type, const QByteArray& chunks)
{
    return chunk("LIST", QByteArray(type, 4) + chunks);
}

int storedBytesPerPixel(AviWriter::Pixels pixels)
{
    return pixels == AviWriter::Pixels::Grey8 ? 1 : 3;
}

uint64_t paddedRow(int width, AviWriter::Pixels pixels)
{
    return (static_cast<uint64_t>(width) * storedBytesPerPixel(pixels) + 3) / 4 * 4;
}

} // namespace

AviWriter::AviWriter(QIODevice& output, uint64_t riffPartBytes)
    : output_(output)
    , riffPartBytes_(riffPartBytes)
{
}

uint64_t AviWriter::estimatedBytes(QSize size, Pixels pixels, uint64_t frames)
{
    // A frame costs its chunk header and an entry of 16 bytes in idx1 or 8 in
    // the OpenDML index; the headers and the palette take less than 32 KB.
    return frames * (paddedRow(size.width(), pixels) * static_cast<uint64_t>(size.height()) + kChunkHeader + 24)
        + 32 * 1024;
}

bool AviWriter::start(QSize size, Pixels pixels, double framesPerSecond, const QByteArray& software, QString& error)
{
    if (size.width() < 1 || size.height() < 1 || !std::isfinite(framesPerSecond) || framesPerSecond <= 0.0)
    {
        error = "The AVI needs a frame size and a frame rate.";
        return false;
    }
    width_ = size.width();
    height_ = size.height();
    pixels_ = pixels;
    rowBytes_ = static_cast<size_t>(width_) * (pixels == Pixels::Rgb888 ? 3 : 1);
    stride_ = static_cast<size_t>(paddedRow(width_, pixels));
    if (static_cast<uint64_t>(stride_) * static_cast<uint64_t>(height_) > kRiffPartBytes)
    {
        error = "The frames are too large for an AVI.";
        return false;
    }
    framesPerSecond_ = std::clamp(framesPerSecond, 0.001, 40'000.0);
    software_ = software;
    stored_ = QByteArray(static_cast<qsizetype>(stride_ * static_cast<size_t>(height_)), '\0');

    riffAt_ = 0;
    QByteArray opening = header();
    moviAt_ = static_cast<uint64_t>(opening.size());
    opening += list("movi", {});
    return write(opening, error);
}

// Everything before the first movi list. Its size does not depend on the
// counts, so finish writes it again over the placeholder. In a file of one
// RIFF part the space for the OpenDML index is a JUNK chunk, as AVI 1.0 asks.
QByteArray AviWriter::header() const
{
    const bool openDml = !indexes_.empty();
    const auto frameBytes = static_cast<uint32_t>(stored_.size());

    QByteArray avih;
    put<uint32_t>(avih, static_cast<uint32_t>(std::lround(1e6 / framesPerSecond_)));
    put<uint32_t>(avih, static_cast<uint32_t>(std::min(4e9, frameBytes * framesPerSecond_)));
    put<uint32_t>(avih, 0);
    put<uint32_t>(avih, kHasIndex);
    put<uint32_t>(avih, framesInFirstPart_);
    put<uint32_t>(avih, 0);
    put<uint32_t>(avih, 1);
    put<uint32_t>(avih, frameBytes);
    put<uint32_t>(avih, static_cast<uint32_t>(width_));
    put<uint32_t>(avih, static_cast<uint32_t>(height_));
    avih += QByteArray(16, '\0');

    QByteArray strh("vidsDIB ", 8);
    put<uint32_t>(strh, 0);
    put<uint32_t>(strh, 0);
    put<uint32_t>(strh, 0);
    put<uint32_t>(strh, kRateScale);
    put<uint32_t>(strh, static_cast<uint32_t>(std::llround(framesPerSecond_ * kRateScale)));
    put<uint32_t>(strh, 0);
    put<uint32_t>(strh, frames_);
    put<uint32_t>(strh, frameBytes);
    put<uint32_t>(strh, 0xFFFFFFFFu);
    put<uint32_t>(strh, 0);
    put<uint16_t>(strh, 0);
    put<uint16_t>(strh, 0);
    put<uint16_t>(strh, static_cast<uint16_t>(std::min(width_, 65535)));
    put<uint16_t>(strh, static_cast<uint16_t>(std::min(height_, 65535)));

    // AVISUPERINDEX: 4 longs an entry, sub-type 0, an index of indexes (0).
    QByteArray superIndex;
    put<uint16_t>(superIndex, 4);
    put<uint16_t>(superIndex, 0);
    put<uint32_t>(superIndex, static_cast<uint32_t>(indexes_.size()));
    superIndex.append(kFrameId, 4);
    superIndex += QByteArray(12, '\0');
    for (const IndexChunk& index : indexes_)
    {
        put<uint64_t>(superIndex, index.at);
        put<uint32_t>(superIndex, index.bytes);
        put<uint32_t>(superIndex, index.frames);
    }
    superIndex.resize(24 + 16 * kMaxParts, '\0');

    QByteArray totalFrames;
    put<uint32_t>(totalFrames, frames_);
    totalFrames.resize(kOdmlHeaderBytes, '\0');
    const QByteArray odml = QByteArray("odml", 4) + chunk("dmlh", totalFrames);

    const QByteArray stream = chunk("strh", strh) + chunk("strf", format())
        + chunk(openDml ? "indx" : "JUNK", superIndex);
    QByteArray out("RIFF\0\0\0\0AVI ", 12);
    out += list("hdrl", chunk("avih", avih) + list("strl", stream) + chunk(openDml ? "LIST" : "JUNK", odml));
    out += list("INFO", chunk("ISFT", software_ + '\0'));
    return out;
}

// BITMAPINFOHEADER, and for grey the palette that makes a byte its own level.
QByteArray AviWriter::format() const
{
    const bool grey = pixels_ == Pixels::Grey8;
    QByteArray out;
    put<uint32_t>(out, 40);
    put<int32_t>(out, width_);
    put<int32_t>(out, height_);
    put<uint16_t>(out, 1);
    put<uint16_t>(out, grey ? 8 : 24);
    put<uint32_t>(out, 0);
    put<uint32_t>(out, static_cast<uint32_t>(stored_.size()));
    put<int32_t>(out, 0);
    put<int32_t>(out, 0);
    put<uint32_t>(out, grey ? 256 : 0);
    put<uint32_t>(out, 0);
    if (grey)
        for (int level = 0; level < 256; ++level)
        {
            out.append(3, static_cast<char>(level));
            out.append('\0');
        }
    return out;
}

bool AviWriter::append(std::span<const uint8_t> frame, QString& error)
{
    if (stored_.isEmpty() || frame.size() != rowBytes_ * static_cast<size_t>(height_))
    {
        error = "A frame does not have the AVI's size.";
        return false;
    }
    // The part must still hold this frame, its indexes and their headers.
    const uint64_t used = static_cast<uint64_t>(output_.pos()) - riffAt_;
    const uint64_t needed = kChunkHeader + static_cast<uint64_t>(stored_.size()) + 24 * (partFrames_.size() + 1) + 64;
    if (!partFrames_.empty() && used + needed > riffPartBytes_ && !startNextPart(error)) return false;

    for (int y = 0; y < height_; ++y)
    {
        const uint8_t* from = frame.data() + static_cast<size_t>(y) * rowBytes_;
        char* to = stored_.data() + static_cast<size_t>(height_ - 1 - y) * stride_;
        if (pixels_ == Pixels::Grey8)
        {
            std::memcpy(to, from, rowBytes_);
            continue;
        }
        if (pixels_ == Pixels::GreyAsRgb24)
        {
            for (size_t x = 0; x < rowBytes_; ++x) std::memset(to + 3 * x, from[x], 3);
            continue;
        }
        for (size_t x = 0; x < rowBytes_; x += 3)
        {
            to[x] = static_cast<char>(from[x + 2]);
            to[x + 1] = static_cast<char>(from[x + 1]);
            to[x + 2] = static_cast<char>(from[x]);
        }
    }

    const auto at = static_cast<uint64_t>(output_.pos());
    QByteArray head(kFrameId, 4);
    put<uint32_t>(head, static_cast<uint32_t>(stored_.size()));
    if (!write(head, error) || !write(stored_, error)) return false;
    partFrames_.push_back(at);
    ++frames_;
    if (firstPart_) ++framesInFirstPart_;
    return true;
}

bool AviWriter::startNextPart(QString& error)
{
    if (indexes_.size() + 2 > static_cast<size_t>(kMaxParts))
    {
        error = "The recording is too long for one AVI.";
        return false;
    }
    if (!writePartIndex(error) || !closePart(error)) return false;
    firstPart_ = false;
    partFrames_.clear();
    riffAt_ = static_cast<uint64_t>(output_.pos());
    moviAt_ = riffAt_ + kListHeader;
    return write(QByteArray("RIFF\0\0\0\0AVIX", 12) + list("movi", {}), error);
}

// AVISTDINDEX: 2 longs an entry, sub-type 0, an index of chunks (1), with the
// frames' data offsets counted from the part's start.
bool AviWriter::writePartIndex(QString& error)
{
    QByteArray index;
    put<uint16_t>(index, 2);
    put<uint16_t>(index, 0x0100);
    put<uint32_t>(index, static_cast<uint32_t>(partFrames_.size()));
    index.append(kFrameId, 4);
    put<uint64_t>(index, riffAt_);
    put<uint32_t>(index, 0);
    for (const uint64_t at : partFrames_)
    {
        put<uint32_t>(index, static_cast<uint32_t>(at + kChunkHeader - riffAt_));
        put<uint32_t>(index, static_cast<uint32_t>(stored_.size()));
    }
    const QByteArray bytes = chunk("ix00", index);
    indexes_.push_back({static_cast<uint64_t>(output_.pos()), static_cast<uint32_t>(bytes.size()),
        static_cast<uint32_t>(partFrames_.size())});
    return write(bytes, error);
}

bool AviWriter::closePart(QString& error)
{
    if (!patchSize(moviAt_ + 4, static_cast<uint64_t>(output_.pos()), error)) return false;
    if (firstPart_)
    {
        // idx1 offsets count from the movi list's type field.
        QByteArray index;
        index.reserve(static_cast<qsizetype>(partFrames_.size() * 16));
        for (const uint64_t at : partFrames_)
        {
            index.append(kFrameId, 4);
            put<uint32_t>(index, kKeyFrame);
            put<uint32_t>(index, static_cast<uint32_t>(at - (moviAt_ + kChunkHeader)));
            put<uint32_t>(index, static_cast<uint32_t>(stored_.size()));
        }
        if (!write(chunk("idx1", index), error)) return false;
    }
    return patchSize(riffAt_ + 4, static_cast<uint64_t>(output_.pos()), error);
}

bool AviWriter::finish(QString& error)
{
    if (frames_ == 0)
    {
        error = "The AVI has no frames.";
        return false;
    }
    if (!firstPart_ && !writePartIndex(error)) return false;
    if (!closePart(error)) return false;
    const qint64 end = output_.pos();
    // The header again with the final counts, keeping the RIFF size just set.
    const QByteArray finished = header();
    if (!output_.seek(8) || !write(finished.mid(8), error) || !output_.seek(end))
    {
        if (error.isEmpty()) error = "Could not complete the AVI header: " + output_.errorString();
        return false;
    }
    return true;
}

// Writes the size of the chunk whose size field is at sizeAt and that ends at end.
bool AviWriter::patchSize(uint64_t sizeAt, uint64_t end, QString& error)
{
    QByteArray size;
    put<uint32_t>(size, static_cast<uint32_t>(end - sizeAt - 4));
    if (!output_.seek(static_cast<qint64>(sizeAt)) || !write(size, error) || !output_.seek(static_cast<qint64>(end)))
    {
        if (error.isEmpty()) error = "Could not update the AVI: " + output_.errorString();
        return false;
    }
    return true;
}

bool AviWriter::write(const QByteArray& bytes, QString& error)
{
    if (output_.write(bytes) == bytes.size()) return true;
    error = "Could not write the AVI: " + output_.errorString();
    return false;
}
