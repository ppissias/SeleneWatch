#include "collab/collab_station_activity.h"

#include <QtCore/QTimeZone>

#include <algorithm>
#include <utility>

namespace {

constexpr qint64 kFinishedStaysMs = 10000;
constexpr qsizetype kHistoryLines = 2000;
const QString kThisStation = QStringLiteral("This station");

QString clockTime(qint64 utcMs)
{
    return QDateTime::fromMSecsSinceEpoch(utcMs, QTimeZone::UTC).toString(QStringLiteral("HH:mm:ss"));
}

QString ownFlash(qint64 captureMs)
{
    return QStringLiteral("Your flash of %1").arg(clockTime(captureMs));
}

QString partnersFlash(const QString& station, qint64 captureMs)
{
    return QStringLiteral("Flash of %1, %2").arg(station, clockTime(captureMs));
}

QString eventName(const QString& eventId)
{
    return QStringLiteral("EV-") + eventId;
}

// "Not sent: the group is closed".
QString notSent(const QString& reason)
{
    return QStringLiteral("Not sent: ") + reason;
}

} // namespace

bool StationHistoryLine::matches(StationHistoryFilter filter) const
{
    return filter == StationHistoryFilter::All || filter == category || (filter == StationHistoryFilter::Problems && problem);
}

CollabStationActivity::CollabStationActivity(Clock clock)
    : clock_(std::move(clock))
{
}

void CollabStationActivity::clear()
{
    *this = CollabStationActivity(std::move(clock_));
}

void CollabStationActivity::watchEnded()
{
    for (Work& work : work_)
    {
        if (work.task.finished) continue;
        addLine(work.own ? StationHistoryFilter::OwnFlashes : StationHistoryFilter::Checks, work.task.flash,
            QStringLiteral("Not finished when the watch ended"), work.task.eventId, true);
        finish(work, QStringLiteral("Not finished when the watch ended"));
    }
}

void CollabStationActivity::ownFlashAnnounced(const QString& observationId, qint64 captureMs, uint64_t clip)
{
    Work& work = begin(observationId, true, ownFlash(captureMs));
    work.clipNumber = clip;
    work.clip = ClipState::Pending;
    step(work, QStringLiteral("Sending the notice"));
}

void CollabStationActivity::ownNoticeAccepted(const QString& observationId)
{
    Work* work = openWork(observationId);
    if (!work) return;
    addLine(StationHistoryFilter::OwnFlashes, work->task.flash, QStringLiteral("Notice sent"));
    waitForPosition(*work);
}

void CollabStationActivity::ownNoticeCancelled(const QString& observationId, const QString& reason)
{
    Work* work = openWork(observationId);
    if (!work) return;
    const QString result = QStringLiteral("Notice cancelled: ") + collabReasonText(reason);
    addLine(StationHistoryFilter::OwnFlashes, work->task.flash, result);
    finish(*work, result);
}

void CollabStationActivity::ownReportMade(const QString& observationId, qint64 captureMs, uint64_t clip)
{
    Work* work = openWork(observationId);
    if (!work)
    {
        work = &begin(observationId, true, ownFlash(captureMs));
        work->clipNumber = clip;
        // A report typed in by hand has no clip.
        work->clip = clip == 0 ? ClipState::None : savedClips_.contains(clip) ? ClipState::Saved : ClipState::Pending;
    }
    work->sendingResult = true;
    step(*work, QStringLiteral("Sending the report"));
}

void CollabStationActivity::ownReportAccepted(const QString& observationId, const QString& eventId)
{
    Work* work = openWork(observationId);
    if (!work) return;
    work->task.eventId = eventId;
    const QString result = QStringLiteral("Reported as ") + eventName(eventId);
    addLine(StationHistoryFilter::OwnFlashes, work->task.flash, result, eventId);
    setResult(*work, result);
}

void CollabStationActivity::ownClipFinished(uint64_t clip, qint64 captureMs, bool saved)
{
    if (saved) savedClips_.insert(clip);
    addLine(StationHistoryFilter::Clips, QStringLiteral("Clip of your flash of %1").arg(clockTime(captureMs)),
        saved ? QStringLiteral("Saved") : QStringLiteral("Not saved"), {}, !saved);
    for (Work& work : work_)
    {
        if (!work.own || work.task.finished || work.clipNumber != clip || work.clip != ClipState::Pending) continue;
        work.clip = saved ? ClipState::Saved : ClipState::NotSaved;
        if (!work.result.isEmpty()) settle(work);
        else if (saved) waitForPosition(work);
    }
}

