#include "session/session.h"

#include <QtCore/QPointer>

#include "session/clock_check.h"
#include "detection/target_defaults.h"
#include "recording/metadata_text.h"
#include "recording/output_paths.h"
#include "selenewatch_version.h"

#include <QtCore/QTimer>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaObject>

#include <algorithm>
#include <format>
#include <utility>
#include <stdexcept>

namespace {

// Plain-text summary of the active detector (and optionally capture) settings
// written to session.txt on monitoring_start and on mid-watch changes.
QString detectorConfigLine(const char* kind, const DetectionSettings& d, const CaptureSettings* c)
{
    QString line = utcText(std::chrono::system_clock::now()) + " " + kind
        + QString(" sigma=%1 min_pixels=%2 max_pixels=%3 one_frame=%4 ref_s=%5 min_noise_adu=%6 max_box_ratio=%7")
              .arg(d.sigma, 0, 'g', 6).arg(d.minPixels).arg(d.maxPixels).arg(d.oneFrame ? "yes" : "no")
              .arg(d.referenceTimeConstantSeconds, 0, 'g', 6).arg(d.minNoiseAdu, 0, 'g', 6)
              .arg(d.maxPatchBoxRatio, 0, 'g', 6);
    if (d.darkening)
        line += QString(" darkening=yes max_dark_pixels=%1 max_dark_box_ratio=%2")
                    .arg(d.maxDarkPixels).arg(d.maxDarkBoxRatio, 0, 'g', 6);
    else
        line += " darkening=no";
    if (d.brighteningShare > 0) line += QString(" brightening_share=%1").arg(d.brighteningShare, 0, 'g', 6);
    if (d.darkeningShare > 0) line += QString(" darkening_share=%1").arg(d.darkeningShare, 0, 'g', 6);
    if (d.releaseSeconds > 0) line += QString(" release_s=%1").arg(d.releaseSeconds, 0, 'g', 6);
    if (d.ignoreAboveShare > 0) line += QString(" ignore_above_share=%1").arg(d.ignoreAboveShare, 0, 'g', 6);
    if (d.ignoreAboveShare > 0 && d.ignoreMarginPixels > 0) line += QString(" ignore_margin_px=%1").arg(d.ignoreMarginPixels);
    if (!d.mask.empty()) line += QString(" mask_shapes=%1").arg(d.mask.count());
    if (d.enhancedShadows) line += " enhanced_shadows=yes";
    if (d.enhancedFlashes)
        line += QString(" enhanced_flashes=yes min_flash_score=%1").arg(d.minFlashScore, 0, 'g', 17);
    if (d.stabilizeDetection) line += " stabilize=yes";
    if (d.darkening) line += d.filterLunarArtifacts ? " lunar_artifacts=filter" : " lunar_artifacts=keep";
    if (d.compensateStarDrift) line += " star_drift=yes";
    if (c)
        line += QString(" history_s=%1 post_s=%2 max_post_s=%3")
                    .arg(c->historySeconds, 0, 'g', 6).arg(c->postSeconds, 0, 'g', 6).arg(c->maxPostSeconds, 0, 'g', 6);
    if (c && !c->recordingClipVideo) line += " recording_clip_video=no";
    return line + "\n";
}

} // namespace

Session::Session(QObject* context, QString outputRoot, Notifications notifications)
    : context_(context)
    , notifications_(std::move(notifications))
    , writer_(context, ::eventsFolder(outputRoot, captureSettings_.target), captureSettings_.memoryBytes * 2 / 5,
          [done = notifications_.clipWritten](const ClipWriteResult& result) {
              if (done)
              {
                  done(result);
              }
          })
    , capture_(
          captureSettings_,
          [this] { post(notifications_.candidateStarted); },
          // A finished clip goes straight from the capture to the writer, on
          // the source thread. The window is not in between.
          [this](EventClip clip) {
              clip.stream = streamInfo_;
              clip.runId = runId_.load();
              clip.meteorOnly = watchIntervalOpen_ && meteorOnlyActive_;
              {
                  std::lock_guard lock(requestMutex_);
                  clip.site = site_;
                  clip.clockRecord = clockRecord_;
                  clip.pointWidth = pointWidth_;
              }
              // Feature-14: the clip names the recording its frames fell in.
              if (recordingKnown_ && !clip.frames.empty() && clip.frames.front()->frameIndex <= recordingLastIndex_
                  && clip.frames.back()->frameIndex >= recordingFirstIndex_)
                  clip.duringRecording = recordingName_;
               std::optional<LockedLunarSolve> locked;
               {
                   std::lock_guard lock(requestMutex_);
                   if (watch_ == Watch::MoonFlashes) locked = lockedLunarSolve_;
               }
               if (!transitFolder_.isEmpty()) ++transitWrites_;
               writer_.submit(std::move(clip), std::move(locked));
               if (!transitFolder_.isEmpty()) writer_.afterQueued([this] { --transitWrites_; });
          }, {}, memory_)
    , collabChecker_(
          [this](const CollabRecoveryRequest& req) {
              return collabHolds_.acquireFrames(req.frameOwner);
          },
          [this](const CollabRecoveryOutcome& outcome) {
              if (auto cb = notifications_.collabCheckFinished)
                  post([cb, outcome] { cb(outcome); });
          })
    , guider_(writer_, [this] { post(notifications_.lockChanged); }, [this](const QString& lines) { recorder_.logGuiding(lines); })
    , outputRoot_(std::move(outputRoot))
    , recorder_([this](const RecordingWriter::Status& status) {
          // Writer thread: the recording ended, by a stop or by itself.
          // Evidence rule 5: Preview creates no candidate records.
          if (status.sessionMode == "monitoring")
          {
              writer_.logRecord(QString("%1 recording_stop name=%2 frames=%3 bytes=%4 seconds=%5 ended=\"%6\"\n")
                  .arg(utcText(std::chrono::system_clock::now()), status.name).arg(status.frames).arg(status.bytes)
                  .arg(status.streamSeconds, 0, 'f', 3).arg(QString::fromStdString(status.endReason)),
                QFileInfo(status.parentFolder).absolutePath());
          }
          post(notifications_.recordingChanged);
      })
    , skyTimelapse_([this](const SkyTimelapse::Status& status) {
          // Its writer thread: the time-lapse ended.
          const QString watchFolder = QFileInfo(status.folder).absolutePath();
          addToRecord(watchFolder, "session.txt", QString("%1 timelapse_stop frames=%2 skipped=%3 video=%4 reason=\"%5\"%6\n")
              .arg(utcText(std::chrono::system_clock::now())).arg(status.frames).arg(status.skipped)
              .arg(status.videoPath.isEmpty() ? "none" : "timelapse/timelapse.mp4", status.endReason,
                  status.problem.isEmpty() ? QString() : " problem=\"" + status.problem + "\""), true);
          if (auto ended = notifications_.watchTimelapseEnded) post([ended, status] { ended(status); });
      })
{
    // Feature-52: let the detector learn background and noise for one Reference
    // time (capped at 15 s) before scoring or triggering on any live/recorded stream.
    capture_.setDetectorWarmupEnabled(true);
    writer_.setFlashSolveFinished(notifications_.flashSolveFinished);
    writer_.setClipWritten([this](const ClipWriteResult& result) {
        clipWritten(result);
    });
    collabHolds_.configure(outputRoot_, collabCacheBudgetBytes_, captureSettings_.diskReserveBytes);
}

void Session::configureCollabRecovery(bool enabled, uint64_t cacheBudgetBytes)
{
    collabCacheBudgetBytes_ = cacheBudgetBytes;
    collabHolds_.configure(outputRoot_, collabCacheBudgetBytes_, captureSettings_.diskReserveBytes);
    collabRecoveryEnabled_.store(enabled, std::memory_order_release);
    collabHolds_.setEnabled(enabled);
}

bool Session::requestCollabNoticeHold(const QString& ownerKey,
    std::chrono::system_clock::time_point captureUtc,
    std::chrono::system_clock::time_point expiresAt, double spanSec)
{
    if (!collabRecoveryEnabled_.load(std::memory_order_acquire) || watch_ != Watch::MoonFlashes)
        return false;
    std::optional<LockedLunarSolve> locked;
    {
        std::lock_guard lock(requestMutex_);
        locked = lockedLunarSolve_;
    }
    if (!locked || !locked->view.valid) return false;
    return collabHolds_.requestNoticeHold(
        ownerKey, captureUtc, expiresAt, *locked,
        stabilizerGeneration_.load(std::memory_order_acquire), spanSec);
}

void Session::cancelCollabNoticeHold(const QString& ownerKey)
{
    collabHolds_.cancelNoticeHold(ownerKey);
}

QString Session::keepCollabFramesUntilWatchEnds(const QString& ownerKey)
{
    return collabHolds_.keepUntilWatchEnds(ownerKey);
}

bool Session::requestCollabRecoveryCheck(CollabRecoveryRequest req)
{
    if (!collabRecoveryEnabled_.load(std::memory_order_acquire)) return false;
    {
        std::lock_guard lock(requestMutex_);
        if (req.clockRecord.isEmpty())
            req.clockRecord = QString::fromStdString(clockRecord_);
    }
    collabChecker_.enqueue(std::move(req));
    return true;
}

bool Session::promoteCollabRecoveryClip(EventClip clip, std::optional<LockedLunarSolve> lockedSolve)
{
    if (clip.stream.camera.empty() && clip.stream.source.empty())
    {
        std::lock_guard lock(requestMutex_);
        clip.stream = streamInfo_;
        clip.site = site_;
        if (clip.clockRecord.empty()) clip.clockRecord = clockRecord_;
    }
    clip.runId = runId_.load();
    clip.captureSettings = captureSettings_; // Among them Disk reserve.
    // closeWatch forgets the folder under this lock before it queues the
    // report, so the clip comes before the report or is refused.
    std::lock_guard lock(lastWatchMutex_);
    if (activeWatchFolder_.isEmpty()) return false;
    if (useFaintClip(clip)) return true;
    if (!clip.triggers.empty())
    {
        const ClipTrigger& found = clip.triggers.front();
        std::lock_guard placeLock(requestMutex_);
        groupClips_.push_back({{activeWatchFolder_, found.triggerTime, found.peakX, found.peakY},
            faintClipAnswer(FaintClipAnswer::Result::Held, found, 0), QString::fromStdString(clip.collabEventId)});
    }
    writer_.submit(std::move(clip), std::move(lockedSolve));
    return true;
}

bool Session::FlashPlace::sameAs(const FlashPlace& other) const
{
    constexpr int beside = 12;
    return watch == other.watch && std::chrono::abs(time - other.time) <= kFlashMomentGap && std::abs(x - other.x) <= beside && std::abs(y - other.y) <= beside;
}

bool Session::useFaintClip(const EventClip& recovered)
{
    if (recovered.triggers.empty()) return false;
    const ClipTrigger& found = recovered.triggers.front();
    const FlashPlace flash{activeWatchFolder_, found.triggerTime, found.peakX, found.peakY};
    std::lock_guard lock(requestMutex_);
    const auto clip = std::find_if(faintClips_.begin(), faintClips_.end(), [&](const FaintClip& c) { return c.flash.sameAs(flash); });
    // One that could not be saved serves nobody.
    if (clip == faintClips_.end() || (clip->written && clip->written->folder.isEmpty())) return false;
    writer_.logRecord(QString("%1 group_check %2 peak_sigma=%3 saved_in_clip_of_faint_search=%4\n")
        .arg(utcText(std::chrono::system_clock::now()), QString::fromStdString(recovered.collabOrigin))
        .arg(found.peakSigma, 0, 'f', 1).arg(utcText(clip->clip.clipTime)), activeWatchFolder_, "session.txt");
    clip->groupEvents.append(QString::fromStdString(recovered.collabEventId));
    if (clip->written)
    {
        ClipWriteResult result = *clip->written;
        result.collabEventId = clip->groupEvents.takeLast();
        if (auto finished = notifications_.groupClipFinished) post([finished, result] { finished(result); });
    }
    return true;
}

