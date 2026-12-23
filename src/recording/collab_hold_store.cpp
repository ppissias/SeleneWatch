#include "recording/collab_hold_store.h"

#include "recording/ser_reader.h"
#include "recording/ser_writer.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QStorageInfo>

#include <algorithm>
#include <cmath>
#include <map>

namespace {

using Clock = std::chrono::system_clock;

// Saved before and after the frames that a check needs, so that a second
// partner's report of the same flash can share the copy.
constexpr double kSpareSeconds = 0.5;
// How long a check waits for the last frames to arrive, and then for the disk.
constexpr auto kWaitForFrames = std::chrono::milliseconds{1500};
constexpr auto kWaitForDisk = std::chrono::seconds{20};
constexpr uint64_t kBytesBetweenDiskChecks = uint64_t{32} * 1024 * 1024;

Clock::duration seconds(double value)
{
    return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(value));
}

double secondsOf(Clock::duration value)
{
    return std::chrono::duration<double>(value).count();
}

// True when less than this would stay free. An unknown amount is no reason to stop.
bool freeSpaceBelow(const QString& folder, uint64_t bytes)
{
    const qint64 available = QStorageInfo(folder).bytesAvailable();
    return available >= 0 && static_cast<uint64_t>(available) < bytes;
}

bool isHoldFolder(const QFileInfo& folder)
{
    return folder.fileName().startsWith(QStringLiteral("hold-")) && folder.dir().dirName() == QStringLiteral("collab_cache");
}

void deleteHoldFolder(const QString& path)
{
    if (isHoldFolder(QFileInfo(path))) QDir(path).removeRecursively();
}

} // namespace

// The open file of one copy. Only the worker thread has it.
struct CollabHoldStore::Writer
{
    explicit Writer(const QString& path) : file(path), ser(file) {}
    QFile file;
    SerWriter ser;
    bool started{false};
    uint64_t bytesSinceDiskCheck{0};
};

CollabHoldStore::CollabHoldStore()
    : worker_([this](std::stop_token stop) { run(stop); })
{
}

CollabHoldStore::~CollabHoldStore()
{
    shutdown();
}

void CollabHoldStore::configure(const QString& outputRoot, uint64_t cacheBudgetBytes, uint64_t diskReserveBytes)
{
    const QString folder = outputRoot.trimmed().isEmpty() ? QString{}
        : QDir(outputRoot.trimmed()).filePath(QStringLiteral("collab_cache"));
    std::lock_guard lock(mutex_);
    cacheBudgetBytes_ = cacheBudgetBytes;
    diskReserveBytes_ = diskReserveBytes;
    if (folder == cacheDir_) return;
    for (const HoldPtr& hold : std::as_const(holds_)) release(*hold);
    cacheDir_ = folder;
    purge_ = !folder.isEmpty();
    workReady_.notify_one();
}

void CollabHoldStore::setMemory(MemoryBudget memory, size_t shareBytes, size_t captureReserveBytes)
{
    std::lock_guard lock(mutex_);
    memory_ = std::move(memory);
    shareBytes_ = shareBytes;
    captureReserveBytes_ = captureReserveBytes;
}

void CollabHoldStore::setEnabled(bool enabled)
{
    std::lock_guard lock(mutex_);
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (enabled) return;
    failUnfinished(QStringLiteral("recover_off"));
    clearMemory();
    changed_.notify_all();
}

void CollabHoldStore::setWriteDelay(std::chrono::milliseconds delay)
{
    std::lock_guard lock(mutex_);
    writeDelay_ = delay;
}

void CollabHoldStore::onFrame(const FramePtr& frame, Clock::time_point collabUtc,
    double cumDx, double cumDy, uint64_t stabGen, StabilizationState stabState,
    const StreamInfo& stream, const ObservingSite& site)
{
    if (!frame) return;
    std::lock_guard lock(mutex_);
    if (!enabled_) return;
    // A search between the pixels would mix the colours, so no frames are kept.
    rawColour_ = isRawBayer(*frame);
    if (rawColour_) return;
    stream_ = stream;
    site_ = site;

    const uint64_t number = firstNumber_ + ring_.size();
    ring_.push_back({frame, stabGen, {*frame, collabUtc, cumDx, cumDy, stabState}});
    ringBytes_ += frame->data.capacity();
    for (const HoldPtr& hold : std::as_const(holds_))
        if (!hold->end && (stabGen != hold->stabGen || collabUtc > hold->endUtc)) hold->end = number;
    trimMemory();
    workReady_.notify_one();
    changed_.notify_all();
}

