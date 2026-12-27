#include "session/faint_flash_watch.h"

#include "recording/metadata_text.h"
#include "recording/output_paths.h"
#include "recording/ser_writer.h"
#include "selenewatch_version.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QStorageInfo>
#include <QtGui/QImage>

#include <algorithm>
#include <cmath>
#include <new>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

bool appendLine(const QString& path, const QString& line)
{
    QFile file(path);
    if (!file.open(QIODevice::Append | QIODevice::Text)) return false;
    const QByteArray utf8 = line.toUtf8();
    return file.write(utf8) == utf8.size() && file.flush();
}

double cropSample(const Frame& crop, int x, int y)
{
    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(crop.width) + static_cast<size_t>(x);
    if (crop.format == PixelFormat::Mono8) return crop.data[i];
    return (crop.data[2 * i] | (crop.data[2 * i + 1] << 8)) >> frameBitShift(crop);
}

// Seven frames side by side, from two before the flash to four after it,
// three times enlarged and with one stretch for all.
QImage strip(const FaintFlash& flash)
{
    constexpr int before = 2, count = 7, zoom = 3, gap = 2;
    const int side = FaintFlashSearch::kCropSide;
    QImage image(count * (side * zoom + gap) - gap, side * zoom, QImage::Format_Grayscale8);
    image.fill(200);
    // The height of a faint spot decides the stretch, so that it can be seen.
    const double span = std::max(6.0, 1.6 * flash.heightAdu);
    const double black = flash.backgroundAdu - 0.4 * span;
    for (int k = 0; k < count; ++k)
    {
        const auto index = static_cast<std::ptrdiff_t>(flash.peakCrop) + k - before;
        if (index < 0 || index >= static_cast<std::ptrdiff_t>(flash.crops.size())) continue;
        const Frame& crop = flash.crops[static_cast<size_t>(index)];
        for (int y = 0; y < side * zoom; ++y)
        {
            uchar* row = image.scanLine(y) + k * (side * zoom + gap);
            for (int x = 0; x < side * zoom; ++x)
                row[x] = static_cast<uchar>(std::clamp(255 * (cropSample(crop, x / zoom, y / zoom) - black) / (1.4 * span), 0.0, 255.0));
        }
    }
    return image;
}

QString writeSer(const QString& path, const FaintFlash& flash)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::Truncate)) return file.errorString();
    SerWriter writer(file);
    QString error;
    const bool test = std::any_of(flash.crops.begin(), flash.crops.end(), [](const Frame& f) { return isTestFrame(f); });
    if (!writer.start(flash.crops.front(), "SeleneWatch faint search", error, test)) return error;
    for (const Frame& crop : flash.crops)
        if (!writer.append(crop, error)) return error;
    if (!writer.finish(error)) return error;
    return file.flush() ? QString() : file.errorString();
}

// A find's number, as its files have it.
QString idText(int id) { return QString("%1").arg(id, 3, 10, QChar('0')); }

} // namespace

FaintFlashWatch::FaintFlashWatch() : thread_([this](std::stop_token stop) { run(stop); }) {}

FaintFlashWatch::~FaintFlashWatch()
{
    finish("the program closed");
    waitIdle();
    thread_.request_stop();
    wake_.notify_all();
    thread_.join();
    // Nobody will say any more what became of these clips.
    for (const Waiting& waiting : waiting_) withoutClip(waiting, "clip_not_saved");
}

void FaintFlashWatch::start(const QString& watchFolder, const FaintSearchSettings& settings, uint64_t diskReserveBytes, bool withoutVideos)
{
    std::lock_guard lock(mutex_);
    if (status_.active) return;
    status_ = {};
    status_.active = true;
    status_.folder = QDir(watchFolder).filePath("faint");
    searching_ = true;
    finishQueued_ = false;
    clipRequests_.clear();
    moonX_ = moonY_ = referenceX_ = referenceY_ = 0;
    asked_ = settings;
    enqueue(Begin{status_.folder, settings, diskReserveBytes, withoutVideos});
}

