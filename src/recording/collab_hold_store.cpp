#include "recording/collab_hold_store.h"

#include "recording/ser_reader.h"
#include "recording/ser_writer.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStorageInfo>
#include <QtCore/QTextStream>

#include <algorithm>
#include <cmath>
#include <map>

namespace {

constexpr qint64 kMaxHoldWaitMs = 1500;

qint64 toEpochMs(std::chrono::system_clock::time_point t)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count();
}

std::chrono::system_clock::time_point fromEpochMs(qint64 ms)
{
    return std::chrono::system_clock::time_point{std::chrono::milliseconds{ms}};
}

std::chrono::milliseconds secToMs(double sec)
{
    return std::chrono::milliseconds{static_cast<qint64>(std::llround(sec * 1000.0))};
}

QJsonObject serializeLockedSolve(const LockedLunarSolve& locked, uint64_t stabGen)
{
    const LunarView& v = locked.view;
    QJsonObject obj{
        {QStringLiteral("valid"), v.valid},
        {QStringLiteral("solved"), v.solved},
        {QStringLiteral("path"), v.path},
        {QStringLiteral("cx"), v.cx},
        {QStringLiteral("cy"), v.cy},
        {QStringLiteral("radius_px"), v.radiusPx},
        {QStringLiteral("rho_deg"), v.rhoDeg},
        {QStringLiteral("parity"), v.parity},
        {QStringLiteral("lon0_deg"), v.lon0Deg},
        {QStringLiteral("lat0_deg"), v.lat0Deg},
        {QStringLiteral("scale_km_per_px"), v.scaleKmPerPx},
        {QStringLiteral("undated_estimate"), v.undatedEstimate},
        {QStringLiteral("libration_fitted"), v.librationFitted},
        {QStringLiteral("base_sensor_dx"), locked.baseSensorDx},
        {QStringLiteral("base_sensor_dy"), locked.baseSensorDy},
        {QStringLiteral("solved_at_utc_ms"), toEpochMs(locked.solvedAtUtc)},
        {QStringLiteral("stab_gen"), static_cast<qint64>(stabGen)},
    };
    if (v.frameCenter)
    {
        obj.insert(QStringLiteral("frame_center_lat"), v.frameCenter->latDeg);
        obj.insert(QStringLiteral("frame_center_lon"), v.frameCenter->lonDeg);
    }
    return obj;
}

bool deserializeLockedSolve(const QString& path, LockedLunarSolve& out, uint64_t& stabGenOut)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    if (obj.isEmpty()) return false;
    LunarView& v = out.view;
    v.valid = obj.value(QStringLiteral("valid")).toBool();
    v.solved = obj.value(QStringLiteral("solved")).toBool();
    v.path = obj.value(QStringLiteral("path")).toString();
    v.cx = obj.value(QStringLiteral("cx")).toDouble();
    v.cy = obj.value(QStringLiteral("cy")).toDouble();
    v.radiusPx = obj.value(QStringLiteral("radius_px")).toDouble();
    v.rhoDeg = obj.value(QStringLiteral("rho_deg")).toDouble();
    v.parity = obj.value(QStringLiteral("parity")).toInt(1);
    v.lon0Deg = obj.value(QStringLiteral("lon0_deg")).toDouble();
    v.lat0Deg = obj.value(QStringLiteral("lat0_deg")).toDouble();
    v.scaleKmPerPx = obj.value(QStringLiteral("scale_km_per_px")).toDouble();
    v.undatedEstimate = obj.value(QStringLiteral("undated_estimate")).toBool();
    v.librationFitted = obj.value(QStringLiteral("libration_fitted")).toBool();
    if (obj.contains(QStringLiteral("frame_center_lat")) && obj.contains(QStringLiteral("frame_center_lon")))
    {
        v.frameCenter = SelenographicCoord{
            obj.value(QStringLiteral("frame_center_lat")).toDouble(),
            obj.value(QStringLiteral("frame_center_lon")).toDouble(),
        };
    }
    out.baseSensorDx = obj.value(QStringLiteral("base_sensor_dx")).toDouble();
    out.baseSensorDy = obj.value(QStringLiteral("base_sensor_dy")).toDouble();
    out.solvedAtUtc = fromEpochMs(obj.value(QStringLiteral("solved_at_utc_ms")).toVariant().toLongLong());
    stabGenOut = static_cast<uint64_t>(obj.value(QStringLiteral("stab_gen")).toVariant().toLongLong());
    return v.valid && v.radiusPx > 0.0;
}

