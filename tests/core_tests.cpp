#include "watch_folders.h"
#include "detector_observation.h"
#include "capture/event_capture.h"
#include "session/blip_injector.h"
#include "recording/event_writer.h"
#include "detection/flash_detector.h"
#include "core/frame_intensity.h"
#include "core/frame_pool.h"
#include "core/row_bands.h"
#include "core/statistics.h"
#include "capture/frame_ring_buffer.h"
#include "recording/avi_reader.h"
#include "recording/ffmpeg_video.h"
#include "recording/output_paths.h"
#include "sky/polar_alignment.h"
#include "sources/frame_source.h"
#include "session/latest_frame_slot.h"
#include "display/preview_image.h"
#include "sources/recording_source.h"
#include "recording/ser_reader.h"
#include "session/session.h"
#include "core/stream_info.h"
#include "sources/synthetic_scene.h"

#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimeZone>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtTest/QTest>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <limits>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

namespace {

using namespace std::chrono;

constexpr int kPostEventFrames = 30;
constexpr int kMaxPostEventFrames = 300;
constexpr int kWidth = 640;
constexpr int kHeight = 480;

// A frame with one pixel, for tests that only care about order and identity.
FramePtr tiny(uint64_t index, uint8_t value)
{
    auto frame = std::make_shared<Frame>();
    frame->frameIndex = index;
    frame->data = {value};
    return frame;
}

FramePtr painted(uint64_t index, bool flash)
{
    auto frame = std::make_shared<Frame>();
    paintSyntheticFrame(*frame, kWidth, kHeight, index, flash);
    frame->timestamp = system_clock::time_point{} + milliseconds{static_cast<int64_t>(index)};
    return frame;
}

// Existing collection tests exercise the selectable two-frame rule; the
// Feature-9 suite separately covers the default one-frame rule.
EventCapture twoFrameCapture(size_t capacity, EventCapture::CandidateStarted candidate, EventCapture::ClipReady clip)
{
    CaptureSettings settings;
    settings.historySeconds = (capacity - 1) / 1000.0;
    settings.postSeconds = kPostEventFrames / 1000.0;
    settings.maxPostSeconds = kMaxPostEventFrames / 1000.0;
    return EventCapture(settings, std::move(candidate), std::move(clip), {6, 8, 400, false});
}

void feed(EventCapture& capture, uint64_t& index, int count, bool flash)
{
    for (int n = 0; n < count; ++n)
    {
        capture.onFrame(painted(index, flash));
        ++index;
    }
}

// Four quiet frames establish a reference. Three flash frames follow: the
// onset, the trigger, and one more frame of the same run. Then `quietAfter`
// quiet frames. A clip ends after kPostEventFrames of those.
void runFlash(EventCapture& capture, uint64_t& index, int quietAfter)
{
    feed(capture, index, 4, false);
    feed(capture, index, 3, true);
    feed(capture, index, quietAfter, false);
}

system_clock::time_point testTime(int millisecond)
{
    const sys_days date = year{2020} / January / day{2};
    return date + hours{3} + minutes{4} + seconds{5} + milliseconds{millisecond};
}

QString utcText(system_clock::time_point time)
{
    const qint64 ms = duration_cast<milliseconds>(time.time_since_epoch()).count();
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString(Qt::ISODateWithMs);
}

QString utcStamp(system_clock::time_point time)
{
    const qint64 ms = duration_cast<milliseconds>(time.time_since_epoch()).count();
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString("yyyyMMdd-HHmmss-zzz");
}

FramePtr smallFrame(uint64_t index, system_clock::time_point time, BudgetVector<uint8_t> pixels,
    int width = 2, int height = 2)
{
    auto frame = std::make_shared<Frame>();
    frame->width = width;
    frame->height = height;
    frame->format = PixelFormat::Mono8;
    frame->frameIndex = index;
    frame->timestamp = time;
    frame->data = std::move(pixels);
    return frame;
}

// Two 2x2 frames around one candidate: onset at frame 4, trigger at frame 5.
EventClip smallClip(system_clock::time_point triggerTime)
{
    EventClip clip;
    clip.triggers.push_back(ClipTrigger{4, 5, triggerTime, 200, false});
    clip.framesBefore = 1;
    clip.framesAfter = 0;
    clip.frames.push_back(smallFrame(4, triggerTime - milliseconds{33}, {10, 10, 10, 10}));
    clip.frames.push_back(smallFrame(5, triggerTime, {255, 255, 255, 255}));
    return clip;
}

QString readText(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

QStringList candidateLines(const QString& root)
{
    // Final outcomes and stream starts. Pending discoveries are checked
    // separately, since they intentionally precede these lines.
    QStringList lines = readText(QDir(root).filePath("candidates.txt")).split('\n', Qt::SkipEmptyParts);
    lines.removeIf([](const QString& line) { return line.contains(" candidate_pending "); });
    return lines;
}

QStringList clipFolders(const QString& root)
{
    return QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

// ------------------------------------------------------------ SER test files

// A SER file built byte by byte from the documented layout. It shares no
// code with the program's reader, so a mistake made the same way in a
// reader and a writer still shows here.
struct SerFileSpec
{
    int colorId = 0;
    int littleEndianFlag = 0;
    int width = 4;
    int height = 2;
    int pixelDepth = 8;

    // -1: the number of frames given.
    int headerFrameCount = -1;

    std::string instrument;
    int64_t dateTimeUtcTicks = 0;

    // The bytes of each frame, exactly as stored in the file.
    std::vector<BudgetVector<uint8_t>> frames;

    // One time per frame, in SER ticks. Empty: no trailer.
    std::vector<int64_t> trailer;

    // Extra bytes after the frames, to make a file cut off mid-frame.
    BudgetVector<uint8_t> tail;
};

void appendLittleEndian(QByteArray& bytes, uint64_t value, int width)
{
    for (int i = 0; i < width; ++i)
    {
        bytes.append(static_cast<char>((value >> (8 * i)) & 0xFF));
    }
}

void appendTextField(QByteArray& bytes, const std::string& text)
{
    QByteArray field(40, '\0');
    for (size_t i = 0; i < text.size() && i < 40; ++i)
    {
        field[static_cast<qsizetype>(i)] = text[i];
    }
    bytes.append(field);
}

QString writeSerFile(const QString& dir, const QString& name, const SerFileSpec& spec)
{
    const int headerCount = spec.headerFrameCount >= 0
        ? spec.headerFrameCount : static_cast<int>(spec.frames.size());

    QByteArray bytes;
    bytes.append("LUCAM-RECORDER", 14);                          // FileID
    appendLittleEndian(bytes, 0, 4);                              // LuID
    appendLittleEndian(bytes, static_cast<uint32_t>(spec.colorId), 4);
    appendLittleEndian(bytes, static_cast<uint32_t>(spec.littleEndianFlag), 4);
    appendLittleEndian(bytes, static_cast<uint32_t>(spec.width), 4);
    appendLittleEndian(bytes, static_cast<uint32_t>(spec.height), 4);
    appendLittleEndian(bytes, static_cast<uint32_t>(spec.pixelDepth), 4);
    appendLittleEndian(bytes, static_cast<uint32_t>(headerCount), 4);
    appendTextField(bytes, "Observer");
    appendTextField(bytes, spec.instrument);
    appendTextField(bytes, "Telescope");
    appendLittleEndian(bytes, static_cast<uint64_t>(spec.dateTimeUtcTicks), 8);  // DateTime
    appendLittleEndian(bytes, static_cast<uint64_t>(spec.dateTimeUtcTicks), 8);  // DateTime_UTC
    Q_ASSERT(bytes.size() == 178);

    for (const BudgetVector<uint8_t>& frame : spec.frames)
    {
        bytes.append(reinterpret_cast<const char*>(frame.data()), static_cast<qsizetype>(frame.size()));
    }
    bytes.append(reinterpret_cast<const char*>(spec.tail.data()), static_cast<qsizetype>(spec.tail.size()));
    for (int64_t ticks : spec.trailer)
    {
        appendLittleEndian(bytes, static_cast<uint64_t>(ticks), 8);
    }

    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
    {
        return {};
    }
    return path;
}

// UTC as SER stores it: 100 ns ticks since 0001-01-01, which is
// 621355968000000000 ticks before 1970-01-01.
int64_t serTicks(system_clock::time_point time)
{
    using Ticks = duration<int64_t, std::ratio<1, 10'000'000>>;
    return duration_cast<Ticks>(time.time_since_epoch()).count() + 621'355'968'000'000'000;
}

BudgetVector<uint8_t> littleEndianSamples(const std::vector<uint16_t>& samples)
{
    BudgetVector<uint8_t> bytes;
    for (uint16_t sample : samples)
    {
        bytes.push_back(static_cast<uint8_t>(sample & 0xFF));
        bytes.push_back(static_cast<uint8_t>(sample >> 8));
    }
    return bytes;
}

BudgetVector<uint8_t> bigEndianSamples(const std::vector<uint16_t>& samples)
{
    BudgetVector<uint8_t> bytes;
    for (uint16_t sample : samples)
    {
        bytes.push_back(static_cast<uint8_t>(sample >> 8));
        bytes.push_back(static_cast<uint8_t>(sample & 0xFF));
    }
    return bytes;
}

std::filesystem::path fsPath(const QString& path)
{
    return std::filesystem::path(path.toStdWString());
}

// A painted 640x480 recording. Frames whose index is in [flashFrom, flashTo]
// carry the synthetic flash. Frame i is 33 ms after testTime(0).
SerFileSpec paintedRecording(int frames, int flashFrom, int flashTo)
{
    SerFileSpec spec;
    spec.width = kWidth;
    spec.height = kHeight;
    spec.instrument = "TestCam";
    spec.dateTimeUtcTicks = serTicks(testTime(0));
    for (int i = 0; i < frames; ++i)
    {
        Frame frame;
        paintSyntheticFrame(frame, kWidth, kHeight, static_cast<uint64_t>(i), i >= flashFrom && i <= flashTo);
        spec.frames.push_back(frame.data);
        spec.trailer.push_back(serTicks(testTime(i * 33)));
    }
    return spec;
}

// The same painted frame as Mono16, its 8-bit values moved into 12
// significant bits at the top or at the bottom of the word.
FramePtr paintedMono16(uint64_t index, bool flash, BitAlignment alignment)
{
    Frame painted8;
    paintSyntheticFrame(painted8, kWidth, kHeight, index, flash);

    auto frame = std::make_shared<Frame>(painted8);
    frame->format = PixelFormat::Mono16;
    frame->significantBits = 12;
    frame->alignment = alignment;
    std::vector<uint16_t> samples;
    for (uint8_t value : painted8.data)
    {
        const uint16_t twelveBit = static_cast<uint16_t>(value << 4);
        samples.push_back(alignment == BitAlignment::High ? static_cast<uint16_t>(twelveBit << 4) : twelveBit);
    }
    frame->data = littleEndianSamples(samples);
    return frame;
}

FramePtr paintedRgb(uint64_t index, bool flash)
{
    Frame painted8;
    paintSyntheticFrame(painted8, kWidth, kHeight, index, flash);

    auto frame = std::make_shared<Frame>(painted8);
    frame->format = PixelFormat::RGB888;
    frame->data.clear();
    for (uint8_t value : painted8.data)
    {
        frame->data.insert(frame->data.end(), {value, value, value});
    }
    return frame;
}

// ------------------------------------------------------------ AVI test files

// Writes RIFF chunks and lists into one byte array. Offsets in the array
// are file offsets, so index entries can be patched in afterwards.
class RiffBuilder
{
public:
    QByteArray bytes;

    // Starts a RIFF or LIST. Returns where its type field is.
    qsizetype beginList(const char* id, const char* type)
    {
        bytes.append(id, 4);
        open_.push_back(bytes.size());
        appendLittleEndian(bytes, 0, 4);
        const qsizetype typeAt = bytes.size();
        bytes.append(type, 4);
        return typeAt;
    }

    void endList()
    {
        const qsizetype sizeAt = open_.back();
        open_.pop_back();
        patch(sizeAt, static_cast<uint64_t>(bytes.size() - sizeAt - 4), 4);
    }

    // Writes a chunk. Returns where its header starts.
    qsizetype chunk(const char* id, const QByteArray& data)
    {
        const qsizetype headerAt = bytes.size();
        bytes.append(id, 4);
        appendLittleEndian(bytes, static_cast<uint64_t>(data.size()), 4);
        bytes.append(data);
        if (data.size() & 1)
        {
            bytes.append('\0');
        }
        return headerAt;
    }

    void patch(qsizetype at, uint64_t value, int width)
    {
        for (int i = 0; i < width; ++i)
        {
            bytes[at + i] = static_cast<char>((value >> (8 * i)) & 0xFF);
        }
    }

private:
    std::vector<qsizetype> open_;
};

uint32_t fourccValue(const char* text)
{
    return static_cast<uint32_t>(static_cast<uint8_t>(text[0])) | (static_cast<uint32_t>(static_cast<uint8_t>(text[1])) << 8)
        | (static_cast<uint32_t>(static_cast<uint8_t>(text[2])) << 16) | (static_cast<uint32_t>(static_cast<uint8_t>(text[3])) << 24);
}

// An AVI file built from the documented layout: RIFF, the AVI headers, a
// BITMAPINFOHEADER, and the AVI 1.0 or OpenDML index. It shares no code
// with the program's reader.
struct AviFileSpec
{
    // Byte layouts generated by the fixture, including an unsupported compressed stream.
    enum class Kind { GreyDib, Bgr24, Bgra32, Y800, Yuy2, Compressed };
    // Index conventions the fixture can write for the same frame sequence.
    enum class Index { OpenDml, Idx1Relative, Idx1Absolute, None };

    Kind kind = Kind::GreyDib;
    Index index = Index::OpenDml;
    int width = 5;
    int height = 3;

    // A DIB's rows are stored bottom-up unless this is false (a negative height).
    bool bottomUp = true;

    bool greyPalette = true;
    uint32_t rate = 25;
    uint32_t scale = 1;

    // OpenDML: frames in the first RIFF part. The rest go into an AVIX part.
    int framesInFirstPart = 2;

    // Each frame as the program should read it: top-down rows of grey
    // values, or of RGB triples for the colour kinds.
    std::vector<BudgetVector<uint8_t>> frames;

    // For Yuy2: the colour samples stored beside the luma. The reader drops them.
    uint8_t chromaU = 17;
    uint8_t chromaV = 230;

    // An empty chunk, a frame dropped during capture, follows each of these frames.
    std::vector<int> emptyChunkAfter;

    // Zero bytes at the end of the first movi list: space a capture program
    // reserved and did not fill.
    int reservedZeroBytes = 0;
};

int bitsPerPixel(AviFileSpec::Kind kind)
{
    switch (kind)
    {
    case AviFileSpec::Kind::GreyDib:
    case AviFileSpec::Kind::Y800:
        return 8;
    case AviFileSpec::Kind::Bgr24:
        return 24;
    case AviFileSpec::Kind::Bgra32:
        return 32;
    case AviFileSpec::Kind::Yuy2:
    case AviFileSpec::Kind::Compressed:
        return 16;
    }
    return 8;
}

bool isDib(AviFileSpec::Kind kind)
{
    return kind == AviFileSpec::Kind::GreyDib || kind == AviFileSpec::Kind::Bgr24 || kind == AviFileSpec::Kind::Bgra32;
}

// One frame as it is stored: DIB rows padded to four bytes and bottom-up
// unless told otherwise, BGR order, YUY2 as Y0 U Y1 V.
QByteArray storedFrame(const AviFileSpec& spec, const BudgetVector<uint8_t>& pixels)
{
    const int bits = bitsPerPixel(spec.kind);
    const int rowBytes = isDib(spec.kind) ? (spec.width * bits + 31) / 32 * 4 : spec.width * bits / 8;
    QByteArray stored(static_cast<qsizetype>(rowBytes) * spec.height, '\0');
    for (int y = 0; y < spec.height; ++y)
    {
        const int storedRow = isDib(spec.kind) && spec.bottomUp ? spec.height - 1 - y : y;
        char* row = stored.data() + static_cast<qsizetype>(storedRow) * rowBytes;
        for (int x = 0; x < spec.width; ++x)
        {
            const size_t grey = static_cast<size_t>(y * spec.width + x);
            const size_t rgb = 3 * grey;
            switch (spec.kind)
            {
            case AviFileSpec::Kind::GreyDib:
            case AviFileSpec::Kind::Y800:
                row[x] = static_cast<char>(pixels[grey]);
                break;
            case AviFileSpec::Kind::Bgr24:
                row[3 * x] = static_cast<char>(pixels[rgb + 2]);
                row[3 * x + 1] = static_cast<char>(pixels[rgb + 1]);
                row[3 * x + 2] = static_cast<char>(pixels[rgb]);
                break;
            case AviFileSpec::Kind::Bgra32:
                row[4 * x] = static_cast<char>(pixels[rgb + 2]);
                row[4 * x + 1] = static_cast<char>(pixels[rgb + 1]);
                row[4 * x + 2] = static_cast<char>(pixels[rgb]);
                row[4 * x + 3] = static_cast<char>(0xFF);
                break;
            case AviFileSpec::Kind::Yuy2:
            case AviFileSpec::Kind::Compressed:
                row[2 * x] = static_cast<char>(pixels[grey]);
                row[2 * x + 1] = static_cast<char>(x % 2 == 0 ? spec.chromaU : spec.chromaV);
                break;
            }
        }
    }
    return stored;
}

QString writeAviFile(const QString& dir, const QString& name, const AviFileSpec& spec)
{
    const int bits = bitsPerPixel(spec.kind);
    const uint32_t compression = spec.kind == AviFileSpec::Kind::Y800 ? fourccValue("Y800")
        : spec.kind == AviFileSpec::Kind::Yuy2 ? fourccValue("YUY2")
        : spec.kind == AviFileSpec::Kind::Compressed ? fourccValue("CRAM")
        : 0;
    const int frameCount = static_cast<int>(spec.frames.size());
    const bool openDml = spec.index == AviFileSpec::Index::OpenDml;
    const int firstPartFrames = openDml ? std::min(spec.framesInFirstPart, frameCount) : frameCount;
    const int parts = openDml && firstPartFrames < frameCount ? 2 : 1;

    QByteArray avih;
    appendLittleEndian(avih, 1'000'000ull * spec.scale / spec.rate, 4);  // dwMicroSecPerFrame
    appendLittleEndian(avih, 0, 4);                                       // dwMaxBytesPerSec
    appendLittleEndian(avih, 0, 4);                                       // dwPaddingGranularity
    appendLittleEndian(avih, 0x10, 4);                                    // dwFlags: has an index
    appendLittleEndian(avih, static_cast<uint64_t>(firstPartFrames), 4);  // dwTotalFrames
    appendLittleEndian(avih, 0, 4);                                       // dwInitialFrames
    appendLittleEndian(avih, 1, 4);                                       // dwStreams
    appendLittleEndian(avih, 0, 4);                                       // dwSuggestedBufferSize
    appendLittleEndian(avih, static_cast<uint64_t>(spec.width), 4);
    appendLittleEndian(avih, static_cast<uint64_t>(spec.height), 4);
    avih.append(QByteArray(16, '\0'));                                    // dwReserved[4]

    QByteArray strh;
    strh.append("vids", 4);
    appendLittleEndian(strh, compression, 4);                             // fccHandler
    appendLittleEndian(strh, 0, 4);                                       // dwFlags
    appendLittleEndian(strh, 0, 4);                                       // wPriority, wLanguage
    appendLittleEndian(strh, 0, 4);                                       // dwInitialFrames
    appendLittleEndian(strh, spec.scale, 4);
    appendLittleEndian(strh, spec.rate, 4);
    appendLittleEndian(strh, 0, 4);                                       // dwStart
    appendLittleEndian(strh, static_cast<uint64_t>(frameCount), 4);       // dwLength
    appendLittleEndian(strh, 0, 4);                                       // dwSuggestedBufferSize
    appendLittleEndian(strh, 0xFFFFFFFFu, 4);                             // dwQuality
    appendLittleEndian(strh, 0, 4);                                       // dwSampleSize
    appendLittleEndian(strh, 0, 8);                                       // rcFrame

    const bool negativeHeight = isDib(spec.kind) && !spec.bottomUp;
    QByteArray strf;
    appendLittleEndian(strf, 40, 4);                                      // biSize
    appendLittleEndian(strf, static_cast<uint32_t>(spec.width), 4);
    appendLittleEndian(strf, static_cast<uint32_t>(negativeHeight ? -spec.height : spec.height), 4);
    appendLittleEndian(strf, 1, 2);                                       // biPlanes
    appendLittleEndian(strf, static_cast<uint64_t>(bits), 2);             // biBitCount
    appendLittleEndian(strf, compression, 4);
    appendLittleEndian(strf, 0, 4);                                       // biSizeImage
    appendLittleEndian(strf, 0, 8);                                       // resolution
    appendLittleEndian(strf, spec.kind == AviFileSpec::Kind::GreyDib ? 256 : 0, 4);  // biClrUsed
    appendLittleEndian(strf, 0, 4);                                       // biClrImportant
    if (spec.kind == AviFileSpec::Kind::GreyDib)
    {
        for (int i = 0; i < 256; ++i)
        {
            const char grey = static_cast<char>(i);
            const char blue = spec.greyPalette ? grey : static_cast<char>(255 - i);
            strf.append(blue).append(grey).append(grey).append('\0');      // RGBQUAD: blue, green, red
        }
    }

    // The OpenDML super index, patched once the standard indexes are written.
    QByteArray indx;
    appendLittleEndian(indx, 4, 2);                                       // wLongsPerEntry
    indx.append('\0').append('\0');                                       // bIndexSubType, bIndexType: of indexes
    appendLittleEndian(indx, static_cast<uint64_t>(parts), 4);            // nEntriesInUse
    indx.append("00db", 4);                                               // dwChunkId
    indx.append(QByteArray(12, '\0'));                                    // dwReserved[3]
    indx.append(QByteArray(16 * parts, '\0'));                            // entries

    RiffBuilder riff;
    riff.beginList("RIFF", "AVI ");
    riff.beginList("LIST", "hdrl");
    riff.chunk("avih", avih);
    riff.beginList("LIST", "strl");
    riff.chunk("strh", strh);
    riff.chunk("strf", strf);
    const qsizetype indxEntriesAt = openDml ? riff.chunk("indx", indx) + 8 + 24 : 0;
    riff.endList();
    riff.endList();

    // Location and extent of one RIFF part's index for patching the OpenDML superindex.
    struct StandardIndex
    {
        qsizetype at;
        int frames;
        int size;
    };
    std::vector<StandardIndex> standardIndexes;
    std::vector<std::pair<qsizetype, int>> idx1Entries;

    int next = 0;
    for (int part = 0; part < parts; ++part)
    {
        if (part > 0)
        {
            riff.endList();  // the previous RIFF part
            riff.beginList("RIFF", "AVIX");
        }
        const qsizetype moviTypeAt = riff.beginList("LIST", "movi");
        const int partEnd = part == 0 ? firstPartFrames : frameCount;
        std::vector<std::pair<qsizetype, int>> partFrames;
        for (; next < partEnd; ++next)
        {
            const QByteArray stored = storedFrame(spec, spec.frames[static_cast<size_t>(next)]);
            const qsizetype headerAt = riff.chunk("00db", stored);
            partFrames.emplace_back(headerAt, static_cast<int>(stored.size()));
            idx1Entries.emplace_back(headerAt, static_cast<int>(stored.size()));

            if (std::find(spec.emptyChunkAfter.begin(), spec.emptyChunkAfter.end(), next) != spec.emptyChunkAfter.end())
            {
                const qsizetype emptyAt = riff.chunk("00db", QByteArray());
                partFrames.emplace_back(emptyAt, 0);
                idx1Entries.emplace_back(emptyAt, 0);
            }
        }
        if (openDml)
        {
            // A standard index: data offsets from a base, here the movi list.
            QByteArray ix;
            appendLittleEndian(ix, 2, 2);                                 // wLongsPerEntry
            ix.append('\0').append('\1');                                 // bIndexSubType, bIndexType: of chunks
            appendLittleEndian(ix, partFrames.size(), 4);
            ix.append("00db", 4);
            appendLittleEndian(ix, static_cast<uint64_t>(moviTypeAt), 8); // qwBaseOffset
            appendLittleEndian(ix, 0, 4);                                 // dwReserved
            for (const auto& [headerAt, size] : partFrames)
            {
                appendLittleEndian(ix, static_cast<uint64_t>(headerAt + 8 - moviTypeAt), 4);
                appendLittleEndian(ix, static_cast<uint64_t>(size), 4);
            }
            const qsizetype ixAt = riff.chunk("ix00", ix);
            standardIndexes.push_back({ixAt, static_cast<int>(partFrames.size()), static_cast<int>(ix.size() + 8)});
        }
        if (part == 0)
        {
            riff.bytes.append(QByteArray(spec.reservedZeroBytes, '\0'));
        }
        riff.endList();  // movi

        if (part == 0 && (spec.index == AviFileSpec::Index::Idx1Relative || spec.index == AviFileSpec::Index::Idx1Absolute))
        {
            QByteArray idx1;
            for (const auto& [headerAt, size] : idx1Entries)
            {
                idx1.append("00db", 4);
                appendLittleEndian(idx1, 0x10, 4);                        // AVIIF_KEYFRAME
                const qsizetype offset = spec.index == AviFileSpec::Index::Idx1Relative ? headerAt - moviTypeAt : headerAt;
                appendLittleEndian(idx1, static_cast<uint64_t>(offset), 4);
                appendLittleEndian(idx1, static_cast<uint64_t>(size), 4);
            }
            riff.chunk("idx1", idx1);
        }
    }
    riff.endList();  // the last RIFF part

    for (size_t i = 0; i < standardIndexes.size(); ++i)
    {
        const qsizetype entry = indxEntriesAt + static_cast<qsizetype>(16 * i);
        riff.patch(entry, static_cast<uint64_t>(standardIndexes[i].at), 8);
        riff.patch(entry + 8, static_cast<uint64_t>(standardIndexes[i].size), 4);
        riff.patch(entry + 12, static_cast<uint64_t>(standardIndexes[i].frames), 4);
    }

    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(riff.bytes) != riff.bytes.size())
    {
        return {};
    }
    return path;
}

// Frames of distinct values: frame f, sample i holds (f * 37 + i * 11) % 256.
std::vector<BudgetVector<uint8_t>> patternFrames(int frames, size_t samples)
{
    std::vector<BudgetVector<uint8_t>> result;
    for (int f = 0; f < frames; ++f)
    {
        BudgetVector<uint8_t> frame(samples);
        for (size_t i = 0; i < samples; ++i)
        {
            frame[i] = static_cast<uint8_t>((static_cast<size_t>(f) * 37 + i * 11) % 256);
        }
        result.push_back(std::move(frame));
    }
    return result;
}

bool writeTextFile(const QString& path, const QString& text)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Text) && file.write(text.toUtf8()) >= 0;
}