FaintClipAnswer Session::clipOfGroup(const FaintFind& find)
{
    std::lock_guard lock(requestMutex_);
    for (const GroupClip& clip : groupClips_)
        if (!clip.lost && clip.flash.sameAs({watchFolder_, find.timestamp, find.x, find.y})) return clip.clip;
    return {};
}

// Writer thread.
void Session::clipWritten(const ClipWriteResult& written)
{
    std::lock_guard lock(requestMutex_);
    if (written.clipNumber == 0)
    {
        for (GroupClip& clip : groupClips_)
            if (!written.collabEventId.isEmpty() && clip.event == written.collabEventId) clip.lost = written.folder.isEmpty();
        return;
    }
    // Several finds can share a clip, and each may serve events of the group.
    for (FaintClip& clip : faintClips_)
    {
        if (clip.clip.clip != written.clipNumber) continue;
        clip.written = written;
        for (const QString& event : std::exchange(clip.groupEvents, {}))
        {
            ClipWriteResult result = written;
            result.collabEventId = event;
            if (auto finished = notifications_.groupClipFinished) post([finished, result] { finished(result); });
        }
    }
}

CollabHoldStoreStatus Session::collabHoldStatus() const
{
    return collabHolds_.status();
}

QString Session::pendingClip(uint64_t lastClip) const
{
    const uint64_t open = capture_.openClip();
    if (open != 0 && open <= lastClip) return QStringLiteral("recording the end of a flash clip");
    return writer_.pendingClip(lastClip);
}

void Session::setDetectorWarmupEnabled(bool enabled)
{
    if (!running_) capture_.setDetectorWarmupEnabled(enabled);
}

Session::~Session()
{
    stop();
    finishInterruptedWatch();
    waitTimeLapseFinished();
    guider_.shutdown();
    // A recording still being written is finished before the record closes.
    skyTimelapse_.finish("the program closed");
    skyTimelapse_.waitIdle();
    faintWatch_.finish("the program closed");
    faintWatch_.waitIdle();
    meteorWatch_.finish("the program closed");
    meteorWatch_.waitIdle();
    recorder_.stop("the program closed");
    recorder_.waitIdle();
    if (clockThread_.joinable()) clockThread_.join();
    collabHolds_.setEnabled(false); // A check may be waiting for frames.
    collabChecker_.shutdown();
    collabHolds_.shutdown();
    writer_.shutdown();
}

QString Session::prepareWatchFolder(QString& error) const
{
    const QString root = trialFolder_.isEmpty() ? eventsRoot() : trialFolder_;
    const QString stamp = "session-" + utcStamp(std::chrono::system_clock::now());
    const QString folder = createUniqueOutputFolder(root, stamp, error);
    if (folder.isEmpty()) error = "Could not create a monitoring session under " + QDir(root).absolutePath();
    return folder;
}

void Session::openWatch(QString preparedFolder)
{
    const bool newFolder = watchFolder_.isEmpty();
    if (newFolder)
    {
        Q_ASSERT(!preparedFolder.isEmpty());
        watchFolder_ = std::move(preparedFolder);
        ++runId_;
    }
    writer_.setOutputRoot(watchFolder_, true);
    {
        std::lock_guard lock(lastWatchMutex_);
        activeWatchFolder_ = watchFolder_;
    }
    watchIntervalOpen_ = true;
    watchStart_ = std::chrono::steady_clock::now();
    processing_.reset();
    watchFrames_ = watchLimitedSearches_ = 0;
    watchSkippedShadows_ = 0;
    lastCandidateTime_.reset();
    watchLimitedFits_ = watchUnsupportedFits_ = 0;
    watchFrameGaps_ = 0;
    watchHasFrameIndex_ = false;
    lastWatchFrameUtc_.reset();
    watchLastFrameIndex_ = 0;
    watchSourceDropsStart_.reset();
    watchSourceDropsLast_.reset();
    watchStabActiveFrames_ = 0;
    watchStabFallbackFrames_ = 0;
    Watch watch;
    double timelapseSeconds = 0;
    std::optional<FaintSearchSettings> faintSearch;
    bool faintMeteors = false;
    DetectionSettings initialDetection;
    QString pendingAutoTune;
    {
        std::lock_guard lock(requestMutex_);
        watch = watch_;
        timelapseSeconds = watchTimelapseSeconds_;
        if (faintSearch_ && watch_ == Watch::MoonFlashes)
        {
            faintSearch.emplace();
            if (pointWidth_.known()) faintSearch->pointWidthPixels = pointWidth_.fwhmPixels;
            faintSearch->ignoreAboveShare = detectionSettings_.ignoreAboveShare;
            faintSearch->ignoreMarginPixels = detectionSettings_.ignoreMarginPixels;
            faintSearch->mask = detectionSettings_.mask;
        }
        faintMeteors = faintMeteors_ && watch_ == Watch::Sky;
        initialDetection = detectionSettings_;
        if (pendingAutoTuneTarget_ == captureSettings_.target && !pendingAutoTune_.isEmpty())
        {
            pendingAutoTune = pendingAutoTune_.join(QString());
            pendingAutoTune_.clear();
        }
    }
    watchLoggedDetection_ = initialDetection;
    watchDetectionLogged_ = true;
    meteorOnlyActive_ = watch == Watch::Sky && meteorOnlyRequested_.load();
    writer_.logRecord(utcText(std::chrono::system_clock::now()) + " monitoring_start target="
        + targetName(captureSettings_.target) + " watch=" + watchName(watch)
        + (meteorOnlyActive_ ? " meteor_only=yes" : "") + "\n", watchFolder_, "session.txt");
    writer_.logRecord(detectorConfigLine("detector_config", initialDetection, &captureSettings_), watchFolder_, "session.txt");
    if (!pendingAutoTune.isEmpty())
        writer_.logRecord(pendingAutoTune, watchFolder_, "autotune.txt");
    guider_.requestWatchSnapshot();
    // Feature-36: one time-lapse per watch folder, across its restarts.
    if (newFolder && timelapseSeconds > 0)
    {
        skyTimelapse_.start(watchFolder_, timelapseSeconds, captureSettings_.diskReserveBytes);
        writer_.logRecord(utcText(std::chrono::system_clock::now()) + " timelapse_start interval_s="
            + QString::number(timelapseSeconds, 'g', 6) + " folder=timelapse\n", watchFolder_, "session.txt");
    }
    // Feature-100: one search per watch folder, across its restarts.
    if (newFolder && faintSearch)
    {
        faintMemoryTold_ = false;
        faintWatch_.start(watchFolder_, *faintSearch, captureSettings_.diskReserveBytes);
        writer_.logRecord(utcText(std::chrono::system_clock::now()) + QString(" faint_search_start min_score=%1 point_width_px=%2 folder=faint\n")
            .arg(faintSearch->minScore, 0, 'g', 4).arg(faintSearch->pointWidthPixels, 0, 'f', 2), watchFolder_, "session.txt");
    }
    if (newFolder && faintMeteors)
    {
        meteorWatch_.start(watchFolder_, initialDetection.mask);
        writer_.logRecord(utcText(std::chrono::system_clock::now()) + " faint_meteors_start file=faint_meteors.txt\n", watchFolder_, "session.txt");
    }
    recordingKnown_ = false;
}

void Session::closeWatch(const QString& reason, bool resume)
{
    if (watchFolder_.isEmpty()) return;
    if (watchIntervalOpen_)
    {
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - watchStart_).count();
        const double fps = seconds > 0.0 ? static_cast<double>(watchFrames_) / seconds : 0.0;
        QString stopLine = utcText(std::chrono::system_clock::now()) + " monitoring_stop seconds="
            + QString::number(seconds, 'f', 3)
            + QString(" frames=%1 fps=%2 frame_gaps=%3").arg(watchFrames_).arg(fps, 0, 'f', 2).arg(watchFrameGaps_);
        if (watchSourceDropsStart_ && watchSourceDropsLast_ && *watchSourceDropsLast_ >= *watchSourceDropsStart_)
            stopLine += QString(" source_drops=%1").arg(*watchSourceDropsLast_ - *watchSourceDropsStart_);
        if (watchSkippedShadows_) stopLine += QString(" skipped_shadow_frames=%1").arg(watchSkippedShadows_);
        if (watchLimitedFits_ || watchUnsupportedFits_)
            stopLine += QString(" limited_flash_frames=%1 unsupported_flash_frames=%2")
                .arg(watchLimitedFits_).arg(watchUnsupportedFits_);
        if (watchStabActiveFrames_ > 0 || watchStabFallbackFrames_ > 0)
            stopLine += QString(" stab_active=%1 stab_fallback=%2").arg(watchStabActiveFrames_).arg(watchStabFallbackFrames_);
        if (watchLimitedSearches_) stopLine += QString(" limited_search_frames=%1").arg(watchLimitedSearches_);
        const auto& p = processing_.totals();
        if (p.frames)
            stopLine += QString(" processing_frames=%1 processing_ms=%2 processing_paced_ms=%3"
                                " processing_budget_ms=%4 processing_peak_pct=%5 processing_near_s=%6")
                .arg(p.frames).arg(p.workMs, 0, 'f', 3).arg(p.pacedWorkMs, 0, 'f', 3)
                .arg(p.budgetMs, 0, 'f', 3).arg(p.peakPercent, 0, 'f', 1).arg(p.nearSeconds, 0, 'f', 3);
        clearProcessingWindow();
        // reason= must stay last because a reason contains spaces.
        stopLine += " reason=" + reason + "\n";
        writer_.logRecord(stopLine, watchFolder_, "session.txt");
        watchIntervalOpen_ = false;
        watchDetectionLogged_ = false;
    }
    if (resume) return;
    capture_.setLookBack(0);
    collabHolds_.clearAll();
    ++reportsPending_;
    finishing_.store(true);
    skyTimelapse_.finish(reason);
    faintWatch_.finish(reason);
    meteorWatch_.finish(reason);
    const QString folder = std::exchange(watchFolder_, QString{});
    {
        std::lock_guard lock(lastWatchMutex_);
        activeWatchFolder_.clear();
        lastWatchFolder_ = folder;
    }
    // The recorder may still be flushing its SER. Its stop record and all
    // earlier clip outcomes must reach the event writer before finalization.
    recorder_.afterQueued([this, folder, done = notifications_.reportReady] {
        faintWatch_.waitIdle(); // At most a few waiting frames.
        meteorWatch_.waitIdle();
        const QPointer<QObject> alive(&timeLapseCallbacks_);
        writer_.finishReport(folder, [this, alive, done](QString path, QString error) {
            if (!alive) return;
            --reportsPending_;
            if (done) done(path, error);
        }, true);
    });
    writer_.setOutputRoot(eventsRoot());
}

QString Session::lastWatchFolder() const
{
    std::lock_guard lock(lastWatchMutex_);
    return lastWatchFolder_;
}

QString Session::activeWatchFolder() const
{
    std::lock_guard lock(lastWatchMutex_);
    return activeWatchFolder_;
}

void Session::addToRecord(const QString& folder, const QString& fileName, const QString& line, bool rewriteReport)
{
    if (folder.isEmpty()) return;
    // Behind the recorder, as closeWatch queues the report.
    finishing_.store(true);
    recorder_.afterQueued([this, folder, fileName, line] { writer_.logRecord(line, folder, fileName); });
    if (rewriteReport) this->rewriteReport(folder);
}

