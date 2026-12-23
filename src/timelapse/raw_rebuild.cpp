#include "timelapse/raw_rebuild.h"

#include "recording/output_paths.h"
#include "recording/recording_reader.h"
#include "selenewatch_version.h"
#include "timelapse/fits_io.h"
#include "timelapse/stack_processor.h"
#include "timelapse/stack_registration.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>

#include <algorithm>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <vector>

namespace {

// One "stack:" line of timelapse.txt.
struct LoggedStack
{
    QString fits;
    QString rawSer; // empty or "failed": there is none
    int kept{0};
    QString opening; // the line up to its measurements, which stay true
    QString period;
};

// The part of timelapse.txt that a rebuild needs.
struct SessionLog
{
    TimelapsePreset preset{TimelapsePreset::Moon};
    bool cropKnown{false};
    std::optional<QRect> crop, lunarAnchor, lockRegion;
    std::vector<LoggedStack> stacks;
    QStringList header; // every line that is not about one stack
};

QString fieldOf(const QString& line, const QString& name)
{
    const QRegularExpression field("(?:^|\\s)" + name + "=(\"[^\"]*\"|\\S+)");
    QString value = field.match(line).captured(1);
    return value.startsWith('"') ? value.mid(1, value.size() - 2) : value;
}

std::optional<QRect> areaOf(const QString& line)
{
    const QRect area(fieldOf(line, "x").toInt(), fieldOf(line, "y").toInt(),
        fieldOf(line, "width").toInt(), fieldOf(line, "height").toInt());
    return area.isEmpty() ? std::nullopt : std::optional<QRect>(area);
}

std::optional<SessionLog> readLog(const QString& sessionDir)
{
    QFile file(QDir(sessionDir).filePath("timelapse.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return std::nullopt;
    SessionLog log;
    for (const QString& line : QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts))
    {
        if (line.startsWith("stack: "))
        {
            log.stacks.push_back({QFileInfo(fieldOf(line, "file")).fileName(), QFileInfo(fieldOf(line, "raw_ser")).fileName(),
                fieldOf(line, "kept").toInt(), line.left(line.indexOf(" quality=")), fieldOf(line, "period")});
            continue;
        }
        if (line.startsWith("preset: "))
        {
            const QString name = line.mid(8).trimmed();
            for (const auto preset : {TimelapsePreset::Moon, TimelapsePreset::Planet, TimelapsePreset::FixedCamera})
                if (name == QString(timelapsePresetName(preset))) log.preset = preset;
        }
        else if (line.startsWith("crop_roi: ")) { log.cropKnown = true; log.crop = areaOf(line); }
        else if (line.startsWith("lunar_anchor: ")) log.lunarAnchor = areaOf(line);
        else if (line.startsWith("lock_region: ")) log.lockRegion = areaOf(line);
        log.header.push_back(line);
    }
    return log;
}

bool hasRecording(const QString& sessionDir, const LoggedStack& stack)
{
    return !stack.rawSer.isEmpty() && stack.rawSer != "failed"
        && QFileInfo(QDir(sessionDir).filePath("raw/" + stack.rawSer)).isFile();
}

// Reads a burst as the capture kept it: the same crop, scored in the same area.
std::vector<RawBurstFrame> readBurst(const QString& path, const LoggedStack& stack, const SessionLog& log)
{
    std::string error;
    const auto reader = openRecordingReader(path.toStdWString(), 30, error);
    if (!reader) throw std::runtime_error("the raw recording cannot be read: " + error);
    if (reader->frameCount() != stack.kept)
        throw std::runtime_error(QString("the raw recording has %1 frames, the stack was made of %2")
                                     .arg(reader->frameCount()).arg(stack.kept).toStdString());
    const auto& quality = log.lunarAnchor ? log.lunarAnchor : log.lockRegion;
    std::vector<RawBurstFrame> burst;
    Frame frame;
    frame.data.resize(reader->frameBytes());
    for (int i = 0; i < reader->frameCount(); ++i)
    {
        if (!reader->readFrame(i, frame, error)) throw std::runtime_error("the raw recording cannot be read: " + error);
        if (log.crop && !QRect(0, 0, frame.width, frame.height).contains(*log.crop))
            throw std::runtime_error("the crop in timelapse.txt lies outside the raw frames");
        frame.frameIndex = reader->frameNumber(i);
        frame.timestamp = reader->frameTime(i);
        RawBurstFrame scored = scoreRawBurstFrame(frame, log.crop, quality);
        scored.copyPixels(frame);
        burst.push_back(std::move(scored));
    }
    std::stable_sort(burst.begin(), burst.end(), [](const auto& a, const auto& b) { return a.sharpness > b.sharpness; });
    return burst;
}

QString logText(const SessionLog& log, const QString& from, bool tiles, const RawRebuildResult& result,
    const QStringList& stackLines, const QRect& overlap)
{
    QString out = "rebuilt_from: " + QFileInfo(from).fileName() + " (raw recordings)\n";
    out += QString("rebuilt_by: SeleneWatch %1\n").arg(SELENEWATCH_VERSION);
    for (const QString& line : log.header)
    {
        if (line.startsWith("rebuilt_") || line.startsWith("burst_alignment: ") || line.startsWith("stacks_completed: ")
            || line.startsWith("common_overlap: ")) continue;
        out += line + '\n';
    }
    out += QString("burst_alignment: ") + (log.preset == TimelapsePreset::FixedCamera ? "fixed" : tiles ? "tiles" : "single shift") + '\n';
    out += QString("stacks_completed: %1\n").arg(result.stacks);
    out += QString("common_overlap: x=%1 y=%2 width=%3 height=%4\n").arg(overlap.x()).arg(overlap.y()).arg(overlap.width()).arg(overlap.height());
    for (const QString& line : result.leftOut) out += "not_rebuilt: " + line + '\n';
    return out + stackLines.join('\n') + '\n';
}

} // namespace

QString rawRebuildObstacle(const QString& sessionDir)
{
    const auto log = readLog(sessionDir);
    if (!log) return "This session has no timelapse.txt.";
    if (!QDir(QDir(sessionDir).filePath("raw")).exists())
        return "This session has no raw recordings. They are saved with \"Also save raw SER bursts\".";
    if (!log->cropKnown)
        return "This session was captured by an older version, which did not note which recording and which part of the "
               "frame belong to a stack.";
    const bool any = std::any_of(log->stacks.begin(), log->stacks.end(),
        [&](const LoggedStack& stack) { return hasRecording(sessionDir, stack); });
    return any ? QString() : QString("None of the raw recordings named in timelapse.txt is there.");
}

bool rawRebuildOffersTiles(const QString& sessionDir)
{
    const auto log = readLog(sessionDir);
    return log && log->preset == TimelapsePreset::Moon;
}

RawRebuildResult rebuildStacksFromRaw(const QString& sessionDir, bool tiles,
    const std::function<void(int done, int total)>& progress, std::atomic<bool>* cancel)
{
    RawRebuildResult result;
    result.error = rawRebuildObstacle(sessionDir);
    if (!result.error.isEmpty()) return result;
    const SessionLog log = *readLog(sessionDir);
    const QDir from(sessionDir);

    QString name = from.dirName();
    name.remove(QRegularExpression("_rebuilt_(tiles|single)(-\\d+)?$"));
    result.folder = createUniqueOutputFolder(QFileInfo(from.absolutePath()).absolutePath(),
        name + (tiles ? "_rebuilt_tiles" : "_rebuilt_single"), result.error);
    if (result.folder.isEmpty() || !QDir(result.folder).mkdir("stacks"))
    {
        if (result.error.isEmpty()) result.error = "could not create the new session folder";
        return result;
    }
    // This folder was made above and holds nothing but what this function wrote.
    const auto giveUp = [&](const QString& why) {
        QDir(result.folder).removeRecursively();
        result.folder.clear();
        result.error = why;
        return result;
    };

    BurstAlignment alignment;
    alignment.frames = log.preset != TimelapsePreset::FixedCamera;
    alignment.tiles = tiles && log.preset == TimelapsePreset::Moon;
    if (!log.crop) alignment.area = log.lunarAnchor ? log.lunarAnchor : log.lockRegion;
    std::optional<QRect> anchor = log.lunarAnchor;
    if (anchor && log.crop) anchor->translate(-log.crop->topLeft());
    StackRegistration registration(log.preset, anchor);
    QStringList stackLines;
    const int total = static_cast<int>(log.stacks.size());
    for (int i = 0; i < total; ++i)
    {
        if (progress) progress(i, total);
        const LoggedStack& stack = log.stacks[static_cast<size_t>(i)];
        const auto began = std::chrono::steady_clock::now();
        FitsImage out;
        QString burstFields;
        double quality = 0;
        SessionAlignResult aligned;
        try
        {
            if (cancel && cancel->load()) return giveUp("cancelled");
            if (!hasRecording(sessionDir, stack)) throw std::runtime_error("no raw recording");
            // Times, camera and site stay as the capture saved them.
            FitsMetadata meta;
            int width = 0, height = 0, channels = 0;
            QString readError;
            if (!readFitsMetadata(from.filePath("stacks/" + stack.fits), meta, width, height, channels, readError))
                throw std::runtime_error("the saved stack cannot be read: " + readError.toStdString());
            const auto burst = readBurst(from.filePath("raw/" + stack.rawSer), stack, log);
            for (const RawBurstFrame& frame : burst) quality += frame.sharpness / static_cast<double>(burst.size());
            BurstStackResult stacked = stackBurst(burst, alignment, cancel);
            if (!stacked.ok)
            {
                if (cancel && cancel->load()) return giveUp("cancelled");
                throw std::runtime_error(stacked.error.toStdString());
            }
            burstFields = stacked.logFields();
            meta.burstAlignment = stacked.alignmentName().toStdString();
            meta.burstPoints = stacked.tilesUsed ? stacked.tilePoints : 0;
            if (stacked.tilesUsed) ++result.withTiles;
            aligned = registration.add(std::move(stacked), quality);
            meta.framesKept = burst.size();
            meta.qualityScore = quality;
            meta.shiftX = aligned.shiftX;
            meta.shiftY = aligned.shiftY;
            meta.rotationDeg = aligned.rotationDeg;
            meta.validArea = aligned.validOverlap;
            meta.softwareVersion = SELENEWATCH_VERSION;
            meta.rawMaxAdu = aligned.aligned.meta.rawMaxAdu;
            out = std::move(aligned.aligned);
            out.meta = meta;
        }
        catch (const std::exception& problem)
        {
            result.leftOut.push_back(stack.fits + ": " + QString::fromUtf8(problem.what()).trimmed());
            continue;
        }
        QString writeError;
        if (!writeFitsFloat(QDir(result.folder).filePath("stacks/" + stack.fits), out, writeError))
            return giveUp("could not write " + stack.fits + ": " + writeError);
        ++result.stacks;
        stackLines.push_back(stack.opening + QString(" quality=%1 dx=%2 dy=%3 rot_deg=%4 proc_s=%5%6 period=%7")
            .arg(quality, 0, 'g', 6).arg(aligned.shiftX, 0, 'f', 2).arg(aligned.shiftY, 0, 'f', 2).arg(aligned.rotationDeg, 0, 'f', 3)
            .arg(std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(), 0, 'f', 3)
            .arg(burstFields, stack.period));
    }
    if (progress) progress(total, total);
    if (result.stacks == 0) return giveUp("no stack could be rebuilt. " + result.leftOut.value(0));

    QSaveFile record(QDir(result.folder).filePath("timelapse.txt"));
    const QByteArray text = logText(log, from.absolutePath(), alignment.tiles, result, stackLines, registration.commonOverlap()).toUtf8();
    if (!record.open(QIODevice::WriteOnly | QIODevice::Text) || record.write(text) != text.size() || !record.commit())
        return giveUp("could not write timelapse.txt: " + record.errorString());
    QString profileError;
    if (!saveProfileJson(QDir(result.folder).filePath("sharpening_profile.json"), sharpeningForPreset(SharpeningPreset::Off),
            defaultTimelapseTone(log.preset), profileError, registration.commonOverlap()))
        return giveUp(profileError);
    result.ok = true;
    return result;
}