// Keeps what a source delivers. Its methods run on the source thread.
class CollectingListener final : public FrameSourceListener
{
public:
    void onFrame(std::shared_ptr<Frame> frame) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        frames_.push_back(std::move(frame));
        sequence_ += 'f';
    }

    void onDiscontinuity() override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sequence_ += '|';
    }

    void onEnded() override
    {
        ended_.store(true);
    }

    void onFailed(const std::string& message) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        failure_ = message;
    }

    [[nodiscard]] bool ended() const
    {
        return ended_.load();
    }

    [[nodiscard]] size_t frameCount() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return frames_.size();
    }

    [[nodiscard]] std::vector<FramePtr> frames() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return {frames_.begin(), frames_.end()};
    }

    // 'f' for each frame and '|' for each discontinuity, in order.
    [[nodiscard]] std::string sequence() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return sequence_;
    }

    [[nodiscard]] std::string failure() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return failure_;
    }

private:
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<Frame>> frames_;
    std::string sequence_;
    std::string failure_;
    std::atomic<bool> ended_{false};
};

} // namespace

// Exercises buffer reuse and the lifetime of shared frames after eviction or pool destruction.
class FramePoolTest : public QObject
{
    Q_OBJECT

private slots:
    void acquireGivesRequestedSize();
    void warmRingAllocatesNoMoreBuffers();
    void clipKeepsItsFramesWhileRingWraps();
    void droppedClipFreesAllButAFewSpares();
    void frameMayOutliveThePool();
};

// Feature-130: checks that a picture's rows are shared out completely, and what the bands' threads do.
class RowBandsTest : public QObject
{
    Q_OBJECT

private slots:
    void eachRowBelongsToOneBand();
    void aSmallPictureIsNotDivided();
    void aProblemInABandReachesTheCaller();
    void theBandsHaveThePriorityOfTheirCaller();
};

// Checks oldest-first history and shared frame ownership through wrap and clear.
class RingBufferTest : public QObject
{
    Q_OBJECT

private slots:
    void oldestFirstBeforeWrap();
    void oldestFirstAfterWrap();
    void storedSharesTheFrames();
    void clearLetsGoOfStoredFrames();
};

// Checks the preview mailbox's replacement policy when the consumer falls behind.
class LatestFrameSlotTest : public QObject
{
    Q_OBJECT

private slots:
    void newerFrameReplacesUnreadOne();
};

// Checks confirmation timing and detection across the formats produced by the synthetic source.
class FlashDetectorTest : public QObject
{
    Q_OBJECT

private slots:
    void markerAloneNeverFires();
    void runFiresOnceOnItsSecondFrame();
    void oneFrameSpotDoesNotFire();
    void mono16FramesFireLikeMono8();
    void rgbFramesFireLikeMono8();
};

// Tests display conversion of native sample layouts using known encoded values.
class PreviewImageTest : public QObject
{
    Q_OBJECT

private slots:
    void twelveBitsAreVisibleAtTopAndBottom();
    void sharedFrameAndStatisticsHelpers();
};

// Checks Gaussian shape, native sample handling and per-frame test marks.
class BlipInjectorTest : public QObject
{
    Q_OBJECT

private slots:
    void gaussianIsAdditiveAndHasRequestedWidth();
    void mono16KeepsBitLayoutAndSaturates();
    void durationAndSettingsAreFixedAtRequest();
    void edgeAndRgbSamplesAreHandled();
    void invalidRequestsAndReset();
    void recycledSyntheticFramesLoseOldMarks();
};

// Reads independent SER fixtures to check sample layouts, timestamps and malformed inputs.
class SerReaderTest : public QObject
{
    Q_OBJECT

private slots:
    void readsMono8FramesAndTrailerTimes();
    void findsTwelveBitsAtTheTop();
    void findsTwelveBitsAtTheBottom();
    void keepsSixteenBitsWhenTheLowBitsAreUsed();
    void readsBigEndianSamplesWhenTheFlagIsOne();
    void turnsBgrIntoRgb();
    void recordsTheBayerPattern();
    void fileWithoutTrailerHasNoFrameTimes();
    void shortFilePlaysTheWholeFramesItHolds();
    void refusesWhatItCannotPlay();
};

// Checks AVI indexes, chunk fallback and FireCapture metadata on constructed files.
class AviReaderTest : public QObject
{
    Q_OBJECT

private slots:
    void readsGreyDibSplitIntoTwoRiffParts();
    void readsBgr24SplitIntoTwoRiffParts();
    void readsThroughIdx1RelativeAndAbsolute();
    void walksAFileWithoutIndex();
    void walkStopsAtSpaceThatHoldsNoChunk();
    void refusesWhatItCannotPlay();
    void fireCaptureLogSuppliesStartAndSettings();
    void fireCaptureLogGivesTheMeanRate();
    void ignoresLogsThatCannotGiveTheStart();
};

// Exercises playback pacing, source timestamps and frame indices through loops and gaps.
class RecordingSourceTest : public QObject
{
    Q_OBJECT

private slots:
    void aviPlaysThroughTheSameSource();
    void droppedFramesLeaveGapsInIndexAndTime();
    void wholeFilePlaysEveryFrameThenEnds();
    void loopRestartsAndKeepsCounting();
    void continuousPingPongLoopsSmoothlyWithoutDiscontinuity();
    void continuousWrapLoopsWithoutDiscontinuity();
    void realTimeFollowsTheFileIntervals();
    void fileWithoutTrailerGetsNominalTimes();
};

// Runs recordings through acquisition, injection and evidence capture using the real Session.
class SessionTest : public QObject
{
    Q_OBJECT

private slots:
    void serFileThroughSessionWritesAClip();
    void endOfFileHandsOffTheOpenClip();
    void loopJumpFiresNoCandidate();
    void continuousLoopPreservesDetectorHistoryAndAutoTune();
    void unreadableFileDoesNotStart();
    void injectedRecordingWritesMarkedPixels_data();
    void injectedRecordingWritesMarkedPixels();
    void stopCancelsAnUnfinishedInjection();
};

// Exercises clip boundaries for isolated flashes, sustained activity and a stopped stream.
class EventCaptureTest : public QObject
{
    Q_OBJECT

private slots:
    void oneClipPerFlash();
    void clipsAreCountedFromTheirBeginning();
    void secondFlashJoinsTheOpenClip();
    void flashWhilePreviousClipWaitsStartsNewClip();
    void endlessTriggerSplitsAtTheCap();
    void aFlashOnTheFrameThatFillsAClipStartsTheNext();
    void partialClipOnStop();
    void stopWhileIdleSavesNothing();
    void clockStepsLeaveTheRingAndManualTailOnLiveCadence();
};

// Checks evidence bytes, candidate records and how the writer handles refused or failed jobs.
class EventWriterTest : public QObject
{
    Q_OBJECT

private slots:
    void writesMetadataAndCandidateLog();
    void serRoundTripIsExact();
    void mono16SerRoundTripIsExact();
    void eventTxtDescribesTheStream();
    void sessionStartLineNamesTheSource();
    void clipBeyondQueueLimitIsLoggedNotSaved();
    void badClipDoesNotStopTheWriter();
    void sameTriggerTimeGetsTwoFolders();
    void unwritableRootIsARecordFailure();
    void submitAfterShutdownIsRefused();
    void captureToWriterEndToEnd();
    void blipMetadataSurvivesAPartialClipAndRefusal();
    void undatedCandidatesKeepTheirRelativeTime();
};

void RowBandsTest::eachRowBelongsToOneBand()
{
    for (const int bands : {1, 3, kMostRowBands})
        for (const int rows : {0, 5, 8, 1001})
        {
            std::vector<int> band(static_cast<size_t>(rows) + 10, -1);
            forEachRowBand(bands, 4, 4 + rows, [&](int number, int firstRow, int endRow) {
                for (int y = firstRow; y < endRow; ++y) band[static_cast<size_t>(y)] = band[static_cast<size_t>(y)] < 0 ? number : 1000;
            });
            QVERIFY(std::all_of(band.begin(), band.begin() + 4, [](int b) { return b < 0; }));
            QVERIFY(std::all_of(band.begin() + 4 + rows, band.end(), [](int b) { return b < 0; }));
            QVERIFY(std::all_of(band.begin() + 4, band.begin() + 4 + rows, [&](int b) { return b >= 0 && b < bands; }));
            QVERIFY(std::is_sorted(band.begin() + 4, band.begin() + 4 + rows));
        }
}

void RowBandsTest::aSmallPictureIsNotDivided()
{
    QCOMPARE(rowBands(640, 480, BandShare::Half), 1);
    const int half = rowBands(6248, 4176, BandShare::Half), quarter = rowBands(6248, 4176, BandShare::Quarter);
    const int threads = static_cast<int>(std::thread::hardware_concurrency());
    QCOMPARE(half, std::clamp(threads / 2, 1, kMostRowBands));
    QCOMPARE(quarter, std::clamp(threads / 4, 1, kMostRowBands));
}

void RowBandsTest::aProblemInABandReachesTheCaller()
{
    std::atomic<int> done{0};
    QVERIFY_THROWS_EXCEPTION(MemoryLimitError, forEachRowBand(4, 0, 100, [&](int band, int, int) {
        if (band == 2) throw MemoryLimitError();
        ++done;
    }));
    QCOMPARE(done.load(), 3); // The others were not left behind.
}

// The faint search has the lowest priority, so that it takes nothing from the camera.
void RowBandsTest::theBandsHaveThePriorityOfTheirCaller()
{
    const auto priorities = [](int own) {
        std::array<int, kMostRowBands> seen{};
        std::thread([&] {
            SetThreadPriority(GetCurrentThread(), own);
            forEachRowBand(kMostRowBands, 0, 800, [&](int band, int, int) {
                seen[static_cast<size_t>(band)] = GetThreadPriority(GetCurrentThread());
                std::this_thread::sleep_for(std::chrono::milliseconds(5)); // So that several threads take part.
            });
        }).join();
        return seen;
    };
    for (const int own : {THREAD_PRIORITY_LOWEST, THREAD_PRIORITY_NORMAL, THREAD_PRIORITY_LOWEST})
        for (const int seen : priorities(own)) QCOMPARE(seen, own);
}