void Session::rewriteReport(const QString& folder)
{
    if (folder.isEmpty()) return;
    ++reportsPending_;
    finishing_.store(true);
    recorder_.afterQueued([this, folder] {
        const QPointer<QObject> alive(&timeLapseCallbacks_);
        writer_.finishReport(folder, [this, alive, folder](QString, QString error) {
            if (alive) retryReport(folder, error, 5);
        });
    });
}

// Context thread. A report written moments ago can still be held open by
// another program (a virus scan), so replacing it is refused; it is tried
// again a second later, a few times.
void Session::retryReport(const QString& folder, const QString& error, int attemptsLeft)
{
    if (error.isEmpty() || attemptsLeft <= 0)
    {
        --reportsPending_;
        if (!error.isEmpty() && notifications_.reportReady) notifications_.reportReady({}, error);
        return;
    }
    QTimer::singleShot(1000, &timeLapseCallbacks_, [this, folder, attemptsLeft] {
        const QPointer<QObject> alive(&timeLapseCallbacks_);
        writer_.finishReport(folder, [this, alive, folder, attemptsLeft](QString, QString error) {
            if (alive) retryReport(folder, error, attemptsLeft - 1);
        });
    });
}

void Session::setSite(const ObservingSite& site)
{
    std::lock_guard lock(requestMutex_);
    site_ = site;
}

void Session::setPointWidth(const PointWidth& width)
{
    std::lock_guard lock(requestMutex_);
    pointWidth_ = width;
}

PointWidth Session::pointWidth() const
{
    std::lock_guard lock(requestMutex_);
    return pointWidth_;
}

void Session::setTestingTools(bool on)
{
    std::lock_guard lock(requestMutex_);
    testingTools_ = on;
}

void Session::setWatch(Watch watch)
{
    std::lock_guard lock(requestMutex_);
    watch_ = watch;
}

void Session::setWatchTimelapse(double intervalSeconds)
{
    std::lock_guard lock(requestMutex_);
    watchTimelapseSeconds_ = std::max(0.0, intervalSeconds);
}

void Session::setFaintSearch(bool enabled)
{
    std::lock_guard lock(requestMutex_);
    faintSearch_ = enabled;
}

void Session::setFaintMeteors(bool enabled)
{
    std::lock_guard lock(requestMutex_);
    faintMeteors_ = enabled;
}

void Session::setOutputRoot(const QString& outputRoot)
{
    if (running_) throw std::logic_error("output folder must be changed while stopped");
    outputRoot_ = outputRoot;
    writer_.setOutputRoot(::eventsFolder(outputRoot_, captureSettings_.target));
    collabHolds_.configure(outputRoot_, collabCacheBudgetBytes_, captureSettings_.diskReserveBytes);
}

QString Session::recordingFolder() const
{
    return ::recordingsFolder(outputRoot_);
}

QString Session::eventsRoot() const
{
    return ::eventsFolder(outputRoot_, captureSettings_.target);
}

QString Session::timelapsesFolder() const
{
    return ::timelapsesFolder(outputRoot_);
}

void Session::setClockCheck(bool enabled, std::string ntpServer)
{
    std::lock_guard lock(requestMutex_);
    clockCheck_ = enabled;
    ntpServer_ = std::move(ntpServer);
}

std::string Session::clockRecord() const
{
    std::lock_guard lock(requestMutex_);
    return clockRecord_;
}

std::optional<NtpResult> Session::clockComparison() const
{
    std::lock_guard lock(requestMutex_);
    return clockComparison_;
}

void Session::setOccultation(std::optional<OccultationNote> note)
{
    if (note) recorder_.setOccultation(*note); // Only the one with a note already takes it.
    std::lock_guard lock(requestMutex_);
    occultation_ = std::move(note);
}

void Session::completeOccultation(const RecordingWriter::Status& ended, OccultationNote note)
{
    if (ended.name.isEmpty()) return;
    recorder_.afterQueued([folder = QDir(ended.parentFolder).filePath(ended.name), span = recordedSpan(ended), note = std::move(note)] {
        QString problem;
        (void)saveOccultation(folder, note, span, false, problem);
    });
}

// Context thread, at Start. One check at a time; a Start during one keeps it.
void Session::startClockCheck()
{
    std::string server;
    {
        std::lock_guard lock(requestMutex_);
        if (!clockCheck_) return;
        server = ntpServer_;
    }
    checkClock(server);
}

bool Session::checkClock(const std::string& server)
{
    if (clockBusy_.exchange(true)) return false;
    if (clockThread_.joinable()) clockThread_.join();
    clockThread_ = std::jthread([this, server] {
        const std::string windows = timeServiceStatus(windowsTimeStatus());
        std::optional<NtpResult> ntp;
        if (!server.empty()) ntp = queryNtp(server, 123, 4, std::chrono::milliseconds{800});
        const std::string text = clockCheckText(windows, ntp ? &*ntp : nullptr, std::chrono::system_clock::now());
        {
            std::lock_guard lock(requestMutex_);
            clockRecord_ = text;
            clockComparison_ = ntp && ntp->answered ? ntp : std::nullopt;
        }
        clockBusy_.store(false);
    });
    return true;
}

bool Session::requestRecording(bool record, uint64_t maxFrames,
    std::optional<LunarAtlasRecordingSnapshot> lunarAtlas,
    std::string lunarAtlasSkipReason)
{
    if (record && !finishingWork().isEmpty()) return false;
    std::lock_guard lock(requestMutex_);
    if (!running_ || sourceFinished_.load() || mode_.load() == Mode::TimeLapse || previewWatchRequest_) return false;
    // A test recording would take the place and the notes of the one that waits.
    if (record && schedule_ && schedule_->inPreview) return false;
    if (record && (recordStarting_ || recordRequest_.value_or(false) || recorder_.status().active)) return false;
    recordRequest_ = record;
    recordMaxFrames_ = record ? maxFrames : 0;
    recordLunarAtlas_ = record ? std::move(lunarAtlas) : std::nullopt;
    recordLunarAtlasSkipReason_ = record ? std::move(lunarAtlasSkipReason) : std::string{};
    return true;
}

void Session::setLocalLunarSolver(std::shared_ptr<LocalLunarSolver> solver)
{
    writer_.setLocalLunarSolver(std::move(solver));
}

uint64_t Session::stabilizerGeneration() const
{
    return stabilizerGeneration_.load(std::memory_order_acquire);
}

void Session::setLockedLunarSolve(std::optional<LockedLunarSolve> solve)
{
    std::lock_guard lock(requestMutex_);
    lockedLunarSolve_ = std::move(solve);
}

void Session::setOfflineBackpressure(bool enabled)
{
    writer_.setBlockOnQueueFull(enabled);
}

void Session::setFlashSolveEnabled(bool enabled)
{
    writer_.setFlashSolveEnabled(enabled);
}

void Session::waitForFlashSolves()
{
    writer_.waitForFlashSolves();
}

void Session::waitForWriterIdle()
{
    std::mutex mutex;
    std::condition_variable cv;
    bool done = false;
    writer_.afterQueued([&] {
        std::lock_guard lock(mutex);
        done = true;
        cv.notify_one();
    });
    std::unique_lock lock(mutex);
    cv.wait(lock, [&] { return done; });
}

void Session::setRecordingLunarAtlas(LunarAtlasRecordingSnapshot snapshot)
{
    {
        std::lock_guard lock(requestMutex_);
        if (recordStarting_ || recordRequest_.value_or(false))
        {
            if (recordLunarAtlasSkipReason_.empty())
                recordLunarAtlas_ = std::move(snapshot);
            return;
        }
    }
    recorder_.setLunarAtlas(std::move(snapshot));
}

void Session::clearRecordingLunarAtlas(std::string reason)
{
    {
        std::lock_guard lock(requestMutex_);
        if (recordStarting_ || recordRequest_.value_or(false))
        {
            recordLunarAtlas_.reset();
            if (recordLunarAtlasSkipReason_.empty())
                recordLunarAtlasSkipReason_ = std::move(reason);
            return;
        }
    }
    recorder_.clearLunarAtlas(std::move(reason));
}

void Session::scheduleRecording(Schedule schedule)
{
    std::lock_guard lock(requestMutex_);
    schedule_ = schedule;
    ++scheduleRevision_;
}

void Session::cancelSchedule()
{
    std::lock_guard lock(requestMutex_);
    schedule_.reset();
}

void Session::clearScheduleIfCurrent(uint64_t revision)
{
    std::lock_guard lock(requestMutex_);
    if (scheduleRevision_ == revision) schedule_.reset();
}

std::optional<Session::Schedule> Session::schedule() const
{
    std::lock_guard lock(requestMutex_);
    return schedule_;
}

bool Session::recordingStartPending() const
{
    std::lock_guard lock(requestMutex_);
    return recordStarting_ || recordRequest_.value_or(false);
}

bool Session::cameraSettingsEditable() const
{
    std::lock_guard lock(requestMutex_);
    return running_ && mode_.load() == Mode::Preview && !sourceFinished_.load()
        && !monitoringRequest_ && !previewWatchRequest_ && !recordStarting_
        && !recordRequest_.value_or(false) && !recorder_.status().active;
}

bool Session::exposureEditable(double seconds) const
{
    if (cameraSettingsEditable()) return true;
    std::lock_guard lock(requestMutex_);
    // A recording that is to begin waits for the observer's own exposure.
    return running_ && exposureLoan_ && std::abs(seconds - askedExposure_) < 1.5e-6
        && (mode_.load() == Mode::TimeLapse || (exposureLoan_->over && !recorder_.status().active));
}

QString Session::finishingWork() const
{
    if (timeLapseFinalizing()) return QStringLiteral("Finishing time-lapse capture");
    if (running_ && mode_.load() != Mode::TimeLapse)
    {
        std::lock_guard lock(requestMutex_);
        if (exposureLoan_ && exposureLoan_->to == ExposureLoan::To::TimeLapse) return QStringLiteral("Setting the camera's own exposure again");
    }
    if (!finishing_.load()) return {};
    const auto guide = guider_.status().guide;
    if (guide.pulseInFlight && !guide.mountNotResponding) return QStringLiteral("Waiting for the current guide pulse to finish");
    if (clockBusy_.load()) return QStringLiteral("Checking the session clock");
    if (skyTimelapse_.busy()) return QStringLiteral("Finishing sky time-lapse output");
    if (recorder_.busy()) return QStringLiteral("Closing the recording");
    if (const auto work = writer_.pendingWork(); !work.isEmpty()) return work;
    if (reportsPending_.load() != 0) return QStringLiteral("Finishing the nightly report");
    finishing_.store(false);
    return {};
}

RecordingWriter::Status Session::recordingStatus() const
{
    return recorder_.status();
}