void CollabStationActivity::partnerFlashAnnounced(const QString& owner, const QString& station, qint64 captureMs)
{
    if (openWork(owner)) return;
    step(begin(owner, false, partnersFlash(station, captureMs)), QStringLiteral("Keeping our frames, waiting for its position"));
}

void CollabStationActivity::partnerFlashEnded(const QString& owner, const QString& result)
{
    if (Work* work = openWork(owner)) finish(*work, result);
}

void CollabStationActivity::checkBegun(const QString& owner, const QString& eventId, const QString& station, qint64 captureMs)
{
    Work* work = openWork(owner);
    if (!work) work = &begin(owner, false, partnersFlash(station, captureMs));
    work->task.eventId = eventId;
    checked_.insert(eventId, station);
    step(*work, QStringLiteral("Waiting for our frames after the flash"));
}

void CollabStationActivity::checkNotBegun(const QString& owner, const QString& eventId, const QString& station, const QString& why)
{
    const QString result = QStringLiteral("Not checked: ") + why;
    partnerFlashEnded(owner, result);
    if (notChecked_.contains(eventId)) return;
    notChecked_.insert(eventId);
    addLine(StationHistoryFilter::Checks, QStringLiteral("%1, flash of %2").arg(eventName(eventId), station), result, eventId);
}

void CollabStationActivity::checkWaitsForOwnReport(const QString& eventId)
{
    if (Work* work = openCheck(eventId)) step(*work, QStringLiteral("Waiting for our own report of this moment"));
}

void CollabStationActivity::checkSearches(const QString& eventId)
{
    if (Work* work = openCheck(eventId)) step(*work, QStringLiteral("Searching our frames"));
}

void CollabStationActivity::checkDropped(const QString& eventId, const QString& reason)
{
    const QString result = QStringLiteral("Not checked: ") + collabReasonText(reason);
    // A station that reports a flash itself has nothing to check.
    addLine(StationHistoryFilter::Checks, checkedFlash(eventId), result, eventId, reason != QStringLiteral("own_report"));
    if (Work* work = openCheck(eventId)) finish(*work, result);
}

void CollabStationActivity::checkFinished(const CollabCheck& check, bool clipFollows)
{
    addLine(StationHistoryFilter::Checks, checkedFlash(check.eventId), checkResultText(check), check.eventId);
    Work* work = openCheck(check.eventId);
    if (!work) return;
    if (clipFollows) work->clip = ClipState::Pending;
    QString found = collabResultText(check.result);
    if (check.result == QStringLiteral("unable_to_check")) found += QStringLiteral(": ") + collabReasonText(check.reason);
    work->result = found;
    work->sendingResult = true;
    step(*work, QStringLiteral("Sending the result: ") + found);
}

void CollabStationActivity::checkAccepted(const QString& eventId)
{
    if (Work* work = openCheck(eventId)) setResult(*work, work->result);
}

void CollabStationActivity::recoveredClipFinished(const QString& eventId, bool saved)
{
    if (saved) savedFinds_.insert(eventId);
    addLine(StationHistoryFilter::Clips, QStringLiteral("Clip of ") + checkedFlash(eventId),
        saved ? QStringLiteral("Saved") : QStringLiteral("Not saved"), eventId, !saved);
    Work* work = openCheck(eventId);
    if (!work) return;
    work->clip = saved ? ClipState::Saved : ClipState::NotSaved;
    if (!work->sendingResult) settle(*work);
}

void CollabStationActivity::messageKept(const QString& kind, const QString& id)
{
    const bool check = kind == QStringLiteral("check");
    Work* work = check ? openCheck(id) : openWork(id);
    if (!work) return;
    const QString waits = check ? work->result + QStringLiteral(", waiting for the connection")
                                : QStringLiteral("Report waits for the connection");
    if (work->task.step == waits) return; // The connection came back only for a moment.
    addLine(check ? StationHistoryFilter::Checks : StationHistoryFilter::OwnFlashes,
        check ? QStringLiteral("Result of ") + checkedFlash(id) : QStringLiteral("Report: ") + work->task.flash,
        QStringLiteral("Waits for the connection"), check ? id : QString{});
    step(*work, waits);
}