void EventCaptureTest::clockStepsLeaveTheRingAndManualTailOnLiveCadence()
{
    CaptureSettings settings;
    settings.historySeconds = 0.2;
    settings.postSeconds = 0.2;
    settings.maxPostSeconds = 1;
    std::vector<EventClip> clips;
    EventCapture capture(settings, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); });
    capture.setMonitoring(true);
    const auto offer = [&](int index, int clockStepMinutes) {
        auto frame = std::make_shared<Frame>(*smallFrame(index,
            testTime(index * 100) + minutes{clockStepMinutes}, {20, 20, 20, 20}));
        frame->steadyTimestamp = steady_clock::time_point{} + seconds{100} + milliseconds{index * 100};
        capture.onFrame(frame);
    };
    offer(0, 0);
    offer(1, 0);
    offer(2, 0);
    QVERIFY(capture.saveNow(testTime(200)));
    offer(3, 5);
    QVERIFY(clips.empty());
    QCOMPARE(capture.bufferSize(), size_t{3});
    offer(4, -5);
    QCOMPARE(clips.size(), size_t{1});
    QCOMPARE(clips.front().frames.back()->timestamp, testTime(400) - minutes{5});
    QCOMPARE(clips.front().frames.size(), size_t{5});
}

void EventWriterTest::undatedCandidatesKeepTheirRelativeTime()
{
    QTemporaryDir directory;
    QObject context;
    EventWriter writer(&context, directory.path(), size_t{1} << 20, {});
    auto clip = smallClip(system_clock::time_point{} + seconds{3});
    for (auto& frame : clip.frames)
    {
        auto undated = std::make_shared<Frame>(*frame);
        undated->timestampKnown = false;
        undated->replayed = true;
        frame = std::move(undated);
    }
    auto& trigger = clip.triggers.front();
    trigger.timestampKnown = false;
    trigger.fallbackTiming = true;
    trigger.kind = TriggerKind::Manual;
    trigger.requestedAt = testTime(0);
    trigger.requestSourceTime = trigger.triggerTime;
    trigger.requestSourceTimeKnown = false;
    writer.submit(std::move(clip));
    writer.shutdown();
    const auto folders = clipFolders(directory.path());
    QCOMPARE(folders.size(), 1);
    const auto note = readText(directory.filePath(folders.front() + "/event.txt"));
    QVERIFY(note.contains("requested_source_utc=unknown requested_source_relative_s=3.000000"));
    QVERIFY(note.contains("trigger_time=unknown relative_s=3.000000 timing_estimated=yes"));
    const auto candidates = readText(directory.filePath("candidates.txt"));
    QVERIFY(candidates.contains("unknown manual_pending"));
    QVERIFY(candidates.contains("relative_s=3.000000 timing_estimated=yes"));
}

// ---------------------------------------------------------------- FramePool

void FramePoolTest::acquireGivesRequestedSize()
{
    FramePool pool;
    const std::shared_ptr<Frame> frame = pool.acquire(100);
    QCOMPARE(frame->data.size(), static_cast<size_t>(100));
    QCOMPARE(pool.allocatedFrames(), static_cast<size_t>(1));
    QVERIFY(pool.allocatedBytes() >= 100);
}

void FramePoolTest::warmRingAllocatesNoMoreBuffers()
{
    FramePool pool;
    FrameRingBuffer ring(5 * 64);

    auto pushFrames = [&](int count) {
        for (int n = 0; n < count; ++n)
        {
            std::shared_ptr<Frame> frame = pool.acquire(64);
            ring.push(std::move(frame));
        }
    };

    // The new frame is acquired before the ring lets the oldest go, so a
    // warm ring of 5 keeps 6 frames in circulation.
    pushFrames(12);
    const size_t warm = pool.allocatedFrames();
    QVERIFY(warm <= size_t{6});

    pushFrames(200);
    QCOMPARE(pool.allocatedFrames(), warm);
}

void FramePoolTest::clipKeepsItsFramesWhileRingWraps()
{
    FramePool pool;
    FrameRingBuffer ring(3 * 4);

    auto pushValue = [&](uint8_t value) {
        std::shared_ptr<Frame> frame = pool.acquire(4);
        std::fill(frame->data.begin(), frame->data.end(), value);
        ring.push(std::move(frame));
    };

    pushValue(1);
    pushValue(2);
    pushValue(3);
    std::vector<FramePtr> clip = ring.stored();
    QCOMPARE(clip.size(), static_cast<size_t>(3));

    // The ring wraps twice. The clip's frames are held, so new buffers are made.
    for (uint8_t value = 10; value < 16; ++value)
    {
        pushValue(value);
    }
    QCOMPARE(clip[0]->data, BudgetVector<uint8_t>(4, 1));
    QCOMPARE(clip[1]->data, BudgetVector<uint8_t>(4, 2));
    QCOMPARE(clip[2]->data, BudgetVector<uint8_t>(4, 3));

    const std::vector<FramePtr> inRing = ring.stored();
    for (const FramePtr& held : clip)
    {
        for (const FramePtr& current : inRing)
        {
            QVERIFY(held.get() != current.get());
        }
    }

    // Dropping the clip returns its three buffers. Further frames reuse them.
    const size_t beforeDrop = pool.allocatedFrames();
    clip.clear();
    for (uint8_t value = 20; value < 40; ++value)
    {
        pushValue(value);
    }
    QCOMPARE(pool.allocatedFrames(), beforeDrop);
}

void FramePoolTest::droppedClipFreesAllButAFewSpares()
{
    FramePool pool;

    // A clip holding many frames, as while it waits for the writer.
    std::vector<FramePtr> clip;
    for (int n = 0; n < 100; ++n)
    {
        clip.push_back(pool.acquire(1000));
    }
    QCOMPARE(pool.allocatedFrames(), static_cast<size_t>(100));
    QVERIFY(pool.allocatedBytes() >= 100 * 1000);

    // Writing it lets all of them go at once. The pool keeps a few spares.
    clip.clear();
    QCOMPARE(pool.allocatedFrames(), FramePool::kMaxSpareFrames);
    QVERIFY(pool.allocatedBytes() < 100 * 1000);
}

void FramePoolTest::frameMayOutliveThePool()
{
    std::shared_ptr<Frame> frame;
    {
        FramePool pool;
        frame = pool.acquire(8);
        frame->data[0] = 42;
    }
    QCOMPARE(frame->data[0], static_cast<uint8_t>(42));
    frame.reset();
}

// -------------------------------------------------------------- RingBuffer

void RingBufferTest::oldestFirstBeforeWrap()
{
    FrameRingBuffer buffer(3);
    buffer.push(tiny(1, 1));
    buffer.push(tiny(2, 2));

    const std::vector<FramePtr> stored = buffer.stored();
    QCOMPARE(stored.size(), static_cast<size_t>(2));
    QCOMPARE(stored[0]->frameIndex, static_cast<uint64_t>(1));
    QCOMPARE(stored[1]->frameIndex, static_cast<uint64_t>(2));
    QCOMPARE(stored[0]->data, BudgetVector<uint8_t>({1}));
    QCOMPARE(stored[1]->data, BudgetVector<uint8_t>({2}));
}

void RingBufferTest::oldestFirstAfterWrap()
{
    FrameRingBuffer buffer(3);
    for (uint64_t index = 1; index <= 4; ++index)
    {
        buffer.push(tiny(index, static_cast<uint8_t>(index)));
    }

    const std::vector<FramePtr> stored = buffer.stored();
    QCOMPARE(stored.size(), static_cast<size_t>(3));
    QCOMPARE(stored[0]->frameIndex, static_cast<uint64_t>(2));
    QCOMPARE(stored[1]->frameIndex, static_cast<uint64_t>(3));
    QCOMPARE(stored[2]->frameIndex, static_cast<uint64_t>(4));
}

void RingBufferTest::storedSharesTheFrames()
{
    FrameRingBuffer buffer(3);
    std::vector<FramePtr> pushed;
    for (uint64_t index = 1; index <= 5; ++index)
    {
        pushed.push_back(tiny(index, static_cast<uint8_t>(index)));
        buffer.push(pushed.back());
    }

    // The ring holds the last three. stored() hands out the same objects.
    const std::vector<FramePtr> stored = buffer.stored();
    QCOMPARE(stored.size(), static_cast<size_t>(3));
    QVERIFY(stored[0].get() == pushed[2].get());
    QVERIFY(stored[1].get() == pushed[3].get());
    QVERIFY(stored[2].get() == pushed[4].get());
}

void RingBufferTest::clearLetsGoOfStoredFrames()
{
    FrameRingBuffer buffer(3);
    const FramePtr frame = tiny(7, 9);
    buffer.push(frame);
    QCOMPARE(frame.use_count(), 2L);

    buffer.clear();
    QCOMPARE(buffer.size(), static_cast<size_t>(0));
    QVERIFY(buffer.stored().empty());
    QCOMPARE(frame.use_count(), 1L);

    buffer.push(tiny(8, 4));
    const std::vector<FramePtr> stored = buffer.stored();
    QCOMPARE(stored.size(), static_cast<size_t>(1));
    QCOMPARE(stored[0]->frameIndex, static_cast<uint64_t>(8));
}

// --------------------------------------------------------- LatestFrameSlot

void LatestFrameSlotTest::newerFrameReplacesUnreadOne()
{
    LatestFrameSlot slot;
    QVERIFY(slot.take().frame == nullptr);

    // Only the first put into an empty slot asks for a wake-up.
    QVERIFY(slot.put(tiny(1, 1)));
    auto view = std::make_shared<DetectionView>();
    view->summary.frameIndex = 2;
    view->summary.peakSigma = 19;
    QVERIFY(!slot.put(tiny(2, 2), view));

    const PreviewFrame packet = slot.take();
    const FramePtr taken = packet.frame;
    QVERIFY(taken != nullptr);
    QCOMPARE(taken->frameIndex, static_cast<uint64_t>(2));
    QVERIFY(packet.detection);
    QCOMPARE(packet.detection->summary.frameIndex, taken->frameIndex);
    QCOMPARE(packet.detection->summary.peakSigma, 19.0);
    QVERIFY(slot.take().frame == nullptr);

    QVERIFY(slot.put(tiny(3, 3)));
}

// ----------------------------------------------------------- FlashDetector

void FlashDetectorTest::markerAloneNeverFires()
{
    FlashDetector detector({6, 8, 400, false});
    int maxRising = 0;
    for (uint64_t index = 0; index < 200; ++index)
    {
        QVERIFY(!observe(detector,*painted(index, false)));
        QVERIFY(!detector.firing());
        maxRising = std::max(maxRising, detector.summary().brightPixels);
    }
    QVERIFY(maxRising < DetectionSettings{}.minPixels);
}

void FlashDetectorTest::runFiresOnceOnItsSecondFrame()
{
    FlashDetector detector({6, 8, 400, false});
    for (uint64_t index = 0; index < 4; ++index)
    {
        QVERIFY(!observe(detector,*painted(index, false)));
    }

    QVERIFY(!observe(detector,*painted(4, true)));
    QVERIFY(!detector.firing());
    QVERIFY(detector.summary().brightPixels >= DetectionSettings{}.minPixels);
    QCOMPARE(detector.summary().onsetFrameIndex, static_cast<uint64_t>(4));

    QVERIFY(observe(detector,*painted(5, true)));
    QVERIFY(detector.firing());
    QCOMPARE(detector.summary().onsetFrameIndex, static_cast<uint64_t>(4));

    // Later frames of the same run are the same candidate.
    QVERIFY(!observe(detector,*painted(6, true)));
    QVERIFY(detector.firing());
    QVERIFY(!observe(detector,*painted(7, true)));
    QVERIFY(detector.firing());

    // A quiet frame ends the run. The next run is a new candidate.
    QVERIFY(!observe(detector,*painted(8, false)));
    QVERIFY(!detector.firing());
    QVERIFY(!observe(detector,*painted(9, true)));
    QVERIFY(observe(detector,*painted(10, true)));
    QCOMPARE(detector.summary().onsetFrameIndex, static_cast<uint64_t>(9));
}

void FlashDetectorTest::oneFrameSpotDoesNotFire()
{
    FlashDetector detector({6, 8, 400, false});
    for (uint64_t index = 0; index < 2; ++index)
    {
        QVERIFY(!observe(detector,*painted(index, false)));
    }

    QVERIFY(!observe(detector,*painted(2, true)));
    QVERIFY(detector.summary().brightPixels >= DetectionSettings{}.minPixels);

    QVERIFY(!observe(detector,*painted(3, false)));
    QVERIFY(!detector.firing());
}

// Equivalent flashes in the native Mono8 and Mono16 sample layouts fire
// the same two-frame trigger without truncating the 16-bit samples.
void FlashDetectorTest::mono16FramesFireLikeMono8()
{
    for (const BitAlignment alignment : {BitAlignment::High, BitAlignment::Low})
    {
        FlashDetector mono8({6, 8, 400, false});
        FlashDetector mono16({6, 8, 400, false});
        for (uint64_t index = 0; index < 4; ++index)
        {
            QVERIFY(!observe(mono8,*painted(index, false)));
            QVERIFY(!observe(mono16,*paintedMono16(index, false, alignment)));
        }

        QVERIFY(!observe(mono8,*painted(4, true)));
        QVERIFY(!observe(mono16,*paintedMono16(4, true, alignment)));
        QCOMPARE(mono16.summary().brightPixels, mono8.summary().brightPixels);
        QVERIFY(mono16.summary().brightPixels >= DetectionSettings{}.minPixels);

        QVERIFY(observe(mono16,*paintedMono16(5, true, alignment)));
        QVERIFY(mono16.firing());
        QCOMPARE(mono16.summary().onsetFrameIndex, static_cast<uint64_t>(4));
    }
}

// Grey stored as colour is read as the mean of its channels: the grey value.
void FlashDetectorTest::rgbFramesFireLikeMono8()
{
    FlashDetector mono8({6, 8, 400, false});
    FlashDetector rgb({6, 8, 400, false});
    for (uint64_t index = 0; index < 4; ++index)
    {
        QVERIFY(!observe(mono8,*painted(index, false)));
        QVERIFY(!observe(rgb,*paintedRgb(index, false)));
    }
    QVERIFY(!observe(mono8,*painted(4, true)));
    QVERIFY(!observe(rgb,*paintedRgb(4, true)));
    QCOMPARE(rgb.summary().brightPixels, mono8.summary().brightPixels);
    QVERIFY(observe(rgb,*paintedRgb(5, true)));
}

// ------------------------------------------------------------ PreviewImage

void PreviewImageTest::twelveBitsAreVisibleAtTopAndBottom()
{
    // Encoded bright, midway and faint samples with their declared interpretation.
    struct Case
    {
        std::vector<uint16_t> samples;
        int significantBits;
        BitAlignment alignment;
    };
    const std::vector<Case> cases = {
        {{0xFFF0, 0x8000, 0x0010}, 12, BitAlignment::High},
        {{0x0FFF, 0x0800, 0x0001}, 12, BitAlignment::Low},
        {{0xFFFF, 0x8000, 0x0001}, 16, BitAlignment::Low},
    };

    for (const Case& c : cases)
    {
        Frame frame;
        frame.width = 3;
        frame.height = 1;
        frame.format = PixelFormat::Mono16;
        frame.significantBits = c.significantBits;
        frame.alignment = c.alignment;
        frame.data = littleEndianSamples(c.samples);
        const BudgetVector<uint8_t> stored = frame.data;

        const QImage image = frameToPreviewImage(frame);
        QCOMPARE(image.format(), QImage::Format_Grayscale8);
        const uchar* row = image.constScanLine(0);
        QCOMPARE(static_cast<int>(row[0]), 255);
        QCOMPARE(static_cast<int>(row[1]), 128);
        QCOMPARE(static_cast<int>(row[2]), 0);

        // The preview works on a copy. The stored samples are unchanged.
        QCOMPARE(frame.data, stored);
    }
}

void PreviewImageTest::sharedFrameAndStatisticsHelpers()
{
    // upperMedian: empty -> 0, single -> element, odd -> middle, even -> upper middle.
    std::vector<double> empty;
    QCOMPARE(upperMedian(empty), 0.0);
    std::vector<double> single{7.5};
    QCOMPARE(upperMedian(single), 7.5);
    std::vector<double> odd{9.0, 1.0, 4.0};
    QCOMPARE(upperMedian(odd), 4.0);
    std::vector<double> even{40.0, 10.0, 30.0, 20.0};
    QCOMPARE(upperMedian(even), 30.0);

    // Frame helpers: bit shift, max code, raw Bayer, test marks, scalar intensity.
    Frame f12h;
    f12h.width = 2; f12h.height = 1;
    f12h.format = PixelFormat::Mono16;
    f12h.significantBits = 12;
    f12h.alignment = BitAlignment::High;
    f12h.bayer = BayerPattern::RGGB;
    f12h.data = littleEndianSamples({0x1230, 0xFFF0});
    QCOMPARE(frameMaxCode(f12h), 4095);
    QCOMPARE(frameBitShift(f12h), 4);
    QVERIFY(isRawBayer(f12h));
    QVERIFY(!isTestFrame(f12h));
    QCOMPARE(frameIntensity(f12h, 0, 0), static_cast<float>(0x123));
    QCOMPARE(frameIntensity(f12h, 1, 0), 4095.0f);
    f12h.syntheticFlash = true;
    QVERIFY(isTestFrame(f12h));

    Frame rgb;
    rgb.width = 1; rgb.height = 1;
    rgb.format = PixelFormat::RGB888;
    rgb.bayer = BayerPattern::RGGB; // RGB888 is already debayered, not raw Bayer.
    rgb.data = {10, 20, 31};
    QCOMPARE(frameMaxCode(rgb), 255);
    QCOMPARE(frameBitShift(rgb), 0);
    QVERIFY(!isRawBayer(rgb));
    QVERIFY(std::abs(frameIntensity(rgb, 0, 0) - (61.0f / 3.0f)) < 1e-5f);

    // Display midtones transfer, even-bounded video sizing, and equatorial separation.
    QCOMPARE(midtones(0.5, 0.0), 0.0);
    QCOMPARE(midtones(0.5, 1.0), 1.0);
    QVERIFY(std::abs(midtones(0.5, 0.37) - 0.37) < 1e-12);
    QCOMPARE(boundedEvenSize(1921, 1081, 1280), QSize(1280, 720));
    QCOMPARE(boundedEvenSize(3, 3, 512), QSize(2, 2));
    QVERIFY(std::abs(equatorialFieldDistance({10.0, 20.0}, {10.0, 21.0}) - 1.0) < 1e-9);
    QVERIFY(std::abs(equatorialFieldDistance({359.5, 0.0}, {0.5, 0.0}) - 1.0) < 1e-9);
}