void FaintFlashWatch::leaveOut(const DetectionSettings& settings)
{
    std::lock_guard lock(mutex_);
    if (!searching_ || (asked_.mask == settings.mask && asked_.ignoreAboveShare == settings.ignoreAboveShare
        && asked_.ignoreMarginPixels == settings.ignoreMarginPixels)) return;
    asked_.mask = settings.mask;
    asked_.ignoreAboveShare = settings.ignoreAboveShare;
    asked_.ignoreMarginPixels = settings.ignoreMarginPixels;
    enqueue(LeftOut{asked_});
}

void FaintFlashWatch::offer(const FramePtr& frame, const FrameShift& shift)
{
    std::unique_lock lock(mutex_);
    if (!searching_ || !frame) return;
    // A new reference is taken to lie where the Moon was seen last.
    if (shift.referenceReset)
    {
        referenceX_ = moonX_;
        referenceY_ = moonY_;
    }
    referenceX_ += shift.recenterX;
    referenceY_ += shift.recenterY;
    if (shift.state == StabilizationState::Locked || shift.state == StabilizationState::GraceHold)
    {
        moonX_ = referenceX_ + shift.dx;
        moonY_ = referenceY_ + shift.dy;
    }
    if (frame->replayed)
    {
        idle_.wait(lock, [this] { return framesWaiting_ < kWaiting || !searching_; });
        if (!searching_) return;
    }
    if (framesWaiting_ >= kWaiting)
    {
        ++status_.skipped;
        return;
    }
    ++framesWaiting_;
    enqueue(Offered{frame, moonX_, moonY_});
}

void FaintFlashWatch::interrupted()
{
    std::lock_guard lock(mutex_);
    if (!searching_ || (!queue_.empty() && std::holds_alternative<Interrupted>(queue_.back().item))) return;
    enqueue(Interrupted{});
}

std::vector<FaintFind> FaintFlashWatch::takeClipRequests()
{
    std::lock_guard lock(mutex_);
    return finishQueued_ ? std::vector<FaintFind>{} : std::exchange(clipRequests_, {});
}

void FaintFlashWatch::clipAnswered(int id, const FaintClipAnswer& answer)
{
    std::lock_guard lock(mutex_);
    enqueue(Answered{id, answer});
}

void FaintFlashWatch::clipClosed(const EventClip& clip, uint64_t number)
{
    if (clip.frames.empty() || clip.triggers.empty()) return;
    std::lock_guard lock(mutex_);
    if (!status_.active) return;
    const Frame& first = *clip.frames.front();
    const Frame& last = *clip.frames.back();
    enqueue(Closed{status_.folder, faintClipAnswer(FaintClipAnswer::Result::Held, clip.triggers.front(), number ? number : clip.number),
        first.frameIndex, last.frameIndex, first.timestamp, last.timestamp, {}});
}

void FaintFlashWatch::clipWritten(uint64_t clip, bool saved)
{
    std::lock_guard lock(mutex_);
    enqueue(Written{clip, saved});
}

void FaintFlashWatch::finish(const QString& reason)
{
    std::lock_guard lock(mutex_);
    if (!status_.active || finishQueued_) return;
    searching_ = false;
    finishQueued_ = true;
    enqueue(Finish{reason});
}

void FaintFlashWatch::waitIdle()
{
    std::unique_lock lock(mutex_);
    // The next watch may queue its frames meanwhile, without a pause.
    idle_.wait(lock, [this, last = queued_] { return done_ >= last || (queue_.empty() && !busy_); });
}

void FaintFlashWatch::enqueue(Item item)
{
    queue_.push_back({++queued_, std::move(item)});
    wake_.notify_all();
}

FaintFlashWatch::Status FaintFlashWatch::status() const
{
    std::lock_guard lock(mutex_);
    return status_;
}