void CollabStationActivity::messageNotSent(const QString& kind, const QString& id, const QString& reason)
{
    const QString result = notSent(reason);
    if (kind == QStringLiteral("check"))
    {
        addLine(StationHistoryFilter::Checks, QStringLiteral("Result of ") + checkedFlash(id), result, id, true);
        if (Work* work = openCheck(id)) setResult(*work, work->result + QStringLiteral(", but not sent"));
        return;
    }
    Work* work = openWork(id);
    const QString flash = work ? work->task.flash : QStringLiteral("Your flash");
    if (kind == QStringLiteral("notice"))
    {
        addLine(StationHistoryFilter::OwnFlashes, QStringLiteral("Notice: ") + flash, result, {}, true);
        if (work) waitForPosition(*work); // The report follows all the same.
    }
    else if (kind == QStringLiteral("report"))
    {
        addLine(StationHistoryFilter::OwnFlashes, QStringLiteral("Report: ") + flash, result, {}, true);
        if (work) setResult(*work, result);
    }
    else addLine(StationHistoryFilter::OwnFlashes, QStringLiteral("Cancelling a notice"), result, {}, true);
}

void CollabStationActivity::connectionChanged(CollabConnectionState state)
{
    const bool connected = state == CollabConnectionState::Live;
    if (connected == connected_) return;
    if (connected) addLine(StationHistoryFilter::Group, QStringLiteral("Connected to the group"), {});
    else if (state == CollabConnectionState::Reconnecting)
        addLine(StationHistoryFilter::Group, QStringLiteral("Connection to the group lost"), QStringLiteral("Trying again"), {}, true);
    else if (state == CollabConnectionState::Revoked)
        addLine(StationHistoryFilter::Group, QStringLiteral("Removed from the group by the host"), {}, {}, true);
    connected_ = connected;
}

void CollabStationActivity::groupActivity(const CollabActivityItem& item)
{
    addLine({0, StationHistoryFilter::Group, item.problem, item.stationLabel, item.what, item.result, item.eventId});
}

void CollabStationActivity::eventsChanged(const QList<CollabEvent>& events, const QString& ownStationId)
{
    if (events.isEmpty()) return; // Also after leaving the group. The highlights stay.
    events_ = events;
    if (!ownStationId.isEmpty()) ownStationId_ = ownStationId; // Still ours after the station has left.
    for (const CollabEvent& event : events_)
    {
        const StationHighlight highlight = highlightOf(event);
        // A flash is confirmed once. Each further site shows only in the highlights.
        const QString told = highlight.confirmed ? QStringLiteral("confirmed") : highlight.headline;
        if (told.isEmpty() || toldHighlights_.value(event.eventId) == told) continue;
        toldHighlights_.insert(event.eventId, told);
        addLine({0, StationHistoryFilter::Highlights, false, QStringLiteral("Highlight"),
            eventName(event.eventId) + QLatin1Char(' ') + highlight.headline, highlight.details, event.eventId});
    }
}

QList<StationTask> CollabStationActivity::tasks() const
{
    QList<StationTask> shown;
    for (const Work& work : work_)
        if (!work.task.finished || clock_() - work.task.sinceMs < kFinishedStaysMs) shown.append(work.task);
    return shown;
}

QString CollabStationActivity::presentTask() const
{
    QString text;
    int open = 0;
    for (const Work& work : work_)
    {
        if (work.task.finished) continue;
        text = work.task.flash + QStringLiteral(": ") + work.task.step;
        ++open;
    }
    return open > 1 ? QStringLiteral("%1 (and %2 more)").arg(text).arg(open - 1) : text;
}

QList<StationHighlight> CollabStationActivity::highlights() const
{
    QList<StationHighlight> found;
    for (const CollabEvent& event : events_)
        if (StationHighlight highlight = highlightOf(event); !highlight.headline.isEmpty()) found.append(std::move(highlight));
    // The server numbers the flashes in the order in which they were reported.
    std::sort(found.begin(), found.end(),
        [](const auto& a, const auto& b) { return a.eventId.toLongLong() > b.eventId.toLongLong(); });
    return found;
}

