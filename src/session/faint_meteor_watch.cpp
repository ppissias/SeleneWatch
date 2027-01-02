#include "session/faint_meteor_watch.h"

#include "recording/metadata_text.h"
#include "recording/output_paths.h"
#include "selenewatch_version.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QStringList>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

using std::chrono::nanoseconds;

constexpr double kFirstSeconds = 0.5;   // Of frames, to know the frame rate at the start.
constexpr double kDecideSeconds = 10;   // Of frames, for every decision after that.
constexpr double kMostBusy = 0.8;       // Of the time: with more, frames would soon be skipped.
constexpr int kCoarserCells = 3;
// So many searched pictures a second are as good as 25 to 50. Without some room a
// camera at the border would change its mind again and again.
constexpr double kFewestPictures = 24, kMostPictures = 52;
constexpr size_t kPicturesWaiting = 4;
constexpr size_t kPicturesToDecide = 3; // A find needs three in a row.
constexpr double kEndedSeconds = 1;     // A find that has not gone on for so long is written.

double seconds(nanoseconds time) { return std::chrono::duration<double>(time).count(); }

bool appendLine(const QString& path, const QString& line)
{
    QFile file(path);
    if (!file.open(QIODevice::Append | QIODevice::Text)) return false;
    const QByteArray utf8 = line.toUtf8();
    return file.write(utf8) == utf8.size() && file.flush();
}

QString placeText(const StreakPlace& place) { return QString("(%1,%2)").arg(place.x, 0, 'f', 1).arg(place.y, 0, 'f', 1); }

// What became of a find's clip, as the faint search of the Flashes watch says it.
QString clipText(const std::optional<FaintClipAnswer>& clip)
{
    using Result = FaintClipAnswer::Result;
    if (!clip) return "result=none reason=watch_ended";
    if (clip->result == Result::Gone) return "result=none reason=left_memory";
    return QString("result=%1 clip_frame=%2 clip_time=%3").arg(clip->result == Result::Own ? "own" : "joined")
        .arg(clip->clipFrame).arg(captureUtcText(clip->clipTime, clip->clipTimeKnown));
}

} // namespace

bool StreakPace::add(uint64_t frameIndex, nanoseconds time, nanoseconds work)
{
    if (!first_ || frameIndex <= first_->frameIndex || time <= first_->time)
    {
        first_ = Start{frameIndex, time};
        work_ = {};
        return false;
    }
    work_ += work;
    const double passed = seconds(time - first_->time);
    if (passed < (framesPerSecond_ > 0 ? kDecideSeconds : kFirstSeconds)) return false;
    framesPerSecond_ = static_cast<double>(frameIndex - first_->frameIndex) / passed;
    const bool tooBusy = seconds(work_) > kMostBusy * passed;
    first_ = Start{frameIndex, time};
    work_ = {};

    int together = framesTogether_;
    if (framesPerSecond_ < kFewestFrames) together = 0;
    else if (!together || framesPerSecond_ < kFewestPictures * together || framesPerSecond_ > kMostPictures * together)
        together = FaintStreakSearch::framesTogether(framesPerSecond_);
    const int cells = tooBusy ? kCoarserCells : cellPixels_;
    return std::exchange(framesTogether_, together) != together || std::exchange(cellPixels_, cells) != cells;
}

FaintMeteorWatch::FaintMeteorWatch() : thread_([this] { stopSearching("Not enough memory for the search for faint meteors."); }) {}

FaintMeteorWatch::~FaintMeteorWatch()
{
    finish("the program closed");
    waitIdle();
}

void FaintMeteorWatch::start(const QString& watchFolder, const DetectionMask& mask)
{
    std::lock_guard lock(mutex_);
    if (status_.active) return;
    status_ = {};
    status_.active = true;
    searching_ = true;
    finishQueued_ = false;
    finds_.clear();
    asked_ = mask;
    thread_.add([this, watchFolder, mask] { begin(watchFolder, mask); });
}

void FaintMeteorWatch::leaveOut(const DetectionMask& mask)
{
    std::lock_guard lock(mutex_);
    if (!searching_ || asked_ == mask) return;
    asked_ = mask;
    thread_.add([this, mask] { mask_ = mask; newSearch(); });
}

void FaintMeteorWatch::offer(const FramePtr& frame)
{
    std::unique_lock lock(mutex_);
    if (!searching_ || !frame) return;
    ++status_.frames;
    const size_t most = kPicturesWaiting * static_cast<size_t>(std::max(1, status_.framesTogether));
    lock.unlock(); // The search takes it, and a played recording waits for the search.
    if (thread_.offer(frame, most, [this](const FramePtr& f) { search(f); })) return;
    lock.lock();
    ++status_.skipped;
}