void FaintFlashWatch::run(std::stop_token stop)
{
#ifdef _WIN32
    // The camera, the live detection and the disk come first.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
    for (;;)
    {
        Item item;
        uint64_t number = 0;
        {
            std::unique_lock lock(mutex_);
            if (!wake_.wait(lock, stop, [this] { return !queue_.empty(); })) return;
            number = queue_.front().number;
            item = std::move(queue_.front().item);
            queue_.pop_front();
            if (std::holds_alternative<Offered>(item)) --framesWaiting_;
            busy_ = true;
        }
        try
        {
            if (const auto* job = std::get_if<Begin>(&item)) begin(*job);
            else if (auto* offered = std::get_if<Offered>(&item))
            {
                search(*offered);
                offered->frame.reset(); // Return the source buffer before signalling idle.
            }
            else if (std::holds_alternative<Interrupted>(item))
            {
                if (search_)
                {
                    write(search_->finish());
                    search_->restart();
                }
            }
            else if (const auto* change = std::get_if<LeftOut>(&item))
            {
                settings_ = change->settings;
                leftOutChanged_ = true;
                if (search_) search_->leaveOut(settings_.mask, settings_.ignoreAboveShare, settings_.ignoreMarginPixels);
            }
            else if (const auto* answered = std::get_if<Answered>(&item)) answer(*answered);
            else if (const auto* clip = std::get_if<Closed>(&item)) closed(*clip);
            else if (const auto* result = std::get_if<Written>(&item)) written(*result);
            else end(std::get<Finish>(item).reason);
        }
        catch (const std::bad_alloc&)
        {
            stopSearching("Not enough memory for the faint search.");
        }
        {
            std::lock_guard lock(mutex_);
            busy_ = false;
            done_ = number;
        }
        idle_.notify_all();
    }
}

void FaintFlashWatch::begin(const Begin& job)
{
    folder_ = job.folder;
    diskReserveBytes_ = job.diskReserveBytes;
    withoutVideos_ = job.withoutVideos;
    settings_ = job.settings;
    leftOutChanged_ = false;
    written_ = 0;
    search_.emplace(job.settings);
    if (!ensureOutputFolder(folder_)) { stopSearching("Could not create " + folder_); return; }
    const QString head = QString("# SeleneWatch faint search (Feature-100): possible flashes, also those too faint for the live detection.\n"
        "# This search saves a clip of the whole picture for each find at a new place and sends nothing. Most finds are noise until a second telescope confirms one.\n"
        "software: SeleneWatch %1\nmin_score: %2\npoint_width_px: %3\nignore_above: %4\nignore_margin_px: %5\nmost_clips: %6\n")
        .arg(QStringLiteral(SELENEWATCH_VERSION)).arg(job.settings.minScore, 0, 'g', 4).arg(job.settings.pointWidthPixels, 0, 'f', 2)
        .arg(job.settings.ignoreAboveShare, 0, 'g', 4).arg(job.settings.ignoreMarginPixels).arg(kMostClips);
    if (!appendLine(QDir(folder_).filePath("faint.txt"), head)) stopSearching("Could not write faint.txt.");
}

void FaintFlashWatch::search(const Offered& offered)
{
    if (!search_) return;
    if (!FaintFlashSearch::supports(*offered.frame))
    {
        stopSearching("The faint search needs a mono camera and a picture of at least 192 x 192 pixels.");
        return;
    }
    if (std::exchange(leftOutChanged_, false)
        && !appendLine(QDir(folder_).filePath("faint.txt"), QString("%1 left_out_changed first_frame=%2 ignore_above=%3 ignore_margin_px=%4 mask_shapes=%5\n")
            .arg(captureUtcText(offered.frame->timestamp, offered.frame->timestampKnown)).arg(offered.frame->frameIndex)
            .arg(settings_.ignoreAboveShare, 0, 'g', 4).arg(settings_.ignoreMarginPixels).arg(settings_.mask.count())))
    {
        stopSearching("Could not write faint.txt.");
        return;
    }
    const std::vector<FaintFlash> decided = search_->add(offered.frame, offered.moonX, offered.moonY);
    {
        std::lock_guard lock(mutex_);
        status_.searched = search_->counts().searched;
    }
    if (!decided.empty()) write(decided);
}