void CollabHoldStore::giveWayToRecording()
{
    std::lock_guard lock(mutex_);
    failUnfinished(QStringLiteral("recording_needs_the_disk"));
}

bool CollabHoldStore::belongs(const Hold& hold, const RingFrame& frame) const
{
    return frame.stabGen == hold.stabGen && frame.meta.collabUtc >= hold.startUtc && frame.meta.collabUtc <= hold.endUtc;
}

const CollabHoldStore::RingFrame* CollabHoldStore::nextFrame(Hold& hold) const
{
    if (hold.complete || !hold.failReason.isEmpty() || hold.deleteFiles) return nullptr;
    hold.next = std::max(hold.next, firstNumber_);
    const uint64_t end = std::min(hold.end.value_or(firstNumber_ + ring_.size()), firstNumber_ + ring_.size());
    for (; hold.next < end; ++hold.next)
    {
        const RingFrame& frame = ring_[static_cast<size_t>(hold.next - firstNumber_)];
        if (belongs(hold, frame)) return &frame;
    }
    return nullptr;
}

double CollabHoldStore::bytesPerSecond() const
{
    if (ring_.size() < 2) return 0.0;
    const double span = secondsOf(ring_.back().meta.collabUtc - ring_.front().meta.collabUtc);
    const size_t withoutLast = ringBytes_ - ring_.back().frame->data.capacity();
    return span > 0.0 ? static_cast<double>(withoutLast) / span : 0.0;
}

// Frames leave when they are too old and written. When the memory is full they
// leave in any case. That happens all the time with a fast camera, so a copy
// that has not begun starts with a later frame. One with a hole is of no use.
void CollabHoldStore::trimMemory()
{
    const auto oldest = ring_.back().meta.collabUtc - seconds(kMemorySeconds);
    while (ring_.size() > 1)
    {
        const MemoryUsage used = memory_.usage();
        const bool full = ringBytes_ > shareBytes_ || used.limit - used.used < captureReserveBytes_;
        if (!full && ring_.front().meta.collabUtc >= oldest) return;
        for (const HoldPtr& hold : std::as_const(holds_))
        {
            if (nextFrame(*hold) != &ring_.front()) continue;
            if (!full) return;
            if (hold->begun) fail(*hold, QStringLiteral("not_enough_memory"));
        }
        ringBytes_ -= ring_.front().frame->data.capacity();
        ring_.pop_front();
        ++firstNumber_;
    }
}

void CollabHoldStore::clearMemory()
{
    firstNumber_ += ring_.size();
    ring_.clear();
    ringBytes_ = 0;
}

void CollabHoldStore::release(Hold& hold)
{
    hold.owners.clear();
    hold.keptForObserver = false;
    hold.deleteFiles = true;
    workReady_.notify_one();
    changed_.notify_all();
}

// The files go at once. The reason stays for the owners.
void CollabHoldStore::fail(Hold& hold, const QString& reason)
{
    if (!hold.failReason.isEmpty()) return;
    hold.failReason = reason;
    hold.end = hold.next;
    hold.deleteFiles = true;
    workReady_.notify_one();
    changed_.notify_all();
}

void CollabHoldStore::failUnfinished(const QString& reason)
{
    for (const HoldPtr& hold : std::as_const(holds_))
        if (!hold->complete && !hold->deleteFiles) fail(*hold, reason);
}

CollabHoldStore::HoldPtr CollabHoldStore::holdOf(const QString& ownerKey) const
{
    for (const HoldPtr& hold : holds_)
        if (hold->owners.contains(ownerKey)) return hold;
    return {};
}

