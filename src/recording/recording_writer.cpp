#include "recording/recording_writer.h"

#include "recording/frame_timing.h"
#include "recording/output_paths.h"
#include "recording/metadata_text.h"
#include "recording/ser_writer.h"
#include "selenewatch_version.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QSaveFile>
#include <QtCore/QStringList>
#include <QtCore/QTextStream>

#include <memory>
#include <utility>

namespace {

constexpr auto kUpdateInterval = std::chrono::seconds{1};
constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

// Writes lunar_atlas_overlay.png, lunar_atlas.txt, and lunar_atlas.json into dir
// atomically via QSaveFile. Returns true only when all three files succeed.
bool writeLunarAtlasFiles(const QDir& dir, const LunarAtlasRecordingSnapshot& snap,
    const QString& capturedUtc, QString& error)
{
    if (!snap.overlay.view.valid || snap.baseImage.isNull())
    {
        error = QStringLiteral("invalid lunar atlas snapshot");
        return false;
    }

    const LunarView& view = snap.overlay.view;
    QStringList captionParts;
    captionParts << QStringLiteral("SeleneWatch %1 Lunar Atlas").arg(QStringLiteral(SELENEWATCH_VERSION));
    if (const auto center = view.unproject(snap.baseImage.width() * 0.5, snap.baseImage.height() * 0.5,
            snap.overlay.shiftDx, snap.overlay.shiftDy))
        captionParts << QStringLiteral("Center ") + formatSelenographicCoord(*center);
    else if (view.frameCenter)
        captionParts << QStringLiteral("Center ") + formatSelenographicCoord(*view.frameCenter);
    if (view.scaleKmPerPx > 0.0)
        captionParts << QStringLiteral("%1 km/px").arg(view.scaleKmPerPx, 0, 'f', 3);
    if (!view.phaseName.isEmpty())
        captionParts << QStringLiteral("%1 (%2% lit)").arg(view.phaseName).arg(view.phaseFraction * 100.0, 0, 'f', 0);
    if (!capturedUtc.isEmpty())
        captionParts << capturedUtc;
    captionParts << QStringLiteral("Solve: %1 · Catalog: IAU/USGS").arg(view.solverShortName());

    const QImage rendered = renderLunarAtlasOverlayImage(snap.baseImage, snap.overlay,
        captionParts.join(QStringLiteral(" · ")));
    if (rendered.isNull())
    {
        error = QStringLiteral("failed to render overlay image");
        return false;
    }

    {
        QSaveFile pngFile(dir.filePath(QStringLiteral("lunar_atlas_overlay.png")));
        if (!pngFile.open(QIODevice::WriteOnly) || !rendered.save(&pngFile, "PNG") || !pngFile.commit())
        {
            error = QStringLiteral("could not write lunar_atlas_overlay.png");
            return false;
        }
    }

    const QString folderName = dir.dirName();
    const QString version = QStringLiteral(SELENEWATCH_VERSION);
    {
        QSaveFile txtFile(dir.filePath(QStringLiteral("lunar_atlas.txt")));
        const QByteArray bytes = formatLunarAtlasText(snap, version, folderName, capturedUtc).toUtf8();
        if (!txtFile.open(QIODevice::WriteOnly) || txtFile.write(bytes) != bytes.size() || !txtFile.commit())
        {
            error = QStringLiteral("could not write lunar_atlas.txt");
            return false;
        }
    }
    {
        QSaveFile jsonFile(dir.filePath(QStringLiteral("lunar_atlas.json")));
        const QByteArray bytes = formatLunarAtlasJson(snap, version, folderName, capturedUtc);
        if (!jsonFile.open(QIODevice::WriteOnly) || jsonFile.write(bytes) != bytes.size() || !jsonFile.commit())
        {
            error = QStringLiteral("could not write lunar_atlas.json");
            return false;
        }
    }
    return true;
}

} // namespace

