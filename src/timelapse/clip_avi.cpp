#include "timelapse/clip_avi.h"

#include "selenewatch_version.h"

#include "recording/metadata_text.h"
#include "recording/ser_reader.h"
#include "timelapse/stack_processor.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>
#include <QtCore/QTextStream>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace {

constexpr double kFallbackFps = 30.0;
constexpr double kGapIntervals = 1.5;

double secondsBetween(const SerReader& reader, int from, int to)
{
    return std::chrono::duration<double>(reader.frameTime(to) - reader.frameTime(from)).count();
}

// The mean rate of the chosen frames, else of the whole recording.
double meanRate(const SerReader& reader, int first, int last)
{
    for (const auto& [from, to] : {std::pair{first, last}, std::pair{0, reader.frameCount() - 1}})
    {
        const double seconds = to > from ? secondsBetween(reader, from, to) : 0.0;
        if (seconds > 0.0) return (to - from) / seconds;
    }
    return kFallbackFps;
}

// SER times are in units of 100 ns.
QString preciseUtc(std::chrono::system_clock::time_point time)
{
    const auto second = std::chrono::floor<std::chrono::seconds>(time);
    const auto fraction = std::chrono::duration_cast<std::chrono::nanoseconds>(time - second).count() / 100;
    return utcDateTime(second).toString("yyyy-MM-ddTHH:mm:ss") + QString(".%1Z").arg(fraction, 7, 10, QChar('0'));
}

QByteArray timesCsv(const SerReader& reader, const QString& serPath, ClipAviExportResult& result)
{
    const ClipAviPlan& plan = result.plan;
    std::vector<double> intervals;
    for (int frame = plan.firstFrame + 1; frame <= plan.lastFrame; ++frame)
        intervals.push_back(secondsBetween(reader, frame - 1, frame));
    double gapSeconds = 0.0;
    if (!intervals.empty())
    {
        std::vector<double> sorted = intervals;
        const auto middle = sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() / 2);
        std::nth_element(sorted.begin(), middle, sorted.end());
        gapSeconds = kGapIntervals * *middle;
    }
    const auto isGap = [&](double interval) { return gapSeconds > 0.0 && interval > gapSeconds; };
    result.gaps = static_cast<int>(std::count_if(intervals.begin(), intervals.end(), isGap));

    const QString times = reader.hasFrameTimes()
        ? (reader.hasAbsoluteTime() ? "UTC of each frame, from the SER"
                                    : "capture UTC unknown; relative times from the SER")
        : "nominal, counted at the frame rate; the SER has no frame times";
    QByteArray bytes;
    QTextStream out(&bytes);
    out << "# software: SeleneWatch " << SELENEWATCH_VERSION << "\n";
    if (reader.isTestData()) out << "# TEST DATA: the SER is marked as a test recording\n";
    out << "# source: " << QFileInfo(serPath).fileName() << "\n"
        << "# avi: " << QFileInfo(result.aviPath).fileName() << "\n"
        << "# ser_frames: " << plan.firstFrame + 1 << "-" << plan.lastFrame + 1 << " of " << reader.frameCount() << "\n"
        << "# pixels: " << plan.conversion << "\n"
        << "# avi_format: " << (plan.pixels == AviWriter::Pixels::Grey8 ? "8-bit grey" : "24-bit")
        << (plan.pixels == AviWriter::Pixels::GreyAsRgb24 ? ", each grey value stored three times" : "") << "\n"
        << "# avi_frame_rate: " << QString::number(plan.framesPerSecond, 'f', 5) << "\n"
        << "# times: " << times << "\n"
        << "# gaps: " << result.gaps << " intervals longer than " << kGapIntervals << " times the median\n"
        << "avi_frame,ser_frame,utc,seconds_from_first,interval_seconds,gap\n";
    for (int frame = plan.firstFrame; frame <= plan.lastFrame; ++frame)
    {
        const int position = frame - plan.firstFrame;
        out << position + 1 << "," << frame + 1 << ","
            << (reader.hasAbsoluteTime() ? preciseUtc(reader.frameTime(frame)) : QString()) << ","
            << QString::number(secondsBetween(reader, plan.firstFrame, frame), 'f', 7) << ",";
        if (position > 0)
        {
            const double interval = intervals[static_cast<size_t>(position - 1)];
            out << QString::number(interval, 'f', 7) << "," << (isGap(interval) ? "yes" : "");
        }
        else out << ",";
        out << "\n";
    }
    out.flush();
    return bytes;
}

} // namespace

QString clipAviTimesPath(const QString& aviPath)
{
    const QFileInfo info(aviPath);
    return info.dir().filePath(info.completeBaseName() + "_times.csv");
}