uint64_t folderBytes(const QString& dirPath)
{
    uint64_t total = 0;
    QDir dir(dirPath);
    for (const QFileInfo& fi : dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot))
        total += static_cast<uint64_t>(std::max<qint64>(0, fi.size()));
    return total;
}

// Per-hold open file handles owned exclusively by the CollabHoldStore writer thread.
struct OpenHoldWriter
{
    QString dirPath;
    QFile serFile;
    std::unique_ptr<SerWriter> ser;
    QFile metaFile;
    StreamInfo stream;
    ObservingSite site;
    bool started{false};
    bool failed{false};
    uint64_t writtenCount{0};
};

} // namespace

CollabHoldStore::CollabHoldStore()
    : worker_([this](std::stop_token stop) { workerLoop(stop); })
{
}

CollabHoldStore::~CollabHoldStore()
{
    shutdown();
}

void CollabHoldStore::configure(const QString& outputRoot, uint64_t cacheBudgetBytes,
    uint64_t diskReserveBytes, size_t liveRingMaxBytes)
{
    QString newCacheDir;
    if (!outputRoot.trimmed().isEmpty())
        newCacheDir = QDir(outputRoot.trimmed()).filePath(QStringLiteral("collab_cache"));

    std::lock_guard lock(mutex_);
    cacheBudgetBytes_ = std::max<uint64_t>(uint64_t{64} * 1024 * 1024, cacheBudgetBytes);
    diskReserveBytes_ = diskReserveBytes;
    liveRingMaxBytes_ = std::max<size_t>(size_t{16} * 1024 * 1024, liveRingMaxBytes);
    if (newCacheDir != cacheDir_)
    {
        for (auto& h : holds_)
        {
            h->openForAppending = false;
            h->deleting = true;
            if (!h->deleted && h->readerPins == 0)
            {
                enqueueLocked({JobKind::Delete, h->id, {}, {}, {}, {}, 0, h->dirPath});
                h->deleted = true;
            }
        }
        cacheDir_ = newCacheDir;
        purgeStaleCacheDirsLocked();
    }
    cv_.notify_one();
}

void CollabHoldStore::purgeStaleCacheDirsLocked()
{
    if (cacheDir_.isEmpty()) return;
    QDir root(cacheDir_);
    if (!root.exists()) return;
    const QString cleanRoot = QDir::cleanPath(root.absolutePath());
    for (const QFileInfo& fi : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        if (!fi.fileName().startsWith(QStringLiteral("hold-"))) continue;
        const QString full = QDir::cleanPath(fi.absoluteFilePath());
        if (full.startsWith(cleanRoot + QLatin1Char('/')))
            QDir(full).removeRecursively();
    }
}

void CollabHoldStore::setEnabled(bool enabled)
{
    enabled_.store(enabled, std::memory_order_release);
    if (!enabled)
    {
        std::lock_guard lock(mutex_);
        liveRing_.clear();
        liveRingBytes_ = 0;
    }
}