// Source thread, for each published frame: a request, a schedule, or the
// end of Monitoring starts or ends the recording; a running one takes the frame.
void Session::updateRecording(const FramePtr& frame)
{
    std::optional<bool> request;
    uint64_t requestMaxFrames = 0;
    std::optional<LunarAtlasRecordingSnapshot> requestLunarAtlas;
    std::string requestLunarAtlasSkipReason;
    std::optional<Schedule> schedule;
    uint64_t scheduleRevision;
    {
        std::lock_guard lock(requestMutex_);
        if (!recording_ && exposureLoan_ && exposureLoan_->to == ExposureLoan::To::Tool
            && (recordRequest_.value_or(false) || (schedule_ && schedule_->inPreview && frame->timestampKnown && frame->timestamp >= schedule_->start)))
        {
            // Nothing is recorded with the exposure of a tool.
            exposureLoan_->over = true;
            return;
        }
        if (recordRequest_.value_or(false) && std::chrono::steady_clock::now() < settlingUntil_) return;
        request = recordRequest_;
        recordStarting_ = request.value_or(false);
        requestMaxFrames = recordMaxFrames_;
        requestLunarAtlas = std::move(recordLunarAtlas_);
        requestLunarAtlasSkipReason = std::move(recordLunarAtlasSkipReason_);
        recordRequest_.reset();
        recordMaxFrames_ = 0;
        recordLunarAtlas_.reset();
        recordLunarAtlasSkipReason_.clear();
        schedule = schedule_;
        scheduleRevision = scheduleRevision_;
    }
    const bool monitoring = mode_.load() == Mode::Monitoring;
    if (recording_)
    {
        if (recordingSchedule_ && !recordingSchedule_->inPreview && !monitoring) endRecording("monitoring stopped");
        else if (request && !*request)
        {
            if (recordingScheduleRevision_ == scheduleRevision) schedule.reset();
            endRecording("stopped by the observer", true);
        }
        else if (recordingSchedule_ && frame->timestampKnown && frame->timestamp >= recordingSchedule_->end)
        {
            // Another schedule may have been set meanwhile.
            if (recordingScheduleRevision_ == scheduleRevision) schedule.reset();
            endRecording("the scheduled end", true);
        }
    }
    if (recording_)
    {
        if (recorder_.push(frame))
        {
            recordingLastIndex_ = frame->frameIndex;
            ++recordingFrames_;
            if (recordingMaxFrames_ > 0 && recordingFrames_ >= recordingMaxFrames_)
                endRecording("reached frame limit");
        }
        else
        {
            // It ended by itself; its writer has the reason and reports it.
            endRecording("the writer stopped");
        }
        if (request.value_or(false)) { std::lock_guard lock(requestMutex_); recordStarting_ = false; }
        return;
    }
    if (request && *request)
    {
        beginRecording(frame, "the observer", requestMaxFrames, std::move(requestLunarAtlas),
            std::move(requestLunarAtlasSkipReason));
        { std::lock_guard lock(requestMutex_); recordStarting_ = false; }
        return;
    }
    if (!schedule || (schedule->inPreview ? mode_.load() != Mode::Preview : !monitoring)) return;
    if (frame->timestampKnown && frame->timestamp >= schedule->start)
    {
        if (schedule->inPreview && std::chrono::steady_clock::now() < settlingUntil_ && frame->timestamp < schedule->end) return;
        if (frame->timestamp < schedule->end)
        {
            beginRecording(frame, std::format("a schedule from {} for {:.1f} s", utcText(schedule->start).toStdString(),
                std::chrono::duration<double>(schedule->end - schedule->start).count()));
            if (recording_)
            {
                recordingScheduleRevision_ = scheduleRevision;
                recordingSchedule_ = schedule;
            }
        }
        else
        {
            // Its end passed while it could not run.
            clearScheduleIfCurrent(scheduleRevision);
            post(notifications_.recordingChanged);
        }
    }
}

void Session::beginRecording(const FramePtr& first, const std::string& startedBy, uint64_t maxFrames,
    std::optional<LunarAtlasRecordingSnapshot> lunarAtlas, std::string lunarAtlasSkipReason)
{
    const auto nowUtc = std::chrono::system_clock::now();
    RecordingWriter::Start start;
    start.folder = mode_.load() == Mode::Monitoring ? QDir(watchFolder_).filePath("recordings") : recordingFolder();
    start.stream = streamInfo_;
    {
        std::lock_guard lock(requestMutex_);
        start.site = site_;
        start.clockRecord = clockRecord_;
        if (mode_.load() == Mode::Preview) start.occultation = occultation_;
    }
    if (start.occultation)
    {
        start.occultation->exposureSeconds = streamInfo_.liveExposureSeconds;
        start.occultation->test = first->testSource;
    }
    start.target = captureSettings_.target;
    start.sessionMode = mode_.load() == Mode::Monitoring ? "monitoring" : "preview";
    start.maxFrames = maxFrames;
    start.diskReserveBytes = captureSettings_.diskReserveBytes;
    start.startedBy = startedBy;
    start.startedAtUtc = nowUtc;
    start.queueBytes = recordingQueueBytes_ ? recordingQueueBytes_ : captureSettings_.memoryBytes / 8;
    start.lunarAtlas = std::move(lunarAtlas);
    start.lunarAtlasSkipReason = std::move(lunarAtlasSkipReason);
    if (!recorder_.start(start, first)) return;
    recording_ = true;
    recordingFrames_ = 1;
    recordingMaxFrames_ = maxFrames;
    recordingFirstIndex_ = recordingLastIndex_ = first->frameIndex;
    if (mode_.load() == Mode::Monitoring)
    {
        recordingKnown_ = true;
        const auto folderTime = first->timestampKnown ? first->timestamp : nowUtc;
        recordingName_ = utcStamp(folderTime).toStdString();
        writer_.logRecord(QString("%1 recording_start name=%2 first_frame_index=%3 started_by=\"%4\" folder=\"%5\"\n")
            .arg(utcText(folderTime), QString::fromStdString(recordingName_)).arg(first->frameIndex)
            .arg(QString::fromStdString(startedBy), QDir::toNativeSeparators(start.folder)));
    }
    else recorder_.logGuiding(guider_.stateLine()); // The log of the watch does not cover it.
    if (recordingMaxFrames_ > 0 && recordingFrames_ >= recordingMaxFrames_)
        endRecording("reached frame limit");
    post(notifications_.recordingChanged);
}

void Session::endRecording(const std::string& reason, bool discardSchedule)
{
    if (!recording_) return;
    const bool wasAccepting = recorder_.stop(reason);
    if (recordingScheduleRevision_ && (discardSchedule || !wasAccepting))
        clearScheduleIfCurrent(*recordingScheduleRevision_);
    recording_ = false;
    recordingScheduleRevision_.reset();
    recordingSchedule_.reset();
}

void Session::setSource(std::unique_ptr<FrameSource> source)
{
    stop();
    source_ = std::move(source);
}

void Session::logRecord(const QString& lines)
{
    if (mode_.load() != Mode::Monitoring || lines.isEmpty()) return;
    writer_.logRecord(lines);
}

void Session::logAutoTune(const QString& lines)
{
    if (lines.isEmpty()) return;
    std::lock_guard lock(requestMutex_);
    if (pendingAutoTuneTarget_ != captureSettings_.target)
    {
        pendingAutoTune_.clear();
        pendingAutoTuneTarget_ = captureSettings_.target;
    }
    constexpr qsizetype kMaxPendingLines = 500;
    if (pendingAutoTune_.size() >= kMaxPendingLines) pendingAutoTune_.pop_front();
    pendingAutoTune_.append(lines);
}

void Session::setCaptureSettings(CaptureSettings settings)
{
    if (running_ || !settings.valid()) throw std::invalid_argument("capture settings must be valid and changed while stopped");
    {
        std::lock_guard lock(requestMutex_);
        if (pendingAutoTuneTarget_ != settings.target)
        {
            pendingAutoTune_.clear();
            pendingAutoTuneTarget_ = settings.target;
        }
    }
    captureSettings_ = settings;
    writer_.setOutputRoot(::eventsFolder(outputRoot_, captureSettings_.target));
}

bool Session::start(QString& error, Mode mode, std::optional<TuneWatchRequest> initialAutoTune,
    const std::function<void()>& afterOpen)
{
    if (mode == Mode::Stopped) throw std::invalid_argument("start in Preview or Monitoring");
    if (running_)
    {
        return true;
    }
    if (const auto work = finishingWork(); !work.isEmpty())
    {
        error = work;
        return false;
    }
    if (!source_)
    {
        error = "no source is selected";
        return false;
    }

    resetCapture();
    (void)previewSlot_.take();
    source_->setMemoryBudget(memory_);
    if (!memory_.setLimit(captureSettings_.memoryBytes))
    {
        error = "RAM ceiling is below buffers still held by the writer or display; wait for them to drain";
        return false;
    }
    budgetPrepared_ = false;
    std::string reason;
    if (!source_->open(reason))
    {
        error = QString::fromStdString(reason);
        return false;
    }

    const auto sourceInfo = source_->streamInfo();
    { std::lock_guard lock(requestMutex_); streamInfo_ = sourceInfo; }
    if (afterOpen) afterOpen();
    guider_.setLiveExposure(sourceInfo.liveExposureSeconds);
    processing_.reset();
    acquiredFrames_.store(0, std::memory_order_relaxed);
    limitedSearchFrames_.store(0, std::memory_order_relaxed);
    skippedShadowFrames_.store(0, std::memory_order_relaxed);
    limitedFlashFrames_.store(0, std::memory_order_relaxed);
    unsupportedFlashFrames_.store(0, std::memory_order_relaxed);
    droppedFrames_.store(0); dropsKnown_.store(false);
    sourceFinished_.store(false);
    { std::lock_guard lock(requestMutex_); manualRequest_.reset(); monitoringRequest_.reset(); cameraTuned_ = false; exposureLoan_.reset(); }
    captureResetRequested_.store(false);
    capture_.setMonitoring(mode == Mode::Monitoring);
    mode_.store(mode);
    settlingUntil_ = {};
    blip_.reset();
    lastPreviewTime_ = {};
    (void)previewSlot_.take();

    if (mode == Mode::Monitoring)
    {
        // A camera restart resumes the current watch, including its time-lapse.
        QString folder;
        if (watchFolder_.isEmpty())
        {
            folder = prepareWatchFolder(error);
            if (folder.isEmpty())
            {
                source_->stop();
                mode_.store(Mode::Stopped);
                return false;
            }
        }
        openWatch(std::move(folder));
    }
    startClockCheck();
    if (mode == Mode::Monitoring)
    {
        std::lock_guard lock(requestMutex_);
        writer_.logSessionStart(streamInfo_, site_, clockRecord_, testingTools_);
    }
    // A held lock carries over; its estimate starts again with this run.
    // Guiding is off at every start (safety rule 1).
    guider_.discontinuity();
    guider_.endGuiding("The stream started. Guiding is off at every start; turn it on again.");
    if (mode == Mode::Preview && initialAutoTune)
    {
        tuneWatch_.start(std::move(*initialAutoTune));
        post(notifications_.autoTuneChanged);
    }
    ++sourceGeneration_;
    if (mode == Mode::Preview) ++runId_;
    running_ = true;
    source_->start(*this);
    return true;
}

void Session::stop(std::string reason, bool resumeWatch)
{
    if (!running_)
    {
        return;
    }
    std::shared_ptr<TimelapseSession> tl;
    {
        std::lock_guard lock(timelapseMutex_);
        if (timelapse_)
        {
            tl = std::move(timelapse_);
            finishingTimelapses_.emplace_back(activeTimelapseId_, tl);
            activeTimelapseId_ = 0;
        }
    }
    if (!resumeWatch) finishing_.store(true);
    if (tl) tl->stop(reason);
    source_->stop();
    { std::lock_guard lock(requestMutex_); exposureLoan_.reset(); } // The next start sets the observer's settings.
    ++sourceGeneration_;
    // Do not block the GUI thread on FFmpeg finalization here; tl stays alive
    // in finishingTimelapses_ until its queued finished callback cleans it up
    // (or ~Session / waitTimeLapseFinished joins it).
    // The source thread is joined, so its recording state is this thread's now.
    endRecording("the stream stopped");
    // Safety rule 8: no guiding without frames. Only pulses were sent, so nothing is undone.
    guider_.endGuiding("The stream stopped (" + reason + ").");
    finishClips(reason);
    setLockedLunarSolve(std::nullopt); // The clip in hand still got its place on the Moon.
    if (tuneWatch_.busy())
    {
        tuneWatch_.stopped("the stream stopped");
        post(notifications_.autoTuneChanged);
    }
    closeTransitWatch(reason);
    closeWatch(QString::fromStdString(reason), resumeWatch);
    blip_.reset();
    running_ = false;
    mode_.store(Mode::Stopped);
    QString unusedFolder;
    {
        std::lock_guard lock(requestMutex_);
        if (monitoringRequest_) unusedFolder = std::move(monitoringRequest_->preparedFolder);
        monitoringRequest_.reset();
        previewWatchRequest_.reset();
        recordRequest_.reset();
        recordStarting_ = false;
        if (schedule_ && schedule_->inPreview) schedule_.reset();
    }
    if (!unusedFolder.isEmpty()) QDir().rmdir(unusedFolder);
}