// ------------------------------------------------------------ BlipInjector

void BlipInjectorTest::gaussianIsAdditiveAndHasRequestedWidth()
{
    Frame frame;
    frame.width = frame.height = 21;
    frame.data.assign(21 * 21, 10);
    frame.frameIndex = 17;
    frame.timestamp = testTime(123);
    frame.steadyTimestamp = steady_clock::time_point{} + seconds{5};
    const Frame before = frame;
    BlipInjector injector;
    injector.apply(frame);
    QCOMPARE(frame.data, before.data);
    QVERIFY(!frame.blip);

    QVERIFY(injector.request({10, 10, 4.0, 100.0, 1}));
    injector.apply(frame);
    QCOMPARE(frame.data[10 * 21 + 10], uint8_t{110});
    // Half the peak at half the FWHM, in each direction, above the baseline.
    QCOMPARE(frame.data[10 * 21 + 8], uint8_t{60});
    QCOMPARE(frame.data[10 * 21 + 12], uint8_t{60});
    QCOMPARE(frame.data[8 * 21 + 10], uint8_t{60});
    QCOMPARE(frame.data[12 * 21 + 10], uint8_t{60});
    QCOMPARE(frame.data.front(), uint8_t{10});
    QCOMPARE(frame.data.back(), uint8_t{10});
    QVERIFY(frame.timestamp == before.timestamp);
    QVERIFY(frame.steadyTimestamp == before.steadyTimestamp);
    QCOMPARE(frame.frameIndex, before.frameIndex);
    QVERIFY(frame.blip);
    QCOMPARE(frame.blip->firstFrameIndex, uint64_t{17});
    QCOMPARE(frame.blip->frameNumber, 1);
    QVERIFY(!injector.busy());
}

void BlipInjectorTest::mono16KeepsBitLayoutAndSaturates()
{
    for (const int bits : {12, 16})
    {
        for (const BitAlignment alignment : {BitAlignment::Low, BitAlignment::High})
        {
            Frame frame;
            frame.width = frame.height = 9;
            frame.format = PixelFormat::Mono16;
            frame.significantBits = bits;
            frame.alignment = alignment;
            frame.bayer = BayerPattern::RGGB;
            const int shift = alignment == BitAlignment::High ? 16 - bits : 0;
            const uint16_t maximum = static_cast<uint16_t>(((1u << bits) - 1u) << shift);
            const uint16_t baseline = static_cast<uint16_t>(1000 << shift);
            frame.data.resize(9 * 9 * 2);
            for (size_t i = 0; i < frame.data.size(); i += 2)
            {
                frame.data[i] = static_cast<uint8_t>(baseline & 0xFF);
                frame.data[i + 1] = static_cast<uint8_t>(baseline >> 8);
            }
            const auto sample = [&frame](int x, int y) {
                const size_t offset = static_cast<size_t>(y * frame.width + x) * 2;
                return frame.data[offset] | (frame.data[offset + 1] << 8);
            };
            BlipInjector injector;
            QVERIFY(injector.request({4, 4, 2.0, 200.0, 1}));
            injector.apply(frame);
            QCOMPARE(sample(4, 4), 1200 << shift);
            QCOMPARE(sample(3, 4), 1100 << shift);
            QCOMPARE(sample(0, 0), static_cast<int>(baseline));
            QVERIFY(frame.bayer == BayerPattern::RGGB);
            QCOMPARE(frame.significantBits, bits);
            QVERIFY(frame.alignment == alignment);
            for (size_t i = 0; i < frame.data.size(); i += 2)
            {
                QCOMPARE((frame.data[i] | (frame.data[i + 1] << 8)) & ((1 << shift) - 1), 0);
            }

            // The next injection clips at the declared sample maximum.
            QVERIFY(injector.request({4, 4, 2.0, 65535.0, 1}));
            injector.apply(frame);
            QCOMPARE(sample(4, 4), static_cast<int>(maximum));
        }
    }
}

void BlipInjectorTest::durationAndSettingsAreFixedAtRequest()
{
    BlipInjector injector;
    BlipSettings settings{2, 2, 2.0, 100.0, 3};
    QVERIFY(injector.request(settings));
    settings.amplitude = 200;
    settings.frames = 1;
    QVERIFY(!injector.request(settings));
    Frame frame;
    frame.width = frame.height = 5;
    for (int i = 0; i < 5; ++i)
    {
        frame.frameIndex = static_cast<uint64_t>(10 + i * 2); // Gaps do not consume duration.
        frame.data.assign(25, 10);
        injector.apply(frame);
        if (i < 3)
        {
            QVERIFY(frame.blip);
            QCOMPARE(frame.blip->frameNumber, i + 1);
            QCOMPARE(frame.blip->firstFrameIndex, uint64_t{10});
            QCOMPARE(frame.blip->settings.amplitude, 100.0);
            QCOMPARE(frame.blip->settings.frames, 3);
            QCOMPARE(frame.data[12], uint8_t{110});
        }
        else
        {
            QVERIFY(!frame.blip);
            QCOMPARE(frame.data, BudgetVector<uint8_t>(25, 10));
        }
        QCOMPARE(injector.busy(), i < 2);
    }
    QVERIFY(injector.request(settings));
}

void BlipInjectorTest::edgeAndRgbSamplesAreHandled()
{
    Frame frame;
    frame.width = frame.height = 5;
    frame.format = PixelFormat::RGB888;
    for (int i = 0; i < 25; ++i)
    {
        frame.data.insert(frame.data.end(), {10, 200, 250});
    }
    BlipInjector injector;
    QVERIFY(injector.request({0, 0, 2.0, 100.0, 1}));
    injector.apply(frame);
    QCOMPARE(frame.data[0], uint8_t{110});
    QCOMPARE(frame.data[1], uint8_t{255});
    QCOMPARE(frame.data[2], uint8_t{255});
    QCOMPARE(frame.data[3], uint8_t{60});
    QCOMPARE(frame.data[4], uint8_t{250});
    QCOMPARE(frame.data[5], uint8_t{255});
    QCOMPARE(frame.data[72], uint8_t{10});
    QCOMPARE(frame.data[73], uint8_t{200});
    QCOMPARE(frame.data[74], uint8_t{250});
}

void BlipInjectorTest::invalidRequestsAndReset()
{
    BlipInjector injector;
    QVERIFY(!injector.request({-1, 0, 3.0, 100.0, 1}));
    QVERIFY(!injector.request({0, 0, 0.0, 100.0, 1}));
    QVERIFY(!injector.request({0, 0, std::numeric_limits<double>::infinity(), 100.0, 1}));
    QVERIFY(!injector.request({0, 0, 3.0, std::numeric_limits<double>::quiet_NaN(), 1}));
    QVERIFY(!injector.request({0, 0, 3.0, 100.0, 0}));
    QVERIFY(!injector.busy());
    QVERIFY(injector.request({0, 0, 3.0, 100.0, 3}));
    injector.reset();
    Frame frame;
    frame.width = frame.height = 1;
    frame.data = {10};
    injector.apply(frame);
    QCOMPARE(frame.data[0], uint8_t{10});
    QVERIFY(!frame.blip);
    QVERIFY(injector.request({0, 0, 3.0, 100.0, 3}));
    injector.apply(frame);
    QVERIFY(frame.blip);
    injector.reset();
    frame.data = {10};
    injector.apply(frame);
    QVERIFY(!frame.blip);
    QCOMPARE(frame.data[0], uint8_t{10});
}

void BlipInjectorTest::recycledSyntheticFramesLoseOldMarks()
{
    Frame frame;
    frame.blip = BlipMark{};
    paintSyntheticFrame(frame, 64, 48, 0, true);
    QVERIFY(!frame.blip);
    QVERIFY(frame.syntheticFlash);
    paintSyntheticFrame(frame, 64, 48, 1, false);
    QVERIFY(!frame.blip);
    QVERIFY(!frame.syntheticFlash);
}

// --------------------------------------------------------------- SerReader

void SerReaderTest::readsMono8FramesAndTrailerTimes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SerFileSpec spec;
    spec.instrument = "Chameleon";
    spec.dateTimeUtcTicks = serTicks(testTime(0));
    for (int i = 0; i < 3; ++i)
    {
        spec.frames.push_back({static_cast<uint8_t>(i), static_cast<uint8_t>(10 + i), 20, 30, 40, 50, 60,
            static_cast<uint8_t>(255 - i)});
        spec.trailer.push_back(serTicks(testTime(40 * i)));
    }
    const QString path = writeSerFile(dir.path(), "mono8.ser", spec);
    QVERIFY(!path.isEmpty());

    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    QCOMPARE(reader.frameCount(), 3);
    QCOMPARE(reader.headerFrameCount(), 3);
    QCOMPARE(reader.frameBytes(), static_cast<size_t>(8));
    QCOMPARE(QString::fromStdString(reader.instrument()), QString("Chameleon"));
    QVERIFY(reader.startTime().has_value());
    QVERIFY(*reader.startTime() == testTime(0));
    QVERIFY(reader.hasFrameTimes());

    for (int i = 0; i < 3; ++i)
    {
        QVERIFY(reader.frameTime(i) == testTime(40 * i));

        Frame frame;
        frame.data.resize(reader.frameBytes());
        frame.blip = BlipMark{};
        frame.syntheticFlash = true;
        frame.testSource = true;
        QVERIFY2(reader.readFrame(i, frame, error), error.c_str());
        QVERIFY(!frame.blip);
        QVERIFY(!frame.syntheticFlash);
        QVERIFY(!frame.testSource);
        QCOMPARE(frame.width, 4);
        QCOMPARE(frame.height, 2);
        QVERIFY(frame.format == PixelFormat::Mono8);
        QCOMPARE(frame.significantBits, 8);
        QVERIFY(frame.alignment == BitAlignment::Low);
        QVERIFY(frame.bayer == BayerPattern::None);
        QCOMPARE(frame.data, spec.frames[static_cast<size_t>(i)]);
    }
}

// FireCapture writes PixelDepthPerPlane 16 for 12-bit data in the top bits.
// A header that says 12 for the same data is read the same way.
void SerReaderTest::findsTwelveBitsAtTheTop()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const std::vector<uint16_t> samples = {0xFFF0, 0x0010, 0x1230, 0x8000, 0x0000, 0x4560, 0x7890, 0xABC0};
    for (const int headerDepth : {16, 12})
    {
        SerFileSpec spec;
        spec.pixelDepth = headerDepth;
        spec.frames = {littleEndianSamples(samples), littleEndianSamples(samples)};
        const QString path = writeSerFile(dir.path(), QString("top%1.ser").arg(headerDepth), spec);

        SerReader reader;
        std::string error;
        QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
        Frame frame;
        frame.data.resize(reader.frameBytes());
        QVERIFY2(reader.readFrame(1, frame, error), error.c_str());
        QVERIFY(frame.format == PixelFormat::Mono16);
        QCOMPARE(frame.significantBits, 12);
        QVERIFY(frame.alignment == BitAlignment::High);
        QCOMPARE(frame.data, littleEndianSamples(samples));
    }
}

void SerReaderTest::findsTwelveBitsAtTheBottom()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const std::vector<uint16_t> samples = {0x0FFF, 0x0001, 0x0123, 0x0800, 0x0000, 0x0456, 0x0789, 0x0ABC};
    SerFileSpec spec;
    spec.pixelDepth = 12;
    spec.frames = {littleEndianSamples(samples)};
    const QString path = writeSerFile(dir.path(), "bottom.ser", spec);

    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    Frame frame;
    frame.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(0, frame, error), error.c_str());
    QCOMPARE(frame.significantBits, 12);
    QVERIFY(frame.alignment == BitAlignment::Low);
    QCOMPARE(frame.data, littleEndianSamples(samples));
}

void SerReaderTest::keepsSixteenBitsWhenTheLowBitsAreUsed()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const std::vector<uint16_t> samples = {0xFFFF, 0x0001, 0x1234, 0x8000, 0x0000, 0x4567, 0x789A, 0xBCDE};
    SerFileSpec spec;
    spec.pixelDepth = 16;
    spec.frames = {littleEndianSamples(samples)};
    const QString path = writeSerFile(dir.path(), "sixteen.ser", spec);

    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    Frame frame;
    frame.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(0, frame, error), error.c_str());
    QCOMPARE(frame.significantBits, 16);
    QCOMPARE(frame.data, littleEndianSamples(samples));
}

// The flag is used inverted in practice: 1 means big-endian data.
void SerReaderTest::readsBigEndianSamplesWhenTheFlagIsOne()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const std::vector<uint16_t> samples = {0x1234, 0xABCD, 0x0001, 0xFF00, 0x0F0F, 0x8001, 0x7FFE, 0x0100};
    SerFileSpec spec;
    spec.pixelDepth = 16;
    spec.littleEndianFlag = 1;
    spec.frames = {bigEndianSamples(samples)};
    const QString path = writeSerFile(dir.path(), "big.ser", spec);

    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    Frame frame;
    frame.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(0, frame, error), error.c_str());
    QCOMPARE(frame.data, littleEndianSamples(samples));
}

void SerReaderTest::turnsBgrIntoRgb()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    for (const int colorId : {100, 101})
    {
        SerFileSpec spec;
        spec.colorId = colorId;
        spec.width = 2;
        spec.height = 1;
        spec.frames = {{1, 2, 3, 4, 5, 6}};
        const QString path = writeSerFile(dir.path(), QString("colour%1.ser").arg(colorId), spec);

        SerReader reader;
        std::string error;
        QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
        Frame frame;
        frame.data.resize(reader.frameBytes());
        QVERIFY2(reader.readFrame(0, frame, error), error.c_str());
        QVERIFY(frame.format == PixelFormat::RGB888);

        const BudgetVector<uint8_t> expected = colorId == 101
            ? BudgetVector<uint8_t>{3, 2, 1, 6, 5, 4}
            : BudgetVector<uint8_t>{1, 2, 3, 4, 5, 6};
        QCOMPARE(frame.data, expected);
    }
}

void SerReaderTest::recordsTheBayerPattern()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const std::vector<std::pair<int, BayerPattern>> patterns = {
        {8, BayerPattern::RGGB}, {9, BayerPattern::GRBG}, {10, BayerPattern::GBRG}, {11, BayerPattern::BGGR}};
    for (const auto& [colorId, pattern] : patterns)
    {
        SerFileSpec spec;
        spec.colorId = colorId;
        spec.frames = {{1, 2, 3, 4, 5, 6, 7, 8}};
        const QString path = writeSerFile(dir.path(), QString("bayer%1.ser").arg(colorId), spec);

        SerReader reader;
        std::string error;
        QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
        Frame frame;
        frame.data.resize(reader.frameBytes());
        QVERIFY2(reader.readFrame(0, frame, error), error.c_str());
        QVERIFY(frame.format == PixelFormat::Mono8);
        QVERIFY(frame.bayer == pattern);
        QCOMPARE(frame.data, spec.frames[0]);
    }
}

void SerReaderTest::fileWithoutTrailerHasNoFrameTimes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SerFileSpec spec;
    spec.dateTimeUtcTicks = serTicks(testTime(0));
    spec.frames = {BudgetVector<uint8_t>(8, 1), BudgetVector<uint8_t>(8, 2)};
    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(writeSerFile(dir.path(), "dated.ser", spec)), 30.0, error), error.c_str());
    QVERIFY(!reader.hasFrameTimes());
    QVERIFY(reader.startTime().has_value());
    QVERIFY(*reader.startTime() == testTime(0));

    spec.dateTimeUtcTicks = 0;
    SerReader undated;
    QVERIFY2(undated.open(fsPath(writeSerFile(dir.path(), "undated.ser", spec)), 30.0, error), error.c_str());
    QVERIFY(!undated.startTime().has_value());
}

void SerReaderTest::shortFilePlaysTheWholeFramesItHolds()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // The header names five frames. The file holds two and a half, so it
    // has no trailer either.
    SerFileSpec spec;
    spec.headerFrameCount = 5;
    spec.frames = {BudgetVector<uint8_t>(8, 1), BudgetVector<uint8_t>(8, 2)};
    spec.tail = {3, 3, 3, 3};
    const QString path = writeSerFile(dir.path(), "short.ser", spec);

    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    QCOMPARE(reader.frameCount(), 2);
    QCOMPARE(reader.headerFrameCount(), 5);
    QVERIFY(!reader.hasFrameTimes());

    Frame frame;
    frame.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(1, frame, error), error.c_str());
    QCOMPARE(frame.data, spec.frames[1]);
    QVERIFY(!reader.readFrame(2, frame, error));
}

void SerReaderTest::refusesWhatItCannotPlay()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    auto writeBytes = [&dir](const QString& name, const QByteArray& bytes) {
        const QString path = QDir(dir.path()).filePath(name);
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
        {
            file.write(bytes);
        }
        return path;
    };

    SerFileSpec colour16;
    colour16.colorId = 16;
    colour16.frames = {BudgetVector<uint8_t>(8, 0)};

    SerFileSpec rgb16;
    rgb16.colorId = 100;
    rgb16.pixelDepth = 16;
    rgb16.frames = {BudgetVector<uint8_t>(48, 0)};

    SerFileSpec empty;

    const std::vector<std::pair<QString, std::string>> cases = {
        {QDir(dir.path()).filePath("missing.ser"), "cannot"},
        {writeBytes("text.ser", QByteArray(300, 'x')), "not a SER file"},
        {writeBytes("tiny.ser", QByteArray(100, 'x')), "shorter than the 178-byte header"},
        {writeSerFile(dir.path(), "cyym.ser", colour16), "colour ID 16"},
        {writeSerFile(dir.path(), "rgb16.ser", rgb16), "16-bit colour"},
        {writeSerFile(dir.path(), "empty.ser", empty), "no complete frame"},
    };

    for (const auto& [path, reason] : cases)
    {
        SerReader reader;
        std::string error;
        QVERIFY(!reader.open(fsPath(path), 30.0, error));
        QVERIFY2(error.find(reason) != std::string::npos, error.c_str());
    }
}

// --------------------------------------------------------------- AviReader

