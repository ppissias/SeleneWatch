#include "timelapse/clip_ser.h"

#include "recording/metadata_text.h"
#include "recording/ser_reader.h"
#include "recording/ser_writer.h"

#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>

#include <algorithm>
#include <filesystem>

namespace {

constexpr double kFallbackFps = 30.0;
constexpr uint64_t kSerHeaderBytes = 178;
constexpr uint64_t kSerTimeBytes = 8;

// Copies the area's rows, sample by sample unchanged. The first pixel of the
// area keeps its colour, since clipSerArea starts at a whole Bayer cell.
void copyArea(const Frame& from, const QRect& area, Frame& to)
{
    static_cast<FrameInfo&>(to) = from;
    to.width = area.width();
    to.height = area.height();
    const auto pixel = static_cast<size_t>(bytesPerPixel(from.format));
    const size_t sourceRow = static_cast<size_t>(from.width) * pixel, row = static_cast<size_t>(area.width()) * pixel;
    to.data.resize(row * static_cast<size_t>(area.height()));
    for (int y = 0; y < area.height(); ++y)
        std::copy_n(from.data.data() + static_cast<size_t>(area.top() + y) * sourceRow + static_cast<size_t>(area.left()) * pixel, row,
            to.data.data() + static_cast<size_t>(y) * row);
}

} // namespace

QRect clipSerArea(const Frame& layout, const std::optional<QRect>& crop)
{
    const QRect whole(0, 0, layout.width, layout.height);
    if (!crop) return whole;
    QRect area = crop->intersected(whole);
    if (area.isEmpty() || !isRawBayer(layout)) return area;
    area.setLeft(area.left() / 2 * 2);
    area.setTop(area.top() / 2 * 2);
    // QRect's right and bottom are the last pixel inside, which is an odd one in a whole cell.
    area.setRight(std::min(area.right() / 2 * 2 + 1, whole.right()));
    area.setBottom(std::min(area.bottom() / 2 * 2 + 1, whole.bottom()));
    return area;
}

uint64_t clipSerBytes(const Frame& layout, const QRect& area, int frames)
{
    return kSerHeaderBytes + static_cast<uint64_t>(frames) * (frameBytes(area.width(), area.height(), layout.format) + kSerTimeBytes);
}

bool exportSerClipSer(const QString& serPath, const QString& outputPath,
    const ClipSerExportOptions& options, ClipSerExportResult& result,
    const std::function<void(int done, int total)>& progress, const std::atomic<bool>* cancel)
{
    result = {};
    const auto fail = [&result](const QString& why) {
        result.error = why;
        return false;
    };
    const QFileInfo source(serPath), target(outputPath);
    if (target.suffix().compare("ser", Qt::CaseInsensitive) != 0) return fail("The copy needs a name ending in .ser.");
    if (source == target) return fail("The copy cannot replace the recording it is made from.");
    result.path = target.absoluteFilePath();

    SerReader reader;
    std::string readError;
    if (!reader.open(std::filesystem::path(source.absoluteFilePath().toStdWString()), kFallbackFps, readError))
        return fail(QString::fromStdString(readError));
    const int last = options.endFrame < 0 ? reader.frameCount() - 1 : options.endFrame;
    if (options.startFrame < 0 || last < options.startFrame || last >= reader.frameCount())
        return fail("The selected frame range is outside the recording.");
    result.frames = last - options.startFrame + 1;
    result.nominalTimes = !reader.hasFrameTimes();

    Frame frame, part;
    frame.data.resize(reader.frameBytes());
    QSaveFile file(result.path);
    SerWriter writer(file);
    QString error;
    for (int index = options.startFrame; index <= last; ++index)
    {
        if (cancel && cancel->load())
        {
            result.cancelled = true;
            return fail("The export was cancelled.");
        }
        if (!reader.readFrame(index, frame, readError)) return fail(QString::fromStdString(readError));
        frame.frameIndex = reader.frameNumber(index);
        frame.timestamp = reader.frameTime(index);
        frame.timestampKnown = reader.hasAbsoluteTime();
        if (index == options.startFrame)
        {
            result.area = clipSerArea(frame, options.crop);
            if (result.area.isEmpty()) return fail("The area is outside the picture.");
            const uint64_t bytes = clipSerBytes(frame, result.area, result.frames);
            if (const auto free = freeBytesAt(target.absolutePath()); free && *free < bytes)
                return fail(QString("The copy needs about %1 MB, but the disk has %2 MB free.")
                    .arg(bytes / 1'000'000 + 1).arg(*free / 1'000'000));
            // QSaveFile keeps the file under a temporary name until commit.
            if (!file.open(QIODevice::WriteOnly)) return fail("Could not create the copy: " + file.errorString());
        }
        copyArea(frame, result.area, part);
        // Times of an undated recording keep the origin that its file has.
        if (index == options.startFrame
            && !writer.start(part, reader.instrument(), error, reader.isTestData(), {}, part.timestamp)) return fail(error);
        if (!writer.append(part, error)) return fail(error);
        if (progress) progress(index - options.startFrame + 1, result.frames);
    }
    if (!writer.finish(error)) return fail(error);
    if (!file.commit())
        return fail("Could not save the copy: " + file.errorString()
            + (target.exists() ? " Is the existing file open in another program?" : ""));
    result.ok = true;
    return true;
}