void CollabHoldStore::onFrame(const FramePtr& frame, std::chrono::system_clock::time_point collabUtc,
    double cumDx, double cumDy, uint64_t stabGen, StabilizationState stabState,
    const StreamInfo& stream, const ObservingSite& site)
{
    if (!enabled_.load(std::memory_order_acquire) || !frame) return;

    std::lock_guard lock(mutex_);
    lastStream_ = stream;
    lastSite_ = site;
    const size_t fBytes = frame->data.size();
    CollabFrameMeta meta{frame, collabUtc, cumDx, cumDy, stabGen, stabState};
    liveRing_.push_back(meta);
    liveRingBytes_ += fBytes;

    const auto cutoff = collabUtc - secToMs(kLiveRingHorizonSec);
    while (liveRing_.size() > 1 && (liveRing_.front().collabUtc < cutoff || liveRingBytes_ > liveRingMaxBytes_))
    {
        liveRingBytes_ -= liveRing_.front().frame ? liveRing_.front().frame->data.size() : 0;
        liveRing_.pop_front();
    }

    bool woke = false;
    for (auto& h : holds_)
    {
        if (!h->openForAppending || h->deleting) continue;
        if (stabGen != h->stabGen)
        {
            h->openForAppending = false;
            enqueueLocked({JobKind::Finalize, h->id, {}, {}, {}, {}, 0, h->dirPath});
            woke = true;
            continue;
        }
        if (collabUtc >= h->startUtc)
        {
            h->lastQueuedUtc = collabUtc;
            enqueueLocked({JobKind::Write, h->id, meta, {}, {}, {}, 0, h->dirPath});
            woke = true;
        }
        if (collabUtc >= h->endUtc)
        {
            h->openForAppending = false;
            enqueueLocked({JobKind::Finalize, h->id, {}, {}, {}, {}, 0, h->dirPath});
            woke = true;
        }
    }
    if (woke) cv_.notify_one();
}

bool CollabHoldStore::hasFreeSpaceForHold() const
{
    if (cacheDir_.isEmpty()) return false;
    if (diskReserveBytes_ == 0) return true;
    QDir().mkpath(cacheDir_);
    const QStorageInfo info(cacheDir_);
    const qint64 avail = info.bytesAvailable();
    if (avail < 0) return true;
    return static_cast<uint64_t>(avail) > diskReserveBytes_;
}

bool CollabHoldStore::requestNoticeHold(const QString& ownerKey,
    std::chrono::system_clock::time_point captureUtc,
    std::chrono::system_clock::time_point expiresAt,
    const LockedLunarSolve& lockedSolve, uint64_t stabGen, double halfWinSec)
{
    if (ownerKey.isEmpty() || !lockedSolve.view.valid) return false;

    const auto now = std::chrono::system_clock::now();
    const auto hardCap = now + secToMs(kHardCapSeconds);
    if (expiresAt > hardCap) expiresAt = hardCap;
    if (expiresAt < now + secToMs(5.0)) expiresAt = now + secToMs(15.0);

    const double padSec = std::clamp(halfWinSec, 0.5, 2.0) + 2.0;
    const auto reqStart = captureUtc - secToMs(padSec);
    const auto reqEnd = captureUtc + secToMs(padSec);
    const auto ramFloor = now - secToMs(kLiveRingHorizonSec);

    std::lock_guard lock(mutex_);
    if (cacheDir_.isEmpty() || !enabled_.load(std::memory_order_relaxed)) return false;

    // Fix #1: merge into an existing open hold whose interval overlaps [reqStart, reqEnd]
    // with matching stabGen, extending start/end up to kMaxHoldSpanSec.
    for (auto& h : holds_)
    {
        if (!h->openForAppending || h->deleting || h->stabGen != stabGen) continue;
        if (reqEnd >= h->startUtc && reqStart <= h->endUtc)
        {
            auto mergedStart = h->startUtc;
            if (reqStart < mergedStart)
                mergedStart = std::max(ramFloor, reqStart);
            if (mergedStart > h->startUtc) mergedStart = h->startUtc;
            const auto mergedEnd = std::max(h->endUtc, reqEnd);
            if (mergedEnd - mergedStart <= secToMs(kMaxHoldSpanSec))
            {
                h->startUtc = mergedStart;
                h->endUtc = mergedEnd;
                h->owners.insert(ownerKey);
                if (expiresAt > h->expiresAt) h->expiresAt = expiresAt;
                return true;
            }
        }
    }

    if (cachedBytes_ >= cacheBudgetBytes_) return false;
    if (!hasFreeSpaceForHold()) return false;

    // Create a new scratch hold and seed it from the live RAM ring.
    const uint64_t id = nextHoldId_++;
    const QString holdDir = QDir(cacheDir_).filePath(QStringLiteral("hold-%1").arg(id));
    auto entry = std::make_shared<HoldEntry>();
    entry->id = id;
    entry->dirPath = holdDir;
    entry->startUtc = reqStart;
    entry->endUtc = reqEnd;
    entry->createdAt = now;
    entry->expiresAt = expiresAt;
    entry->owners.insert(ownerKey);
    entry->lockedSolve = lockedSolve;
    entry->stabGen = stabGen;
    entry->stream = lastStream_;
    entry->site = lastSite_;
    entry->openForAppending = true;
    holds_.insert(id, entry);

    enqueueLocked({JobKind::Open, id, {}, entry->stream, entry->site, lockedSolve, stabGen, holdDir});
    for (const auto& m : liveRing_)
    {
        if (m.stabGen != stabGen) continue;
        if (m.collabUtc >= reqStart && m.collabUtc <= reqEnd)
        {
            entry->lastQueuedUtc = m.collabUtc;
            enqueueLocked({JobKind::Write, id, m, {}, {}, {}, 0, holdDir});
        }
    }
    if (!liveRing_.empty() && liveRing_.back().collabUtc >= reqEnd)
    {
        entry->openForAppending = false;
        enqueueLocked({JobKind::Finalize, id, {}, {}, {}, {}, 0, holdDir});
    }
    cv_.notify_one();
    return true;
}