namespace {

// Opens an AVI and reads every frame. Fails the calling test on an error.
std::vector<Frame> readAllAviFrames(AviReader& reader)
{
    std::vector<Frame> frames;
    for (int i = 0; i < reader.frameCount(); ++i)
    {
        Frame frame;
        frame.data.resize(reader.frameBytes());
        std::string error;
        if (!reader.readFrame(i, frame, error))
        {
            qWarning("%s", error.c_str());
            return {};
        }
        frames.push_back(std::move(frame));
    }
    return frames;
}

} // namespace

// An OpenDML file of two RIFF parts. A width of 5 pads each stored row to 8
// bytes, and the rows are stored bottom-up.
void AviReaderTest::readsGreyDibSplitIntoTwoRiffParts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec spec;
    spec.kind = AviFileSpec::Kind::GreyDib;
    spec.width = 5;
    spec.height = 3;
    spec.framesInFirstPart = 2;
    spec.frames = patternFrames(5, 15);
    const QString path = writeAviFile(dir.path(), "grey.avi", spec);
    QVERIFY(!path.isEmpty());

    AviReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    QCOMPARE(QString::fromStdString(reader.indexUsed()), QString("OpenDML index"));
    QCOMPARE(reader.frameCount(), 5);
    QCOMPARE(reader.frameBytes(), static_cast<size_t>(15));

    const std::vector<Frame> frames = readAllAviFrames(reader);
    QCOMPARE(frames.size(), static_cast<size_t>(5));
    for (size_t i = 0; i < frames.size(); ++i)
    {
        QCOMPARE(frames[i].width, 5);
        QCOMPARE(frames[i].height, 3);
        QVERIFY(frames[i].format == PixelFormat::Mono8);
        QCOMPARE(frames[i].data, spec.frames[i]);
    }
    QCOMPARE(QString::fromStdString(reader.describe().conversion), QString("rows turned the right way up; no value changed"));
}

// A width of 3 makes 9-byte rows, padded to 12.
void AviReaderTest::readsBgr24SplitIntoTwoRiffParts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec spec;
    spec.kind = AviFileSpec::Kind::Bgr24;
    spec.width = 3;
    spec.height = 2;
    spec.framesInFirstPart = 1;
    spec.frames = patternFrames(3, 18);
    const QString path = writeAviFile(dir.path(), "colour.avi", spec);

    AviReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    QCOMPARE(QString::fromStdString(reader.indexUsed()), QString("OpenDML index"));
    QCOMPARE(reader.frameCount(), 3);

    const std::vector<Frame> frames = readAllAviFrames(reader);
    QCOMPARE(frames.size(), static_cast<size_t>(3));
    for (size_t i = 0; i < frames.size(); ++i)
    {
        QVERIFY(frames[i].format == PixelFormat::RGB888);
        QCOMPARE(frames[i].data, spec.frames[i]);
    }
    QVERIFY(QString::fromStdString(reader.describe().conversion).contains("BGR turned into RGB"));
}

// idx1 offsets count from the 'movi' type field in most files and from the
// file start in some. A negative height stores the rows top-down.
void AviReaderTest::readsThroughIdx1RelativeAndAbsolute()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    for (const auto index : {AviFileSpec::Index::Idx1Relative, AviFileSpec::Index::Idx1Absolute})
    {
        AviFileSpec spec;
        spec.kind = AviFileSpec::Kind::Bgra32;
        spec.index = index;
        spec.width = 2;
        spec.height = 2;
        spec.bottomUp = false;
        spec.frames = patternFrames(3, 12);
        const QString name = index == AviFileSpec::Index::Idx1Relative ? "relative.avi" : "absolute.avi";
        const QString path = writeAviFile(dir.path(), name, spec);

        AviReader reader;
        std::string error;
        QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
        QCOMPARE(QString::fromStdString(reader.indexUsed()), QString("idx1"));

        const std::vector<Frame> frames = readAllAviFrames(reader);
        QCOMPARE(frames.size(), static_cast<size_t>(3));
        for (size_t i = 0; i < frames.size(); ++i)
        {
            QCOMPARE(frames[i].data, spec.frames[i]);
        }
        const QString conversion = QString::fromStdString(reader.describe().conversion);
        QVERIFY(!conversion.contains("rows turned"));
        QVERIFY(conversion.contains("fourth byte dropped"));
    }
}

// Y800 is kept as stored. YUY2 keeps only its luma, and says the pixels are derived.
void AviReaderTest::walksAFileWithoutIndex()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    for (const auto kind : {AviFileSpec::Kind::Y800, AviFileSpec::Kind::Yuy2})
    {
        AviFileSpec spec;
        spec.kind = kind;
        spec.index = AviFileSpec::Index::None;
        spec.width = 4;
        spec.height = 3;
        spec.frames = patternFrames(4, 12);
        const QString path = writeAviFile(dir.path(), kind == AviFileSpec::Kind::Y800 ? "y800.avi" : "yuy2.avi", spec);

        AviReader reader;
        std::string error;
        QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
        QCOMPARE(QString::fromStdString(reader.indexUsed()), QString("movi walk"));

        const std::vector<Frame> frames = readAllAviFrames(reader);
        QCOMPARE(frames.size(), static_cast<size_t>(4));
        for (size_t i = 0; i < frames.size(); ++i)
        {
            QVERIFY(frames[i].format == PixelFormat::Mono8);
            QCOMPARE(frames[i].data, spec.frames[i]);
        }

        const QString conversion = QString::fromStdString(reader.describe().conversion);
        if (kind == AviFileSpec::Kind::Y800)
        {
            QCOMPARE(conversion, QString("none"));
        }
        else
        {
            QVERIFY(conversion.startsWith("derived"));
        }
    }
}

// A capture that stopped early, before writing an index, leaves the rest of
// its reserved file as zeros. The walk stops there and says so.
void AviReaderTest::walkStopsAtSpaceThatHoldsNoChunk()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec spec;
    spec.index = AviFileSpec::Index::None;
    spec.frames = patternFrames(3, 15);
    spec.emptyChunkAfter = {0};
    spec.reservedZeroBytes = 4096;
    const QString path = writeAviFile(dir.path(), "stopped.avi", spec);

    AviReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    QCOMPARE(QString::fromStdString(reader.indexUsed()), QString("movi walk"));
    QCOMPARE(reader.frameCount(), 3);
    QCOMPARE(reader.frameNumber(2), static_cast<uint64_t>(3));

    const std::vector<Frame> frames = readAllAviFrames(reader);
    for (size_t i = 0; i < frames.size(); ++i)
    {
        QCOMPARE(frames[i].data, spec.frames[i]);
    }
    const QString frameIndex = QString::fromStdString(reader.describe().frameIndex);
    QVERIFY2(frameIndex.contains("stopped at 4096 bytes"), qPrintable(frameIndex));

    // A file that ends at its last chunk says nothing of the kind.
    spec.reservedZeroBytes = 0;
    AviReader whole;
    QVERIFY2(whole.open(fsPath(writeAviFile(dir.path(), "whole.avi", spec)), 30.0, error), error.c_str());
    QVERIFY(!QString::fromStdString(whole.describe().frameIndex).contains("stopped"));
}

void AviReaderTest::refusesWhatItCannotPlay()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec compressed;
    compressed.kind = AviFileSpec::Kind::Compressed;
    compressed.width = 4;
    compressed.frames = patternFrames(2, 12);

    AviFileSpec colourPalette;
    colourPalette.greyPalette = false;
    colourPalette.frames = patternFrames(2, 15);

    AviFileSpec noFrames;

    const QString text = QDir(dir.path()).filePath("text.avi");
    QVERIFY(writeTextFile(text, QString(300, QChar('x'))));

    const std::vector<std::pair<QString, std::string>> cases = {
        {writeAviFile(dir.path(), "cram.avi", compressed), "'CRAM'"},
        {writeAviFile(dir.path(), "palette.avi", colourPalette), "not a grey ramp"},
        {writeAviFile(dir.path(), "empty.avi", noFrames), "no complete video frame"},
        {text, "not an AVI file"},
        {QDir(dir.path()).filePath("missing.avi"), "cannot"},
    };

    for (const auto& [path, reason] : cases)
    {
        AviReader reader;
        std::string error;
        QVERIFY(!reader.open(fsPath(path), 30.0, error));
        QVERIFY2(error.find(reason) != std::string::npos, error.c_str());
    }
}

// The capture started at 00:30 local time on 1 January 2016, which was
// 23:30 UT on 31 December 2015. The local date is not the UT date.
void AviReaderTest::fireCaptureLogSuppliesStartAndSettings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec spec;
    spec.rate = 25;
    spec.frames = patternFrames(3, 15);
    const QString path = writeAviFile(dir.path(), "night.avi", spec);
    QVERIFY(writeTextFile(QDir(dir.path()).filePath("night.txt"),
        "FireCapture v2.4  Settings\n"
        "------------------------------------\n"
        "Camera=Chameleon CMLN-13S2M\n"
        "Filename=night.avi\n"
        "Date=010116\n"
        "Start=003000.250\n"
        "Start(UT)=233000.250\n"
        "Date_format=ddMMyy\n"
        "Shutter=8.088ms\n"
        "Gain=510\n"));

    AviReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());

    const sys_days lastDay = year{2015} / December / day{31};
    const system_clock::time_point start = lastDay + hours{23} + minutes{30} + milliseconds{250};
    QVERIFY(reader.frameTime(0) == start);
    QVERIFY(reader.frameTime(2) == start + milliseconds{80});

    const StreamInfo info = reader.describe();
    QCOMPARE(QString::fromStdString(info.camera), QString("Chameleon CMLN-13S2M"));
    QCOMPARE(QString::fromStdString(info.exposure), QString("8.088ms"));
    QCOMPARE(QString::fromStdString(info.gain), QString("510"));
    QCOMPARE(QString::fromStdString(info.frameRate), QString("25.000 fps, from the AVI header"));
    QVERIFY(QString::fromStdString(info.frameTime).contains("FireCapture's log night.txt"));
}

// FireCapture writes its rate into the header rounded; its log has the span.
// Four frames in Duration 0.200 s are 20 fps, not the header's 25: frame n is
// at Start + n x 50 ms. A log that counts other frames than the file holds,
// or gives whole seconds, leaves the header's rate.
void AviReaderTest::fireCaptureLogGivesTheMeanRate()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec spec;
    spec.rate = 25;
    spec.frames = patternFrames(4, 15);
    const auto log = [](const QString& frames, const QString& duration) {
        return "FireCapture v2.4  Settings\nFilename=clip.avi\nDate=261015\nStart=200059.270\nStart(UT)=190059.270\n"
               "Duration=" + duration + "\nFrames captured=" + frames + "\nDate_format=ddMMyy\n";
    };
    const QString path = writeAviFile(dir.path(), "clip.avi", spec);
    const QString logPath = QDir(dir.path()).filePath("clip.txt");
    const sys_days day = year{2015} / October / 26;
    const system_clock::time_point start = day + hours{19} + seconds{59} + milliseconds{270};

    QVERIFY(writeTextFile(logPath, log("4", "0.200s")));
    AviReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
    QVERIFY(reader.hasAbsoluteTime());
    QVERIFY(reader.frameTime(0) == start);
    QVERIFY(reader.frameTime(3) == start + milliseconds{150});
    StreamInfo info = reader.describe();
    QCOMPARE(QString::fromStdString(info.frameRate),
        QString("20.000 fps, the mean in FireCapture's log clip.txt (4 frames captured in its Duration of 0.200 s); "
                "the AVI header states 25.000 fps"));
    QVERIFY(QString::fromStdString(info.frameTime).contains("spreads the frames evenly"));

    QVERIFY(writeTextFile(logPath, log("5", "0.200s")));
    AviReader otherCount;
    QVERIFY2(otherCount.open(fsPath(path), 30.0, error), error.c_str());
    QVERIFY(otherCount.frameTime(3) == start + milliseconds{120});
    info = otherCount.describe();
    QVERIFY2(QString::fromStdString(info.frameRate).startsWith("25.000 fps, from the AVI header; FireCapture's log "
        "clip.txt counts 5 frames captured but the file holds 4 frame chunks"), info.frameRate.c_str());
    QVERIFY(!QString::fromStdString(info.frameTime).contains("evenly"));

    QVERIFY(writeTextFile(logPath, log("4", "1s")));
    AviReader wholeSeconds;
    QVERIFY2(wholeSeconds.open(fsPath(path), 30.0, error), error.c_str());
    QCOMPARE(QString::fromStdString(wholeSeconds.describe().frameRate), QString("25.000 fps, from the AVI header"));
}

// FireCapture 2.2 gives only the local start. A log that names another file
// is another recording's.
void AviReaderTest::ignoresLogsThatCannotGiveTheStart()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec spec;
    spec.frames = patternFrames(2, 15);

    const QString oldPath = writeAviFile(dir.path(), "old.avi", spec);
    QVERIFY(writeTextFile(QDir(dir.path()).filePath("old.txt"),
        "FireCapture v2.2 Settings\n-----------------------------\nCamera=Chameleon\nFilename=old.avi\n"
        "Date=250613\nStart=202643\nShutter=0.763ms\nGain=611\n"));

    AviReader old;
    std::string error;
    QVERIFY2(old.open(fsPath(oldPath), 30.0, error), error.c_str());
    QVERIFY(!old.hasAbsoluteTime());
    QVERIFY(old.frameTime(0) == system_clock::time_point{});
    QVERIFY(QString::fromStdString(old.describe().frameTime).contains("unknown start time"));
    QCOMPARE(QString::fromStdString(old.describe().gain), QString("611"));

    const QString otherPath = writeAviFile(dir.path(), "this.avi", spec);
    QVERIFY(writeTextFile(QDir(dir.path()).filePath("this.txt"),
        "FireCapture v2.4  Settings\nCamera=Elsewhere\nFilename=that.avi\nDate=010116\nStart=003000\n"
        "Start(UT)=233000\n"));

    AviReader other;
    QVERIFY2(other.open(fsPath(otherPath), 30.0, error), error.c_str());
    QVERIFY(!other.hasAbsoluteTime());
    QVERIFY(other.frameTime(0) == system_clock::time_point{});
    QVERIFY(other.describe().camera.empty());
}

// --------------------------------------------------------- RecordingSource

void RecordingSourceTest::aviPlaysThroughTheSameSource()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AviFileSpec spec;
    spec.rate = 30000;
    spec.scale = 1001;
    spec.frames = patternFrames(4, 15);
    const QString path = writeAviFile(dir.path(), "played.AVI", spec);

    RecordingSource source(fsPath(path));
    source.setSpeed(RecordingSource::Speed::Fast);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    const StreamInfo info = source.streamInfo();
    QCOMPARE(QString::fromStdString(info.source), path);
    QCOMPARE(QString::fromStdString(info.playback), QString("whole file once, frames 0 to 3"));
    QVERIFY(QString::fromStdString(info.frameRate).startsWith("29.970 fps"));

    CollectingListener listener;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.ended(), 10000);
    source.stop();

    const std::vector<FramePtr> frames = listener.frames();
    QCOMPARE(frames.size(), static_cast<size_t>(4));
    for (size_t i = 0; i < frames.size(); ++i)
    {
        QCOMPARE(frames[i]->frameIndex, static_cast<uint64_t>(i));
        QCOMPARE(frames[i]->data, spec.frames[i]);
        const auto expected = duration_cast<system_clock::duration>(duration<double>(static_cast<double>(i) * 1001.0 / 30000.0));
        const auto offset = frames[i]->timestamp.time_since_epoch() - expected;
        QVERIFY(offset < microseconds{1} && offset > -microseconds{1});
    }
}

// Four frames at 25 fps, with an empty chunk after frame 1: the frames are
// numbered 0, 1, 3, 4 and timed at 0, 40, 120, 160 ms, through every index.
// Looped, the next lap continues at 5, 6, 8, 9.
void RecordingSourceTest::droppedFramesLeaveGapsInIndexAndTime()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    for (const auto index : {AviFileSpec::Index::OpenDml, AviFileSpec::Index::Idx1Relative, AviFileSpec::Index::None})
    {
        AviFileSpec spec;
        spec.index = index;
        spec.framesInFirstPart = 2;
        spec.frames = patternFrames(4, 15);
        spec.emptyChunkAfter = {1};
        const QString path = writeAviFile(dir.path(), QString("dropped%1.avi").arg(static_cast<int>(index)), spec);

        AviReader reader;
        std::string error;
        QVERIFY2(reader.open(fsPath(path), 30.0, error), error.c_str());
        QCOMPARE(reader.frameCount(), 4);
        QVERIFY(QString::fromStdString(reader.describe().frameIndex).contains("1 empty chunks"));

        for (const double loopSeconds : {0.0, 100.0})
        {
            RecordingSource source(fsPath(path));
            source.setLoopSeconds(loopSeconds);
            source.setSpeed(RecordingSource::Speed::Fast);
            QVERIFY2(source.open(error), error.c_str());

            CollectingListener listener;
            source.start(listener);
            if (loopSeconds > 0.0)
            {
                QTRY_VERIFY_WITH_TIMEOUT(listener.frameCount() >= 8, 10000);
            }
            else
            {
                QTRY_VERIFY_WITH_TIMEOUT(listener.ended(), 10000);
            }
            source.stop();

            const std::vector<uint64_t> expected = {0, 1, 3, 4, 5, 6, 8, 9};
            const std::vector<FramePtr> frames = listener.frames();
            const size_t checked = loopSeconds > 0.0 ? 8 : 4;
            QVERIFY(frames.size() >= checked);
            for (size_t k = 0; k < checked; ++k)
            {
                QCOMPARE(frames[k]->frameIndex, expected[k]);
                QCOMPARE(frames[k]->data, spec.frames[k % 4]);
                const auto time = milliseconds{40} * static_cast<int64_t>(expected[k]);
                const auto offset = frames[k]->timestamp.time_since_epoch() - time;
                QVERIFY2(offset < microseconds{1} && offset > -microseconds{1},
                    qPrintable(QString("frame %1 is %2 us off").arg(k).arg(duration_cast<microseconds>(offset).count())));
            }
        }
    }
}

