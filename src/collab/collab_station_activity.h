#pragma once

// What this station does in a group watch, for the My Station tab (Feature-98).
// The window reports each step where the step happens, so what is shown cannot
// differ from what is done. No window code here, and no decisions about a flash.

#include "collab/collab_client.h"

#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QSet>
#include <QtCore/QString>

#include <cstdint>
#include <functional>

// A flash that this station works on, with its present step or its result.
struct StationTask
{
    QString flash;   // "Your flash of 21:34:05" or "Flash of Crete-150, 21:34:05".
    QString eventId; // Empty until the server has given one.
    QString step;
    qint64 sinceMs{0};
    bool finished{false};
};

// What the history can be filtered by.
enum class StationHistoryFilter
{
    All,
    Highlights,
    OwnFlashes,
    Checks,
    Clips,
    Group,
    Problems,
};

// One line of the history. A problem and a highlight are shown by two filters.
struct StationHistoryLine
{
    qint64 utcMs{0};
    StationHistoryFilter category{StationHistoryFilter::Group};
    bool problem{false};
    QString station;
    QString what;
    QString result;
    QString eventId;

    [[nodiscard]] bool matches(StationHistoryFilter filter) const;
};

// A flash confirmed by several sites, or found only because another station reported it.
struct StationHighlight
{
    QString eventId;
    bool confirmed{false};
    QString headline; // "confirmed by 3 sites".
    QString details;  // "16.0°N, 21.0°W · you reported it".
};

// The tasks, the history and the highlights of one group watch. An own flash is
// known by its observation ID; a partner's by the owner of the frames kept for
// it, and by its event once it has been reported.
class CollabStationActivity
{
public:
    using Clock = std::function<qint64()>;
    explicit CollabStationActivity(Clock clock = &QDateTime::currentMSecsSinceEpoch);

    // For a new group.
    void clear();
    // What is still open does not end any more.
    void watchEnded();

    // This station's own flashes. A clip can have several.
    void ownFlashAnnounced(const QString& observationId, qint64 captureMs, uint64_t clip);
    void ownNoticeAccepted(const QString& observationId);
    void ownNoticeCancelled(const QString& observationId, const QString& reason);
    void ownReportMade(const QString& observationId, qint64 captureMs, uint64_t clip);
    void ownReportAccepted(const QString& observationId, const QString& eventId);
    void ownClipFinished(uint64_t clip, qint64 captureMs, bool saved);

    // A partner's flash, from its notice to the clip of what was found.
    void partnerFlashAnnounced(const QString& owner, const QString& station, qint64 captureMs);
    void partnerFlashEnded(const QString& owner, const QString& result);
    void checkBegun(const QString& owner, const QString& eventId, const QString& station, qint64 captureMs);
    void checkNotBegun(const QString& owner, const QString& eventId, const QString& station, const QString& why);
    void checkWaitsForOwnReport(const QString& eventId);
    void checkSearches(const QString& eventId);
    void checkDropped(const QString& eventId, const QString& reason);
    void checkFinished(const CollabCheck& check, bool clipFollows);
    void checkAccepted(const QString& eventId);
    void recoveredClipFinished(const QString& eventId, bool saved);

    // A report or the result of a check that is sent when the connection is back.
    void messageKept(const QString& kind, const QString& id);
    // A message that the group does not get. The ID is that of the observation, or of the event of a check.
    void messageNotSent(const QString& kind, const QString& id, const QString& reason);

    // The group.
    void connectionChanged(CollabConnectionState state);
    void groupActivity(const CollabActivityItem& item);
    void eventsChanged(const QList<CollabEvent>& events, const QString& ownStationId);

    // The open tasks, and for ten seconds the finished ones. The oldest is first.
    [[nodiscard]] QList<StationTask> tasks() const;
    // The newest open task in one line; empty when there is none.
    [[nodiscard]] QString presentTask() const;
    // The oldest line is first. Only the last 2,000 are kept.
    [[nodiscard]] const QList<StationHistoryLine>& history() const { return history_; }
    // Counts every line ever added, also those no longer kept.
    [[nodiscard]] qint64 linesAdded() const { return linesAdded_; }
    // The newest flash is first.
    [[nodiscard]] QList<StationHighlight> highlights() const;

private:
    enum class ClipState { None, Pending, Saved, NotSaved };
    struct Work
    {
        StationTask task;
        QString key; // The observation ID, or the owner of the frames.
        bool own{false};
        uint64_t clipNumber{0};
        ClipState clip{ClipState::None};
        QString result;            // Known, though the clip can still be missing.
        bool sendingResult{false}; // The report, or the answer to a partner, is on its way.
    };

    [[nodiscard]] Work* openWork(const QString& key);
    [[nodiscard]] Work* openCheck(const QString& eventId);
    Work& begin(const QString& key, bool own, const QString& flash);
    void step(Work& work, const QString& text);
    void waitForPosition(Work& work);
    void setResult(Work& work, const QString& result);
    void settle(Work& work);
    void finish(Work& work, const QString& result);
    void addLine(StationHistoryFilter category, const QString& what, const QString& result, const QString& eventId = {},
        bool problem = false);
    void addLine(StationHistoryLine line);
    [[nodiscard]] QString checkedFlash(const QString& eventId) const;
    [[nodiscard]] StationHighlight highlightOf(const CollabEvent& event) const;

    Clock clock_;
    QList<Work> work_;
    QList<StationHistoryLine> history_;
    qint64 linesAdded_{0};
    QSet<uint64_t> savedClips_;
    QSet<QString> savedFinds_;       // Events with a saved clip of what was found.
    QSet<QString> notChecked_;       // Events for which that was said once.
    QHash<QString, QString> checked_; // By event ID: whose flash it was.
    QList<CollabEvent> events_;
    QString ownStationId_;
    QHash<QString, QString> toldHighlights_; // By event ID: what the history says already.
    bool connected_{false};
};