void FaintFlashWatch::write(const std::vector<FaintFlash>& decided)
{
    for (const FaintFlash& flash : decided)
    {
        if (flash.verdict != FaintVerdict::Possible) continue;
        const int id = ++written_;
        const QString name = idText(id);
        QString picture;
        QStorageInfo storage(folder_);
        const uint64_t needed = diskReserveBytes_ + 16 * 1024 * 1024;
        const bool room = !storage.isValid() || static_cast<uint64_t>(storage.bytesAvailable()) >= needed;
        const bool keep = room && written_ <= kMostPictures && !flash.crops.empty();
        if (keep && strip(flash).save(QDir(folder_).filePath(name + ".png"), "PNG")) picture = QString(" png=%1.png").arg(name);
        QStringList light;
        for (size_t i = 0; i < flash.light.size() && i < 12; ++i) light << QString::number(flash.light[i], 'f', 1);
        QString line = QString("%1 possible id=%2 frame=%3 x=%4 y=%5 score=%6 frames_summed=%7 height_adu=%8 background_adu=%9 width_px=%10")
            .arg(captureUtcText(flash.timestamp, flash.timestampKnown), name).arg(flash.frameIndex).arg(flash.x).arg(flash.y)
            .arg(flash.score, 0, 'f', 1).arg(flash.framesSummed).arg(flash.heightAdu, 0, 'f', 1).arg(flash.backgroundAdu, 0, 'f', 1)
            .arg(flash.widthPixels, 0, 'f', 1);
        line += QString(" same_place=%1 light=%2").arg(flash.samePlace).arg(light.join(','));
        if (std::any_of(flash.crops.begin(), flash.crops.end(), [](const Frame& f) { return isTestFrame(f); }))
            line += " contains_test_signal=yes";
        if (!appendLine(QDir(folder_).filePath("faint.txt"), line + picture + '\n'))
        {
            stopSearching("Could not write faint.txt.");
            return;
        }
        {
            std::lock_guard lock(mutex_);
            ++status_.possible;
        }
        Waiting waiting{{id, flash.frameIndex, flash.timestamp, flash.x, flash.y, flash.score, flash.framesSummed,
            flash.heightAdu, flash.backgroundAdu, flash.widthPixels}, flash, folder_, {}, keep};
        const auto begun = std::count_if(waiting_.begin(), waiting_.end(), [](const Waiting& w) { return w.find.mayBegin && !w.clip; });
        // What comes back at one place is most likely the ground.
        if (flash.samePlace > 0) waiting.noClip = "same_place";
        else if (!room) waiting.noClip = "disk_reserve";
        else if (status().clips + static_cast<int>(begun) >= kMostClips) waiting.noClip = "limit";
        waiting.find.mayBegin = waiting.noClip.isEmpty();
        waiting.inRecording = withoutVideos_ && std::all_of(flash.crops.begin(), flash.crops.end(), [](const Frame& f) { return isInRecording(f); });
        if (!keep || waiting.inRecording) waiting.flash.crops.clear();
        {
            std::lock_guard lock(mutex_);
            clipRequests_.push_back(waiting.find);
        }
        waiting_.push_back(std::move(waiting));
    }
}

void FaintFlashWatch::answer(const Answered& answered)
{
    const auto waiting = std::find_if(waiting_.begin(), waiting_.end(), [&](const Waiting& w) { return w.find.id == answered.id && !w.clip; });
    if (waiting == waiting_.end()) return;
    if (answered.answer.result != FaintClipAnswer::Result::Gone) inClip(*waiting, answered.answer);
    else
    {
        withoutClip(*waiting, waiting->noClip.isEmpty() ? "left_history" : waiting->noClip);
        waiting_.erase(waiting);
    }
    forgetWritten();
}

void FaintFlashWatch::closed(const Closed& clip)
{
    constexpr size_t kept = 64;
    closed_.push_back(clip);
    while (closed_.size() > kept && closed_.front().saved) closed_.pop_front();
}

void FaintFlashWatch::written(const Written& result)
{
    for (Closed& clip : closed_)
        if (clip.clip.clip == result.clip) clip.saved = result.saved;
    forgetWritten();
}

void FaintFlashWatch::inClip(Waiting& waiting, const FaintClipAnswer& answer)
{
    waiting.clip = answer.clip;
    const bool own = answer.result == FaintClipAnswer::Result::Own;
    if (own)
    {
        std::lock_guard lock(mutex_);
        ++status_.clips;
    }
    appendLine(QDir(waiting.folder).filePath("faint.txt"), QString("%1 clip id=%2 result=%3 clip_frame=%4 clip_time=%5\n")
        .arg(utcText(std::chrono::system_clock::now()), idText(waiting.find.id),
            own ? "own" : answer.result == FaintClipAnswer::Result::Joined ? "joined" : "held")
        .arg(answer.clipFrame).arg(captureUtcText(answer.clipTime, answer.clipTimeKnown)));
}