void FaintMeteorWatch::interrupted()
{
    std::lock_guard lock(mutex_);
    if (!searching_) return;
    thread_.addInterruption([this] {
        pace_.restart();
        if (search_) search_->forgetSky();
    });
}

std::vector<FaintStreak> FaintMeteorWatch::takeFinds()
{
    std::lock_guard lock(mutex_);
    return finishQueued_ ? std::vector<FaintStreak>{} : std::exchange(finds_, {});
}

void FaintMeteorWatch::clipAnswered(int id, const FaintClipAnswer& answer)
{
    thread_.add([this, id, answer] {
        // A find that goes on is answered again. The first clip holds its beginning.
        if (const auto find = unwritten_.find(id); find != unwritten_.end() && !find->second.clip) find->second.clip = answer;
    });
}

void FaintMeteorWatch::finish(const QString& reason)
{
    std::lock_guard lock(mutex_);
    if (!status_.active || finishQueued_) return;
    searching_ = false;
    finishQueued_ = true;
    thread_.add([this, reason] { end(reason); });
}

FaintMeteorWatch::Status FaintMeteorWatch::status() const
{
    std::lock_guard lock(mutex_);
    return status_;
}

bool FaintMeteorWatch::searching() const
{
    std::lock_guard lock(mutex_);
    return searching_;
}

size_t FaintMeteorWatch::lookBack() const
{
    std::lock_guard lock(mutex_);
    if (!searching_ || !status_.framesTogether) return 0;
    // One more waits to be handed out, and one is being searched.
    return (kPicturesToDecide + kPicturesWaiting) * static_cast<size_t>(status_.framesTogether) + 2;
}

void FaintMeteorWatch::begin(const QString& folder, const DetectionMask& mask)
{
    file_ = QDir(folder).filePath("faint_meteors.txt");
    mask_ = mask;
    pace_ = {};
    search_.reset();
    stopped_ = false;
    earlierFinds_ = 0;
    earlierReady_ = {};
    unwritten_.clear();
    const QString head = QString("# SeleneWatch search for faint meteors (Feature-148): lights that moved on by the same step on three searched pictures or more.\n"
        "# Places are pixels of the camera. A picture is one frame, or several added together. sigma is for the best three pictures together.\n"
        "software: SeleneWatch %1\nmin_sigma: %2\n")
        .arg(QStringLiteral(SELENEWATCH_VERSION)).arg(StreakSearchSettings{}.minSigma, 0, 'g', 4);
    if (!ensureOutputFolder(folder) || !appendLine(file_, head)) stopSearching("Could not write faint_meteors.txt.");
}

void FaintMeteorWatch::newSearch()
{
    if (search_)
    {
        earlierReady_ += search_->counts().ready;
        earlierFinds_ = status().finds;
    }
    search_.reset();
    if (pace_.framesTogether())
    {
        StreakSearchSettings settings;
        settings.framesTogether = pace_.framesTogether();
        settings.cellPixels = pace_.cellPixels();
        settings.mask = mask_;
        search_.emplace(settings);
    }
}

void FaintMeteorWatch::search(const FramePtr& frame)
{
    if (stopped_ || file_.isEmpty()) return;
    const auto begun = std::chrono::steady_clock::now();
    look(*frame);
    if (const auto delay = searchDelay_.load(); delay.count() > 0) std::this_thread::sleep_for(delay);
    // A played recording waits for the search, which can take its time.
    const nanoseconds work = frame->replayed ? nanoseconds{} : std::chrono::steady_clock::now() - begun;
    const nanoseconds time = frame->intervalTime();
    if (pace_.add(frame->frameIndex, time, work))
    {
        newSearch();
        if (!appendLine(file_, QString("%1 searching first_frame=%2 frames_per_second=%3 frames_together=%4 cell_px=%5\n")
                .arg(captureUtcText(frame->timestamp, frame->timestampKnown)).arg(frame->frameIndex + 1)
                .arg(pace_.framesPerSecond(), 0, 'f', 1).arg(pace_.framesTogether()).arg(pace_.cellPixels())))
            stopSearching("Could not write faint_meteors.txt.");
    }
    writeEnded(time);
    std::lock_guard lock(mutex_);
    status_.framesPerSecond = pace_.framesPerSecond();
    status_.framesTogether = pace_.framesTogether();
    status_.cellPixels = pace_.cellPixels();
    status_.readySeconds = seconds(earlierReady_ + (search_ ? search_->counts().ready : nanoseconds{}));
}

