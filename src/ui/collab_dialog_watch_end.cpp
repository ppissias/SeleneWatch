// Feature-95: how a group watch ends. It first waits for the work that had
// already begun, then writes the final report once, and only then disconnects
// or stops the server. The waiting is a timer in the window's thread that looks
// again four times a second; nothing here blocks.

#include "ui/collab_dialog.h"
#include "ui/collab_moon_map.h"

#include <QtCore/QBuffer>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QTimer>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>

#include <algorithm>

namespace {

// The server runs on this PC, so closing the group usually takes well under a second.
constexpr qint64 kCloseGroupLimitMs = 15000;
// After the group is closed the server runs on for this long, so that the
// partners' open requests bring them the news.
constexpr qint64 kTellPartnersMs = 2000;

qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

} // namespace

void CollabDialog::startClientWatch()
{
    if (clientWatch_.phase == WatchPhase::Running || clientWatch_.phase == WatchPhase::Finishing) return;
    clientWatch_ = {};
    clientWatch_.phase = WatchPhase::Running;
    clientGroupId_ = observerClient_->groupId();
    startHistory(clientGroupId_);
    clipsBeforeWatch_ = recoveryBridge_.clipsBegun ? recoveryBridge_.clipsBegun() : 0;
    pendingRecoveredClips_.clear();
    checkedEvents_.clear();
    ownNotices_.clear();
    reportedMoments_.clear();
    unansweredReports_.clear();
    ownEvents_.clear();
    clientHasSimulatedNodes_ = testFleet_->runningCount() > 0;

    refreshClientLocalContext();
    const CollabLocalContext& ctx = clientLogger_.localContext();
    const bool started = clientLogger_.startSession(makeSessionFolder(QStringLiteral("client"), clientGroupId_), QJsonObject{
        {QStringLiteral("mode"), QStringLiteral("client")},
        {QStringLiteral("group_id"), clientGroupId_},
        {QStringLiteral("group_name"), observerClient_->snapshot().group.name},
        {QStringLiteral("station_id"), observerClient_->stationId()},
        {QStringLiteral("nickname"), observerClient_->nickname()},
        {QStringLiteral("site_group"), observerClient_->siteGroup()},
        {QStringLiteral("role"), collabRoleToString(observerClient_->role())},
        {QStringLiteral("has_simulated_nodes"), clientHasSimulatedNodes_},
        {QStringLiteral("source_name"), ctx.sourceName},
        {QStringLiteral("is_playback_or_test"), ctx.isPlaybackOrTestSource},
    });
    if (!started)
        appendBannerNote(QStringLiteral("The log folder could not be created under %1, so this watch will have no report.")
            .arg(QDir::toNativeSeparators(effectiveOutputRoot())), true);
    refreshClientControls();
}

bool CollabDialog::acceptsClip(uint64_t clipNumber) const
{
    if (clientWatch_.phase == WatchPhase::Running) return clipNumber > clipsBeforeWatch_;
    return clientWatch_.phase == WatchPhase::Finishing && clipNumber > clipsBeforeWatch_ && clipNumber <= lastWatchClip_;
}

bool CollabDialog::observing() const
{
    return clientWatch_.phase == WatchPhase::Running || clientWatch_.phase == WatchPhase::Finishing;
}

bool CollabDialog::observesInHostedGroup() const
{
    return observing() && !clientGroupId_.isEmpty() && clientGroupId_ == hostClient_->groupId();
}

void CollabDialog::endClientWatch(bool disconnectAfter)
{
    if (clientWatch_.phase == WatchPhase::Finishing) disconnectAfterClient_ = disconnectAfterClient_ || disconnectAfter;
    if (clientWatch_.phase != WatchPhase::Running) return;
    disconnectAfterClient_ = disconnectAfter;
    // A flash still being measured belongs to this watch, and so do the clips
    // begun until now.
    if (recoveryBridge_.sendPendingFlash) recoveryBridge_.sendPendingFlash();
    lastWatchClip_ = recoveryBridge_.clipsBegun ? recoveryBridge_.clipsBegun() : 0;
    clientWatch_.phase = WatchPhase::Finishing;
    clientWatch_.endedMs = nowMs();
    clientWatch_.finishByMs = clientWatch_.endedMs + finishLimit_.count();
    faintSearchUntilMs_ = clientWatch_.endedMs
        + (recoveryBridge_.faintSearchDelay && sharesOwnFlashes() ? recoveryBridge_.faintSearchDelay().count() : 0);
    quietChecks_ = 0;
    clientSnapshotAsked_ = false;
    clientSnapshotReady_ = false;
    clientLogger_.appendRecord(QStringLiteral("watch_ending"));
    syncRecoveryReadiness();
    endingTimer_->start();
    refreshServerControls();
    refreshAllViews();
}