void RecordingSourceTest::wholeFilePlaysEveryFrameThenEnds()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SerFileSpec spec;
    for (int i = 0; i < 5; ++i)
    {
        spec.frames.push_back(BudgetVector<uint8_t>(8, static_cast<uint8_t>(10 * i)));
        spec.trailer.push_back(serTicks(testTime(40 * i)));
    }
    const QString path = writeSerFile(dir.path(), "whole.ser", spec);

    RecordingSource source(fsPath(path));
    source.setSpeed(RecordingSource::Speed::Fast);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    const StreamInfo info = source.streamInfo();
    QCOMPARE(QString::fromStdString(info.source), path);
    QCOMPARE(QString::fromStdString(info.playback), QString("whole file once, frames 0 to 4"));

    CollectingListener listener;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.ended(), 10000);
    source.stop();

    QCOMPARE(QString::fromStdString(listener.sequence()), QString("fffff"));
    const std::vector<FramePtr> frames = listener.frames();
    for (size_t i = 0; i < frames.size(); ++i)
    {
        QCOMPARE(frames[i]->frameIndex, static_cast<uint64_t>(i));
        QVERIFY(frames[i]->timestamp == testTime(40 * static_cast<int>(i)));
        QCOMPARE(frames[i]->data, spec.frames[i]);
    }
}

// Ten frames 100 ms apart. A loop over the first 0.35 s plays frames 0-3.
// Each lap is 0.4 s, so frame k of the run has the time of frame k at the
// file's rate, and its index is k.
void RecordingSourceTest::loopRestartsAndKeepsCounting()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SerFileSpec spec;
    for (int i = 0; i < 10; ++i)
    {
        spec.frames.push_back(BudgetVector<uint8_t>(8, static_cast<uint8_t>(i)));
        spec.trailer.push_back(serTicks(testTime(100 * i)));
    }
    const QString path = writeSerFile(dir.path(), "loop.ser", spec);

    RecordingSource source(fsPath(path));
    source.setLoopSeconds(0.35);
    source.setSpeed(RecordingSource::Speed::Fast);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    QVERIFY(QString::fromStdString(source.streamInfo().playback).startsWith("loop over frames 0 to 3 of 10"));

    CollectingListener listener;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.frameCount() >= 12, 10000);
    source.stop();
    QVERIFY(!listener.ended());

    QVERIFY(QString::fromStdString(listener.sequence()).startsWith("ffff|ffff|ffff"));
    const std::vector<FramePtr> frames = listener.frames();
    for (size_t k = 0; k < 12; ++k)
    {
        QCOMPARE(frames[k]->frameIndex, static_cast<uint64_t>(k));
        QVERIFY(frames[k]->timestamp == testTime(100 * static_cast<int>(k)));
        QCOMPARE(frames[k]->data, spec.frames[k % 4]);
    }
}

// Feature-53: continuous ping-pong plays 0..N-1..0 without repeating endpoints
// or notifying onDiscontinuity(), advancing indices and non-uniform intervals
// monotonically forward. Also verifies 2-frame and 1-frame edge cases.
void RecordingSourceTest::continuousPingPongLoopsSmoothlyWithoutDiscontinuity()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // Non-uniform intervals: 0, 50, 200, 250 ms for the first 4 frames (loop 0.26 s).
    SerFileSpec spec;
    const std::vector<int> timesMs{0, 50, 200, 250, 350, 450, 550};
    for (size_t i = 0; i < timesMs.size(); ++i)
    {
        spec.frames.push_back(BudgetVector<uint8_t>(8, static_cast<uint8_t>(i)));
        spec.trailer.push_back(serTicks(testTime(timesMs[i])));
    }
    const QString path = writeSerFile(dir.path(), "pingpong.ser", spec);

    RecordingSource source(fsPath(path));
    source.setLoopSeconds(0.26);
    source.setLoopMode(RecordingSource::LoopMode::ContinuousPingPong);
    source.setSpeed(RecordingSource::Speed::Fast);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    const QString playback = QString::fromStdString(source.streamInfo().playback);
    QVERIFY2(playback.contains("continuous ping-pong loop over frames 0 to 3 of 7"), qPrintable(playback));
    QVERIFY2(playback.contains("detector not reset"), qPrintable(playback));

    CollectingListener listener;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.frameCount() >= 12, 10000);
    source.stop();
    QVERIFY(!listener.ended());
    QVERIFY2(listener.sequence().find('|') == std::string::npos, listener.sequence().c_str());

    const std::vector<int> expectedPos{0, 1, 2, 3, 2, 1, 0, 1, 2, 3, 2, 1};
    const std::vector<int> expectedMs{0, 50, 200, 250, 300, 450, 500, 550, 700, 750, 800, 950};
    const std::vector<FramePtr> frames = listener.frames();
    for (size_t k = 0; k < expectedPos.size(); ++k)
    {
        QCOMPARE(frames[k]->frameIndex, static_cast<uint64_t>(k));
        QVERIFY2(frames[k]->timestamp == testTime(expectedMs[k]),
            qPrintable(QString("frame %1 time mismatch").arg(k)));
        QCOMPARE(frames[k]->data, spec.frames[static_cast<size_t>(expectedPos[k])]);
    }

    // Two-frame lap alternates 0, 1, 0, 1 without discontinuity.
    {
        RecordingSource two(fsPath(path));
        two.setLoopSeconds(0.01);
        two.setLoopMode(RecordingSource::LoopMode::ContinuousPingPong);
        two.setSpeed(RecordingSource::Speed::Fast);
        QVERIFY2(two.open(error), error.c_str());
        CollectingListener twoListener;
        two.start(twoListener);
        QTRY_VERIFY_WITH_TIMEOUT(twoListener.frameCount() >= 6, 10000);
        two.stop();
        QVERIFY(twoListener.sequence().find('|') == std::string::npos);
        const auto twoFrames = twoListener.frames();
        for (size_t k = 0; k < 6; ++k)
        {
            QCOMPARE(twoFrames[k]->frameIndex, static_cast<uint64_t>(k));
            QCOMPARE(twoFrames[k]->data, spec.frames[k % 2]);
            QVERIFY(twoFrames[k]->timestamp == testTime(50 * static_cast<int>(k)));
        }
    }

    // One-frame file still advances index and time cleanly without stalling.
    {
        SerFileSpec oneSpec;
        oneSpec.frames.push_back(BudgetVector<uint8_t>(8, 42));
        oneSpec.trailer.push_back(serTicks(testTime(0)));
        const QString onePath = writeSerFile(dir.path(), "single.ser", oneSpec);
        RecordingSource one(fsPath(onePath));
        one.setNominalFps(20.0);
        one.setLoopSeconds(1.0);
        one.setLoopMode(RecordingSource::LoopMode::ContinuousPingPong);
        one.setSpeed(RecordingSource::Speed::Fast);
        QVERIFY2(one.open(error), error.c_str());
        CollectingListener oneListener;
        one.start(oneListener);
        QTRY_VERIFY_WITH_TIMEOUT(oneListener.frameCount() >= 4, 10000);
        one.stop();
        QVERIFY(oneListener.sequence().find('|') == std::string::npos);
        const auto oneFrames = oneListener.frames();
        for (size_t k = 0; k < 4; ++k)
        {
            QCOMPARE(oneFrames[k]->frameIndex, static_cast<uint64_t>(k));
            QCOMPARE(oneFrames[k]->data, oneSpec.frames[0]);
            if (k > 0) QVERIFY(oneFrames[k]->timestamp > oneFrames[k - 1]->timestamp);
        }
    }
}

// Feature-53: continuous wrap loops forward 0..N-1 without notifying onDiscontinuity().
void RecordingSourceTest::continuousWrapLoopsWithoutDiscontinuity()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SerFileSpec spec;
    for (int i = 0; i < 10; ++i)
    {
        spec.frames.push_back(BudgetVector<uint8_t>(8, static_cast<uint8_t>(i)));
        spec.trailer.push_back(serTicks(testTime(100 * i)));
    }
    const QString path = writeSerFile(dir.path(), "wrap.ser", spec);

    RecordingSource source(fsPath(path));
    source.setLoopSeconds(0.35);
    source.setLoopMode(RecordingSource::LoopMode::ContinuousWrap);
    source.setSpeed(RecordingSource::Speed::Fast);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    const QString playback = QString::fromStdString(source.streamInfo().playback);
    QVERIFY2(playback.contains("continuous wrap loop over frames 0 to 3 of 10"), qPrintable(playback));
    QVERIFY2(playback.contains("detector not reset"), qPrintable(playback));

    CollectingListener listener;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.frameCount() >= 12, 10000);
    source.stop();
    QVERIFY(!listener.ended());
    QVERIFY2(listener.sequence().find('|') == std::string::npos, listener.sequence().c_str());

    const std::vector<FramePtr> frames = listener.frames();
    for (size_t k = 0; k < 12; ++k)
    {
        QCOMPARE(frames[k]->frameIndex, static_cast<uint64_t>(k));
        QVERIFY(frames[k]->timestamp == testTime(100 * static_cast<int>(k)));
        QCOMPARE(frames[k]->data, spec.frames[k % 4]);
    }
}

void RecordingSourceTest::realTimeFollowsTheFileIntervals()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SerFileSpec spec;
    for (int i = 0; i < 4; ++i)
    {
        spec.frames.push_back(BudgetVector<uint8_t>(8, 0));
        spec.trailer.push_back(serTicks(testTime(50 * i)));
    }
    const QString path = writeSerFile(dir.path(), "realtime.ser", spec);

    RecordingSource source(fsPath(path));
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    CollectingListener listener;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.ended(), 10000);
    source.stop();

    // Three intervals of 50 ms. Allow for a coarse timer.
    const std::vector<FramePtr> frames = listener.frames();
    QCOMPARE(frames.size(), static_cast<size_t>(4));
    const auto played = frames.back()->steadyTimestamp - frames.front()->steadyTimestamp;
    QVERIFY2(played >= milliseconds{130},
        qPrintable(QString("played in %1 ms").arg(duration_cast<milliseconds>(played).count())));
}

void RecordingSourceTest::fileWithoutTrailerGetsNominalTimes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SerFileSpec spec;
    spec.dateTimeUtcTicks = serTicks(testTime(0));
    spec.frames = {BudgetVector<uint8_t>(8, 0), BudgetVector<uint8_t>(8, 1), BudgetVector<uint8_t>(8, 2)};
    const QString path = writeSerFile(dir.path(), "nominal.ser", spec);

    RecordingSource source(fsPath(path));
    source.setNominalFps(20.0);
    source.setSpeed(RecordingSource::Speed::Fast);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    QVERIFY(QString::fromStdString(source.streamInfo().frameTime).startsWith("nominal"));

    CollectingListener listener;
    source.start(listener);
    QTRY_VERIFY_WITH_TIMEOUT(listener.ended(), 10000);
    source.stop();

    const std::vector<FramePtr> frames = listener.frames();
    QCOMPARE(frames.size(), static_cast<size_t>(3));
    for (size_t i = 0; i < frames.size(); ++i)
    {
        const auto offset = frames[i]->timestamp - testTime(50 * static_cast<int>(i));
        QVERIFY(offset < microseconds{1} && offset > -microseconds{1});
    }
}

// ----------------------------------------------------------------- Session

// A SER file runs through a Session with no window, and the clip folder is
// named after the trigger frame's time in the file.
void SessionTest::serFileThroughSessionWritesAClip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeSerFile(dir.path(), "painted.ser", paintedRecording(60, 20, 22));
    const QString root = QDir(dir.path()).filePath("events");

    QObject context;
    std::vector<ClipWriteResult> results;
    bool ended = false;
    int candidates = 0;
    {
        Session::Notifications notifications;
        notifications.ended = [&ended] { ended = true; };
        notifications.candidateStarted = [&candidates] { ++candidates; };
        notifications.clipWritten = [&results](const ClipWriteResult& result) { results.push_back(result); };
        Session session(&context, root, std::move(notifications));
        session.setDetectorWarmupEnabled(false);
        session.setDetectionSettings({6, 8, 400, false});

        auto source = std::make_unique<RecordingSource>(fsPath(path));
        source->setSpeed(RecordingSource::Speed::Fast);
        session.setSource(std::move(source));

        QString error;
        QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(ended, 30000);
        QVERIFY(session.sourceFinished());
        session.stop();
        QCOMPARE(session.acquiredFrames(), static_cast<uint64_t>(60));
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 30000);
    }

    QCOMPARE(candidates, 1);
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));
    const system_clock::time_point triggerTime = testTime(21 * 33);
    QCOMPARE(QDir(results[0].folder).dirName(), utcStamp(triggerTime));

    const QString text = readText(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.contains("source: " + path + "\n"));
    QVERIFY(text.contains("camera: TestCam\n"));
    QVERIFY(text.contains("frame_time: UTC from the file's trailer"));
    QVERIFY(text.contains("frame_index: the position in the file, from 0\n"));
    QVERIFY(text.contains("playback: whole file once, frames 0 to 59\n"));
    QVERIFY(text.contains("frame_size: 640x480\n"));
    QVERIFY(text.contains("pixel_format: Mono8\n"));
    QVERIFY(text.contains("trigger: onset_frame_index=20 trigger_frame_index=21 "));
    QVERIFY(text.trimmed().endsWith("complete: yes"));

    const QStringList lines = candidateLines(latestWatch(eventsFolder(root, Target::Moon)));
    QCOMPARE(lines.size(), static_cast<qsizetype>(2));
    QVERIFY2(lines[0].contains(" session_start camera=\"TestCam\" playback=\"whole file once, frames 0 to 59\" observer="),
        qPrintable(lines[0]));
    QVERIFY2(lines[0].endsWith(" source=\"" + path + "\""), qPrintable(lines[0]));
    QVERIFY(lines[1].startsWith(utcText(triggerTime) + " onset_frame_index=20 trigger_frame_index=21 "));
    QVERIFY(lines[1].endsWith("clip=clips/" + utcStamp(triggerTime)));
}

// A flash near the end: the file ends while its clip is still collecting.
void SessionTest::endOfFileHandsOffTheOpenClip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeSerFile(dir.path(), "late.ser", paintedRecording(30, 25, 27));
    const QString root = QDir(dir.path()).filePath("events");

    QObject context;
    std::vector<ClipWriteResult> results;
    bool ended = false;
    {
        Session::Notifications notifications;
        notifications.ended = [&ended] { ended = true; };
        notifications.clipWritten = [&results](const ClipWriteResult& result) { results.push_back(result); };
        Session session(&context, root, std::move(notifications));
        session.setDetectorWarmupEnabled(false);
        session.setDetectionSettings({6, 8, 400, false});

        auto source = std::make_unique<RecordingSource>(fsPath(path));
        source->setSpeed(RecordingSource::Speed::Fast);
        session.setSource(std::move(source));

        QString error;
        QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));

        // The clip is handed off at the end, before the window stops anything.
        QTRY_VERIFY_WITH_TIMEOUT(ended, 30000);
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 30000);
        session.stop();
    }

    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));
    const QString text = readText(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.contains("trigger: onset_frame_index=25 trigger_frame_index=26 "));
    QVERIFY(text.contains("frames_before: 26\n"));
    QVERIFY(text.contains("frames_after: 3\n"));
    QVERIFY(text.trimmed().endsWith("complete: yes"));
}

// Each frame of the file is darker than the one before, so the jump from the
// last frame back to the first is a large rise over the whole frame.
void SessionTest::loopJumpFiresNoCandidate()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const int width = 64;
    const int height = 48;
    SerFileSpec spec;
    spec.width = width;
    spec.height = height;
    for (int i = 0; i < 10; ++i)
    {
        spec.frames.push_back(BudgetVector<uint8_t>(static_cast<size_t>(width * height),
            static_cast<uint8_t>(200 - 10 * i)));
        spec.trailer.push_back(serTicks(testTime(100 * i)));
    }
    const QString path = writeSerFile(dir.path(), "darkening.ser", spec);
    const QString root = QDir(dir.path()).filePath("events");

    // Feature-9 rejects the broad jump itself. The restart is still needed
    // so history and an open clip cannot span a playback discontinuity.

    QObject context;
    std::vector<ClipWriteResult> results;
    int candidates = 0;
    {
        Session::Notifications notifications;
        notifications.candidateStarted = [&candidates] { ++candidates; };
        notifications.clipWritten = [&results](const ClipWriteResult& result) { results.push_back(result); };
        Session session(&context, root, std::move(notifications));
        session.setDetectorWarmupEnabled(false);
        session.setDetectionSettings({6, 8, 400, false});

        // A loop longer than the file loops the whole file.
        auto source = std::make_unique<RecordingSource>(fsPath(path));
        source->setLoopSeconds(100.0);
        source->setSpeed(RecordingSource::Speed::Fast);
        session.setSource(std::move(source));

        QString error;
        QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(session.acquiredFrames() >= 50, 10000);
        session.stop();
        QVERIFY(!session.sourceFinished());
        QVERIFY(session.bufferSize() <= 10);
    }
    QTest::qWait(100);

    QCOMPARE(candidates, 0);
    QVERIFY(results.empty());
    QVERIFY(watchClips(eventsFolder(root, Target::Moon)).isEmpty());
    const QStringList lines = candidateLines(latestWatch(eventsFolder(root, Target::Moon)));
    QCOMPARE(lines.size(), static_cast<qsizetype>(1));
    QVERIFY(lines[0].contains(" session_start "));
}