bool CollabHoldStore::requestNoticeHold(const QString& ownerKey, Clock::time_point captureUtc,
    Clock::time_point expiresAt, const LockedLunarSolve& lockedSolve, uint64_t stabGen, double spanSec)
{
    if (ownerKey.isEmpty() || !lockedSolve.view.valid) return false;
    const auto now = Clock::now();
    expiresAt = std::clamp(expiresAt, now + seconds(5.0), now + seconds(kLongestHoldSeconds));
    const auto neededFrom = captureUtc - seconds(spanSec);
    const auto neededTo = captureUtc + seconds(spanSec);

    std::lock_guard lock(mutex_);
    if (!enabled_ || cacheDir_.isEmpty()) return false;
    HoldPtr hold = holdOf(ownerKey);
    for (auto it = holds_.cbegin(); !hold && it != holds_.cend(); ++it)
        if (!it.value()->deleteFiles && it.value()->stabGen == stabGen
            && it.value()->startUtc <= neededFrom && it.value()->endUtc >= neededTo) hold = it.value();
    if (hold)
    {
        hold->owners.insert(ownerKey);
        hold->expiresAt = std::max(hold->expiresAt, expiresAt);
        return hold->failReason.isEmpty();
    }

    hold = std::make_shared<Hold>();
    hold->id = nextHoldId_++;
    hold->folder = QDir(cacheDir_).filePath(QStringLiteral("hold-%1").arg(hold->id));
    hold->startUtc = neededFrom - seconds(kSpareSeconds);
    hold->endUtc = neededTo + seconds(kSpareSeconds);
    hold->expiresAt = expiresAt;
    hold->owners.insert(ownerKey);
    hold->lockedSolve = lockedSolve;
    hold->stabGen = stabGen;
    hold->stream = stream_;
    hold->site = site_;
    hold->next = firstNumber_;
    hold->expectedBytes = static_cast<uint64_t>(bytesPerSecond() * secondsOf(hold->endUtc - hold->startUtc));
    // The flash can be over already: then the last frames are in memory too.
    for (size_t i = 0; i < ring_.size() && !hold->end; ++i)
        if (ring_[i].stabGen == stabGen && ring_[i].meta.collabUtc > hold->endUtc) hold->end = firstNumber_ + i;
    holds_.insert(hold->id, hold);

    uint64_t planned = 0;
    for (const HoldPtr& other : std::as_const(holds_))
        if (!other->deleteFiles) planned += other->complete ? other->bytesOnDisk : std::max(other->expectedBytes, other->bytesOnDisk);
    if (rawColour_) fail(*hold, QStringLiteral("raw_bayer_unsupported"));
    else if (hold->end && !nextFrame(*hold)) fail(*hold, QStringLiteral("frames_expired_before_report"));
    else if (planned > cacheBudgetBytes_) fail(*hold, QStringLiteral("cache_limit"));
    workReady_.notify_one();
    return hold->failReason.isEmpty();
}

void CollabHoldStore::cancelNoticeHold(const QString& ownerKey)
{
    std::lock_guard lock(mutex_);
    const HoldPtr hold = holdOf(ownerKey);
    if (!hold) return;
    hold->owners.remove(ownerKey);
    if (hold->owners.isEmpty() && !hold->keptForObserver) release(*hold);
}

QString CollabHoldStore::keepUntilWatchEnds(const QString& ownerKey)
{
    std::lock_guard lock(mutex_);
    const HoldPtr hold = holdOf(ownerKey);
    if (!hold || hold->deleteFiles) return {};
    hold->keptForObserver = true;
    return hold->folder;
}