void CollabDialog::endHostWatch(bool stopServerAfter)
{
    stopServerAfterHost_ = stopServerAfterHost_ || stopServerAfter;
    if (hostWatch_.phase == WatchPhase::Running)
    {
        hostWatch_.phase = WatchPhase::Finishing;
        hostCloseAsked_ = false;
        hostLogger_.appendRecord(QStringLiteral("watch_ending"));
        if (observesInHostedGroup()) endClientWatch(false);
    }
    endingTimer_->start();
    refreshServerControls();
    refreshAllViews();
}

QStringList CollabDialog::clientPendingWork() const
{
    QStringList pending;
    if (nowMs() < faintSearchUntilMs_) pending.append(QStringLiteral("searching the last frames for faint flashes"));
    if (recoveryBridge_.pendingClip)
        if (const QString work = recoveryBridge_.pendingClip(lastWatchClip_); !work.isEmpty()) pending.append(work);
    if (!checks_.isEmpty()) pending.append(QStringLiteral("checking a partner's flash"));
    if (!pendingRecoveredClips_.isEmpty()) pending.append(QStringLiteral("saving a recovered clip"));
    if (observerClient_->unsentMessages() > 0)
        pending.append(observerClient_->connectionState() == CollabConnectionState::Reconnecting
            ? QStringLiteral("waiting for the connection to send this station's last reports")
            : QStringLiteral("sending this station's last reports"));
    return pending;
}

void CollabDialog::continueEnding()
{
    if (clientWatch_.phase == WatchPhase::Finishing)
    {
        const QStringList pending = clientPendingWork();
        quietChecks_ = pending.isEmpty() ? quietChecks_ + 1 : 0;
        const bool canAskServer = observerClient_->isLive()
            || observerClient_->connectionState() == CollabConnectionState::Closed;
        if (nowMs() >= clientWatch_.finishByMs)
        {
            finishClientWatch(pending);
        }
        else if (quietChecks_ >= 2) // A result posted just before the first quiet look has arrived by the second.
        {
            if (!canAskServer || clientSnapshotReady_)
            {
                finishClientWatch({});
            }
            else if (!clientSnapshotAsked_)
            {
                // The last report can be accepted before the group's state shows it.
                clientSnapshotAsked_ = true;
                observerClient_->refreshSnapshot([this] { clientSnapshotReady_ = true; });
            }
        }
    }
    if (hostWatch_.phase == WatchPhase::Finishing)
    {
        // A host who also observes needs the group open for the last reports.
        const bool waitForClient = observesInHostedGroup() && clientWatch_.phase == WatchPhase::Finishing;
        if (!hostCloseAsked_ && !waitForClient) closeHostGroup();
        else if (hostCloseAsked_ && nowMs() >= hostWatch_.finishByMs)
            finishHostWatch({QStringLiteral("loading the server's timeline of the events")});
    }
    stopServerWhenTold();

    if (clientWatch_.phase == WatchPhase::Finishing || hostWatch_.phase == WatchPhase::Finishing || stopServerAfterHost_)
    {
        const QString text = finishingText();
        if (!clientWatch_.unsaved) appendBannerNote(text); // An error stays in view.
        emit finishingChanged(text);
        refreshClientControls();
        return;
    }
    endingTimer_->stop();
    refreshServerControls();
    refreshClientControls();
    refreshAllViews();
    if (std::exchange(exiting_, false)) emit watchesEnded();
}