bool planClipAvi(const SerReader& reader, const Frame& layout,
    const ClipAviExportOptions& options, ClipAviPlan& plan, QString& error)
{
    plan = {};
    plan.firstFrame = options.startFrame;
    plan.lastFrame = options.endFrame < 0 ? reader.frameCount() - 1 : options.endFrame;
    if (plan.firstFrame < 0 || plan.lastFrame < plan.firstFrame || plan.lastFrame >= reader.frameCount())
    {
        error = "The selected frame range is outside the recording.";
        return false;
    }
    const bool deep = layout.format == PixelFormat::Mono16;
    if (deep && !(options.blackLevel >= 0.0 && options.whiteLevel <= 1.0 && options.blackLevel < options.whiteLevel))
    {
        error = "The white level must be above the black level.";
        return false;
    }
    const bool toColour = isRawBayer(layout) && !options.rawMosaic;
    const bool colour = toColour || layout.format == PixelFormat::RGB888;
    plan.pixels = colour ? AviWriter::Pixels::Rgb888
        : options.compactGrey ? AviWriter::Pixels::Grey8 : AviWriter::Pixels::GreyAsRgb24;
    plan.identical = !deep && !toColour;

    if (plan.identical) plan.conversion = "identical to the SER";
    if (toColour) plan.conversion = QString("colour calculated from the %1 mosaic").arg(bayerPatternName(layout.bayer));
    if (deep)
    {
        if (toColour) plan.conversion += "; ";
        plan.conversion += QString("reduced from %1 to 8 bits, the same for every frame").arg(layout.significantBits);
        if (options.blackLevel > 0.0 || options.whiteLevel < 1.0)
            plan.conversion += QString(" (levels %1 to %2 of the range; values outside are clipped)")
                .arg(options.blackLevel, 0, 'f', 4).arg(options.whiteLevel, 0, 'f', 4);
    }
    if (isRawBayer(layout) && options.rawMosaic)
        plan.conversion += QString("; raw %1 mosaic shown as grey").arg(bayerPatternName(layout.bayer));

    plan.framesPerSecond = meanRate(reader, plan.firstFrame, plan.lastFrame);
    plan.bytes = AviWriter::estimatedBytes(QSize(layout.width, layout.height), plan.pixels,
        static_cast<uint64_t>(plan.frames()));
    return true;
}

bool exportSerClipAvi(const QString& serPath, const QString& aviPath,
    const ClipAviExportOptions& options, ClipAviExportResult& result,
    const std::function<void(int done, int total)>& progress, const std::atomic<bool>* cancel)
{
    result = {};
    const auto fail = [&result](const QString& why) {
        result.error = why;
        return false;
    };
    const QFileInfo source(serPath);
    const QFileInfo target(aviPath);
    if (target.suffix().compare("avi", Qt::CaseInsensitive) != 0) return fail("The AVI needs a name ending in .avi.");
    result.aviPath = target.absoluteFilePath();
    result.timesPath = clipAviTimesPath(result.aviPath);

    SerReader reader;
    std::string readError;
    if (!reader.open(std::filesystem::path(source.absoluteFilePath().toStdWString()), kFallbackFps, readError))
        return fail(QString::fromStdString(readError));
    Frame frame;
    frame.data.resize(reader.frameBytes());
    if (!reader.readFrame(std::clamp(options.startFrame, 0, reader.frameCount() - 1), frame, readError))
        return fail(QString::fromStdString(readError));
    QString error;
    if (!planClipAvi(reader, frame, options, result.plan, error)) return fail(error);
    const ClipAviPlan& plan = result.plan;

    const std::optional<uint64_t> free = freeBytesAt(target.absolutePath());
    if (free && *free < plan.bytes)
        return fail(QString("The AVI needs about %1 MB, but the disk has %2 MB free.")
            .arg(plan.bytes / 1'000'000 + 1).arg(*free / 1'000'000));

    // QSaveFile keeps the file under a temporary name until commit.
    QSaveFile file(result.aviPath);
    if (!file.open(QIODevice::WriteOnly)) return fail("Could not create the AVI: " + file.errorString());
    AviWriter writer(file);
    QByteArray software = "SeleneWatch " SELENEWATCH_VERSION;
    if (reader.isTestData()) software += " TEST DATA";
    if (!writer.start(QSize(frame.width, frame.height), plan.pixels, plan.framesPerSecond, software, error))
        return fail(error);

    // Neutral settings: only the levels, no curve.
    VideoToneSettings linear;
    linear.stretchCurve = StretchCurve::Gamma;
    linear.gamma = 1.0;
    linear.blackLevel = frame.format == PixelFormat::Mono16 ? options.blackLevel : 0.0;
    linear.whiteLevel = frame.format == PixelFormat::Mono16 ? options.whiteLevel : 1.0;
    std::vector<uint8_t> packed;
    for (int index = plan.firstFrame; index <= plan.lastFrame; ++index)
    {
        if (cancel && cancel->load())
        {
            result.cancelled = true;
            return fail("The export was cancelled.");
        }
        if (!reader.readFrame(index, frame, readError)) return fail(QString::fromStdString(readError));
        std::span<const uint8_t> pixels(frame.data.data(), frame.data.size());
        if (!plan.identical)
        {
            if (options.rawMosaic) frame.bayer = BayerPattern::None;
            const QImage image = toneMapFrameToImage(frame, linear);
            if (image.isNull()) return fail(QString("Frame %1 could not be converted.").arg(index + 1));
            const size_t row = static_cast<size_t>(image.width()) * (plan.pixels == AviWriter::Pixels::Rgb888 ? 3 : 1);
            packed.resize(row * static_cast<size_t>(image.height()));
            for (int y = 0; y < image.height(); ++y)
                std::copy_n(image.constScanLine(y), row, packed.data() + static_cast<size_t>(y) * row);
            pixels = packed;
        }
        if (!writer.append(pixels, error)) return fail(error);
        if (progress) progress(index - plan.firstFrame + 1, plan.frames());
    }
    if (!writer.finish(error)) return fail(error);

    QSaveFile times(result.timesPath);
    const QByteArray csv = timesCsv(reader, serPath, result);
    if (!times.open(QIODevice::WriteOnly) || times.write(csv) != csv.size())
        return fail("Could not write the frame times: " + times.errorString());
    if (!file.commit())
        return fail("Could not save the AVI: " + file.errorString()
            + (target.exists() ? " Is the existing file open in another program?" : ""));
    if (!times.commit())
        return fail("The AVI was saved, but its frame times could not be: " + times.errorString());
    result.ok = true;
    return true;
}