void CollabHoldStore::cancelNoticeHold(const QString& ownerKey)
{
    if (ownerKey.isEmpty()) return;
    std::lock_guard lock(mutex_);
    bool woke = false;
    for (auto& h : holds_)
    {
        if (h->deleting) continue;
        h->owners.remove(ownerKey);
        if (h->owners.isEmpty())
        {
            // User decision #2: delete scratch file immediately once the last owner cancels.
            h->openForAppending = false;
            h->deleting = true;
            if (!h->deleted && h->readerPins == 0)
            {
                enqueueLocked({JobKind::Delete, h->id, {}, {}, {}, {}, 0, h->dirPath});
                h->deleted = true;
                woke = true;
            }
        }
    }
    if (woke) cv_.notify_one();
}

CollabAcquiredFrames CollabHoldStore::acquireFramesForCheck(
    const QString& ownerKey,
    std::chrono::system_clock::time_point captureUtc,
    double halfWinSec,
    double controlSpanSec,
    const LockedLunarSolve* liveLocked,
    uint64_t liveStabGen,
    const StreamInfo& liveStream,
    const ObservingSite& liveSite)
{
    const auto needStart = captureUtc - secToMs(halfWinSec);
    const auto needEnd = captureUtc + secToMs(halfWinSec);
    const auto fullStart = captureUtc - secToMs(halfWinSec + controlSpanSec);
    const auto fullEnd = captureUtc + secToMs(halfWinSec + controlSpanSec);
    const auto grace = captureUtc + secToMs(kPostReportGraceSec);

    std::shared_ptr<HoldEntry> best;
    {
        std::unique_lock lock(mutex_);

        // Fix #3: release ownerKey across ALL holds without breaking early.
        for (auto& h : holds_)
        {
            if (h->deleting) continue;
            if (h->owners.remove(ownerKey) && h->owners.isEmpty() && grace < h->expiresAt)
                h->expiresAt = grace;
        }

        // Priority 1: zero-I/O live RAM ring (ideal for Option-A immediate reports).
        if (liveLocked && liveLocked->view.valid && !liveRing_.empty())
        {
            std::vector<CollabFrameMeta> matched;
            for (const auto& m : liveRing_)
            {
                if (m.stabGen != liveStabGen) continue;
                if (m.collabUtc >= fullStart && m.collabUtc <= fullEnd)
                    matched.push_back(m);
            }
            if (matched.size() >= 6
                && matched.front().collabUtc <= needStart + secToMs(0.35)
                && matched.back().collabUtc >= needEnd - secToMs(0.35))
            {
                CollabAcquiredFrames out;
                out.ok = true;
                out.sourceLabel = QStringLiteral("live_ram");
                out.frames = std::move(matched);
                out.lockedSolve = *liveLocked;
                out.stabGen = liveStabGen;
                out.stream = liveStream.camera.empty() ? lastStream_ : liveStream;
                out.site = liveSite.site.empty() ? lastSite_ : liveSite;
                return out;
            }
        }

        // Priority 2: pick best-covering collab_cache hold deterministically.
        bool bestFull = false;
        std::chrono::milliseconds bestOverlap{-1};
        for (auto& h : holds_)
        {
            if (h->deleting || h->deleted) continue;
            if (captureUtc < h->startUtc || captureUtc > h->endUtc) continue;
            const bool full = (h->startUtc <= needStart && h->endUtc >= needEnd);
            const auto ovStart = std::max(needStart, h->startUtc);
            const auto ovEnd = std::min(needEnd, h->endUtc);
            const auto ov = std::chrono::duration_cast<std::chrono::milliseconds>(ovEnd - ovStart);
            if (!best || (full && !bestFull) || (full == bestFull && ov > bestOverlap))
            {
                best = h;
                bestFull = full;
                bestOverlap = ov;
            }
        }
        if (!best)
        {
            CollabAcquiredFrames fail;
            fail.failReason = QStringLiteral("frames_expired_before_report");
            return fail;
        }
        best->readerPins++;
        if (best->openForAppending)
        {
            best->openForAppending = false;
            enqueueLocked({JobKind::Finalize, best->id, {}, {}, {}, {}, 0, best->dirPath});
            cv_.notify_one();
        }
        idleCv_.wait_for(lock, std::chrono::milliseconds(kMaxHoldWaitMs), [&] {
            return best->finalized || best->deleted || stopping_;
        });
        if (best->deleted || !best->finalized)
        {
            best->readerPins--;
            CollabAcquiredFrames fail;
            fail.failReason = QStringLiteral("hold_unavailable");
            return fail;
        }
    }

    // Read raw SER + drift sidecar off the mutex (caller runs on recovery worker thread).
    const QString label = QStringLiteral("collab_cache/%1").arg(QFileInfo(best->dirPath).fileName());
    CollabAcquiredFrames result = readHoldFromDisk(
        best->dirPath, best->lockedSolve, best->stabGen, best->stream, best->site, label);

    {
        std::lock_guard lock(mutex_);
        best->readerPins--;
        if (best->deleting && !best->deleted && best->readerPins == 0)
        {
            enqueueLocked({JobKind::Delete, best->id, {}, {}, {}, {}, 0, best->dirPath});
            best->deleted = true;
            cv_.notify_one();
        }
    }
    return result;
}