// The recording being written, on the writer thread.
struct RecordingWriter::Open
{
    explicit Open(bool hostClock) : timing(hostClock) {}
    RecordingWriter::Start start;
    uint64_t generation{0};
    QString folder;
    QFile serFile;
    std::unique_ptr<SerWriter> ser;
    QFile framesFile;
    QFile noteFile;
    QFile guidingFile; // Made with its first line.
    bool guidingFailed{false};
    // Lines are missing there. The recording ends, and its video is still finished.
    bool framesFailed{false}, noteFailed{false};
    FrameTimingMeter timing;
    uint64_t position{0};
    std::optional<uint64_t> lastIndex;
    std::chrono::system_clock::time_point lastTime{};
    bool lastTimestampKnown{true};
    std::chrono::nanoseconds firstInterval{}, lastInterval{};
    std::optional<std::chrono::system_clock::time_point> firstTime;
    uint64_t gaps{0}, missing{0}, bytes{0};
    double writeSeconds{0};
    std::chrono::steady_clock::time_point nextUpdate{};
    bool failed{false};
};

RecordingWriter::RecordingWriter(Ended ended)
    : ended_(std::move(ended)), freeSpace_(freeBytesAt)
{
    thread_ = std::jthread([this](std::stop_token stopToken) { run(stopToken); });
}

RecordingWriter::~RecordingWriter()
{
    stop("the program closed");
    thread_.request_stop();
    ready_.notify_all();
    thread_.join();
}

bool RecordingWriter::start(Start start, const FramePtr& first)
{
    std::lock_guard lock(mutex_);
    if (accepting_ || !first) return false;
    accepting_ = true;
    allowance_ = start.queueBytes;
    status_ = {};
    status_.active = true;
    status_.sessionMode = start.sessionMode;
    status_.parentFolder = start.folder;
    status_.frameLimit = start.maxFrames;
    Job job;
    job.generation = ++generation_;
    job.start = std::move(start);
    job.frame = first;
    queuedBytes_ += first->data.capacity();
    queue_.push_back(std::move(job));
    ready_.notify_one();
    return true;
}

bool RecordingWriter::push(const FramePtr& frame)
{
    std::lock_guard lock(mutex_);
    if (!accepting_) return false;
    const size_t bytes = frame->data.capacity();
    if (queuedBytes_ + bytes > allowance_)
    {
        // The disk is not keeping up. Stop now rather than drop frames.
        accepting_ = false;
        Job end;
        end.end = QString("disk too slow: %1 MB of frames waited to be written")
                      .arg(static_cast<double>(queuedBytes_) / 1e6, 0, 'f', 0).toStdString();
        end.failed = true;
        queue_.push_back(std::move(end));
        ready_.notify_one();
        return false;
    }
    queuedBytes_ += bytes;
    Job job;
    job.frame = frame;
    queue_.push_back(std::move(job));
    ready_.notify_one();
    return true;
}

bool RecordingWriter::stop(const std::string& reason)
{
    std::lock_guard lock(mutex_);
    if (!accepting_) return false;
    accepting_ = false;
    Job end;
    end.end = reason;
    queue_.push_back(std::move(end));
    ready_.notify_one();
    return true;
}

void RecordingWriter::setLunarAtlas(LunarAtlasRecordingSnapshot snapshot)
{
    std::lock_guard lock(mutex_);
    if (!accepting_) return;
    Job job;
    job.generation = generation_;
    job.lunarAtlas = std::move(snapshot);
    queue_.push_back(std::move(job));
    ready_.notify_one();
}

void RecordingWriter::clearLunarAtlas(std::string reason)
{
    std::lock_guard lock(mutex_);
    if (!accepting_) return;
    Job job;
    job.generation = generation_;
    job.lunarAtlasSkipReason = std::move(reason);
    queue_.push_back(std::move(job));
    ready_.notify_one();
}

void RecordingWriter::logGuiding(const QString& lines)
{
    std::lock_guard lock(mutex_);
    if (!accepting_ || lines.isEmpty()) return;
    Job job;
    job.generation = generation_;
    job.guidingLines = lines;
    queue_.push_back(std::move(job));
    ready_.notify_one();
}

void RecordingWriter::endItself(uint64_t generation, const std::string& reason)
{
    std::lock_guard lock(mutex_);
    if (!accepting_ || generation != generation_) return;
    accepting_ = false;
    Job end;
    end.end = reason;
    end.failed = true;
    queue_.push_back(std::move(end));
}