StationHighlight CollabStationActivity::highlightOf(const CollabEvent& event) const
{
    StationHighlight highlight{event.eventId, event.tier() == CollabEventTier::ConfirmedMultiSite, {}, {}};
    if (!highlight.confirmed && !event.isFaintFind()) return highlight;

    QStringList reporters, details;
    bool youReported = false;
    QSet<QString> reported;
    for (const CollabReport& report : event.reports)
    {
        reported.insert(report.stationId);
        youReported = youReported || report.stationId == ownStationId_;
        if (!reporters.contains(report.nickname)) reporters.append(report.nickname);
    }
    // Who found the flash when told where to look.
    QStringList finders, strengths;
    std::optional<QString> yourFind;
    for (const CollabCheck& check : event.checks)
    {
        if (check.result != QStringLiteral("supporting_signal") || reported.contains(check.stationId)) continue;
        const QString strength = check.peakSigma ? QStringLiteral("%1σ").arg(*check.peakSigma, 0, 'f', 1) : QString{};
        if (check.stationId == ownStationId_) yourFind = strength;
        else
        {
            finders.append(check.nickname);
            if (!strength.isEmpty()) strengths.append(strength);
        }
    }
    const QString others = finders.join(QStringLiteral(", "));

    if (highlight.confirmed)
    {
        highlight.headline = QStringLiteral("confirmed by %1 sites").arg(event.distinctReportingSites().size());
        details.append(lunarPlaceText(event.meanLatitudeDeg(), event.meanLongitudeDeg(), 1));
        if (youReported) details.append(QStringLiteral("you reported it"));
        if (yourFind) details.append(QStringLiteral("you found it too"));
    }
    else if (yourFind) highlight.headline = QStringLiteral("you found the faint flash of ") + reporters.join(QStringLiteral(", "));
    else if (youReported) highlight.headline = others + QStringLiteral(" found your flash");
    else highlight.headline = QStringLiteral("%1 found the flash of %2").arg(others, reporters.join(QStringLiteral(", ")));

    if (yourFind && !yourFind->isEmpty()) details.append(*yourFind);
    if (savedFinds_.contains(event.eventId)) details.append(QStringLiteral("clip saved"));
    if (!finders.isEmpty() && (highlight.confirmed || yourFind)) details.append(QStringLiteral("also found by ") + others);
    else details.append(strengths);
    highlight.details = details.join(QStringLiteral(" · "));
    return highlight;
}

CollabStationActivity::Work* CollabStationActivity::openWork(const QString& key)
{
    const auto it = std::find_if(work_.begin(), work_.end(),
        [&](const Work& work) { return !work.task.finished && work.key == key; });
    return it == work_.end() ? nullptr : &*it;
}

CollabStationActivity::Work* CollabStationActivity::openCheck(const QString& eventId)
{
    const auto it = std::find_if(work_.begin(), work_.end(),
        [&](const Work& work) { return !work.own && !work.task.finished && work.task.eventId == eventId; });
    return it == work_.end() ? nullptr : &*it;
}

CollabStationActivity::Work& CollabStationActivity::begin(const QString& key, bool own, const QString& flash)
{
    work_.removeIf([this](const Work& work) { return work.task.finished && clock_() - work.task.sinceMs >= kFinishedStaysMs; });
    Work work;
    work.key = key;
    work.own = own;
    work.task.flash = flash;
    work_.append(std::move(work));
    return work_.last();
}

void CollabStationActivity::step(Work& work, const QString& text)
{
    if (work.task.step == text) return;
    work.task.step = text;
    work.task.sinceMs = clock_();
}

// The position is measured in the saved clip.
void CollabStationActivity::waitForPosition(Work& work)
{
    if (work.sendingResult) return;
    step(work, work.clip == ClipState::Saved ? QStringLiteral("Finding the position") : QStringLiteral("Saving the clip"));
}

void CollabStationActivity::setResult(Work& work, const QString& result)
{
    work.sendingResult = false;
    work.result = result;
    settle(work);
}

// The result is known. The task ends when its clip is on the disk.
void CollabStationActivity::settle(Work& work)
{
    if (work.clip == ClipState::Pending) step(work, work.result + QStringLiteral(", saving the clip"));
    else if (work.clip == ClipState::None) finish(work, work.result);
    else finish(work, work.result + (work.clip == ClipState::Saved ? QStringLiteral(", clip saved") : QStringLiteral(", clip not saved")));
}

void CollabStationActivity::finish(Work& work, const QString& result)
{
    step(work, result);
    work.task.sinceMs = clock_();
    work.task.finished = true;
}

void CollabStationActivity::addLine(StationHistoryFilter category, const QString& what, const QString& result,
    const QString& eventId, bool problem)
{
    addLine({0, category, problem, kThisStation, what, result, eventId});
}

void CollabStationActivity::addLine(StationHistoryLine line)
{
    line.utcMs = clock_();
    history_.append(std::move(line));
    if (history_.size() > kHistoryLines) history_.removeFirst();
    ++linesAdded_;
}

QString CollabStationActivity::checkedFlash(const QString& eventId) const
{
    return QStringLiteral("%1, flash of %2").arg(eventName(eventId), checked_.value(eventId, QStringLiteral("a partner")));
}