QString CollabDialog::finishingText() const
{
    if (clientWatch_.phase == WatchPhase::Finishing)
    {
        const QStringList pending = clientPendingWork();
        const qint64 left = std::max<qint64>(0, clientWatch_.finishByMs - nowMs());
        return QStringLiteral("Finishing the watch: %1… (at most %2 s more)")
            .arg(pending.isEmpty() ? QStringLiteral("writing your report") : pending.join(QStringLiteral(", ")))
            .arg((left + 999) / 1000);
    }
    if (hostWatch_.phase == WatchPhase::Finishing) return QStringLiteral("Finishing the watch: closing the group…");
    return QStringLiteral("Finishing the watch: telling the partners that it is over…");
}

void CollabDialog::finishClientWatch(const QStringList& unfinished)
{
    if (!observing()) return;
    observerClient_->giveUpKeptMessages(QStringLiteral("the connection did not return before the watch ended"));
    syncClientEvents();
    CollabWatchRecord record;
    record.snapshot = observerClient_->snapshot();
    record.mapPngB64 = captureMapPngBase64(record.snapshot);
    record.hasSimulatedNodes = clientHasSimulatedNodes_;
    record.unfinished = unfinished;
    record.stationId = observerClient_->stationId();
    record.nickname = observerClient_->nickname();
    record.siteGroup = observerClient_->siteGroup();
    record.role = observerClient_->role();

    clientWatch_.phase = WatchPhase::Ended;
    dropChecks(QStringLiteral("group_watch_ended"));
    activity_.watchEnded();
    clientLogger_.closeSession();
    pendingRecoveredClips_.clear();
    saveClientReport(std::move(record));
    if (disconnectAfterClient_) observerClient_->disconnectSession();
    syncRecoveryReadiness();
    refreshAllViews();
}

void CollabDialog::closeHostGroup()
{
    hostCloseAsked_ = true;
    hostWatch_.finishByMs = nowMs() + kCloseGroupLimitMs;
    const int endId = ++hostEndId_;
    // An answer that comes after the report was written is ignored.
    const auto late = [this, endId] { return endId != hostEndId_ || hostWatch_.phase != WatchPhase::Finishing; };
    hostClient_->closeGroup([this, late](bool closed, const QString& error) {
        if (late()) return;
        if (!closed && !stopServerAfterHost_)
        {
            // The group is still open for everyone, so the watch goes on.
            hostWatch_.phase = WatchPhase::Running;
            appendBannerNote(QStringLiteral("The group could not be closed (%1). Use Close Group to try again.").arg(error), true);
            refreshServerControls();
            return;
        }
        if (closed) groupClosedMs_ = nowMs();
        hostClient_->refreshSnapshot([this, late] {
            if (late()) return;
            hostClient_->fetchHostExport([this, late](bool ok, const QJsonObject& exported, const QString&) {
                if (late()) return;
                if (ok) hostExport_ = exported;
                finishHostWatch(ok ? QStringList{} : QStringList{QStringLiteral("loading the server's timeline of the events")});
            });
        });
    });
}

void CollabDialog::finishHostWatch(const QStringList& unfinished)
{
    if (hostWatch_.phase != WatchPhase::Running && hostWatch_.phase != WatchPhase::Finishing) return;
    CollabWatchRecord record;
    record.snapshot = hostClient_->snapshot();
    record.mapPngB64 = captureMapPngBase64(record.snapshot);
    record.hasSimulatedNodes = hostHasSimulatedNodes_;
    record.unfinished = unfinished;
    record.serverExport = hostExport_;

    hostWatch_.phase = WatchPhase::Ended;
    hostLogger_.closeSession();
    saveHostReport(std::move(record));
    refreshAllViews();
}

void CollabDialog::stopServerWhenTold()
{
    if (!stopServerAfterHost_ || hostWatch_.phase == WatchPhase::Finishing) return;
    if (nowMs() - groupClosedMs_ >= kTellPartnersMs) stopServerNow();
}

void CollabDialog::stopServerNow()
{
    stopServerAfterHost_ = false;
    testFleet_->stopAll();
    hostClient_->disconnectSession();
    serverProc_->stop();
}

void CollabDialog::saveClientReport(CollabWatchRecord record)
{
    if (clientLogger_.sessionDir().isEmpty()) return; // Said when the watch began.
    QStringList watchFolders;
    QString error;
    const QString path = clientLogger_.writeClientReport(record, &watchFolders, error);
    if (path.isEmpty())
    {
        clientWatch_.unsaved = std::move(record);
        appendBannerNote(QStringLiteral("Your watch report could not be saved (%1). Its data is kept: use Save Report to try again.")
            .arg(error), true);
    }
    else
    {
        clientWatch_.unsaved.reset();
        for (const QString& folder : watchFolders) emit watchCollabSummaryUpdated(folder);
        appendBannerNote(QStringLiteral("The watch has ended. Your report is saved: %1").arg(QDir::toNativeSeparators(path)));
        emit watchReportReady(path, false);
    }
    refreshClientControls();
}