bool Session::requestMonitoring(bool monitoring)
{
    if (monitoring && !finishingWork().isEmpty()) return false;
    std::unique_lock lock(requestMutex_);
    if (!running_ || sourceFinished_.load() || monitoringRequest_ || previewWatchRequest_
        || mode_.load() == Mode::TimeLapse) return false;
    if (monitoring && (cameraTuned_ || recordStarting_ || recordRequest_.value_or(false) || recorder_.status().active
        || (schedule_ && schedule_->inPreview))) return false;

    QString folder;
    if (monitoring && mode_.load() == Mode::Preview)
    {
        // Only the context can request a watch change. Keep Preview running
        // while it prepares storage, without holding the frame-path lock.
        lock.unlock();
        QString error;
        folder = prepareWatchFolder(error);
        if (folder.isEmpty())
        {
            if (auto done = notifications_.reportReady) post([done, error] { done({}, error); });
            return false;
        }
        lock.lock();
        if (sourceFinished_.load() || cameraTuned_)
        {
            lock.unlock();
            QDir().rmdir(folder);
            return false;
        }
    }
    monitoringRequest_ = MonitoringRequest{monitoring, std::move(folder)};
    return true;
}

Session::Mode Session::mode() const { return mode_.load(); }
bool Session::modeChangePending() const
{
    std::lock_guard lock(requestMutex_);
    return monitoringRequest_.has_value() || previewWatchRequest_.has_value();
}

bool Session::canChangePreviewWatchLocked() const
{
    return running_ && mode_.load() == Mode::Preview && !sourceFinished_.load()
        && !monitoringRequest_ && !previewWatchRequest_ && !recordRequest_ && !recordStarting_ && !recorder_.status().active
        && !(schedule_ && schedule_->inPreview); // Another watch has other camera settings.
}

bool Session::canChangePreviewWatch() const
{
    std::lock_guard lock(requestMutex_);
    return canChangePreviewWatchLocked();
}

bool Session::previewWatchChangePending() const
{
    std::lock_guard lock(requestMutex_);
    return previewWatchRequest_.has_value();
}

bool Session::requestPreviewWatch(Watch watch, const DetectionSettings& detection, CaptureSettings capture)
{
    if (!detection.valid() || !capture.valid() || capture.target != watchTarget(watch)) return false;
    std::lock_guard lock(requestMutex_);
    if (!canChangePreviewWatchLocked()) return false;
    previewWatchRequest_ = PreviewWatch{watch, detection, capture};
    return true;
}

bool Session::applyPreviewWatch()
{
    {
        std::lock_guard lock(requestMutex_);
        if (!previewWatchRequest_) return true;
        const auto& next = *previewWatchRequest_;
        clearProcessingWindow();
        lockedLunarSolve_.reset();
        resetCapture(true, false);
        (void)previewSlot_.take();
        // An older evidence job may still own buffers. Leave the change queued
        // until those readers drain if the observer chose a lower ceiling.
        if (captureSettings_.memoryBytes != next.capture.memoryBytes && !memory_.setLimit(next.capture.memoryBytes))
            return false;
        if (captureSettings_.target != next.capture.target)
        {
            pendingAutoTune_.clear();
            pendingAutoTuneTarget_ = next.capture.target;
        }
        captureSettings_ = next.capture;
        watch_ = next.watch;
        detectionSettings_ = next.detection;
        budgetPrepared_ = false;
        previewWatchRequest_.reset();
    }
    lastPreviewTime_ = {};
    blip_.reset();
    writer_.setOutputRoot(eventsRoot());
    cancelAutoTune("The observing watch changed.");
    post(notifications_.modeChanged);
    return true;
}

void Session::applyModeRequest()
{
    // Keep the request pending until capture has crossed the boundary, so
    // the context cannot enable camera edits while an old clip is open.
    bool enable;
    QString folder;
    {
        std::lock_guard lock(requestMutex_);
        if (!monitoringRequest_) return;
        enable = monitoringRequest_->enable;
        folder = std::move(monitoringRequest_->preparedFolder);
        // A live edit can arrive after arming was requested.
        if (enable && cameraTuned_)
        {
            monitoringRequest_.reset();
            if (!folder.isEmpty()) post([folder] { QDir().rmdir(folder); });
            post(notifications_.modeChanged);
            return;
        }
    }
    const bool arming = enable && mode_.load() != Mode::Monitoring;
    if (arming) openWatch(std::move(folder));
    if (recording_)
        endRecording(enable ? "monitoring started" : "monitoring stopped");
    if (!enable) finishClips("monitoring stopped");
    capture_.setMonitoring(enable);
    if (arming)
    {
        std::lock_guard lock(requestMutex_);
        writer_.logSessionStart(streamInfo_, site_, clockRecord_, testingTools_);
    }
    if (!enable) closeWatch("monitoring stopped");
    mode_.store(enable ? Mode::Monitoring : Mode::Preview);
    { std::lock_guard lock(requestMutex_); monitoringRequest_.reset(); }
    post(notifications_.modeChanged);
}

bool Session::requestBlip(const BlipSettings& settings)
{
    return running_ && !sourceFinished_.load() && blip_.request(settings);
}

bool Session::blipBusy() const
{
    return blip_.busy();
}

uint64_t Session::startAutoTune(TuneWatchRequest request)
{
    if (!running_ || sourceFinished_.load() || mode_.load() != Mode::Preview || modeChangePending() || exposureBorrowed()) return 0;
    // A flash check's test flash must never be written into a recording.
    if (request.kind == TuneWatchRequest::Kind::FlashCheck && (recorder_.status().active || blip_.busy())) return 0;
    const uint64_t id = tuneWatch_.start(std::move(request));
    post(notifications_.autoTuneChanged);
    return id;
}

void Session::cancelAutoTune(const std::string& reason)
{
    if (!tuneWatch_.busy()) return;
    tuneWatch_.cancel(reason);
    post(notifications_.autoTuneChanged);
}

bool Session::requestManualSave()
{
    std::lock_guard<std::mutex> lock(requestMutex_);
    if (!running_ || sourceFinished_.load() || mode_.load() != Mode::Monitoring || monitoringRequest_ || manualRequest_) return false;
    manualRequest_=std::chrono::system_clock::now();
    return true;
}

bool Session::manualSavePending() const
{
    std::lock_guard<std::mutex> lock(requestMutex_);
    return manualRequest_.has_value();
}

void Session::applySaveRequests()
{
    std::optional<std::chrono::system_clock::time_point> request;
    { std::lock_guard<std::mutex> lock(requestMutex_); request=manualRequest_; manualRequest_.reset(); }
    if (request)
    {
        const bool saved=capture_.saveNow(*request);
        if (notifications_.manualSaveHandled)
            post([done=notifications_.manualSaveHandled,saved]{ done(saved); });
    }
    for (const FaintFind& find : faintWatch_.takeClipRequests())
    {
        FaintClipAnswer answer = clipOfGroup(find);
        if (answer.result == FaintClipAnswer::Result::Gone) answer = capture_.saveFaint(find);
        faintWatch_.clipAnswered(find.id, answer);
        if (!answer.trigger) continue;
        {
            std::lock_guard lock(requestMutex_);
            faintClips_.push_back({{watchFolder_, find.timestamp, find.x, find.y}, answer, {}, {}});
        }
        if (notifications_.faintFlashFound)
            post([found = notifications_.faintFlashFound, trigger = *answer.trigger, clip = answer.clip,
                     ago = std::chrono::duration_cast<std::chrono::milliseconds>(lastFrameTime_ - answer.trigger->intervalTime)] {
                found(trigger, {clip, trigger.momentFrame}, ago);
            });
    }
    for (const FaintStreak& streak : meteorWatch_.takeFinds())
        meteorWatch_.clipAnswered(streak.id, capture_.saveStreak(streak));
}

void Session::finishClips(const std::string& reason, std::optional<std::chrono::milliseconds> limit)
{
    if (faintWatch_.searching())
    {
        faintWatch_.interrupted();
        // Only a few frames wait. When Monitoring ends, the camera still delivers.
        (void)faintWatch_.waitIdle(limit);
    }
    if (meteorWatch_.searching()) (void)meteorWatch_.waitIdle(limit);
    applySaveRequests();
    capture_.finishPartial(reason);
}

// The finds need the frames of the last seconds and those before the flash.
void Session::warnAboutFaintSearchMemory()
{
    if (faintMemoryTold_ || !faintWatch_.searching()) return;
    const RingUsage history = capture_.historyUsage();
    if (!history.lookBackClamped) return;
    faintMemoryTold_ = true;
    const QString text = history.frames <= FaintFlashWatch::kLookBack
        ? QString("The RAM ceiling is too small for the faint search: its finds get no clips and are not sent to a group. Increase it under Capture & storage.")
        : QString("The RAM ceiling is small for the faint search: its clips begin less than the Pre-event history before the flash. "
            "Increase it under Capture & storage.");
    faintWatch_.advise(text);
    writer_.logRecord(utcText(std::chrono::system_clock::now()) + QString(" faint_search_memory frames_in_memory=%1 look_back_frames=%2\n")
        .arg(history.frames).arg(FaintFlashWatch::kLookBack), watchFolder_, "session.txt");
    if (notifications_.watchWarning) post([warn = notifications_.watchWarning, text] { warn(text); });
}

bool Session::isRunning() const
{
    return running_;
}

bool Session::sourceFinished() const
{
    return sourceFinished_.load();
}

StreamInfo Session::streamInfo() const
{
    std::lock_guard lock(requestMutex_);
    return streamInfo_;
}

uint64_t Session::acquiredFrames() const
{
    return acquiredFrames_.load(std::memory_order_relaxed);
}

std::optional<uint64_t> Session::droppedFrames() const
{
    if (!dropsKnown_.load()) return {};
    return droppedFrames_.load();
}

size_t Session::bufferSize() const
{
    return capture_.bufferSize();
}

RingUsage Session::historyUsage() const { return capture_.historyUsage(); }
MemoryUsage Session::memoryUsage() const { return memory_.usage(); }
WriterUsage Session::writerUsage() const { return writer_.usage(); }

PreviewFrame Session::takePreview()
{
    return previewSlot_.take();
}

void Session::setDetectionSettings(const DetectionSettings& settings)
{
    if (!settings.valid()) throw std::invalid_argument("invalid detection settings");
    std::lock_guard<std::mutex> lock(requestMutex_);
    if (previewWatchRequest_) previewWatchRequest_->detection = settings;
    detectionSettings_ = settings;
}

void Session::setDetectionDisplay(DetectionOverlay overlay, int probeX, int probeY)
{
    std::lock_guard<std::mutex> lock(requestMutex_);
    displayRequest_.overlay = overlay;
    displayRequest_.probeX = probeX;
    displayRequest_.probeY = probeY;
}