RecordingWriter::Status RecordingWriter::status() const
{
    std::lock_guard lock(mutex_);
    return status_;
}

void RecordingWriter::setFreeSpace(FreeSpace freeSpace)
{
    std::lock_guard lock(mutex_);
    freeSpace_ = std::move(freeSpace);
}

void RecordingWriter::setWriteDelay(std::chrono::milliseconds delay)
{
    std::lock_guard lock(mutex_);
    delay_ = delay;
}

void RecordingWriter::setOccultation(OccultationNote note)
{
    {
        std::lock_guard lock(mutex_);
        if (!status_.active) return;
        Job job;
        job.generation = generation_;
        job.occultation = std::make_shared<OccultationNote>(std::move(note));
        queue_.push_back(std::move(job));
    }
    ready_.notify_one();
}

void RecordingWriter::afterQueued(std::function<void()> callback)
{
    std::lock_guard lock(mutex_);
    Job job;
    job.callback = std::move(callback);
    queue_.push_back(std::move(job));
    ready_.notify_one();
}

bool RecordingWriter::fallingBehind() const
{
    std::lock_guard lock(mutex_);
    return accepting_ && queuedBytes_ > allowance_ / 2;
}

bool RecordingWriter::busy() const
{
    std::lock_guard lock(mutex_);
    return busy_ || !queue_.empty();
}

void RecordingWriter::waitIdle()
{
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return queue_.empty() && !busy_; });
}