void CollabDialog::saveHostReport(CollabWatchRecord record)
{
    if (hostLogger_.sessionDir().isEmpty()) return; // Said when hosting began.
    QString error;
    const QString path = hostLogger_.writeHostReport(record, error);
    if (path.isEmpty())
    {
        hostWatch_.unsaved = std::move(record);
        appendBannerNote(QStringLiteral("The group report could not be saved (%1). Its data is kept: use Save Report to try again.")
            .arg(error), true);
    }
    else
    {
        hostWatch_.unsaved.reset();
        if (!clientWatch_.unsaved)
            appendBannerNote(QStringLiteral("The watch has ended. The group report is saved: %1").arg(QDir::toNativeSeparators(path)));
        emit watchReportReady(path, true);
    }
    refreshServerControls();
}

bool CollabDialog::settleUnsavedReport(GroupWatch& watch)
{
    if (!watch.unsaved) return true;
    const bool client = &watch == &clientWatch_;
    if (client) saveClientReport(*watch.unsaved);
    else saveHostReport(*watch.unsaved);
    if (!watch.unsaved) return true;
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Watch report not saved"),
        QStringLiteral("The report of the last group watch could still not be saved in\n%1")
            .arg(QDir::toNativeSeparators(client ? clientSessionDir() : hostSessionDir())),
        QMessageBox::NoButton, isVisible() ? this : parentWidget());
    box.setObjectName(QStringLiteral("collabUnsavedReport"));
    box.setInformativeText(QStringLiteral("The log of the watch is in that folder. Without the report, its summary is lost."));
    auto* keep = box.addButton(QStringLiteral("Keep and try again later"), QMessageBox::RejectRole);
    auto* discard = box.addButton(QStringLiteral("Continue without the report"), QMessageBox::DestructiveRole);
    box.setDefaultButton(keep);
    box.exec();
    if (box.clickedButton() != discard) return false;
    watch.unsaved.reset();
    return true;
}

bool CollabDialog::settleUnsavedReports()
{
    return settleUnsavedReport(clientWatch_) && settleUnsavedReport(hostWatch_);
}

bool CollabDialog::endWatches()
{
    if (clientWatch_.phase == WatchPhase::Running || clientWatch_.phase == WatchPhase::Finishing) endClientWatch(true);
    if (serverProc_->isRunning() || hostWatch_.phase == WatchPhase::Finishing) endHostWatch(true);
    exiting_ = clientWatch_.phase == WatchPhase::Finishing || hostWatch_.phase == WatchPhase::Finishing || stopServerAfterHost_;
    return exiting_;
}

void CollabDialog::finishWatchesNow()
{
    clientWatch_.finishByMs = 0;
    if (hostCloseAsked_) hostWatch_.finishByMs = 0;
    if (endingTimer_->isActive()) continueEnding();
}

void CollabDialog::shutdownAll()
{
    endingTimer_->stop();
    finishClientWatch(clientPendingWork());
    finishHostWatch({QStringLiteral("closing the group")});
    observerClient_->disconnectSession();
    stopServerNow();
}

QByteArray CollabDialog::captureMapPngBase64(const CollabSnapshot& snapshot)
{
    moonMap_->setSnapshot(snapshot);
    const QPixmap map = moonMap_->grab();
    QByteArray png;
    QBuffer buffer(&png);
    if (map.isNull() || !buffer.open(QIODevice::WriteOnly) || !map.toImage().save(&buffer, "PNG")) return {};
    return png.toBase64();
}

void CollabDialog::refreshReportButton(QPushButton* button, const GroupWatch& watch, const QString& path)
{
    button->setText(watch.unsaved ? QStringLiteral("Save Report") : QStringLiteral("Open Report"));
    button->setEnabled(watch.phase == WatchPhase::Ended && (watch.unsaved || !path.isEmpty()));
}