bool Session::startTimeLapse(const TimelapseSettings& settings, QString& error,
    FreeSpaceQuery freeSpace, std::chrono::milliseconds stackDelay, std::optional<DetectionSettings> transitDetection)
{
    if (const auto work = finishingWork(); !work.isEmpty())
    {
        error = work;
        return false;
    }
    if (!settings.valid())
    {
        error = "invalid time-lapse settings";
        return false;
    }
    if (mode_.load() == Mode::Monitoring || modeChangePending() || recordingStartPending() || recordingStatus().active
        || (running_ && sourceFinished()))
    {
        error = "stop Monitoring and recording before starting a time-lapse";
        return false;
    }
    if (const auto waiting = schedule(); waiting && waiting->inPreview)
    {
        error = "a recording waits for its time in Preview; cancel it first";
        return false;
    }
    if (exposureBorrowed())
    {
        error = "the camera does not have its own exposure back yet; try again in a moment";
        return false;
    }
    if (settings.watchTransits)
    {
        if (captureSettings_.target != Target::Moon || (transitDetection && !transitDetection->valid()))
        {
            error = "choose a Moon watch with valid transit settings";
            return false;
        }
        transitDetection = settingsForWatch(transitDetection.value_or(defaultDetectionSettings(Watch::MoonShadows)),
            Watch::MoonShadows);
    }
    else transitDetection.reset();
    uint64_t tlId = 0;
    {
        std::lock_guard lock(timelapseMutex_);
        if (timelapse_ || !finishingTimelapses_.empty())
        {
            error = "a time-lapse is still active or finalizing";
            return false;
        }
        tlId = ++nextTimelapseId_;
    }
    if (!running_)
    {
        if (!start(error, Mode::Preview)) return false;
    }
    const auto gStatus = guider_.status();
    if (settings.twoExposures())
    {
        const double present = streamInfo().liveExposureSeconds;
        QString refusal;
        if (present <= 0 || !source_->acceptsExposure(settings.longExposureSeconds))
            refusal = "a second exposure needs a live camera whose range contains it";
        else if (3 * present > 1.001 * settings.longExposureSeconds)
            refusal = "the long exposure must be at least three times the exposure of the camera now";
        else if (gStatus.guide.mode != GuideMode::Idle && gStatus.lock.method != LockMethod::DiskCentroid)
            refusal = "guiding holds on to a detail, which burns out in the long exposure. Lock on the whole planet with dark sky around it, "
                "or stop guiding";
        if (!refusal.isEmpty())
        {
            error = refusal;
            return false;
        }
    }
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = trialFolder_.isEmpty() ? timelapsesFolder() : trialFolder_;
    cfg.settings = settings;
    {
        std::lock_guard lock(requestMutex_);
        cfg.stream = streamInfo_;
        cfg.site = site_;
    }
    cfg.softwareVersion = SELENEWATCH_VERSION;
    cfg.diskReserveBytes = captureSettings_.diskReserveBytes;
    cfg.memory = memory_;
    if (gStatus.lock.state == LockState::Locked)
        cfg.lockRegion = gStatus.lock.region;
    cfg.freeSpace = std::move(freeSpace);
    if (settings.watchTransits) cfg.beforeBurst = [this] { resetCapture(); };
    if (settings.twoExposures()) cfg.requestExposure = [this](double seconds) { return askForExposure(seconds, ExposureLoan::To::TimeLapse); };
    cfg.statusChanged = [this](TimelapseStatus status) {
        status.transitWatch = transitState_.load();
        if (notifications_.timeLapseChanged) notifications_.timeLapseChanged(status);
    };
    cfg.finished = [this, tlId](const TimelapseFinishResult& res) { finishTimeLapse(tlId, res); };

    auto tl = std::make_shared<TimelapseSession>(&timeLapseCallbacks_, std::move(cfg));
    if (!tl->valid())
    {
        error = tl->initError();
        return false;
    }
    if (stackDelay.count() > 0) tl->setStackDelay(stackDelay);
    {
        std::lock_guard lock(timelapseMutex_);
        timelapse_ = tl;
        activeTimelapseId_ = tlId;
        transitDetection_ = std::move(transitDetection);
        transitDraining_ = transitDetection_.has_value();
    }
    transitState_.store(TransitWatchState::Off);
    captureResetRequested_.store(true);
    ++runId_;
    mode_.store(Mode::TimeLapse);
    post(notifications_.modeChanged);
    return true;
}

void Session::finishTimeLapse(uint64_t id, TimelapseFinishResult result)
{
    bool clearedActive = false;
    {
        std::lock_guard lock(timelapseMutex_);
        if (transitDraining_)
        {
            transitFinish_.emplace(id, std::move(result));
            return;
        }
        if (activeTimelapseId_ == id)
        {
            timelapse_.reset();
            activeTimelapseId_ = 0;
            clearedActive = true;
        }
        std::erase_if(finishingTimelapses_, [id](const auto& entry) { return entry.first == id; });
    }
    finishing_.store(true);
    if (clearedActive && running_ && mode_.load() == Mode::TimeLapse) mode_.store(Mode::Preview);
    const QString transitFolder = QDir(result.sessionDir).filePath("transits");
    if (QFileInfo::exists(transitFolder)) result.transitFolder = transitFolder;
    post(notifications_.modeChanged);
    if (notifications_.timeLapseFinished) notifications_.timeLapseFinished(result);
}

void Session::stopTimeLapse(const std::string& reason)
{
    std::shared_ptr<TimelapseSession> tl;
    {
        std::lock_guard lock(timelapseMutex_);
        tl = timelapse_;
    }
    if (tl) tl->stop(reason);
    // Keep Mode::TimeLapse until the worker finishes finalizing and cfg.finished runs,
    // preventing overlapping sessions or premature mode changes while the capture log is being saved.
    post(notifications_.modeChanged);
}

void Session::waitTimeLapseFinished()
{
    std::vector<std::shared_ptr<TimelapseSession>> pending;
    {
        std::lock_guard lock(timelapseMutex_);
        if (timelapse_) pending.push_back(timelapse_);
        for (const auto& entry : finishingTimelapses_)
            if (entry.second) pending.push_back(entry.second);
    }
    for (const auto& tl : pending) tl->waitFinished();
}

bool Session::timeLapseFinalizing() const
{
    std::lock_guard lock(timelapseMutex_);
    if (!finishingTimelapses_.empty()) return true;
    return timelapse_ && !timelapse_->active();
}

TimelapseStatus Session::timeLapseStatus() const
{
    std::lock_guard lock(timelapseMutex_);
    TimelapseStatus status;
    if (timelapse_) status = timelapse_->status();
    else if (!finishingTimelapses_.empty()) status = finishingTimelapses_.back().second->status();
    status.transitWatch = transitState_.load();
    return status;
}

void Session::openTransitWatch()
{
    std::lock_guard lock(timelapseMutex_);
    if (!transitDetection_ || !transitFolder_.isEmpty()) return;
    const auto& run = timelapse_ ? timelapse_ : finishingTimelapses_.back().second;
    transitFolder_ = QDir(run->sessionDir()).filePath("transits");
    resetCapture();
    capture_.setDetectionSettings(*transitDetection_);
    capture_.setMonitoring(true);
    writer_.setOutputRoot(transitFolder_, true);
    writer_.logRecord(detectorConfigLine("detector_config", *transitDetection_, &captureSettings_), transitFolder_, "session.txt");
    std::lock_guard requestLock(requestMutex_);
    writer_.logSessionStart(streamInfo_, site_, clockRecord_, testingTools_);
}

void Session::setTransitState(TransitWatchState state, std::chrono::system_clock::time_point utc, bool timestampKnown)
{
    const auto previous = transitState_.exchange(state);
    if (previous == state) return;
    const auto watching = [](TransitWatchState value) {
        return value == TransitWatchState::Watching || value == TransitWatchState::Saving;
    };
    if (watching(previous) != watching(state))
    {
        const auto now = std::chrono::steady_clock::now();
        QString boundary;
        if (watching(state))
        {
            transitWatchStart_ = now;
            transitSkippedShadows_ = 0;
            boundary = " monitoring_start target=moon watch=moon_shadows";
        }
        else
        {
            const double seconds = std::chrono::duration<double>(now - transitWatchStart_).count();
            boundary = " monitoring_stop seconds=" + QString::number(seconds, 'f', 3);
            if (transitSkippedShadows_) boundary += QString(" skipped_shadow_frames=%1").arg(transitSkippedShadows_);
            boundary += state == TransitWatchState::Finished ? " reason=time-lapse ended" : " reason=time-lapse burst";
        }
        writer_.logRecord(utcText(std::chrono::system_clock::now()) + boundary + "\n", transitFolder_, "session.txt");
    }
    QString line;
    if (state == TransitWatchState::Finished) line = "transit_end";
    else if (watching(state) && !watching(previous)) line = "transit_resume";
    else if (!watching(state) && (watching(previous) || previous == TransitWatchState::Off))
        line = "transit_pause reason=time-lapse";
    if (!line.isEmpty())
        writer_.logRecord(captureUtcText(utc, timestampKnown) + " " + line
            + (timestampKnown ? QString() : " relative_s=" + sourceOffsetText(utc)) + "\n", transitFolder_, "session.txt");
}

void Session::updateTransitWatch(const FramePtr& frame, TimelapseWork work)
{
    if (transitFolder_.isEmpty()) return;
    transitFrameUtc_ = frame->timestamp;
    transitFrameUtcKnown_ = frame->timestampKnown;
    if (work != TimelapseWork::Idle)
    {
        setTransitState(work == TimelapseWork::Capturing ? TransitWatchState::Capturing : TransitWatchState::Stacking,
            frame->timestamp, frame->timestampKnown);
        return;
    }
    bool stabilizeTransit = false;
    {
        std::lock_guard lock(timelapseMutex_);
        stabilizeTransit = transitDetection_ && transitDetection_->stabilizeDetection;
    }
    const FrameShift shift = stepStabilizer(*frame, stabilizeTransit, transitFolder_);
    capture_.onFrame(frame, {}, shift);
    setTransitState(capture_.collectingClip() || transitWrites_.load() ? TransitWatchState::Saving : TransitWatchState::Watching,
        frame->timestamp, frame->timestampKnown);
    if (capture_.detectionSummary().motionSkipped)
    {
        skippedShadowFrames_.fetch_add(1, std::memory_order_relaxed);
        ++transitSkippedShadows_;
    }
}

void Session::closeTransitWatch(const std::string& reason)
{
    openTransitWatch();
    {
        std::lock_guard lock(timelapseMutex_);
        if (!transitDetection_) return;
        transitDetection_.reset();
    }
    if (!transitFolder_.isEmpty())
    {
        capture_.finishPartial(reason);
        capture_.setMonitoring(false);
        resetCapture();
        const bool noSourceFrame = transitState_.load() == TransitWatchState::Off;
        setTransitState(TransitWatchState::Finished, noSourceFrame ? std::chrono::system_clock::now() : transitFrameUtc_,
            noSourceFrame || transitFrameUtcKnown_);
        ++reportsPending_;
        finishing_.store(true);
        const QPointer<QObject> alive(&timeLapseCallbacks_);
        writer_.finishReport(transitFolder_, [this, alive, done = notifications_.reportReady](QString path, QString error) {
            if (!alive) return;
            --reportsPending_;
            if (done) done(path, error);
        });
        transitFolder_.clear();
        writer_.setOutputRoot(eventsRoot());
    }
    writer_.afterQueued([this] {
        QMetaObject::invokeMethod(&timeLapseCallbacks_, [this] {
            std::optional<std::pair<uint64_t, TimelapseFinishResult>> pending;
            {
                std::lock_guard lock(timelapseMutex_);
                transitDraining_ = false;
                pending = std::exchange(transitFinish_, std::nullopt);
            }
            if (pending) finishTimeLapse(pending->first, std::move(pending->second));
        }, Qt::QueuedConnection);
    });
}