CollabKeptFrames CollabHoldStore::acquireFrames(const QString& ownerKey)
{
    CollabKeptFrames kept;
    std::unique_lock lock(mutex_);
    const HoldPtr hold = holdOf(ownerKey);
    if (!hold)
    {
        kept.failReason = QStringLiteral("frames_not_kept");
        return kept;
    }
    // The files stay while this exists. The reader below closes them first.
    ++hold->readers;
    std::shared_ptr<void> pin(nullptr, [this, hold](void*) {
        std::lock_guard unpin(mutex_);
        --hold->readers;
        workReady_.notify_one();
    });
    const auto stopped = [&] { return hold->deleteFiles || stopping_; };
    if (!changed_.wait_for(lock, kWaitForFrames, [&] { return hold->end || stopped(); }))
    {
        hold->end = firstNumber_ + ring_.size(); // The camera sends no more.
        workReady_.notify_one();
    }
    changed_.wait_for(lock, kWaitForDisk, [&] { return hold->complete || stopped(); });
    if (!hold->complete || stopped())
    {
        kept.failReason = !hold->failReason.isEmpty() ? hold->failReason
            : stopped() ? QStringLiteral("frames_not_kept") : QStringLiteral("disk_too_slow");
        lock.unlock(); // The pin needs it.
        return kept;
    }
    kept.frames = hold->written;
    kept.lockedSolve = hold->lockedSolve;
    kept.stream = hold->stream;
    kept.site = hold->site;
    kept.sourceLabel = QStringLiteral("collab_cache/%1").arg(QFileInfo(hold->folder).fileName());
    kept.clipByteLimit = shareBytes_ / 2;
    const MemoryBudget memory = memory_;
    const size_t reserve = captureReserveBytes_;
    lock.unlock();
    if (kept.frames.empty())
    {
        kept.failReason = QStringLiteral("frames_expired_before_report");
        return kept;
    }

    struct Copy
    {
        std::shared_ptr<void> pin;
        SerReader reader;
        std::vector<FrameInfo> info;
    };
    auto copy = std::make_shared<Copy>();
    copy->pin = std::move(pin);
    std::string error;
    const auto path = QDir(hold->folder).filePath(QStringLiteral("hold.ser")).toStdWString();
    if (!copy->reader.open(path, 30.0, error) || copy->reader.frameCount() != static_cast<int>(kept.frames.size()))
    {
        kept.failReason = QStringLiteral("temporary_copy_unreadable");
        return kept;
    }
    for (const auto& frame : kept.frames) copy->info.push_back(frame.info);
    kept.load = [copy, memory, reserve](size_t index) -> FramePtr {
        const MemoryUsage used = memory.usage();
        if (used.limit - used.used < reserve + copy->reader.frameBytes()) throw MemoryLimitError();
        auto frame = std::make_shared<Frame>(memory);
        frame->data.resize(copy->reader.frameBytes());
        std::string problem;
        if (!copy->reader.readFrame(static_cast<int>(index), *frame, problem)) return {};
        static_cast<FrameInfo&>(*frame) = copy->info[index]; // The exact times, and the marks that SER does not have.
        return frameIsWhole(*frame) ? frame : nullptr;
    };
    kept.ok = true;
    return kept;
}

void CollabHoldStore::clearAll()
{
    std::lock_guard lock(mutex_);
    clearMemory();
    for (const HoldPtr& hold : std::as_const(holds_)) release(*hold);
}

void CollabHoldStore::waitIdle()
{
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return !workerBusy_ && !nextWork(); });
}

void CollabHoldStore::shutdown()
{
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        enabled_ = false;
        clearMemory();
        for (const HoldPtr& hold : std::as_const(holds_)) release(*hold);
        workReady_.notify_all();
        changed_.notify_all();
    }
    if (worker_.joinable()) worker_.join();
}

CollabHoldStoreStatus CollabHoldStore::status() const
{
    std::lock_guard lock(mutex_);
    CollabHoldStoreStatus status;
    status.enabled = enabled_;
    for (const HoldPtr& hold : holds_) status.activeHolds += hold->deleteFiles ? 0 : 1;
    if (const double rate = bytesPerSecond(); rate > 0.0)
        status.memorySeconds = std::min(kMemorySeconds, static_cast<double>(shareBytes_) / rate);
    status.cachedBytes = cachedBytes_;
    return status;
}

void CollabHoldStore::removeExpired()
{
    const auto now = Clock::now();
    for (auto it = holds_.begin(); it != holds_.end();)
    {
        Hold& hold = **it;
        const bool expired = now >= hold.expiresAt && !hold.keptForObserver && hold.readers == 0;
        if (expired && !hold.owners.isEmpty()) release(hold);
        if (hold.filesGone && hold.owners.isEmpty()) it = holds_.erase(it);
        else ++it;
    }
}

std::optional<CollabHoldStore::Work> CollabHoldStore::nextWork()
{
    if (purge_) return Work{Step::Purge, {}, {}};
    for (const HoldPtr& hold : std::as_const(holds_))
        if (hold->deleteFiles && !hold->filesGone && hold->readers == 0) return Work{Step::Delete, hold, {}};
    // The oldest frame first, so that the copies progress together and the memory empties.
    std::optional<Work> next;
    uint64_t oldest = 0;
    for (const HoldPtr& hold : std::as_const(holds_))
    {
        if (hold->deleteFiles || hold->complete) continue;
        if (!hold->opened) return Work{Step::Open, hold, {}};
        const RingFrame* frame = nextFrame(*hold);
        if (frame && (!next || hold->next < oldest))
        {
            next = Work{Step::Write, hold, *frame};
            oldest = hold->next;
        }
        else if (!frame && hold->end && hold->next >= *hold->end) return Work{Step::Complete, hold, {}};
    }
    return next;
}