// Feature-53: continuous ping-pong playback keeps the detector adapted, keeps
// the ring buffer filled across lap turnarounds, lets Auto-Tune complete a
// multi-lap watch, and lets clips finish normally across a turnaround.
void SessionTest::continuousLoopPreservesDetectorHistoryAndAutoTune()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const int width = 64;
    const int height = 48;
    SerFileSpec spec;
    spec.width = width;
    spec.height = height;
    // 10 frames, 100 ms apart (1.0 s total), gently varying background so a
    // hard jump would step by 18 ADU while ping-pong steps smoothly by 2 ADU.
    for (int i = 0; i < 10; ++i)
    {
        spec.frames.push_back(BudgetVector<uint8_t>(static_cast<size_t>(width * height),
            static_cast<uint8_t>(100 + 2 * i)));
        spec.trailer.push_back(serTicks(testTime(100 * i)));
    }
    const QString path = writeSerFile(dir.path(), "smooth_pingpong.ser", spec);
    const QString root = QDir(dir.path()).filePath("events");

    QObject context;
    std::vector<ClipWriteResult> results;
    int candidates = 0;
    {
        Session::Notifications notifications;
        notifications.candidateStarted = [&candidates] { ++candidates; };
        notifications.clipWritten = [&results](const ClipWriteResult& result) { results.push_back(result); };
        Session session(&context, root, std::move(notifications));

        DetectionSettings det;
        det.sigma = 6;
        det.minPixels = 8;
        det.maxPixels = 400;
        det.oneFrame = false;
        det.referenceTimeConstantSeconds = 0.6;
        session.setDetectionSettings(det);

        CaptureSettings cap;
        cap.historySeconds = 2.0;
        cap.postSeconds = 1.5;
        cap.maxPostSeconds = 3.0;
        session.setCaptureSettings(cap);

        auto source = std::make_unique<RecordingSource>(fsPath(path));
        source->setLoopSeconds(10.0);
        source->setLoopMode(RecordingSource::LoopMode::ContinuousPingPong);
        source->setSpeed(RecordingSource::Speed::Fast);
        session.setSource(std::move(source));

        QString error;
        QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));

        // Let playback cross multiple laps and finish the Feature-52 warmup.
        QTRY_VERIFY_WITH_TIMEOUT(session.acquiredFrames() >= 35, 10000);
        // Ring buffer exceeds a single 10-frame lap because it was never reset.
        QVERIFY2(session.bufferSize() > 12, qPrintable(QString("bufferSize=%1").arg(session.bufferSize())));

        // Verify the detector stayed adapted across laps (not reset to learningFrames < 10).
        std::shared_ptr<const DetectionView> latestView;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            if (auto pf = session.takePreview(); pf.detection) latestView = pf.detection;
            return latestView && latestView->summary.ready && !latestView->summary.warmingUp
                && latestView->summary.learningFrames > 15;
        })(), 10000);

        // A noise measurement spans multiple laps (2.5 s and 100 frames over a 1.0 s file) without interrupting.
        TuneWatchRequest req;
        req.kind = TuneWatchRequest::Kind::Noise;
        req.offline = true;
        req.seconds = 2.5;
        req.settings = det;
        QVERIFY(session.startAutoTune(req) != 0);
        QTRY_COMPARE_WITH_TIMEOUT(session.autoTuneStatus().state, TuneWatchStatus::State::Finished, 15000);
        const TuneWatchStatus tune = session.autoTuneStatus();
        QVERIFY2(tune.seconds >= 2.4, qPrintable(QString("tune seconds=%1 note=%2").arg(tune.seconds).arg(QString::fromStdString(tune.note))));
        QVERIFY2(tune.note.find("Ended early") == std::string::npos, tune.note.c_str());
        QVERIFY(!tune.noiseLevels.empty());

        // Switch to Monitoring and trigger a manual clip that spans >1.5 s (>1 lap);
        // it must complete normally instead of being truncated at a playback loop boundary.
        QVERIFY(session.requestMonitoring(true));
        QTRY_COMPARE_WITH_TIMEOUT(session.mode(), Session::Mode::Monitoring, 10000);
        QVERIFY(session.requestManualSave());
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 15000);
        session.stop();
    }

    QCOMPARE(candidates, 0);
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));
    const QString eventTxt = readText(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY2(eventTxt.contains("playback: continuous ping-pong loop"), qPrintable(eventTxt));
    QVERIFY2(eventTxt.contains("collection_end: post-event interval complete"), qPrintable(eventTxt));
    QVERIFY2(!eventTxt.contains("playback loop boundary"), qPrintable(eventTxt));
}

void SessionTest::unreadableFileDoesNotStart()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = QDir(dir.path()).filePath("bad.ser");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(300, 'x'));
    file.close();

    QObject context;
    Session session(&context, QDir(dir.path()).filePath("events"), {});
    session.setDetectionSettings({6, 8, 400, false});
    session.setSource(std::make_unique<RecordingSource>(fsPath(path)));

    QString error;
    QVERIFY(!session.start(error, Session::Mode::Monitoring));
    QVERIFY2(error.contains("not a SER file"), qPrintable(error));
    QVERIFY(!session.isRunning());
}

void SessionTest::injectedRecordingWritesMarkedPixels_data()
{
    QTest::addColumn<int>("kind");
    QTest::newRow("mono8") << 0;
    QTest::newRow("mono16-bayer-high12") << 1;
    QTest::newRow("rgb") << 2;
}

void SessionTest::injectedRecordingWritesMarkedPixels()
{
    QFETCH(int, kind);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SerFileSpec spec;
    spec.width = spec.height = 64;
    spec.pixelDepth = kind == 1 ? 16 : 8;
    spec.colorId = kind == 1 ? 8 : (kind == 2 ? 100 : 0);
    BudgetVector<uint8_t> pixels;
    for (int i = 0; i < 64 * 64; ++i)
    {
        if (kind == 1)
        {
            // 161 ADU in the high 12 bits; bit 4 establishes the alignment.
            pixels.insert(pixels.end(), {0x10, 0x0A});
        }
        else if (kind == 2)
        {
            pixels.insert(pixels.end(), {10, 11, 12});
        }
        else
        {
            pixels.push_back(10);
        }
    }
    for (int i = 0; i < 40; ++i)
    {
        spec.frames.push_back(pixels);
        spec.trailer.push_back(serTicks(testTime(i * 33)));
    }
    const QString path = writeSerFile(dir.path(), "quiet.ser", spec);
    QFile original(path);
    QVERIFY(original.open(QIODevice::ReadOnly));
    const QByteArray originalBytes = original.readAll();
    original.close();
    const QString root = QDir(dir.path()).filePath("events");
    QObject context;
    std::vector<ClipWriteResult> results;
    bool ended = false;
    bool requested = false;
    Session* running = nullptr;
    const BlipSettings settings{32, 32, 6.0, kind == 1 ? 3200.0 : 200.0, 3};
    Session::Notifications notifications;
    notifications.previewReady = [&] {
        const FramePtr frame = running->takePreview().frame;
        if (frame && !requested)
        {
            requested = running->requestBlip(settings);
        }
    };
    notifications.ended = [&] { ended = true; };
    notifications.clipWritten = [&](const ClipWriteResult& result) { results.push_back(result); };
    {
        Session session(&context, root, std::move(notifications));
        session.setDetectorWarmupEnabled(false);
        session.setDetectionSettings({6, 8, 400, false});
        running = &session;
        session.setSource(std::make_unique<RecordingSource>(fsPath(path)));
        QString error;
        QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(ended, 10000);
        QVERIFY(requested);
        QVERIFY(!session.blipBusy());
        session.stop();
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 10000);
    }
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));
    const QString text = readText(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.contains("contains_test_signal: yes\n"));
    QCOMPARE(text.count("\nblip: "), 1);
    QVERIFY(text.contains("centre_x=32 centre_y=32 fwhm_px=6 amplitude_adu="));
    QVERIFY(text.contains("duration_frames=3\n"));
    QCOMPARE(text.count(" test_blip="), 3);
    QVERIFY(text.contains(" blip_frame=1\n"));
    QVERIFY(text.contains(" blip_frame=2\n"));
    QVERIFY(text.contains(" blip_frame=3\n"));
    SerReader saved;
    std::string readError;
    QVERIFY2(saved.open(fsPath(QDir(results[0].folder).filePath("event.ser")), 30, readError), readError.c_str());
    for (const QString& line : text.split('\n'))
    {
        bool isFrame = false;
        const int position = line.section(' ', 0, 0).toInt(&isFrame);
        if (!isFrame)
        {
            continue;
        }
        Frame frame;
        frame.data.resize(saved.frameBytes());
        QVERIFY2(saved.readFrame(position, frame, readError), readError.c_str());
        const bool marked = line.contains(" test_blip=");
        if (kind == 1)
        {
            QVERIFY(text.contains("significant_bits: 12\n"));
            QVERIFY(text.contains("bayer_pattern: RGGB\n"));
            QCOMPARE(reinterpret_cast<const quint16*>(frame.data.data())[32 * 64 + 32],
                static_cast<quint16>((marked ? 3361 : 161) << 4));
            QCOMPARE(reinterpret_cast<const quint16*>(frame.data.data())[0], quint16{161 << 4});
        }
        else
        {
            const int stride = kind == 2 ? 3 : 1;
            QCOMPARE(frame.data[(32 * 64 + 32) * stride], marked ? 210 : 10);
            if (kind == 2) QCOMPARE(frame.data[(32 * 64 + 32) * stride + 1], marked ? 211 : 11);
            QCOMPARE(frame.data[0], 10);
        }
    }
    QVERIFY(candidateLines(latestWatch(eventsFolder(root, Target::Moon))).back().contains("contains_test_signal=yes"));
    QVERIFY(original.open(QIODevice::ReadOnly));
    QCOMPARE(original.readAll(), originalBytes);
}

void SessionTest::stopCancelsAnUnfinishedInjection()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SerFileSpec spec;
    spec.width = spec.height = 1;
    for (int i = 0; i < 4; ++i)
    {
        spec.frames.push_back({10});
        spec.trailer.push_back(serTicks(testTime(i * 100)));
    }
    const QString path = writeSerFile(dir.path(), "quiet.ser", spec);
    QObject context;
    Session session(&context, QDir(dir.path()).filePath("events"), {});
    session.setDetectionSettings({6, 8, 400, false});
    const BlipSettings settings{0, 0, 3, 100, 100};
    QVERIFY(!session.requestBlip(settings));
    session.setSource(std::make_unique<RecordingSource>(fsPath(path)));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QVERIFY(session.requestBlip(settings));
    FramePtr observed;
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        if (!observed || !observed->blip)
        {
            observed = session.takePreview().frame;
        }
        return observed && observed->blip.has_value();
    })(), 1000);
    QVERIFY(session.blipBusy());
    session.stop();
    QVERIFY(!session.blipBusy());
    QVERIFY(!session.requestBlip(settings));
    QTRY_VERIFY_WITH_TIMEOUT(session.finishingWork().isEmpty(), 5000);
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    observed.reset();
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        if (!observed)
        {
            observed = session.takePreview().frame;
        }
        return observed != nullptr;
    })(), 1000);
    QVERIFY(observed);
    QVERIFY(!observed->blip);
    QCOMPARE(observed->data[0], uint8_t{10});
    session.stop();
}

// ------------------------------------------------------------ EventCapture

void EventCaptureTest::oneClipPerFlash()
{
    std::vector<EventClip> clips;
    int candidates = 0;
    auto capture = twoFrameCapture(50, [&candidates] { ++candidates; }, [&clips](EventClip clip) {
        clips.push_back(std::move(clip));
    });

    uint64_t index = 0;
    runFlash(capture, index, kPostEventFrames - 1);
    QVERIFY(clips.empty());
    feed(capture, index, 1, false);

    QCOMPARE(candidates, 1);
    QCOMPARE(clips.size(), static_cast<size_t>(1));
    const EventClip& clip = clips[0];
    QCOMPARE(clip.triggers.size(), static_cast<size_t>(1));
    QCOMPARE(clip.triggers[0].onsetFrameIndex, static_cast<uint64_t>(4));
    QCOMPARE(clip.triggers[0].triggerFrameIndex, static_cast<uint64_t>(5));
    QVERIFY(!clip.triggers[0].continuesPreviousClip);
    QVERIFY(clip.triggers[0].brightPixelCount >= DetectionSettings{}.minPixels);
    QCOMPARE(clip.triggers.front().settings.sigma, 6.0);
    QCOMPARE(clip.triggers.front().settings.minPixels, DetectionSettings{}.minPixels);

    // Frames 0-4 come before the trigger frame. After it: the third flash
    // frame, then the quiet tail.
    QCOMPARE(clip.framesBefore, 5);
    QCOMPARE(clip.framesAfter, 1 + kPostEventFrames);
    QCOMPARE(clip.frames.size(), static_cast<size_t>(5 + 1 + 1 + kPostEventFrames));
    for (size_t i = 0; i < clip.frames.size(); ++i)
    {
        QCOMPARE(clip.frames[i]->frameIndex, static_cast<uint64_t>(i));
    }
}

void EventCaptureTest::secondFlashJoinsTheOpenClip()
{
    std::vector<EventClip> clips;
    int candidates = 0;
    auto capture = twoFrameCapture(100, [&candidates] { ++candidates; }, [&clips](EventClip clip) {
        clips.push_back(std::move(clip));
    });

    // First flash: onset 4, trigger 5, last flash frame 6.
    // Second flash ten frames later: onset 14, trigger 15, last flash frame 16.
    uint64_t index = 0;
    feed(capture, index, 4, false);
    feed(capture, index, 3, true);
    feed(capture, index, 7, false);
    feed(capture, index, 3, true);

    // The tail is counted from the end of the second flash.
    feed(capture, index, kPostEventFrames - 1, false);
    QVERIFY(clips.empty());
    feed(capture, index, 1, false);

    QCOMPARE(candidates, 2);
    QCOMPARE(clips.size(), static_cast<size_t>(1));
    const EventClip& clip = clips[0];
    QCOMPARE(clip.triggers.size(), static_cast<size_t>(2));
    QCOMPARE(clip.triggers[0].onsetFrameIndex, static_cast<uint64_t>(4));
    QCOMPARE(clip.triggers[0].triggerFrameIndex, static_cast<uint64_t>(5));
    QCOMPARE(clip.triggers[1].onsetFrameIndex, static_cast<uint64_t>(14));
    QCOMPARE(clip.triggers[1].triggerFrameIndex, static_cast<uint64_t>(15));

    const uint64_t lastIndex = 16 + kPostEventFrames;
    QCOMPARE(clip.frames.back()->frameIndex, lastIndex);
    QCOMPARE(clip.framesAfter, static_cast<int>(lastIndex - 5));
    QCOMPARE(clip.frames.size(), static_cast<size_t>(lastIndex + 1));
}

void EventCaptureTest::flashWhilePreviousClipWaitsStartsNewClip()
{
    // The clips collected here stand for clips waiting in the writer's queue.
    std::vector<EventClip> clips;
    auto capture = twoFrameCapture(50, [] {}, [&clips](EventClip clip) {
        clips.push_back(std::move(clip));
    });

    uint64_t index = 0;
    runFlash(capture, index, kPostEventFrames);
    QCOMPARE(clips.size(), static_cast<size_t>(1));

    // Nothing has been "written". A second flash is still detected and kept.
    runFlash(capture, index, kPostEventFrames);
    QCOMPARE(clips.size(), static_cast<size_t>(2));
    QVERIFY(clips[1].triggers[0].triggerFrameIndex > clips[0].triggers[0].triggerFrameIndex);

    // The second clip's history overlaps the first clip's tail. The frames
    // they have in common are the same objects, not copies.
    int shared = 0;
    for (const FramePtr& first : clips[0].frames)
    {
        for (const FramePtr& second : clips[1].frames)
        {
            if (first->frameIndex == second->frameIndex)
            {
                QVERIFY(first.get() == second.get());
                ++shared;
            }
        }
    }
    QVERIFY(shared > 0);
}

void EventCaptureTest::endlessTriggerSplitsAtTheCap()
{
    std::vector<EventClip> clips;
    int candidates = 0;
    auto capture = twoFrameCapture(50, [&candidates] { ++candidates; }, [&clips](EventClip clip) {
        clips.push_back(std::move(clip));
    });

    // The flash never ends: onset 4, trigger 5, and every later frame fires.
    uint64_t index = 0;
    feed(capture, index, 4, false);
    feed(capture, index, 2, true);
    feed(capture, index, kMaxPostEventFrames - 1, true);
    QVERIFY(clips.empty());

    feed(capture, index, 1, true);
    QCOMPARE(clips.size(), static_cast<size_t>(1));
    QCOMPARE(clips[0].framesAfter, kMaxPostEventFrames);
    QCOMPARE(clips[0].frames.back()->frameIndex, static_cast<uint64_t>(5 + kMaxPostEventFrames));

    // A new clip started at once and carries on. It is not a new candidate.
    feed(capture, index, 10, true);
    capture.finishPartial();
    QCOMPARE(clips.size(), static_cast<size_t>(2));
    QCOMPARE(candidates, 1);

    const EventClip& next = clips[1];
    QCOMPARE(next.triggers.size(), static_cast<size_t>(1));
    QVERIFY(next.triggers[0].continuesPreviousClip);
    QCOMPARE(next.triggers[0].onsetFrameIndex, static_cast<uint64_t>(4));
    QCOMPARE(next.triggers[0].triggerFrameIndex, static_cast<uint64_t>(5 + kMaxPostEventFrames));
    QCOMPARE(next.framesAfter, 10);

    // Its history is the ring at that moment, so it overlaps the first clip.
    QVERIFY(next.frames.front()->frameIndex < clips[0].frames.back()->frameIndex);
}

// Feature-92: flashes every 20 frames keep one Moon clip open until one falls
// on the frame that fills it. That flash is the next clip's own first trigger,
// with the frames after it, and is not written twice.
void EventCaptureTest::aFlashOnTheFrameThatFillsAClipStartsTheNext()
{
    std::vector<EventClip> clips;
    int candidates = 0;
    auto capture = twoFrameCapture(50, [&candidates] { ++candidates; }, [&clips](EventClip clip) {
        clips.push_back(std::move(clip));
    });
    // Onsets at 4 + 20 k, triggers at 5 + 20 k: the 16th at 305, the frame
    // that is kMaxPostEventFrames after the first trigger.
    uint64_t index = 0;
    feed(capture, index, 4, false);
    for (int k = 0; k < 16; ++k)
    {
        feed(capture, index, 3, true);
        feed(capture, index, 17, false);
    }
    QCOMPARE(clips.size(), size_t{1});
    capture.finishPartial();
    QCOMPARE(clips.size(), size_t{2});
    QCOMPARE(candidates, 16);

    const EventClip& full = clips[0];
    QCOMPARE(full.endReason, std::string("maximum post-event interval"));
    QCOMPARE(full.triggers.size(), size_t{15});
    QCOMPARE(full.triggers.back().triggerFrameIndex, uint64_t{285});
    QCOMPARE(full.frames.back()->frameIndex, uint64_t{304});

    const EventClip& next = clips[1];
    QCOMPARE(next.triggers.size(), size_t{1});
    QVERIFY(!next.triggers[0].continuesPreviousClip);
    QCOMPARE(next.triggers[0].triggerFrameIndex, uint64_t{305});
    QVERIFY(next.framesBefore > 0);
    QCOMPARE(next.frames.back()->frameIndex, uint64_t{323});
}

void EventCaptureTest::partialClipOnStop()
{
    std::vector<EventClip> clips;
    auto capture = twoFrameCapture(50, [] {}, [&clips](EventClip clip) {
        clips.push_back(std::move(clip));
    });

    uint64_t index = 0;
    // The third flash frame plus 9 quiet frames is a 10-frame tail.
    runFlash(capture, index, 9);
    QVERIFY(clips.empty());
    capture.finishPartial();

    QCOMPARE(clips.size(), static_cast<size_t>(1));
    QCOMPARE(clips[0].framesAfter, 10);
    QCOMPARE(clips[0].triggers[0].triggerFrameIndex, static_cast<uint64_t>(5));
}