CollabAcquiredFrames CollabHoldStore::readHoldFromDisk(
    const QString& dirPath, const LockedLunarSolve& lockedSolve, uint64_t stabGen,
    const StreamInfo& stream, const ObservingSite& site, const QString& label) const
{
    CollabAcquiredFrames out;
    out.sourceLabel = label;
    out.lockedSolve = lockedSolve;
    out.stabGen = stabGen;
    out.stream = stream;
    out.site = site;

    uint64_t diskStabGen = stabGen;
    LockedLunarSolve diskSolve = lockedSolve;
    if (deserializeLockedSolve(QDir(dirPath).filePath(QStringLiteral("hold_solve.json")), diskSolve, diskStabGen))
    {
        out.lockedSolve = diskSolve;
        out.stabGen = diskStabGen;
    }

    struct SidecarRow
    {
        uint64_t frameIndex{0};
        qint64 collabUtcMs{0};
        double cumDx{0.0};
        double cumDy{0.0};
        StabilizationState stabState{StabilizationState::Off};
        qint64 sourceUtcMs{0};
        bool timestampKnown{true};
        bool replayed{false};
        bool fallbackTiming{false};
        bool testFlash{false};
        bool testSource{false};
        std::optional<uint64_t> sourceDroppedFrames;
    };
    std::map<int, SidecarRow> rows;
    QFile metaFile(QDir(dirPath).filePath(QStringLiteral("hold_frames.txt")));
    if (metaFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QTextStream in(&metaFile);
        while (!in.atEnd())
        {
            const QString line = in.readLine().trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
            const QStringList parts = line.split(QLatin1Char(','));
            if (parts.size() < 13) continue;
            const int idx = parts[0].toInt();
            SidecarRow r;
            r.frameIndex = static_cast<uint64_t>(parts[1].toULongLong());
            r.collabUtcMs = parts[2].toLongLong();
            r.cumDx = parts[3].toDouble();
            r.cumDy = parts[4].toDouble();
            r.stabState = static_cast<StabilizationState>(parts[5].toInt());
            r.sourceUtcMs = parts[6].toLongLong();
            r.timestampKnown = (parts[7].toInt() != 0);
            r.replayed = (parts[8].toInt() != 0);
            r.fallbackTiming = (parts[9].toInt() != 0);
            r.testFlash = (parts[10].toInt() != 0);
            r.testSource = (parts[11].toInt() != 0);
            if (!parts[12].isEmpty()) r.sourceDroppedFrames = parts[12].toULongLong();
            rows[idx] = r;
        }
    }

    const QString serPath = QDir(dirPath).filePath(QStringLiteral("hold.ser"));
    SerReader reader;
    std::string err;
    const double fps = stream.liveExposureSeconds > 0.0 ? (1.0 / stream.liveExposureSeconds) : 30.0;
    if (!reader.open(serPath.toStdWString(), fps, err))
    {
        out.failReason = QStringLiteral("ser_read_failed");
        return out;
    }

    const int n = reader.frameCount();
    if (n < 6)
    {
        out.failReason = QStringLiteral("insufficient_frames");
        return out;
    }
    out.frames.reserve(static_cast<size_t>(n));
    const size_t fBytes = reader.frameBytes();
    for (int i = 0; i < n; ++i)
    {
        auto f = std::make_shared<Frame>();
        f->data.resize(fBytes);
        if (!reader.readFrame(i, *f, err))
            continue;
        CollabFrameMeta m;
        m.frame = f;
        auto it = rows.find(i);
        if (it != rows.end())
        {
            f->frameIndex = it->second.frameIndex;
            f->timestampKnown = it->second.timestampKnown;
            f->replayed = it->second.replayed;
            f->fallbackTiming = it->second.fallbackTiming;
            // The SER header marks a whole file as test data, also when it is
            // only a replay. The rows say which frames really are.
            f->syntheticFlash = it->second.testFlash;
            f->testSource = it->second.testSource;
            f->sourceDroppedFrames = it->second.sourceDroppedFrames;
            if (it->second.sourceUtcMs != 0)
                f->timestamp = fromEpochMs(it->second.sourceUtcMs);
            else
                f->timestamp = reader.frameTime(i);
            m.collabUtc = fromEpochMs(it->second.collabUtcMs);
            m.cumDx = it->second.cumDx;
            m.cumDy = it->second.cumDy;
            m.stabState = it->second.stabState;
        }
        else
        {
            f->frameIndex = reader.frameNumber(i);
            f->timestamp = reader.frameTime(i);
            m.collabUtc = f->timestamp;
        }
        m.stabGen = out.stabGen;
        out.frames.push_back(std::move(m));
    }
    out.ok = (out.frames.size() >= 6);
    if (!out.ok) out.failReason = QStringLiteral("insufficient_frames");
    return out;
}