// The registration template and its clock belong to the same history as the detector.
void Session::resetCapture(bool releaseDetectorBuffers, bool clearLocked)
{
    capture_.reset(releaseDetectorBuffers);
    resetStabilizer(clearLocked);
    faintWatch_.interrupted();
    meteorWatch_.interrupted();
}

void Session::resetStabilizer(bool clearLocked)
{
    stabilizer_.reset();
    starDrift_.reset();
    prevStabilizeEnabled_ = false;
    lastStabilizerTime_ = {};
    stabilizerGeneration_.fetch_add(1, std::memory_order_release);
    if (clearLocked)
    {
        std::lock_guard lock(requestMutex_);
        lockedLunarSolve_.reset();
    }
}

FrameShift Session::stepStabilizer(const Frame& frame, bool enabled, const QString& logFolder, const DetectionMask* skyMask)
{
    const bool referenceChanged = enabled != prevStabilizeEnabled_;
    if (referenceChanged)
    {
        resetStabilizer();
        capture_.resetDetector(false);
        prevStabilizeEnabled_ = enabled;
    }
    if (!enabled) return {.referenceReset = referenceChanged};

    double dt = lastStabilizerTime_
        ? std::chrono::duration<double>(frame.intervalTime() - *lastStabilizerTime_).count()
        : (1.0 / 30.0);
    lastStabilizerTime_ = frame.intervalTime();

    FrameStabilizer::StepResult res;
    if (skyMask) res = starDrift_.step(frame, *skyMask);
    else
    {
        std::optional<LockRegion> preferred;
        const GuiderStatus gStatus = guider_.status();
        // The whole picture is what the stabilizer takes by itself; only a chosen box replaces that.
        if (gStatus.lock.state == LockState::Locked && !gStatus.lock.automatic) preferred = gStatus.lock.region;
        res = stabilizer_.step(frame, dt, preferred);
    }
    if (res.resetDetector)
        capture_.resetDetector(false);
    else if (res.recenterStepX != 0 || res.recenterStepY != 0)
        capture_.recenterDetector(res.recenterStepX, res.recenterStepY, frame, res.shift);
    if (res.resetDetector || (!skyMask && (res.shift.state == StabilizationState::LostFallback
        || res.shift.state == StabilizationState::Off)))
    {
        stabilizerGeneration_.fetch_add(1, std::memory_order_release);
        std::lock_guard lock(requestMutex_);
        lockedLunarSolve_.reset();
    }

    if (!res.logEvent.empty() && !logFolder.isEmpty())
        writer_.logRecord(captureUtcText(frame.timestamp, frame.timestampKnown) + " " + QString::fromStdString(res.logEvent)
            + (frame.timestampKnown ? QString() : " relative_s=" + sourceOffsetText(frame.timestamp)) + "\n", logFolder, "session.txt");

    res.shift.recenterX = res.recenterStepX;
    res.shift.recenterY = res.recenterStepY;
    res.shift.referenceReset = referenceChanged || res.resetDetector;
    return res.shift;
}

void Session::prepareCaptureBudget(const Frame& frame)
{
    if (!budgetPrepared_)
    {
        // Reserve for mean/variance, two maps/differences, GUI/writer images,
        // incoming/spare frames, and bounded sparse work before sharing the
        // rest between the open clip and all writer-held clips.
        const size_t pixels = static_cast<size_t>(frame.width) * frame.height;
        // Sky can opt in to a second mask and a map of visible reference pixels, and to the
        // search for faint meteors, whose cells take 7 bytes a pixel.
        // Moon crossings also track the age of newly exposed reference pixels.
        const size_t bytesPerPixel = captureSettings_.target == Target::Sky ? 41
            : captureSettings_.target == Target::Moon ? 33 : 32;
        const size_t sized = pixels * bytesPerPixel + frame.data.capacity() * 5 + size_t{4} * 1024 * 1024;
        const size_t working = std::max(captureSettings_.memoryBytes / 5, sized);
        if (working >= captureSettings_.memoryBytes) throw std::runtime_error("RAM ceiling too small for this frame layout and processing reserve; increase it");
        const size_t half = (captureSettings_.memoryBytes - working) / 2;
        const size_t previewAndNextFrame = pixels * sizeof(float) + frame.data.capacity();
        if (previewAndNextFrame >= half) throw std::runtime_error("RAM ceiling leaves too little room for a frame and its difference; increase it");
        capture_.configure(captureSettings_, half - previewAndNextFrame, half / 2);
        writer_.setByteLimit(half);
        // A recording's backlog mostly shares its frames with the ring; past
        // the ring's allowance the disk is not keeping up (Feature-14).
        recordingQueueBytes_ = half / 2;
        // Recover shares most of its frames with the clip. What it holds beyond
        // that comes out of what the capture does not use at the moment.
        collabHolds_.setMemory(memory_, captureSettings_.memoryBytes / 4, working);
        tuneSpareBytes_.store(working > sized ? working - sized : 0);
        budgetPrepared_ = true;
    }
}