void CollabHoldStore::run(std::stop_token stop)
{
    std::map<uint64_t, std::unique_ptr<Writer>> writers;
    while (true)
    {
        Work work;
        std::chrono::milliseconds delay{0};
        {
            std::unique_lock lock(mutex_);
            workerBusy_ = false;
            removeExpired();
            std::optional<Work> next = nextWork();
            if (!next)
            {
                changed_.notify_all();
                if (stopping_ || stop.stop_requested()) return;
                workReady_.wait_for(lock, std::chrono::seconds(2));
                continue;
            }
            workerBusy_ = true;
            delay = writeDelay_;
            work = std::move(*next);
            if (work.step == Step::Purge) purge_ = false;
            if (work.step == Step::Write)
            {
                ++work.hold->next;
                work.hold->begun = true;
            }
            work.hold = work.hold ? work.hold : std::make_shared<Hold>();
            if (work.step == Step::Purge) work.hold->folder = cacheDir_;
        }

        const uint64_t id = work.hold->id;
        switch (work.step)
        {
        case Step::Purge:
            for (const QFileInfo& old : QDir(work.hold->folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
                deleteHoldFolder(old.absoluteFilePath());
            break;
        case Step::Delete:
        {
            writers.erase(id);
            deleteHoldFolder(work.hold->folder);
            std::lock_guard lock(mutex_);
            work.hold->filesGone = true;
            cachedBytes_ -= std::exchange(work.hold->bytesOnDisk, 0);
            work.hold->written.clear();
            break;
        }
        case Step::Open:
        {
            uint64_t reserve = 0;
            {
                std::lock_guard lock(mutex_);
                reserve = diskReserveBytes_ ? diskReserveBytes_ + work.hold->expectedBytes : 0;
            }
            QString problem;
            if (!QDir().mkpath(work.hold->folder)) problem = QStringLiteral("disk_write_failed");
            else if (freeSpaceBelow(work.hold->folder, reserve)) problem = QStringLiteral("disk_reserve");
            else
            {
                auto writer = std::make_unique<Writer>(QDir(work.hold->folder).filePath(QStringLiteral("hold.ser")));
                if (!writer->file.open(QIODevice::ReadWrite | QIODevice::Truncate)) problem = QStringLiteral("disk_write_failed");
                else writers[id] = std::move(writer);
            }
            std::lock_guard lock(mutex_);
            work.hold->opened = true;
            if (!problem.isEmpty()) fail(*work.hold, problem);
            break;
        }
        case Step::Write:
            if (delay.count() > 0) std::this_thread::sleep_for(delay);
            write(work, *writers.at(id));
            break;
        case Step::Complete:
        {
            QString error;
            Writer& writer = *writers.at(id);
            const bool good = !writer.started || (writer.ser.finish(error) && writer.file.flush());
            writers.erase(id);
            std::lock_guard lock(mutex_);
            if (good) work.hold->complete = true;
            else fail(*work.hold, QStringLiteral("disk_write_failed"));
            changed_.notify_all();
            break;
        }
        }
    }
}

void CollabHoldStore::write(const Work& work, Writer& writer)
{
    Hold& hold = *work.hold;
    const Frame& frame = *work.frame.frame;
    QString error;
    bool good = true;
    if (!writer.started)
        good = writer.started = writer.ser.start(frame, hold.stream.camera, error, frame.testSource || frame.replayed,
            hold.site.telescope, work.frame.meta.collabUtc);
    good = good && writer.ser.append(frame, error);

    const uint64_t bytes = frame.data.size();
    writer.bytesSinceDiskCheck += bytes;
    const bool checkDisk = writer.bytesSinceDiskCheck >= kBytesBetweenDiskChecks;
    if (checkDisk) writer.bytesSinceDiskCheck = 0;
    uint64_t reserve = 0;
    {
        std::lock_guard lock(mutex_);
        reserve = diskReserveBytes_;
    }
    const bool diskFull = checkDisk && reserve > 0 && freeSpaceBelow(hold.folder, reserve);

    std::lock_guard lock(mutex_);
    if (good)
    {
        hold.written.push_back(work.frame.meta);
        hold.bytesOnDisk += bytes;
        cachedBytes_ += bytes;
    }
    if (!good) fail(hold, QStringLiteral("disk_write_failed"));
    else if (diskFull) fail(hold, QStringLiteral("disk_reserve"));
    else if (cachedBytes_ > cacheBudgetBytes_) fail(hold, QStringLiteral("cache_limit"));
}