void CollabHoldStore::clearAll()
{
    std::lock_guard lock(mutex_);
    liveRing_.clear();
    liveRingBytes_ = 0;
    for (auto& h : holds_)
    {
        h->openForAppending = false;
        h->deleting = true;
        if (!h->deleted && h->readerPins == 0)
        {
            enqueueLocked({JobKind::Delete, h->id, {}, {}, {}, {}, 0, h->dirPath});
            h->deleted = true;
        }
    }
    cv_.notify_one();
}

void CollabHoldStore::waitIdle()
{
    std::unique_lock lock(mutex_);
    idleCv_.wait(lock, [&] { return jobs_.empty() && !workerBusy_; });
}

void CollabHoldStore::shutdown()
{
    {
        std::lock_guard lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
        enabled_.store(false, std::memory_order_release);
        liveRing_.clear();
        liveRingBytes_ = 0;
        for (auto& h : holds_)
        {
            h->openForAppending = false;
            h->deleting = true;
            if (!h->deleted)
            {
                enqueueLocked({JobKind::Delete, h->id, {}, {}, {}, {}, 0, h->dirPath});
                h->deleted = true;
            }
        }
    }
    cv_.notify_all();
    idleCv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

CollabHoldStoreStatus CollabHoldStore::status() const
{
    std::lock_guard lock(mutex_);
    CollabHoldStoreStatus st;
    st.enabled = enabled_.load(std::memory_order_relaxed);
    for (const auto& h : holds_)
        if (!h->deleting && !h->deleted) ++st.activeHolds;
    st.liveRingFrames = static_cast<int>(liveRing_.size());
    st.cachedBytes = cachedBytes_;
    st.cacheBudgetBytes = cacheBudgetBytes_;
    return st;
}

void CollabHoldStore::enqueueLocked(Job job)
{
    jobs_.push_back(std::move(job));
}

void CollabHoldStore::workerLoop(std::stop_token stop)
{
    std::map<uint64_t, std::unique_ptr<OpenHoldWriter>> writers;
    auto lastSweep = std::chrono::steady_clock::now();

    auto safeDeleteHoldDir = [this](const QString& dirPath) {
        if (dirPath.isEmpty()) return;
        QString cleanCache;
        {
            std::lock_guard lock(mutex_);
            cleanCache = QDir::cleanPath(QDir(cacheDir_).absolutePath());
        }
        const QString cleanTarget = QDir::cleanPath(QFileInfo(dirPath).absoluteFilePath());
        if (!cleanCache.isEmpty() && cleanTarget.startsWith(cleanCache + QLatin1Char('/')))
            QDir(cleanTarget).removeRecursively();
    };

    while (true)
    {
        Job job;
        bool hasJob = false;
        {
            std::unique_lock lock(mutex_);
            if (jobs_.empty() && !stopping_ && !stop.stop_requested())
            {
                idleCv_.notify_all();
                cv_.wait_for(lock, std::chrono::seconds(2));
            }
            if (!jobs_.empty())
            {
                job = std::move(jobs_.front());
                jobs_.pop_front();
                workerBusy_ = true;
                hasJob = true;
            }
            else if (stopping_ || stop.stop_requested())
            {
                workerBusy_ = false;
                idleCv_.notify_all();
                break;
            }
        }

        if (hasJob)
        {
            if (job.kind == JobKind::Open)
            {
                QDir().mkpath(job.dirPath);
                auto w = std::make_unique<OpenHoldWriter>();
                w->dirPath = job.dirPath;
                w->stream = job.stream;
                w->site = job.site;
                w->serFile.setFileName(QDir(job.dirPath).filePath(QStringLiteral("hold.ser")));
                w->metaFile.setFileName(QDir(job.dirPath).filePath(QStringLiteral("hold_frames.txt")));
                if (!w->serFile.open(QIODevice::ReadWrite | QIODevice::Truncate)
                    || !w->metaFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
                {
                    w->failed = true;
                }
                else
                {
                    w->ser = std::make_unique<SerWriter>(w->serFile);
                    QTextStream metaOut(&w->metaFile);
                    metaOut << "# idx,frame_index,collab_utc_ms,cum_dx,cum_dy,stab_state,source_utc_ms,ts_known,replayed,fallback_timing,test_flash,test_source,source_dropped\n";
                    metaOut.flush();
                }
                QFile solveFile(QDir(job.dirPath).filePath(QStringLiteral("hold_solve.json")));
                if (solveFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
                {
                    solveFile.write(QJsonDocument(serializeLockedSolve(job.lockedSolve, job.stabGen))
                        .toJson(QJsonDocument::Compact));
                    solveFile.close();
                }
                writers.insert_or_assign(job.holdId, std::move(w));
            }
            else if (job.kind == JobKind::Write && job.meta.frame)
            {
                auto it = writers.find(job.holdId);
                if (it != writers.end() && it->second && !it->second->failed)
                {
                    OpenHoldWriter& w = *it->second;
                    QString err;
                    if (!w.started)
                    {
                        w.started = w.ser->start(*job.meta.frame, w.stream.camera, err,
                            job.meta.frame->testSource || job.meta.frame->replayed,
                            w.site.telescope, job.meta.collabUtc);
                        if (!w.started) w.failed = true;
                    }
                    if (!w.failed && w.ser->append(*job.meta.frame, err))
                    {
                        const uint64_t idx = w.writtenCount++;
                        QTextStream metaOut(&w.metaFile);
                        metaOut << idx << ','
                                << job.meta.frame->frameIndex << ','
                                << toEpochMs(job.meta.collabUtc) << ','
                                << QString::number(job.meta.cumDx, 'f', 4) << ','
                                << QString::number(job.meta.cumDy, 'f', 4) << ','
                                << static_cast<int>(job.meta.stabState) << ','
                                << toEpochMs(job.meta.frame->timestamp) << ','
                                << (job.meta.frame->timestampKnown ? 1 : 0) << ','
                                << (job.meta.frame->replayed ? 1 : 0) << ','
                                << (job.meta.frame->fallbackTiming ? 1 : 0) << ','
                                << (hasTestFlash(*job.meta.frame) ? 1 : 0) << ','
                                << (job.meta.frame->testSource ? 1 : 0) << ',';
                        if (job.meta.frame->sourceDroppedFrames) metaOut << *job.meta.frame->sourceDroppedFrames;
                        metaOut << '\n';
                        metaOut.flush();
                        std::lock_guard lock(mutex_);
                        if (auto h = holds_.value(job.holdId))
                        {
                            const uint64_t addBytes = job.meta.frame->data.size();
                            h->bytesOnDisk += addBytes;
                            cachedBytes_ += addBytes;
                            h->writtenFrames = w.writtenCount;
                        }
                    }
                    else if (!w.failed)
                    {
                        w.failed = true;
                    }
                }
            }
            else if (job.kind == JobKind::Finalize)
            {
                if (auto it = writers.find(job.holdId); it != writers.end())
                {
                    auto w = std::move(it->second);
                    writers.erase(it);
                    if (w)
                    {
                        QString err;
                        if (w->started && w->ser && !w->failed)
                            (void)w->ser->finish(err);
                        w->ser.reset();
                        if (w->serFile.isOpen()) w->serFile.close();
                        if (w->metaFile.isOpen()) w->metaFile.close();
                    }
                }
                const uint64_t actual = folderBytes(job.dirPath);
                std::lock_guard lock(mutex_);
                if (auto h = holds_.value(job.holdId))
                {
                    if (cachedBytes_ >= h->bytesOnDisk) cachedBytes_ -= h->bytesOnDisk;
                    else cachedBytes_ = 0;
                    h->bytesOnDisk = actual;
                    cachedBytes_ += actual;
                    h->finalized = true;
                }
                idleCv_.notify_all();
            }
            else if (job.kind == JobKind::Delete)
            {
                if (auto it = writers.find(job.holdId); it != writers.end())
                {
                    auto w = std::move(it->second);
                    writers.erase(it);
                    if (w)
                    {
                        w->ser.reset();
                        if (w->serFile.isOpen()) w->serFile.close();
                        if (w->metaFile.isOpen()) w->metaFile.close();
                    }
                }
                safeDeleteHoldDir(job.dirPath);
                std::lock_guard lock(mutex_);
                if (auto h = holds_.take(job.holdId))
                {
                    if (cachedBytes_ >= h->bytesOnDisk) cachedBytes_ -= h->bytesOnDisk;
                    else cachedBytes_ = 0;
                    h->deleted = true;
                    h->finalized = false;
                }
                idleCv_.notify_all();
            }

            std::lock_guard lock(mutex_);
            workerBusy_ = false;
            if (jobs_.empty()) idleCv_.notify_all();
        }

        const auto steadyNow = std::chrono::steady_clock::now();
        if (steadyNow - lastSweep >= std::chrono::seconds(2))
        {
            lastSweep = steadyNow;
            const auto wallNow = std::chrono::system_clock::now();
            std::lock_guard lock(mutex_);
            for (auto& h : holds_)
            {
                if (h->deleting || h->deleted) continue;
                const auto hardCap = h->createdAt + secToMs(kHardCapSeconds);
                if (wallNow >= h->expiresAt || wallNow >= hardCap)
                {
                    h->openForAppending = false;
                    h->deleting = true;
                    if (h->readerPins == 0)
                    {
                        enqueueLocked({JobKind::Delete, h->id, {}, {}, {}, {}, 0, h->dirPath});
                        h->deleted = true;
                    }
                }
            }
        }
    }

    for (auto& [id, w] : writers)
    {
        (void)id;
        if (w)
        {
            w->ser.reset();
            if (w->serFile.isOpen()) w->serFile.close();
            if (w->metaFile.isOpen()) w->metaFile.close();
        }
    }
    writers.clear();
}