void FaintMeteorWatch::look(const Frame& frame)
{
    if (!search_) return;
    for (FaintStreak& found : search_->add(frame))
    {
        found.id += earlierFinds_;
        Listed& listed = unwritten_[found.id];
        listed.seen = frame.intervalTime();
        listed.streak = found;
        std::lock_guard lock(mutex_);
        status_.finds = std::max(status_.finds, found.id);
        const auto waiting = std::find_if(finds_.begin(), finds_.end(), [&](const FaintStreak& other) { return other.id == found.id; });
        if (waiting != finds_.end()) *waiting = std::move(found);
        else finds_.push_back(std::move(found));
    }
}

// Without a time: all of them, because the watch ends.
void FaintMeteorWatch::writeEnded(std::optional<nanoseconds> now)
{
    for (auto next = unwritten_.begin(); next != unwritten_.end();)
    {
        const auto& [id, find] = *next;
        if (now && (!find.clip || seconds(*now - find.seen) < kEndedSeconds)) { ++next; continue; }
        const FaintStreak& streak = find.streak;
        const StreakPlace &first = streak.places.front(), &last = streak.places.back();
        QStringList each;
        for (const StreakPlace& place : streak.places) each << QString::number(place.sigma, 'f', 1);
        QString line = QString("%1 find id=%2 first_frame=%3 last_frame=%4 pictures=%5 seconds=%6 from=%7 to=%8")
            .arg(captureUtcText(first.firstTime, streak.timestampKnown), QString("%1").arg(id, 3, 10, QChar('0'))).arg(first.firstFrame).arg(last.lastFrame)
            .arg(streak.places.size()).arg(std::chrono::duration<double>(last.firstTime - first.firstTime).count(), 0, 'f', 3)
            .arg(placeText(first), placeText(last));
        line += QString(" px_per_s=%1 sigma=%2 sigmas=%3 ").arg(streak.pixelsPerSecond, 0, 'f', 1).arg(streak.sigma, 0, 'f', 1).arg(each.join(','));
        if (streak.testFrames) line += "contains_test_signal=yes ";
        if (!appendLine(file_, line + clipText(find.clip) + "\n")) stopSearching("Could not write faint_meteors.txt.");
        next = unwritten_.erase(next);
    }
}

void FaintMeteorWatch::end(const QString& reason)
{
    writeEnded(std::nullopt);
    search_.reset();
    const Status now = status();
    QString line = QString("%1 end searched_s=%2 frames=%3 skipped_frames=%4 finds=%5").arg(utcText(std::chrono::system_clock::now()))
        .arg(now.readySeconds, 0, 'f', 1).arg(now.frames).arg(now.skipped).arg(now.finds);
    if (!now.problem.isEmpty()) line += " problem=\"" + now.problem + "\"";
    line += " note=\"" + faintMeteorLine(now) + "\"";
    // reason= must stay last because a reason contains spaces.
    appendLine(file_, line + " reason=" + reason + "\n");
    std::lock_guard lock(mutex_);
    status_.active = false;
}

void FaintMeteorWatch::stopSearching(const QString& problem)
{
    stopped_ = true;
    {
        std::lock_guard lock(mutex_);
        searching_ = false;
        if (status_.problem.isEmpty()) status_.problem = problem;
    }
    thread_.dropFrames();
}

QString faintMeteorLine(const FaintMeteorWatch::Status& status)
{
    if (!status.problem.isEmpty()) return status.problem;
    if (!(status.framesPerSecond > 0)) return "Faint meteors: waiting for the first frames.";
    if (!status.framesTogether)
        return QString("Faint meteors: not searched. The camera gives %1 frames a second, and the search needs %2. Use a shorter exposure.")
            .arg(status.framesPerSecond, 0, 'f', 1).arg(StreakPace::kFewestFrames);
    QString text = QString("Faint meteors: %1 found. ").arg(status.finds);
    const double missed = status.frames ? 100.0 * static_cast<double>(status.skipped) / static_cast<double>(status.frames) : 0;
    if (!status.skipped) text += "Every frame is searched.";
    else if (missed < 1) text += QString("%1 of %2 frames were not searched.").arg(status.skipped).arg(status.frames);
    else text += QString("%1% of the frames are not searched. Use a smaller camera area or a longer exposure.").arg(std::lround(missed));
    if (status.cellPixels >= kCoarserCells) text += " It looks less finely, because this computer needs the time.";
    if (status.framesTogether > 1)
        text += QString(" At %1 frames a second, %2 are added together. An exposure of 33 ms would give 30 a second, with less noise and less data.")
            .arg(std::lround(status.framesPerSecond)).arg(status.framesTogether);
    else if (status.framesPerSecond < kFewestPictures)
        text += QString(" With %1 frames a second, short meteors are missed.").arg(std::lround(status.framesPerSecond));
    return text;
}