void EventCaptureTest::stopWhileIdleSavesNothing()
{
    std::vector<EventClip> clips;
    auto capture = twoFrameCapture(50, [] {}, [&clips](EventClip clip) {
        clips.push_back(std::move(clip));
    });

    uint64_t index = 0;
    feed(capture, index, 3, false);
    capture.finishPartial();
    QVERIFY(clips.empty());
}

// Feature-95: the end of a group watch asks which clips had begun, and waits
// until each has been written.
void EventCaptureTest::clipsAreCountedFromTheirBeginning()
{
    QTemporaryDir root;
    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 512 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    auto capture = twoFrameCapture(50, [] {}, [&writer](EventClip clip) { writer.submit(std::move(clip)); });
    QCOMPARE(capture.clipsBegun(), uint64_t{0});
    uint64_t index = 0;
    for (uint64_t number = 1; number <= 2; ++number)
    {
        runFlash(capture, index, kPostEventFrames - 1);
        QCOMPARE(capture.clipsBegun(), number);
        QCOMPARE(capture.openClip(), number);
        feed(capture, index, 1, false);
        QCOMPARE(capture.openClip(), uint64_t{0});
        // The result can already be on its way here, so nothing pending means
        // that it arrives in the next turn.
        QTRY_VERIFY_WITH_TIMEOUT(writer.pendingClip(number).isEmpty(), 30000);
        QCoreApplication::processEvents();
        QCOMPARE(results.size(), static_cast<size_t>(number));
        QCOMPARE(results.back().clipNumber, number);
        // A clip begun after the end is not waited for.
        QVERIFY(writer.pendingClip(number - 1).isEmpty());
    }
}

// ------------------------------------------------------------- EventWriter

void EventWriterTest::writesMetadataAndCandidateLog()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    const system_clock::time_point triggerTime = testTime(6);
    QVERIFY(utcText(triggerTime).endsWith(QLatin1Char('Z')));

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.submit(smallClip(triggerTime));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 10000);

    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));
    QVERIFY(!results[0].recordFailed);
    QCOMPARE(QDir(results[0].folder).dirName(), utcStamp(triggerTime));

    const QString text = readText(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.contains("triggers: 1\n"));
    QVERIFY(text.contains("trigger: onset_frame_index=4 trigger_frame_index=5 bright_pixel_count=200 "));
    // Feature-79: a Moon flash trigger carries its spot checks; with one
    // frame before it, too few to measure.
    QVERIFY2(text.contains("trigger_time=" + utcText(triggerTime) + " spot_label=none spots_on_frame=1 "
        "pixel_fired_before=0 spot_facts=\"not measured: "), qPrintable(text));
    QVERIFY(text.contains("detector: per-pixel sigma / compact patch\n"));
    QVERIFY(text.contains("min_pixels=8 max_pixels=400"));
    QVERIFY(text.contains("frames_before: 1\n"));
    QVERIFY(text.contains("0000 4 " + utcText(triggerTime - milliseconds{33}) + " ser_utc_ticks="));
    QVERIFY(text.contains("0001 5 " + utcText(triggerTime) + " ser_utc_ticks="));
    QVERIFY(text.trimmed().endsWith("complete: yes"));
    const QDir output(results[0].folder);
    QCOMPARE(output.entryList(QStringList() << "*.png").size(), qsizetype{5});
    QVERIFY(output.exists("comparison-5.png"));

    const QStringList lines = candidateLines(root.path());
    QCOMPARE(lines.size(), static_cast<qsizetype>(1));
    QVERIFY(lines[0].startsWith(utcText(triggerTime) + " onset_frame_index=4 trigger_frame_index=5 "));
    QVERIFY(lines[0].contains("sigma=6 min_pixels=8 max_pixels=400"));
    QVERIFY(lines[0].endsWith("clip=" + utcStamp(triggerTime)));
    const QStringList journal = readText(QDir(root.path()).filePath("candidates.txt")).split('\n', Qt::SkipEmptyParts);
    QCOMPARE(journal.size(), qsizetype{2});
    QVERIFY(journal[0].contains(" candidate_pending "));
    const QString recordId = journal[0].section("record_id=", 1);
    QVERIFY(!recordId.isEmpty());
    QVERIFY(journal[1].contains("record_id=" + recordId + " "));
}

void EventWriterTest::serRoundTripIsExact()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    // Every 8-bit value, in an image whose width is not a multiple of four.
    const int width = 17;
    const int height = 16;
    BudgetVector<uint8_t> pixels(static_cast<size_t>(width * height));
    for (size_t i = 0; i < pixels.size(); ++i)
    {
        pixels[i] = static_cast<uint8_t>((i * 7) % 256);
    }

    EventClip clip;
    clip.triggers.push_back(ClipTrigger{0, 0, testTime(100), 0, false});
    clip.frames.push_back(smallFrame(0, testTime(100), pixels, width, height));

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.submit(std::move(clip));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 10000);
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));

    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(QDir(results[0].folder).filePath("event.ser")), 30, error), error.c_str());
    Frame saved;
    saved.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(0, saved, error), error.c_str());
    QCOMPARE(saved.width, width);
    QCOMPARE(saved.height, height);
    QCOMPARE(saved.data, pixels);
    QVERIFY(reader.frameTime(0) == testTime(100));
}

void EventWriterTest::clipBeyondQueueLimitIsLoggedNotSaved()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    QObject context;
    std::vector<ClipWriteResult> results;
    // Room for one waiting frame. The clip has two.
    EventWriter writer(&context, root.path(), 1, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });

    EventClip clip = smallClip(testTime(200));
    const FramePtr watched = clip.frames[0];
    writer.submit(std::move(clip));

    // The frames were dropped at once, before the writer thread did anything.
    QCOMPARE(watched.use_count(), 1L);

    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 10000);
    QVERIFY(results[0].folder.isEmpty());
    QCOMPARE(results[0].notSaved, QString("writer busy"));
    QVERIFY(!results[0].recordFailed);

    QVERIFY(clipFolders(root.path()).isEmpty());
    const QStringList lines = candidateLines(root.path());
    QCOMPARE(lines.size(), static_cast<qsizetype>(1));
    QVERIFY(lines[0].startsWith(utcText(testTime(200))));
    QVERIFY(lines[0].endsWith("not_saved=writer busy"));
}

void EventWriterTest::badClipDoesNotStopTheWriter()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });

    // A 2x2 frame that holds three bytes cannot be written.
    EventClip bad = smallClip(testTime(300));
    bad.frames[1] = smallFrame(5, testTime(300), {1, 2, 3});
    writer.submit(std::move(bad));
    writer.submit(smallClip(testTime(400)));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(2), 10000);

    QVERIFY(results[0].folder.isEmpty());
    QVERIFY(results[0].notSaved.contains("holds 3 bytes"));
    QVERIFY(!results[0].recordFailed);

    QVERIFY2(results[1].notSaved.isEmpty(), qPrintable(results[1].notSaved));
    QCOMPARE(QDir(results[1].folder).dirName(), utcStamp(testTime(400)));
    QVERIFY(readText(QDir(results[1].folder).filePath("event.txt")).trimmed().endsWith("complete: yes"));

    // The failed clip left a folder without the completion marker.
    const QString partial = readText(QDir(root.path()).filePath(utcStamp(testTime(300)) + "/event.txt"));
    QVERIFY(!partial.isEmpty());
    QVERIFY(!partial.contains("complete: yes"));

    const QStringList lines = candidateLines(root.path());
    QCOMPARE(lines.size(), static_cast<qsizetype>(2));
    QVERIFY(lines[0].contains("not_saved="));
    QVERIFY(lines[0].contains("holds 3 bytes"));
    QVERIFY(lines[1].endsWith("clip=" + utcStamp(testTime(400))));
}

void EventWriterTest::sameTriggerTimeGetsTwoFolders()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.submit(smallClip(testTime(500)));
    writer.submit(smallClip(testTime(500)));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(2), 10000);

    QCOMPARE(QDir(results[0].folder).dirName(), utcStamp(testTime(500)));
    QCOMPARE(QDir(results[1].folder).dirName(), utcStamp(testTime(500)) + "-2");
    QCOMPARE(clipFolders(root.path()).size(), static_cast<qsizetype>(2));
    for (const ClipWriteResult& result : results)
    {
        QVERIFY(readText(QDir(result.folder).filePath("event.txt")).trimmed().endsWith("complete: yes"));
    }
}

void EventWriterTest::unwritableRootIsARecordFailure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // The output root lies under a file, so nothing can be created there.
    const QString blocker = QDir(dir.path()).filePath("blocker");
    QFile file(blocker);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, blocker + "/events", 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.submit(smallClip(testTime(600)));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 10000);

    QVERIFY(results[0].folder.isEmpty());
    QVERIFY(!results[0].notSaved.isEmpty());
    QVERIFY(results[0].recordFailed);
}

void EventWriterTest::submitAfterShutdownIsRefused()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.shutdown();

    EventClip clip = smallClip(testTime(700));
    const FramePtr watched = clip.frames[0];
    writer.submit(std::move(clip));
    QCOMPARE(watched.use_count(), 1L);

    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 10000);
    QVERIFY(results[0].folder.isEmpty());
    QVERIFY(results[0].recordFailed);
    QVERIFY(clipFolders(root.path()).isEmpty());
}

void EventWriterTest::captureToWriterEndToEnd()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 512 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    auto capture = twoFrameCapture(50, [] {}, [&writer](EventClip clip) {
        writer.submit(std::move(clip));
    });

    // Two flashes far enough apart to make two clips, the second while the
    // first may still be with the writer.
    uint64_t index = 0;
    runFlash(capture, index, kPostEventFrames);
    runFlash(capture, index, kPostEventFrames);
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(2), 30000);

    for (const ClipWriteResult& result : results)
    {
        QVERIFY2(result.notSaved.isEmpty(), qPrintable(result.notSaved));
        QVERIFY(readText(QDir(result.folder).filePath("event.txt")).trimmed().endsWith("complete: yes"));
    }
    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(QDir(results[0].folder).filePath("event.ser")), 30, error), error.c_str());
    QCOMPARE(reader.frameCount(), 5 + 1 + 1 + kPostEventFrames);
    QCOMPARE(QDir(results[0].folder).entryList(QStringList() << "*.png").size(), qsizetype{5});
    QCOMPARE(QDir(results[0].folder).entryList(QStringList() << "comparison-*.png").size(), qsizetype{1});
    QCOMPARE(candidateLines(root.path()).size(), static_cast<qsizetype>(2));
}

// Feature-7's item 9 for Mono16: values above 255, with the low bits set,
// come back from SER exactly.
void EventWriterTest::mono16SerRoundTripIsExact()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    const int width = 17;
    const int height = 16;
    std::vector<uint16_t> samples(static_cast<size_t>(width * height));
    for (size_t i = 0; i < samples.size(); ++i)
    {
        samples[i] = static_cast<uint16_t>((i * 241 + 3) % 65536);
    }

    auto frame = std::make_shared<Frame>();
    frame->width = width;
    frame->height = height;
    frame->format = PixelFormat::Mono16;
    frame->significantBits = 16;
    frame->timestamp = testTime(150);
    frame->data = littleEndianSamples(samples);

    EventClip clip;
    clip.triggers.push_back(ClipTrigger{0, 0, testTime(150), 0, false});
    clip.frames.push_back(frame);

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.submit(std::move(clip));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 10000);
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));

    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(fsPath(QDir(results[0].folder).filePath("event.ser")), 30, error), error.c_str());
    Frame saved;
    saved.data.resize(reader.frameBytes());
    QVERIFY2(reader.readFrame(0, saved, error), error.c_str());
    QVERIFY(saved.format == PixelFormat::Mono16);
    QCOMPARE(saved.width, width);
    QCOMPARE(saved.height, height);
    QCOMPARE(saved.data, littleEndianSamples(samples));
    QVERIFY(reader.frameTime(0) == testTime(150));
}

void EventWriterTest::eventTxtDescribesTheStream()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    auto mono16 = [](uint64_t index, system_clock::time_point time) {
        auto frame = std::make_shared<Frame>();
        frame->width = 2;
        frame->height = 2;
        frame->format = PixelFormat::Mono16;
        frame->significantBits = 12;
        frame->alignment = BitAlignment::High;
        frame->frameIndex = index;
        frame->timestamp = time;
        frame->data = littleEndianSamples({0x0010, 0x0020, 0xFFF0, 0x1230});
        return FramePtr(frame);
    };

    EventClip played;
    played.triggers.push_back(ClipTrigger{4, 5, testTime(800), 200, false});
    played.frames = {mono16(4, testTime(767)), mono16(5, testTime(800))};
    played.stream.source = "D:/space/Moon 1.ser";
    played.stream.exposure = "8.088ms";
    played.stream.gain = "510";
    played.stream.frameRate = "not stored in SER files";
    played.stream.frameTime = "UTC from the file's trailer";
    played.stream.frameIndex = "the position in the file, from 0";
    played.stream.conversion = "none";
    played.stream.playback = "whole file once, frames 0 to 9";

    // A live source has no playback line.
    EventClip live = smallClip(testTime(850));
    live.stream.source = "synthetic";

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.submit(std::move(played));
    writer.submit(std::move(live));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(2), 10000);
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));

    const QString text = readText(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.startsWith("software: SeleneWatch "));
    QVERIFY(text.contains("source: D:/space/Moon 1.ser\n"));
    QVERIFY(text.contains("camera: unknown\n"));
    QVERIFY(text.contains("exposure: 8.088ms\n"));
    QVERIFY(text.contains("gain: 510\n"));
    QVERIFY(text.contains("frame_rate: not stored in SER files\n"));
    QVERIFY(text.contains("conversion: none\n"));
    QVERIFY(text.contains("frame_time: UTC from the file's trailer\n"));
    QVERIFY(text.contains("frame_index: the position in the file, from 0\n"));
    QVERIFY(text.contains("playback: whole file once, frames 0 to 9\n"));
    QVERIFY(text.contains("frame_size: 2x2\n"));
    QVERIFY(text.contains("pixel_format: Mono16\n"));
    QVERIFY(text.contains("significant_bits: 12\n"));
    QVERIFY(text.contains("bit_alignment: high\n"));
    QVERIFY(text.contains("bayer_pattern: none\n"));
    QVERIFY(text.trimmed().endsWith("complete: yes"));

    const QString liveText = readText(QDir(results[1].folder).filePath("event.txt"));
    QVERIFY(liveText.contains("source: synthetic\n"));
    QVERIFY(!liveText.contains("playback:"));
    QVERIFY(liveText.contains("pixel_format: Mono8\n"));
}

void EventWriterTest::sessionStartLineNamesTheSource()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    StreamInfo recording;
    recording.source = "C:/data/Moon 2015.ser";
    recording.camera = "Chameleon";
    recording.playback = "loop over frames 0 to 3 of 10";

    StreamInfo synthetic;
    synthetic.source = "synthetic";

    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&results](const ClipWriteResult& result) {
        results.push_back(result);
    });
    writer.logSessionStart(recording);
    writer.submit(smallClip(testTime(900)));
    writer.logSessionStart(synthetic);

    // Only the clip is reported. A session_start line is reported only when
    // it cannot be written.
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), static_cast<size_t>(1), 10000);
    writer.shutdown();
    QCOMPARE(results.size(), static_cast<size_t>(1));

    const QStringList lines = candidateLines(root.path());
    QCOMPARE(lines.size(), static_cast<qsizetype>(3));
    // Feature-14: the site and the clock check come before the source.
    QVERIFY2(lines[0].contains(
        " session_start camera=\"Chameleon\" playback=\"loop over frames 0 to 3 of 10\" observer=\"not entered\" site=\"not entered\""),
        qPrintable(lines[0]));
    QVERIFY2(lines[0].endsWith(" clock_check=\"not made\" source=\"C:/data/Moon 2015.ser\""), qPrintable(lines[0]));
    QVERIFY(lines[1].startsWith(utcText(testTime(900)) + " onset_frame_index=4 "));
    QVERIFY2(lines[2].contains(" session_start camera=\"unknown\" observer=") && lines[2].endsWith(" source=\"synthetic\""),
        qPrintable(lines[2]));
}

void EventWriterTest::blipMetadataSurvivesAPartialClipAndRefusal()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    EventClip clip = smallClip(testTime(900));
    auto first = std::make_shared<Frame>(*clip.frames[0]);
    first->blip = BlipMark{{1, 0, 2.5, 80.5, 3}, 3, 2}; // First injected frame is outside this clip.
    first->syntheticFlash = true;
    clip.frames[0] = first;
    auto second = std::make_shared<Frame>(*clip.frames[1]);
    second->blip = BlipMark{{0, 1, 4, 90, 1}, 5, 1};
    clip.frames[1] = second;
    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, root.path(), 128 * 1024 * 1024, [&](const ClipWriteResult& result) { results.push_back(result); });
    writer.submit(clip);
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 10000);
    QVERIFY(results[0].notSaved.isEmpty());
    const QString text = readText(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.contains("contains_test_signal: yes\n"));
    QVERIFY(text.contains("blip: first_frame_index=3 centre_x=1 centre_y=0 fwhm_px=2.5 amplitude_adu=80.5 duration_frames=3\n"));
    QVERIFY(text.contains("blip: first_frame_index=5 centre_x=0 centre_y=1 fwhm_px=4 amplitude_adu=90 duration_frames=1\n"));
    QVERIFY(text.contains(" test_blip=3 blip_frame=2 synthetic_flash\n"));
    QVERIFY(text.contains(" test_blip=5 blip_frame=1\n"));
    QVERIFY(candidateLines(root.path()).back().contains("contains_test_signal=yes"));

    const QString refusedRoot = QDir(root.path()).filePath("refused");
    EventWriter refused(&context, refusedRoot, 1, [&](const ClipWriteResult& result) { results.push_back(result); });
    refused.submit(std::move(clip));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{2}, 10000);
    QCOMPARE(results[1].notSaved, QString("writer busy"));
    QVERIFY(candidateLines(refusedRoot).back().contains("contains_test_signal=yes"));
    QVERIFY(candidateLines(refusedRoot).back().endsWith("not_saved=writer busy"));
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    int status = 0;
    {
        FramePoolTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        RowBandsTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        RingBufferTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        LatestFrameSlotTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        FlashDetectorTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        PreviewImageTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        BlipInjectorTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        SerReaderTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        AviReaderTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        RecordingSourceTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        EventCaptureTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        EventWriterTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    {
        SessionTest tests;
        status |= QTest::qExec(&tests, argc, argv);
    }
    return status;
}

#include "core_tests.moc"