// The square is then the only recording of the find, unless a recording is played.
void FaintFlashWatch::withoutClip(const Waiting& waiting, const QString& reason)
{
    const QString name = idText(waiting.find.id);
    QString file;
    if (waiting.inRecording) file = " video_not_saved=yes";
    else if (waiting.room)
        file = writeSer(QDir(waiting.folder).filePath(name + ".ser"), waiting.flash).isEmpty() ? " ser=" + name + ".ser" : " ser_failed=yes";
    appendLine(QDir(waiting.folder).filePath("faint.txt"), QString("%1 clip id=%2 result=none%3 reason=%4\n")
        .arg(utcText(std::chrono::system_clock::now()), name, file, reason));
}

// A clip that was saved has its finds. For one that was not, the squares are written.
void FaintFlashWatch::forgetWritten()
{
    std::erase_if(waiting_, [this](const Waiting& waiting) {
        const auto clip = std::find_if(closed_.begin(), closed_.end(), [&](const Closed& c) { return c.clip.clip == waiting.clip; });
        if (!waiting.clip || clip == closed_.end() || !clip->saved) return false;
        if (!*clip->saved) withoutClip(waiting, "clip_not_saved");
        return true;
    });
}

void FaintFlashWatch::end(const QString& reason)
{
    if (search_)
    {
        write(search_->finish());
        // The watch is over: nobody takes these requests any more, but the last clips are known.
        std::erase_if(waiting_, [this](Waiting& waiting) {
            if (waiting.clip) return false;
            const FaintFind& find = waiting.find;
            const auto clip = std::find_if(closed_.rbegin(), closed_.rend(), [&](const Closed& c) {
                return c.folder == folder_ && find.frameIndex >= c.firstFrame && find.frameIndex <= c.lastFrame && find.timestamp >= c.firstTime && find.timestamp <= c.lastTime;
            });
            if (clip != closed_.rend()) { inClip(waiting, clip->clip); return false; }
            withoutClip(waiting, waiting.noClip.isEmpty() ? "watch_ended" : waiting.noClip);
            return true;
        });
        forgetWritten();
        const FaintFlashSearch::Counts& c = search_->counts();
        if (const auto width = search_->likelierWidth())
        {
            std::lock_guard lock(mutex_);
            status_.advice = QString("%1 of the %2 spots left out as too sharp are only a little narrower than the %3 px the search "
                "was told. Sensor hits are much narrower, so these may be real flashes. Search again with a width of a point of light of about %4 px.")
                .arg(c.nearlyWide).arg(c.sharp).arg(settings_.pointWidthPixels, 0, 'f', 1).arg(*width, 0, 'f', 1);
        }
        const Status now = status();
        QString line = QString("%1 end searched_frames=%2 learning_frames=%3 disturbed_frames=%4 skipped_frames=%5 possible=%6 sharp=%7"
                " irregular=%8 satellites=%9")
            .arg(utcText(std::chrono::system_clock::now())).arg(c.searched).arg(c.learning).arg(c.disturbed).arg(now.skipped)
            .arg(c.possible).arg(c.sharp).arg(c.irregular).arg(c.satellites);
        line += QString(" lasting=%1").arg(c.lasting);
        line += QString(" clips=%1").arg(now.clips);
        if (!now.problem.isEmpty()) line += " problem=\"" + now.problem + "\"";
        if (!now.advice.isEmpty()) line += " advice=\"" + now.advice + "\"";
        // reason= must stay last because a reason contains spaces.
        appendLine(QDir(folder_).filePath("faint.txt"), line + " reason=" + reason + "\n");
    }
    search_.reset();
    std::lock_guard lock(mutex_);
    status_.active = false;
}

void FaintFlashWatch::stopSearching(const QString& problem)
{
    std::lock_guard lock(mutex_);
    searching_ = false;
    framesWaiting_ = 0;
    std::erase_if(queue_, [](const Queued& queued) { return std::holds_alternative<Offered>(queued.item); });
    if (status_.problem.isEmpty()) status_.problem = problem;
}