void RecordingWriter::run(std::stop_token stopToken)
{
    std::unique_ptr<Open> open;

    // Ends the recording being written: its trailer, its summary, its marker.
    const auto finish = [&](const std::string& reason, bool failed = false) {
        Status ended;
        if (open)
        {
            QString error;
            const bool serDone = !open->failed && open->ser && open->ser->frames() > 0 && open->ser->finish(error)
                && open->serFile.flush();
            open->serFile.close();
            if (!open->framesFile.flush()) open->framesFailed = true;
            open->framesFile.close();
            bool atlasSaved = false;
            QString atlasError;
            const std::string& skipReason = open->start.lunarAtlasSkipReason;
            if (!open->failed && !open->folder.isEmpty() && open->start.lunarAtlas && skipReason.empty())
            {
                const auto& snap = *open->start.lunarAtlas;
                const QString captureTime = snap.capturedAt ? utcText(*snap.capturedAt) : QStringLiteral("unknown");
                atlasSaved = writeLunarAtlasFiles(QDir(open->folder), snap, captureTime, atlasError);
            }
            if (open->noteFile.isOpen())
            {
                QTextStream out(&open->noteFile);
                out << "last_frame_index: " << (open->lastIndex ? QString::number(*open->lastIndex) : QString("none")) << "\n";
                out << "last_frame_utc: "
                    << (open->lastTimestampKnown ? utcText(open->lastTime) : QStringLiteral("unknown")) << "\n";
                out << "frames_written: " << open->position << "\n";
                out << "dropped_frame_gaps: " << open->gaps << " missing_frames=" << open->missing << "\n";
                out << "frame_intervals: " << timingText(open->timing.result()) << "\n";
                out << "bytes_written: " << open->bytes << "\n";
                out << "write_seconds: " << QString::number(open->writeSeconds, 'f', 3) << "\n";
                out << "write_MB_per_second: "
                    << QString::number(open->writeSeconds > 0 ? static_cast<double>(open->bytes) / open->writeSeconds / 1e6 : 0, 'f', 1) << "\n";
                out << "ended: " << QString::fromStdString(reason) << "\n";
                if (open->guidingFailed) out << "guiding_log: failed, lines are missing in guiding.txt\n";
                else if (open->guidingFile.isOpen()) out << "guiding_log: guiding.txt\n";
                if (atlasSaved)
                    out << "lunar_atlas_files: lunar_atlas_overlay.png, lunar_atlas.txt, lunar_atlas.json\n";
                else if (!skipReason.empty())
                    out << "lunar_atlas_export: skipped (" << QString::fromStdString(skipReason) << ")\n";
                else if (open->start.lunarAtlas && !atlasError.isEmpty())
                    out << "lunar_atlas_export: failed: " << atlasError << "\n";
                if (!serDone) out << "ser_finish: failed" << (error.isEmpty() ? QString() : QString(": %1").arg(error)) << "\n";
                if (open->framesFailed) out << "frame_log: failed, lines are missing in frames.txt\n";
                // The completion marker: a recording without it is partial.
                if (serDone && !open->framesFailed && !open->noteFailed) out << "complete: yes\n";
                out.flush();
                if (out.status() != QTextStream::Ok || !open->noteFile.flush()) open->noteFailed = true;
                open->noteFile.close();
            }
            failed = failed || !serDone || open->framesFailed || open->noteFailed;
            ended.lunarAtlasSaved = atlasSaved;
            if (!atlasSaved && !skipReason.empty())
                ended.lunarAtlasSkipReason = skipReason;
        }
        ended.endReason = reason;
        ended.failed = failed;
        if (open)
        {
            if (open->framesFailed) ended.endReason += "; frames.txt is incomplete";
            if (open->noteFailed) ended.endReason += "; recording.txt is incomplete";
            ended.sessionMode = open->start.sessionMode;
            ended.parentFolder = open->start.folder;
            ended.name = open->folder.isEmpty() ? QString() : QDir(open->folder).dirName();
            ended.frames = open->position;
            ended.bytes = open->bytes;
            ended.streamSeconds = std::chrono::duration<double>(open->lastInterval - open->firstInterval).count();
            ended.frameLimit = open->start.maxFrames;
            ended.firstTime = open->firstTime;
            if (open->firstTime && open->lastTimestampKnown) ended.lastTime = open->lastTime;
            ended.missing = open->missing;
            ended.timing = open->timing.result();
            ended.megabytesPerSecond = open->writeSeconds > 0 ? static_cast<double>(open->bytes) / open->writeSeconds / 1e6 : 0;
            if (open->start.occultation && !open->folder.isEmpty())
                (void)saveOccultation(open->folder, *open->start.occultation, recordedSpan(ended), true, ended.occultationProblem);
            // Last, so that whoever sees the reason of the end finds the files complete.
            std::lock_guard lock(mutex_);
            if (generation_ == open->generation) status_ = ended;
        }
        open.reset();
        if (ended_) ended_(ended);
    };

    for (;;)
    {
        Job job;
        std::chrono::milliseconds delay{0};
        FreeSpace freeSpace;
        {
            std::unique_lock lock(mutex_);
            busy_ = false;
            if (queue_.empty()) idle_.notify_all();
            ready_.wait(lock, stopToken, [this] { return !queue_.empty(); });
            if (queue_.empty())
            {
                lock.unlock();
                if (open) finish("the program closed");
                return;
            }
            job = std::move(queue_.front());
            queue_.pop_front();
            if (job.frame) queuedBytes_ -= job.frame->data.capacity();
            busy_ = true;
            delay = delay_;
            freeSpace = freeSpace_;
        }

        if (job.callback) { job.callback(); continue; }
        if (job.lunarAtlasSkipReason)
        {
            if (open && open->generation == job.generation)
            {
                open->start.lunarAtlas.reset();
                if (open->start.lunarAtlasSkipReason.empty())
                    open->start.lunarAtlasSkipReason = std::move(*job.lunarAtlasSkipReason);
            }
            continue;
        }
        if (job.lunarAtlas)
        {
            if (open && open->generation == job.generation && open->start.lunarAtlasSkipReason.empty())
                open->start.lunarAtlas = std::move(*job.lunarAtlas);
            continue;
        }
        if (job.occultation)
        {
            if (open && open->generation == job.generation && open->start.occultation)
            {
                // What was true at the first frame stays.
                job.occultation->exposureSeconds = open->start.occultation->exposureSeconds;
                job.occultation->test = open->start.occultation->test;
                open->start.occultation = std::move(*job.occultation);
            }
            continue;
        }
        if (!job.guidingLines.isEmpty())
        {
            if (!open || open->failed || open->generation != job.generation) continue;
            QFile& file = open->guidingFile;
            if (!file.isOpen())
            {
                file.setFileName(QDir(open->folder).filePath("guiding.txt"));
                if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) open->guidingFailed = true;
            }
            const QByteArray bytes = job.guidingLines.toUtf8();
            if (!file.isOpen() || file.write(bytes) != bytes.size() || !file.flush()) open->guidingFailed = true;
            continue;
        }
        if (job.end)
        {
            finish(*job.end, job.failed);
            continue;
        }
        if (job.start)
        {
            // A new recording; one left open had its end queued before.
            if (open) finish("a new recording started");
            const Frame& first = *job.frame;
            open = std::make_unique<Open>(!first.replayed && first.steadyTimestamp != std::chrono::steady_clock::time_point{});
            open->generation = job.generation;
            open->start = *job.start;
            const auto recordedAt = open->start.startedAtUtc != std::chrono::system_clock::time_point{}
                ? open->start.startedAtUtc : std::chrono::system_clock::now();
            const auto folderTime = first.timestampKnown ? first.timestamp : recordedAt;
            QString error;
            open->folder = createUniqueOutputFolder(open->start.folder, utcStamp(folderTime), error);
            const QDir dir(open->folder);
            open->serFile.setFileName(dir.filePath("recording.ser"));
            open->framesFile.setFileName(dir.filePath("frames.txt"));
            open->noteFile.setFileName(dir.filePath("recording.txt"));
            open->ser = std::make_unique<SerWriter>(open->serFile);
            if (open->folder.isEmpty() || !open->serFile.open(QIODevice::ReadWrite | QIODevice::NewOnly)
                || !open->framesFile.open(QIODevice::WriteOnly | QIODevice::Text)
                || !open->noteFile.open(QIODevice::WriteOnly | QIODevice::Text)
                || !open->ser->start(first, open->start.stream.camera, error, false, open->start.site.telescope, recordedAt))
            {
                open->failed = true;
                endItself(open->generation, QString("the recording could not be created: %1").arg(error.isEmpty() ? "file error" : error).toStdString());
                continue;
            }
            QTextStream out(&open->noteFile);
            out << "software: SeleneWatch " << SELENEWATCH_VERSION << "\n";
            out << "kind: continuous recording\n";
            out << "session_mode: " << QString::fromStdString(open->start.sessionMode) << "\n";
            out << "mode: " << targetName(open->start.target) << "\n";
            if (open->start.maxFrames > 0) out << "frame_limit: " << open->start.maxFrames << "\n";
            out << "started_by: " << QString::fromStdString(open->start.startedBy) << "\n";
            out << "recorded_at_utc: " << utcText(recordedAt) << "\n";
            writeSiteLines(out, open->start.site);
            writeStreamLines(out, open->start.stream, &first);
            out << "clock_check: " << (open->start.clockRecord.empty() ? QString("not made") : QString::fromStdString(open->start.clockRecord)) << "\n";
            out << "disk_reserve_bytes: " << open->start.diskReserveBytes << "\n";
            out << "queue_allowance_bytes: " << open->start.queueBytes << "\n";
            out << "first_frame_index: " << first.frameIndex << "\n";
            out << "first_frame_utc: "
                << (first.timestampKnown ? utcText(first.timestamp) : QStringLiteral("unknown")) << "\n";
            if (!first.timestampKnown)
                out << "ser_timestamps: relative intervals anchored at recorded_at_utc (capture UTC unknown)\n";
            out.flush();
            open->noteFailed = out.status() != QTextStream::Ok || !open->noteFile.flush();
            open->firstInterval = first.intervalTime();
            if (first.timestampKnown) open->firstTime = first.timestamp;
            open->lastTimestampKnown = first.timestampKnown;
            open->nextUpdate = std::chrono::steady_clock::now() + kUpdateInterval;
            if (open->start.occultation)
            {
                // Already now, in case that the computer does not come to the end. The pictures take longer and follow then.
                QString problem;
                (void)saveOccultation(open->folder, *open->start.occultation, {open->firstTime}, false, problem);
            }
            {
                std::lock_guard lock(mutex_);
                if (generation_ == open->generation)
                {
                    status_.name = dir.dirName();
                    status_.firstTime = open->firstTime;
                }
            }
        }
        if (!open || open->failed) continue;

        // A frame of the recording.
        if (delay.count() > 0) std::this_thread::sleep_for(delay);
        const Frame& frame = *job.frame;
        const auto writeStarted = std::chrono::steady_clock::now();
        QString error;
        if (!open->ser->append(frame, error))
        {
            open->failed = true;
            endItself(open->generation, QString("write error: %1").arg(error).toStdString());
            continue;
        }
        QTextStream lines(&open->framesFile);
        if (open->lastIndex && frame.frameIndex > *open->lastIndex + 1)
        {
            ++open->gaps;
            open->missing += frame.frameIndex - *open->lastIndex - 1;
            lines << "gap: after=" << *open->lastIndex << " before=" << frame.frameIndex
                  << " missing=" << frame.frameIndex - *open->lastIndex - 1 << "\n";
        }
        if (frame.timestampKnown)
        {
            lines << open->position << " " << frame.frameIndex << " " << utcText(frame.timestamp)
                  << " ser_utc_ticks=" << timeToSerTicks(frame.timestamp);
        }
        else
        {
            lines << open->position << " " << frame.frameIndex << " unknown"
                  << " relative_s=" << sourceOffsetText(frame.timestamp);
        }
        // The PC's own steady clock since the first frame: it shows a jump of the UTC clock, or a pause.
        if (!frame.replayed && frame.steadyTimestamp != std::chrono::steady_clock::time_point{})
            lines << " steady_s=" << QString::number(std::chrono::duration<double>(frame.intervalTime() - open->firstInterval).count(), 'f', 6);
        if (frame.fallbackTiming) lines << " timing_estimated=yes";
        if (frame.blip) lines << " test_blip=" << frame.blip->firstFrameIndex << " blip_frame=" << frame.blip->frameNumber;
        if (frame.syntheticFlash) lines << " synthetic_flash";
        if (frame.testSource) lines << " test_source";
        if (frame.sourceDroppedFrames) lines << " sdk_dropped_frames=" << *frame.sourceDroppedFrames;
        lines << "\n";
        lines.flush();
        if (lines.status() != QTextStream::Ok && !std::exchange(open->framesFailed, true))
            endItself(open->generation, "write error");
        open->timing.add(frame);
        ++open->position;
        open->lastIndex = frame.frameIndex;
        open->lastTime = frame.timestamp;
        open->lastInterval = frame.intervalTime();
        open->lastTimestampKnown = frame.timestampKnown;
        open->bytes += frame.data.size();
        const auto now = std::chrono::steady_clock::now();
        open->writeSeconds += std::chrono::duration<double>(now - writeStarted).count();
        {
            std::lock_guard lock(mutex_);
            if (generation_ == open->generation)
            {
                status_.frames = open->position;
                status_.bytes = open->bytes;
                status_.streamSeconds = std::chrono::duration<double>(open->lastInterval - open->firstInterval).count();
                status_.megabytesPerSecond = open->writeSeconds > 0 ? static_cast<double>(open->bytes) / open->writeSeconds / 1e6 : 0;
            }
        }

        // Once a second: a readable file so far, and room left on the drive.
        if (now >= open->nextUpdate)
        {
            open->nextUpdate = now + kUpdateInterval;
            if (!open->ser->updateCount(error) || !open->serFile.flush())
            {
                open->failed = true;
                endItself(open->generation, QString("write error: %1").arg(error.isEmpty() ? "flush failed" : error).toStdString());
                continue;
            }
            const uint64_t reserve = open->start.diskReserveBytes;
            const auto free = reserve > 0 && freeSpace ? freeSpace(open->folder) : std::nullopt;
            if (free && *free < reserve)
                endItself(open->generation, QString("disk reserve: %1 GiB free, below the reserve of %2 GiB")
                    .arg(static_cast<double>(*free) / kGiB, 0, 'f', 1).arg(static_cast<double>(reserve) / kGiB, 0, 'f', 0).toStdString());
        }
    }
}

RecordedSpan recordedSpan(const RecordingWriter::Status& ended)
{
    return {ended.firstTime, ended.lastTime, ended.frames, ended.missing, ended.timing,
        ended.endReason.empty() ? QString() : QString::fromStdString(ended.endReason)};
}