// From the moment the frame is held as a FramePtr it is published: nobody
// writes it again. Test injection is the last write before publication.
void Session::onFrame(std::shared_ptr<Frame> frame)
{
    const auto start = ProcessingMonitor::Clock::now();
    FrameWork costs;
    const bool watchReady = applyPreviewWatch();
    applyModeRequest();
    restoreExposure();
    acquiredFrames_.fetch_add(1, std::memory_order_relaxed);
    if (frame->sourceDroppedFrames) droppedFrames_.store(*frame->sourceDroppedFrames);
    dropsKnown_.store(frame->sourceDroppedFrames.has_value());
    if (!watchReady) return;
    prepareCaptureBudget(*frame);

    if (mode_.load() == Mode::TimeLapse)
    {
        std::shared_ptr<TimelapseSession> activeTl;
        {
            std::lock_guard lock(timelapseMutex_);
            activeTl = timelapse_;
        }
        if (tuneWatch_.busy())
        {
            tuneWatch_.stopped("a time-lapse started");
            post(notifications_.autoTuneChanged);
        }
        if (captureResetRequested_.exchange(false)) resetCapture();
        const FramePtr published = std::move(frame);
        bool detected = false;
        if (activeTl && activeTl->active())
        {
            if (transitFolder_.isEmpty()) openTransitWatch();
            const auto before = ProcessingMonitor::Clock::now();
            const TimelapseWork work = activeTl->onFrame(published, capture_.collectingClip() || transitWrites_.load(), before < settlingUntil_);
            costs.timelapse = std::chrono::duration<double, std::milli>(ProcessingMonitor::Clock::now() - before).count();
            if (activeTl->active())
            {
                detected = work == TimelapseWork::Idle && !transitFolder_.isEmpty();
                updateTransitWatch(published, work);
            }
            else closeTransitWatch("time-lapse capture ended");
            const GuiderStatus gs = guider_.status();
            activeTl->setGuidingStatus(gs, gs.guide.mode == GuideMode::Guiding);
        }
        else closeTransitWatch("time-lapse capture ended");
        guider_.offer(published, !transitFolder_.isEmpty());
        const auto now = std::chrono::steady_clock::now();
        if (now - lastPreviewTime_ >= std::chrono::milliseconds{50})
        {
            lastPreviewTime_ = now;
            if (previewSlot_.put(published, nullptr)) post(notifications_.previewReady);
        }
        finishFrame(start, *published, costs, detected);
        return;
    }

    if (captureResetRequested_.exchange(false))
    {
        resetCapture();
    }

    // Feature-26: a flash check's test flash never goes into a recording,
    // even one that starts with this frame.
    if (tuneWatch_.injecting())
    {
        bool recordingAsked = false;
        { std::lock_guard lock(requestMutex_); recordingAsked = recordRequest_.value_or(false); }
        if (recording_ || recordingAsked)
        {
            blip_.reset();
            tuneWatch_.cancel("A recording started: the test flash would have been written into it.");
        }
    }
    blip_.apply(*frame);
    const FramePtr published = std::move(frame);
    updateRecording(published);
    if (mode_.load() == Mode::Monitoring) skyTimelapse_.offer(published);

    DetectionSettings settings;
    DetectionDisplayRequest display;
    {
        std::lock_guard<std::mutex> lock(requestMutex_);
        settings = detectionSettings_;
        display = displayRequest_;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool settling = now < settlingUntil_;
    // Analyse every delivered tuning frame, but do not let a delayed SDK
    // brightness step hold a patch reference through the settling interval.
    if (settling) resetCapture(false);
    const bool previewDue = now - lastPreviewTime_ >= std::chrono::milliseconds{50};
    display.makeMap = previewDue;
    capture_.setDetectionSettings(settings);
    const bool monitoring = mode_.load() == Mode::Monitoring;
    if (monitoring)
    {
        ++watchFrames_;
        if (!published->replayed && published->timestampKnown &&
            published->steadyTimestamp != std::chrono::steady_clock::time_point{})
        {
            if (lastWatchFrameUtc_)
            {
                const auto utcDelta = published->timestamp - *lastWatchFrameUtc_;
                const auto intervalDelta = published->intervalTime() - lastWatchFrameInterval_;
                const auto step = std::chrono::duration<double, std::milli>(utcDelta - intervalDelta).count();
                if (std::abs(step) >= 100 && !watchFolder_.isEmpty())
                    writer_.logRecord(utcText(published->timestamp) + QString(" utc_clock_step frame=%1 delta_ms=%2\n")
                        .arg(published->frameIndex).arg(step, 0, 'f', 3), watchFolder_, "session.txt");
            }
            lastWatchFrameUtc_ = published->timestamp;
            lastWatchFrameInterval_ = published->intervalTime();
        }
        if (watchHasFrameIndex_ && published->frameIndex > watchLastFrameIndex_ + 1)
            watchFrameGaps_ += published->frameIndex - watchLastFrameIndex_ - 1;
        watchLastFrameIndex_ = published->frameIndex;
        watchHasFrameIndex_ = true;
        if (published->sourceDroppedFrames)
        {
            if (!watchSourceDropsStart_) watchSourceDropsStart_ = *published->sourceDroppedFrames;
            watchSourceDropsLast_ = *published->sourceDroppedFrames;
        }
        if (watchDetectionLogged_ && settings != watchLoggedDetection_ && !watchFolder_.isEmpty())
        {
            writer_.logRecord(detectorConfigLine("detector_change", settings, nullptr), watchFolder_, "session.txt");
            watchLoggedDetection_ = settings;
        }
    }
    const bool sky = captureSettings_.target == Target::Sky;
    const bool stabilizeNow = !settling && (sky ? settings.compensateStarDrift : settings.stabilizeDetection);
    const FrameShift shift = stepStabilizer(*published, stabilizeNow,
        monitoring ? watchFolder_ : QString(), sky ? &settings.mask : nullptr);
    if (monitoring)
    {
        faintWatch_.leaveOut(settings);
        meteorWatch_.leaveOut(settings.mask);
        if (!settling)
        {
            faintWatch_.offer(published, shift);
            meteorWatch_.offer(published);
        }
    }
    capture_.setLookBack(monitoring ? std::max(faintSearchLookBack(), meteorWatch_.lookBack()) : 0);
    lastFrameTime_ = published->intervalTime();
    if (monitoring && stabilizeNow)
    {
        if (shift.state == StabilizationState::Locked || shift.state == StabilizationState::GraceHold)
            ++watchStabActiveFrames_;
        else
            ++watchStabFallbackFrames_;
    }
    capture_.onFrame(published, display, shift);
    if (monitoring) warnAboutFaintSearchMemory();
    if (monitoring && watch_ == Watch::MoonFlashes && collabRecoveryEnabled_.load(std::memory_order_acquire))
    {
        const auto& det = capture_.detectionSummary();
        if (recording_ && recorder_.fallingBehind()) collabHolds_.giveWayToRecording();
        const double cumDx = (det.sensorDx - std::lround(det.stabilizationDx)) + det.stabilizationDx;
        const double cumDy = (det.sensorDy - std::lround(det.stabilizationDy)) + det.stabilizationDy;
        const auto collabUtc = (published->replayed || !published->timestampKnown)
            ? std::chrono::system_clock::now()
            : published->timestamp;
        ObservingSite siteSnap;
        {
            std::lock_guard lock(requestMutex_);
            siteSnap = site_;
        }
        collabHolds_.onFrame(published, collabUtc, cumDx, cumDy,
            stabilizerGeneration_.load(std::memory_order_acquire), shift.state, streamInfo_, siteSnap);
    }
    const auto& flash = capture_.detectionSummary().flash;
    if (capture_.detectionSummary().motionSkipped)
    {
        skippedShadowFrames_.fetch_add(1, std::memory_order_relaxed);
        if (monitoring) ++watchSkippedShadows_;
    }
    if (flash.limited)
    {
        limitedFlashFrames_.fetch_add(1, std::memory_order_relaxed);
        if (monitoring) ++watchLimitedFits_;
    }
    if (flash.unsupported)
    {
        unsupportedFlashFrames_.fetch_add(1, std::memory_order_relaxed);
        if (monitoring) ++watchUnsupportedFits_;
    }
    if (capture_.detectionSummary().patchSearchLimited)
    {
        limitedSearchFrames_.fetch_add(1, std::memory_order_relaxed);
        if (monitoring) ++watchLimitedSearches_;
    }
    if (notifications_.candidatesDetected && !capture_.detectionCandidates().empty())
    {
        auto detected = capture_.detectionCandidates();
        post([cb = notifications_.candidatesDetected, detected = std::move(detected), moment = capture_.flashMoment()]() mutable {
            cb(std::move(detected), moment);
        });
    }
    if (!capture_.detectionCandidates().empty()) lastCandidateTime_ = published->intervalTime();
    if (monitoring && notifications_.patchesFollowed && lastCandidateTime_ && !capture_.detectionPatches().empty()
        && published->intervalTime() - *lastCandidateTime_ <= std::chrono::milliseconds(500))
    {
        std::vector<uint32_t> tracks;
        for (const PatchRecord& patch : capture_.detectionPatches()) tracks.push_back(patch.track);
        post([cb = notifications_.patchesFollowed, tracks = std::move(tracks), frameIndex = published->frameIndex]() mutable {
            cb(std::move(tracks), frameIndex);
        });
    }
    // Feature-26: auto-tune measures after the live detector learned from the frame.
    if (tuneWatch_.busy())
    {
        const bool adapting = settling || capture_.detectionSummary().warmingUp;
        const AutoTuneWatch::Context context{settings, mode_.load() == Mode::Preview, adapting, tuneSpareBytes_.load(),
            shift};
        if (const auto testFlash = tuneWatch_.onFrame(*published, capture_.detector(), capture_.detectionCandidates(), context))
        {
            if (recording_) tuneWatch_.cancel("A recording is running: the test flash would be written into it.");
            else if (!blip_.request(*testFlash)) tuneWatch_.cancel("Another test flash is in progress.");
        }
        if (tuneWatch_.takeChanged(now)) post(notifications_.autoTuneChanged);
    }
    applySaveRequests();
    // The guider keeps only the newest frame and does nothing when no lock is wanted.
    guider_.offer(published, mode_.load() == Mode::Monitoring);

    // The preview converts on the context thread. It is woken once per frame
    // it has not yet taken, and skips frames when it falls behind.
    if (previewDue || capture_.detectionSummary().triggered)
    {
        lastPreviewTime_ = now;
        auto snapshot = capture_.detectionView();
        snapshot.monitoring = mode_.load() == Mode::Monitoring;
        snapshot.settling = settling;
        auto view = std::make_shared<const DetectionView>(std::move(snapshot));
        if (previewSlot_.put(published, std::move(view))) post(notifications_.previewReady);
    }
    finishFrame(start, *published, costs, true);
}

void Session::finishFrame(ProcessingMonitor::Clock::time_point start, const Frame& frame, FrameWork costs, bool detected)
{
    if (detected)
    {
        const auto& summary = capture_.detectionSummary();
        costs.alignment = summary.stabilizationMs;
        costs.detector = summary.processingMs;
        costs.fits = summary.flashFitMs;
    }
    const auto end = ProcessingMonitor::Clock::now();
    costs.total = std::chrono::duration<double, std::milli>(end - start).count();
    const bool wasNear = processing_.nearCapacity();
    processing_.record(end, source_->cadence(), costs, frame.sourceDroppedFrames);
    if (wasNear != processing_.nearCapacity()) logProcessingLimit(processing_.nearCapacity());
}

void Session::logProcessingLimit(bool nearLimit)
{
    if (!watchIntervalOpen_) return;
    writer_.logRecord(utcText(std::chrono::system_clock::now())
        + (nearLimit ? " processing_near_start\n" : " processing_near_end\n"), watchFolder_, "session.txt");
}

void Session::clearProcessingWindow()
{
    if (processing_.nearCapacity()) logProcessingLimit(false);
    processing_.clearWindow();
}

// The next frame is not the sky a moment later (a loop starting again). The
// jump would look like a sudden change, so the capture starts afresh.
void Session::onDiscontinuity()
{
    clearProcessingWindow();
    finishClips("playback loop boundary", std::nullopt);
    resetCapture();
    guider_.discontinuity();
    setLockedLunarSolve(std::nullopt);
    // Feature-26: a repeated clip is not a longer observation.
    if (tuneWatch_.busy())
    {
        tuneWatch_.sourceInterrupted("the recording jumped or started again from its beginning");
        post(notifications_.autoTuneChanged);
    }
}

std::shared_ptr<TimelapseSession> Session::runningTimeLapse() const
{
    std::lock_guard lock(timelapseMutex_);
    return timelapse_ && timelapse_->active() ? timelapse_ : nullptr;
}

bool Session::borrowExposure(double seconds)
{
    if (!cameraSettingsEditable() || !source_ || !source_->acceptsExposure(seconds)) return false;
    {
        std::lock_guard lock(requestMutex_);
        if (exposureLoan_ && exposureLoan_->to != ExposureLoan::To::Tool) return false;
        if (exposureLoan_) exposureLoan_->over = false;
    }
    return askForExposure(seconds, ExposureLoan::To::Tool);
}

void Session::returnExposure()
{
    std::lock_guard lock(requestMutex_);
    if (exposureLoan_ && exposureLoan_->to == ExposureLoan::To::Tool) exposureLoan_->over = true;
}

void Session::keepExposure()
{
    std::lock_guard lock(requestMutex_);
    if (exposureLoan_ && exposureLoan_->to == ExposureLoan::To::Tool) exposureLoan_.reset();
}

bool Session::exposureBorrowed() const
{
    std::lock_guard lock(requestMutex_);
    return running_ && exposureLoan_.has_value();
}

double Session::observersExposure() const
{
    std::lock_guard lock(requestMutex_);
    return exposureLoan_ ? exposureLoan_->own : streamInfo_.liveExposureSeconds;
}

bool Session::askForExposure(double seconds, ExposureLoan::To borrower)
{
    {
        std::lock_guard lock(requestMutex_);
        if (!exposureLoan_) exposureLoan_ = ExposureLoan{borrower, streamInfo_.liveExposureSeconds};
        askedExposure_ = seconds;
        exposurePending_ = true;
        exposureAskedAt_ = std::chrono::steady_clock::now();
    }
    try { source_->requestExposure(seconds); }
    catch (const std::exception&) { return false; }
    return true;
}

void Session::restoreExposure()
{
    std::optional<ExposureLoan> loan;
    {
        std::lock_guard lock(requestMutex_);
        loan = exposureLoan_;
    }
    if (!loan || (loan->to == ExposureLoan::To::Tool ? !loan->over : runningTimeLapse() != nullptr)) return;
    {
        std::lock_guard lock(requestMutex_);
        if (!exposureLoan_) return;
        if (askedExposure_ == loan->own)
        {
            // Nothing is reported when an earlier request had not reached the camera yet.
            if (!exposurePending_ || streamInfo_.liveExposureSeconds == loan->own)
            {
                exposureLoan_.reset();
                return;
            }
            if (std::chrono::steady_clock::now() - exposureAskedAt_ < std::chrono::duration<double>(TimelapseSession::kAskAgainSeconds)) return;
        }
    }
    (void)askForExposure(loan->own, loan->to);
}

void Session::onSettingsChanged(const StreamInfo& info, std::chrono::duration<double> settling)
{
    const Mode mode = mode_.load();
    {
        std::lock_guard lock(requestMutex_);
        if (mode != Mode::Preview && !(mode == Mode::TimeLapse && exposureLoan_))
            throw std::logic_error("camera settings changed outside Preview; stopping to preserve clip metadata");
        // A stream that was tuned is opened again for Monitoring, also after a time-lapse:
        // frames that wait in the camera may still have the other exposure.
        streamInfo_ = info;
        cameraTuned_ = true;
        exposurePending_ = false;
    }
    settlingUntil_ = std::chrono::steady_clock::now()
        + std::chrono::duration_cast<std::chrono::steady_clock::duration>(settling);
    guider_.exposureChanged(info.liveExposureSeconds, settling);
    if (mode == Mode::TimeLapse)
    {
        if (const auto lapse = runningTimeLapse()) lapse->exposureChanged(info.liveExposureSeconds, settling);
        return;
    }
    resetCapture();
    blip_.reset();
    (void)previewSlot_.take();
    lastPreviewTime_ = {};
    clearProcessingWindow();
    // Feature-26: a measurement belongs to the camera settings it started with.
    tuneWatch_.cancel("The camera settings changed during the measurement.");
    post(notifications_.cameraSettingsChanged);
}

void Session::onIdle()
{
    applyPreviewWatch();
    applyModeRequest();
    restoreExposure();
    if (timeLapseFinalizing()) closeTransitWatch("time-lapse capture ended");
}

void Session::onEnded()
{
    sourceFinished_.store(true);
    std::shared_ptr<TimelapseSession> tl;
    {
        std::lock_guard lock(timelapseMutex_);
        tl = timelapse_;
    }
    if (tl) tl->stop("source ended");
    endRecording("the source ended");
    finishClips("source ended", std::nullopt);
    closeTransitWatch("source ended");
    closeWatch("source ended");
    if (tuneWatch_.busy())
    {
        tuneWatch_.sourceInterrupted("the recording ended");
        post(notifications_.autoTuneChanged);
    }
    const auto generation = sourceGeneration_.load();
    QMetaObject::invokeMethod(&timeLapseCallbacks_, [this, generation] {
        if (generation == sourceGeneration_.load() && notifications_.ended) notifications_.ended();
    }, Qt::QueuedConnection);
}

void Session::onFailed(const std::string& message)
{
    sourceFinished_.store(true);
    std::shared_ptr<TimelapseSession> tl;
    {
        std::lock_guard lock(timelapseMutex_);
        tl = timelapse_;
    }
    if (tl) tl->stop("source failure: " + message);
    endRecording("source failure: " + message);
    finishClips("source failure: " + message);
    closeTransitWatch("source failure: " + message);
    closeWatch("source failure: " + QString::fromStdString(message));
    const QString text = QString::fromStdString(message);
    if (notifications_.failed)
    {
        const auto generation = sourceGeneration_.load();
        QMetaObject::invokeMethod(&timeLapseCallbacks_, [this, generation, text] {
            if (generation == sourceGeneration_.load()) notifications_.failed(text);
        }, Qt::QueuedConnection);
    }
}

void Session::post(std::function<void()> call)
{
    if (call)
    {
        QMetaObject::invokeMethod(context_, std::move(call), Qt::QueuedConnection);
    }
}
