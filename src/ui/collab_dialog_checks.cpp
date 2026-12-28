// How a partner's flash is checked in this station's own frames (Recover), and
// how this station's own flashes are announced and reported. Feature-95: a check
// belongs to one event, one group and one monitoring run. A station reports or
// checks an event once: while its own report for that moment is on its way, the
// check waits. The waiting is a timer in the window's thread; nothing here blocks.

#include "ui/collab_dialog.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QDir>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QSpinBox>

#include <algorithm>
#include <cmath>

namespace {

// The quiet frames wanted before and after the search, and a moment for them to arrive.
constexpr double kControlSpanSec = 1.5;
constexpr double kArrivalSec = 0.5;
// A partner's clock that is further ahead than this is wrong. The check then
// starts at once, and says that there are no frames for that time.
constexpr qint64 kLongestWaitForFramesMs = 12000;
// The server joins reports less than a second apart. Reports of this station
// within this time of a partner's flash can therefore be of the same flash.
constexpr qint64 kSameMomentMs = 2000;
// How long a check waits for this station's own report. The frames are kept a little longer.
constexpr qint64 kOwnReportLimitMs = 60000;
constexpr qint64 kFramesKeptAfterMs = 15000;
constexpr qint64 kNoticeLimitMs = 120000;

qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

std::optional<qint64> utcMs(const QString& iso)
{
    QDateTime time = QDateTime::fromString(iso.trimmed(), Qt::ISODateWithMs);
    if (!time.isValid()) time = QDateTime::fromString(iso.trimmed(), Qt::ISODate);
    return time.isValid() ? std::optional(time.toMSecsSinceEpoch()) : std::nullopt;
}

QString isoUtc(qint64 utcMs)
{
    return QDateTime::fromMSecsSinceEpoch(utcMs, QTimeZone::UTC).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

std::chrono::system_clock::time_point timePoint(qint64 utcMs)
{
    return std::chrono::system_clock::time_point{std::chrono::milliseconds{utcMs}};
}

// The frames kept for a notice and for the check that follows have the same owner.
QString frameOwner(const QString& stationId, const QString& observationId)
{
    return stationId + QLatin1Char(':') + observationId;
}

CollabReport ownReport(const QString& observationId, const QString& captureUtc, double exposureMs, double durationMs,
    int frameCount, double latDeg, double lonDeg, double positionErrorKm, double peakSigma)
{
    CollabReport report;
    report.observationId = observationId;
    report.captureUtc = captureUtc;
    report.timeBasis = QStringLiteral("host_arrival_estimated");
    report.exposureMs = std::max(1.0, exposureMs);
    report.durationMs = std::max(exposureMs, durationMs);
    report.frameCount = std::max(1, frameCount);
    report.timeErrorMs = 50.0;
    report.latitudeDeg = latDeg;
    report.longitudeDeg = lonDeg;
    report.positionErrorKm = std::max(2.0, positionErrorKm);
    report.peakSigma = std::max(3.0, peakSigma);
    return report;
}

CollabCheck checkMessage(const CollabRecoveryOutcome& outcome)
{
    CollabCheck check;
    check.eventId = outcome.eventId;
    check.result = outcome.result;
    check.reason = outcome.reason;
    check.checkedStartUtc = outcome.checkedStartUtc;
    check.checkedEndUtc = outcome.checkedEndUtc;
    check.searchRadiusKm = outcome.searchRadiusKm;
    check.validFrames = outcome.validFrames;
    check.droppedFrames = outcome.droppedFramesInWindow;
    check.trialsTested = outcome.trialsTested;
    check.exposureMs = outcome.exposureMs;
    check.apertureMm = outcome.apertureMm;
    check.peakSigma = outcome.peakSigma;
    check.controlMaxSigma = outcome.controlMaxSigma;
    check.limitSigma = outcome.limitSigma;
    check.peakUtc = outcome.peakUtc;
    check.offsetKm = outcome.offsetKm;
    return check;
}

} // namespace

void CollabDialog::setRecoveryBridge(CollabRecoveryBridge bridge)
{
    recoveryBridge_ = std::move(bridge);
    syncRecoveryReadiness();
}

void CollabDialog::setRecoveryReadiness(bool monitoringFlashes, bool lunarCoordsLocked, bool rawColour)
{
    const bool changed = monitoringFlashes_ != monitoringFlashes || lunarCoordsLocked_ != lunarCoordsLocked
        || rawColour_ != rawColour;
    monitoringFlashes_ = monitoringFlashes;
    rawColour_ = rawColour;
    lunarCoordsLocked_ = lunarCoordsLocked;
    if (!monitoringFlashes) dropChecks(QStringLiteral("monitoring_ended"));
    if (changed)
    {
        // A new lock can answer where earlier events fell, and a new monitoring
        // run has a new watch folder.
        syncClientEvents();
        syncRecoveryReadiness();
        refreshEventsTable();
    }
    else refreshClientControls();
}

bool CollabDialog::isRecoveryReady() const
{
    return whyNoChecks().isEmpty();
}

bool CollabDialog::checksPartners() const
{
    return clientWatch_.phase == WatchPhase::Running && observerClient_->role() == CollabRole::Recover;
}

QString CollabDialog::whyNoChecks() const
{
    if (clientWatch_.phase == WatchPhase::Finishing) return QStringLiteral("the watch is finishing");
    if (clientWatch_.phase != WatchPhase::Running || !observerClient_->isLive()) return QStringLiteral("not connected to a group");
    if (observerClient_->role() != CollabRole::Recover)
        return QStringLiteral("this station's role is %1").arg(collabRoleLabel(observerClient_->role()));
    if (rawColour_) return QStringLiteral("not available for raw colour cameras; your own flashes are still reported");
    if (!monitoringFlashes_) return QStringLiteral("Moon Flashes monitoring is not running");
    if (!lunarCoordsLocked_) return QStringLiteral("lunar coordinates are not locked");
    if (finishingChecks_) return QStringLiteral("monitoring is about to stop");
    return {};
}

uint64_t CollabDialog::recoveryCacheBudgetBytes() const
{
    const double gib = clientCacheLimitSpin_ ? clientCacheLimitSpin_->value() : 5.0;
    return static_cast<uint64_t>(std::llround(std::clamp(gib, 0.5, 50.0) * 1024.0 * 1024.0 * 1024.0));
}

double CollabDialog::recoveryHalfWinSec() const
{
    return clientRecoveryHalfWinSpin_ ? std::clamp(clientRecoveryHalfWinSpin_->value(), 0.5, 2.0) : 1.0;
}

void CollabDialog::syncRecoveryReadiness()
{
    const bool ready = isRecoveryReady();
    // While a watch or a monitoring run finishes, the checks already begun
    // still need their frames.
    const bool finishing = (finishingChecks_ || (clientWatch_.phase == WatchPhase::Finishing && !checks_.isEmpty()))
        && monitoringFlashes_ && lunarCoordsLocked_;
    observerClient_->setAcceptsNotices(ready);
    if (recoveryBridge_.configure) recoveryBridge_.configure(ready || finishing, recoveryCacheBudgetBytes());
    refreshClientControls();
}

void CollabDialog::onPartnerNotice(const CollabNotice& notice)
{
    const auto captureMs = utcMs(notice.captureUtc);
    if (!isRecoveryReady() || !recoveryBridge_.requestNoticeHold || !captureMs) return;
    const qint64 expiresMs = std::min(utcMs(notice.expiresUtc).value_or(nowMs() + kNoticeLimitMs), nowMs() + kNoticeLimitMs);
    const QString owner = frameOwner(notice.stationId, notice.observationId);
    if (recoveryBridge_.requestNoticeHold(owner, timePoint(*captureMs), timePoint(expiresMs), recoveryHalfWinSec() + kControlSpanSec))
    {
        partnerNotices_.insert(owner, expiresMs);
        activity_.partnerFlashAnnounced(owner, notice.nickname, *captureMs);
        checkTimer_->start(); // Notices when it expires.
    }
    refreshClientControls();
}

void CollabDialog::onPartnerNoticeCancelled(const QString& stationId, const QString& observationId)
{
    const QString owner = frameOwner(stationId, observationId);
    partnerNotices_.remove(owner);
    releaseFrames(owner);
    activity_.partnerFlashEnded(owner, QStringLiteral("Notice cancelled by the partner"));
    refreshClientControls();
}

void CollabDialog::keepFrames(const CollabRecoveryRequest& request, qint64 untilMs)
{
    if (recoveryBridge_.requestNoticeHold)
        (void)recoveryBridge_.requestNoticeHold(request.frameOwner, request.captureUtc, timePoint(untilMs),
            request.configuredHalfWinSec + request.controlSpanSec);
}

void CollabDialog::releaseFrames(const QString& owner)
{
    if (recoveryBridge_.cancelNoticeHold) recoveryBridge_.cancelNoticeHold(owner);
}

void CollabDialog::onPartnerReport(const QString& eventId, const CollabReport& report)
{
    const QString owner = frameOwner(report.stationId, report.observationId);
    const bool announced = partnerNotices_.remove(owner);
    // While monitoring is about to stop, only a flash announced before counts.
    const auto captureMs = utcMs(report.captureUtc);
    if ((!isRecoveryReady() && !(finishingChecks_ && announced)) || !recoveryBridge_.requestRecoveryCheck
        || eventId.isEmpty() || report.stationId == observerClient_->stationId() || !captureMs
        || checkedEvents_.contains(eventId) || answeredByThisStation(eventId))
    {
        if (announced) releaseFrames(owner);
        if (checkedEvents_.contains(eventId))
            activity_.partnerFlashEnded(owner, QStringLiteral("Same flash as EV-%1, which has a check").arg(eventId));
        else if (answeredByThisStation(eventId))
            activity_.partnerFlashEnded(owner, QStringLiteral("Reported by this station too"));
        else if (const QString why = whyNoChecks(); !why.isEmpty() && observerClient_->role() == CollabRole::Recover)
            activity_.checkNotBegun(owner, eventId, report.nickname, why);
        return;
    }

    checkedEvents_.insert(eventId);
    PartnerCheck check;
    CollabRecoveryRequest& req = check.request;
    req.checkId = ++lastCheckId_;
    req.eventId = eventId;
    req.senderStationId = report.stationId;
    req.observationId = report.observationId;
    req.frameOwner = owner;
    req.captureUtc = timePoint(*captureMs);
    req.latitudeDeg = report.latitudeDeg;
    req.longitudeDeg = report.longitudeDeg;
    req.positionErrorKm = std::max(2.0, report.positionErrorKm);
    req.exposureMs = std::max(1.0, report.exposureMs);
    req.senderTimeBasis = report.timeBasis;
    req.localTimeBasis = QStringLiteral("host_arrival_estimated");
    req.configuredHalfWinSec = recoveryHalfWinSec();
    req.controlSpanSec = kControlSpanSec;
    req.apertureMm = clientApertureSpin_ ? clientApertureSpin_->value() : 200;
    check.captureMs = *captureMs;
    check.framesReadyMs = *captureMs
        + static_cast<qint64>(std::llround((req.configuredHalfWinSec + kControlSpanSec + kArrivalSec) * 1000.0));
    if (check.framesReadyMs > nowMs() + kLongestWaitForFramesMs) check.framesReadyMs = nowMs();
    check.waitForOwnUntilMs = nowMs() + kOwnReportLimitMs;
    // At once: memory holds only the last seconds, and fast cameras fewer still.
    keepFrames(req, check.waitForOwnUntilMs + kFramesKeptAfterMs);
    checks_.insert(eventId, std::move(check));
    activity_.checkBegun(owner, eventId, report.nickname, *captureMs);
    checkTimer_->start();
    continueChecks();
}

bool CollabDialog::answeredByThisStation(const QString& eventId) const
{
    const CollabSnapshot& snapshot = observerClient_->snapshot();
    const auto answered = [&](const QString& id) {
        if (ownEvents_.contains(id)) return true;
        const int index = snapshot.findEventIndex(id);
        if (index < 0) return false;
        const CollabEvent& event = snapshot.events[index];
        return event.checks.contains(observerClient_->stationId())
            || std::any_of(event.reports.begin(), event.reports.end(),
                [this](const CollabReport& r) { return r.stationId == observerClient_->stationId(); });
    };
    if (answered(eventId)) return true;
    // Two linked events can be the same flash.
    const int index = snapshot.findEventIndex(eventId);
    if (index < 0) return false;
    const QStringList& related = snapshot.events[index].relatedEventIds;
    return std::any_of(related.begin(), related.end(),
        [&](const QString& id) { return checkedEvents_.contains(id) || answered(id); });
}

bool CollabDialog::ownReportOnItsWay(qint64 captureMs) const
{
    const auto sameMoment = [captureMs](qint64 other) { return std::abs(other - captureMs) <= kSameMomentMs; };
    return std::any_of(unansweredReports_.begin(), unansweredReports_.end(), sameMoment)
        || std::any_of(ownNotices_.begin(), ownNotices_.end(),
            [&](const auto& notice) { return sameMoment(notice.second.captureMs); });
}

void CollabDialog::continueChecks()
{
    const qint64 now = nowMs();
    partnerNotices_.removeIf([&](const auto& notice) {
        if (notice.value() > now) return false;
        activity_.partnerFlashEnded(notice.key(), QStringLiteral("No position came"));
        return true;
    });
    const QStringList events = checks_.keys();
    for (const QString& eventId : events)
    {
        PartnerCheck& check = checks_[eventId];
        if (check.searching) continue;
        if (answeredByThisStation(eventId))
        {
            dropCheck(eventId, QStringLiteral("own_report"));
            continue;
        }
        if (now < check.framesReadyMs) continue;
        if (now < check.waitForOwnUntilMs && ownReportOnItsWay(check.captureMs))
        {
            activity_.checkWaitsForOwnReport(eventId);
            continue;
        }
        check.searching = true;
        activity_.checkSearches(eventId);
        if (!recoveryBridge_.requestRecoveryCheck(check.request)) dropCheck(eventId, QStringLiteral("frames_no_longer_kept"));
    }
    if (finishingChecks_ && ((checks_.isEmpty() && partnerNotices_.isEmpty()) || now >= finishChecksByMs_))
    {
        dropChecks(QStringLiteral("not_finished_in_time"));
        return;
    }
    if (checks_.isEmpty() && partnerNotices_.isEmpty()) checkTimer_->stop();
}

void CollabDialog::dropCheck(const QString& eventId, const QString& reason)
{
    const PartnerCheck check = checks_.take(eventId);
    releaseFrames(check.request.frameOwner);
    clientLogger_.appendRecord(QStringLiteral("local_check_dropped"), QJsonObject{
        {QStringLiteral("event_id"), eventId},
        {QStringLiteral("reason"), reason},
    });
    activity_.checkDropped(eventId, reason);
}

void CollabDialog::dropChecks(const QString& reason)
{
    const QStringList events = checks_.keys();
    for (const QString& eventId : events) dropCheck(eventId, reason);
    for (const QString& owner : partnerNotices_.keys())
        activity_.partnerFlashEnded(owner, QStringLiteral("Not checked: ") + collabReasonText(reason));
    partnerNotices_.clear();
    checkTimer_->stop();
    if (!std::exchange(finishingChecks_, false)) return;
    syncRecoveryReadiness();
    emit checksFinished();
}

bool CollabDialog::finishChecks()
{
    if (finishingChecks_) return true;
    continueChecks();
    if (checks_.isEmpty() && partnerNotices_.isEmpty()) return false;
    finishingChecks_ = true;
    finishChecksByMs_ = nowMs() + finishLimit_.count();
    syncRecoveryReadiness();
    checkTimer_->start();
    return true;
}

void CollabDialog::finishChecksNow()
{
    dropChecks(QStringLiteral("stopped_by_the_observer"));
}

void CollabDialog::onRecoveryCheckFinished(const CollabRecoveryOutcome& outcome)
{
    // The check was dropped when its group, its monitoring run or the wait for
    // it ended. Event numbers begin again in every group, so they are not enough.
    const auto it = checks_.constFind(outcome.eventId);
    if (it == checks_.constEnd() || it->request.checkId != outcome.checkId) return;
    if (answeredByThisStation(outcome.eventId))
    {
        dropCheck(outcome.eventId, QStringLiteral("own_report"));
        return;
    }
    const QString owner = it->request.frameOwner;
    // Also a spot that is only a possible flash is saved, though it confirms nothing.
    if (outcome.promotedClip && recoveryBridge_.promoteClip)
    {
        if (!recoveryBridge_.promoteClip(*outcome.promotedClip, outcome.promotedLockedSolve))
        {
            dropCheck(outcome.eventId, QStringLiteral("monitoring_ended"));
            return;
        }
        // The temporary copy stays until the clip is on the disk.
        pendingRecoveredClips_.insert(outcome.eventId, owner);
    }
    else if (!outcome.clipWanted) releaseFrames(owner);
    checks_.erase(it);
    const CollabCheck check = checkMessage(outcome);
    clientLogger_.recordCheckResult(check);
    activity_.checkFinished(check, outcome.clipWanted);
    observerClient_->postCheck(check);
    appendBannerNote(QStringLiteral("Checked EV-%1: %2").arg(check.eventId, checkResultText(check)));
    if (outcome.clipWanted && !outcome.promotedClip) tellClipNotSaved(outcome.eventId, owner);
    if (clientWatch_.phase == WatchPhase::Finishing) syncRecoveryReadiness();
    refreshClientControls();
}

void CollabDialog::tellClipNotSaved(const QString& eventId, const QString& owner)
{
    const QString folder = recoveryBridge_.keepUntilWatchEnds ? recoveryBridge_.keepUntilWatchEnds(owner) : QString{};
    clientLogger_.appendRecord(QStringLiteral("recovered_clip_not_saved"), QJsonObject{
        {QStringLiteral("event_id"), eventId},
        {QStringLiteral("temporary_copy"), folder},
    });
    activity_.recoveredClipFinished(eventId, false);
    appendBannerNote(folder.isEmpty()
        ? QStringLiteral("The clip of EV-%1 could not be saved.").arg(eventId)
        : QStringLiteral("The clip of EV-%1 could not be saved. Its frames stay in %2 until Monitoring stops.")
            .arg(eventId, QDir::toNativeSeparators(folder)), true);
}

bool CollabDialog::sharesOwnFlashes() const
{
    return clientShareLiveCheck_ && clientShareLiveCheck_->isChecked() && observerClient_->role() != CollabRole::Follow;
}

// The log and My Station say the same.
void CollabDialog::tellNotSent(const QString& kind, const QString& id, const QString& reason)
{
    clientLogger_.appendRecord(QStringLiteral("local_message_not_sent"), QJsonObject{
        {QStringLiteral("kind"), kind},
        {kind == QStringLiteral("check") ? QStringLiteral("event_id") : QStringLiteral("observation_id"), id},
        {QStringLiteral("reason"), reason},
    });
    activity_.messageNotSent(kind, id, reason);
    unansweredReports_.remove(id); // No check has to wait for it any more.
}

void CollabDialog::tellKept(const QString& kind, const QString& id)
{
    clientLogger_.appendRecord(QStringLiteral("local_message_waits_for_connection"), QJsonObject{
        {QStringLiteral("kind"), kind},
        {kind == QStringLiteral("check") ? QStringLiteral("event_id") : QStringLiteral("observation_id"), id},
    });
    activity_.messageKept(kind, id);
}

QString CollabDialog::newObservationId(const QString& prefix)
{
    return QStringLiteral("%1-%2-%3").arg(prefix).arg(nowMs()).arg(localObsSeq_++);
}

void CollabDialog::sendOwnReport(const CollabReport& report, const QString& mode, uint64_t clipNumber)
{
    refreshClientLocalContext();
    clientLogger_.recordOutgoingReport(report.observationId, mode, report.captureUtc, true,
        report.latitudeDeg, report.longitudeDeg, report.peakSigma, clipNumber);
    const qint64 captureMs = utcMs(report.captureUtc).value_or(nowMs());
    activity_.ownReportMade(report.observationId, captureMs, clipNumber);
    unansweredReports_.insert(report.observationId, captureMs);
    observerClient_->postReport(report);
}

bool CollabDialog::acceptsFlash(qint64 captureMs, FlashMoment moment)
{
    if (acceptsNewDetections()) return true;
    if (clientWatch_.phase != WatchPhase::Finishing || captureMs > clientWatch_.endedMs) return false;
    lastWatchClip_ = std::max(lastWatchClip_, moment.clip);
    return true;
}

void CollabDialog::notifyLocalFlashCandidate(const QString& captureUtcIso, double exposureMs, FlashMoment moment)
{
    const qint64 captureMs = utcMs(captureUtcIso).value_or(nowMs());
    if (!sharesOwnFlashes() || !acceptsFlash(captureMs, moment) || !observerClient_->isLive() || ownNotices_.contains(moment)) return;
    const OwnNotice notice{newObservationId(QStringLiteral("sw")), captureUtcIso, captureMs};
    ownNotices_.emplace(moment, notice);
    activity_.ownFlashAnnounced(notice.observationId, notice.captureMs, moment.clip);
    observerClient_->postNotice(notice.observationId, captureUtcIso, std::max(1.0, exposureMs), 50.0, 120);
}

void CollabDialog::cancelOwnNotices(uint64_t clipNumber, const QString& reason)
{
    std::erase_if(ownNotices_, [&](const auto& entry) {
        if (entry.first.clip != clipNumber) return false;
        if (observerClient_->isLive()) observerClient_->postNoticeCancel(entry.second.observationId, reason);
        activity_.ownNoticeCancelled(entry.second.observationId, reason);
        return true;
    });
}

void CollabDialog::notifyImmediateFlashReport(const QString& captureUtcIso, double exposureMs,
    double durationMs, int frameCount, double latDeg, double lonDeg,
    double positionErrorKm, double peakSigma, FlashMoment moment)
{
    if (!sharesOwnFlashes() || !acceptsFlash(utcMs(captureUtcIso).value_or(nowMs()), moment)) return;
    reportedMoments_.insert(moment);
    sendOwnReport(ownReport(newObservationId(QStringLiteral("sw-imm")), captureUtcIso, exposureMs, durationMs, frameCount,
        latDeg, lonDeg, positionErrorKm, peakSigma), QStringLiteral("immediate_locked"), moment.clip);
}

void CollabDialog::notifyLocalFlashClip(const QString& captureUtcIso, double exposureMs,
    double durationMs, int frameCount, double latDeg, double lonDeg,
    double positionErrorKm, double peakSigma, FlashMoment moment, qint64 delayMs)
{
    if (reportedMoments_.contains(moment) || !sharesOwnFlashes() || !acceptsClip(moment.clip)) return;
    // The report answers the notice, so it has the same number and counts its
    // time from there.
    QString observationId, captureUtc = captureUtcIso;
    if (const auto announced = ownNotices_.extract(moment))
    {
        observationId = announced.mapped().observationId;
        captureUtc = delayMs == 0 ? announced.mapped().captureUtc : isoUtc(announced.mapped().captureMs + delayMs);
    }
    else observationId = newObservationId(QStringLiteral("sw"));
    sendOwnReport(ownReport(observationId, captureUtc, exposureMs, durationMs, frameCount,
        latDeg, lonDeg, positionErrorKm, peakSigma), QStringLiteral("post_clip_solved"), moment.clip);
}

void CollabDialog::notifyLocalClipFinished(const QString& clipFolder, const QString& captureUtcIso,
    uint64_t clipNumber, const QString& recoveryEventId)
{
    // A recovered clip has no number of its own; its check belonged to this watch.
    const QString frames = pendingRecoveredClips_.take(recoveryEventId);
    if (observing() && recoveryEventId.isEmpty())
        activity_.ownClipFinished(clipNumber, utcMs(captureUtcIso).value_or(QDateTime::currentMSecsSinceEpoch()), !clipFolder.isEmpty());
    const bool belongsToWatch = recoveryEventId.isEmpty() ? acceptsClip(clipNumber) : !frames.isEmpty();
    if (!frames.isEmpty())
    {
        if (clipFolder.isEmpty()) tellClipNotSaved(recoveryEventId, frames);
        else
        {
            releaseFrames(frames);
            activity_.recoveredClipFinished(recoveryEventId, true);
        }
    }
    // A clip that was not saved is not solved either, so no report follows.
    if (clipFolder.isEmpty()) cancelOwnNotices(clipNumber, QStringLiteral("clip_not_saved"));
    if (!belongsToWatch || clipFolder.isEmpty()) return;
    refreshClientLocalContext();
    clientLogger_.recordLocalClipSaved(clipFolder, captureUtcIso, clipNumber, recoveryEventId);
}

void CollabDialog::notifyLocalClipSolved(uint64_t clipNumber)
{
    cancelOwnNotices(clipNumber, QStringLiteral("solve_unavailable"));
}
