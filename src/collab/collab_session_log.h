#pragma once

// Session audit logging, local evidence indexing, and offline HTML/CSV/JSON
// report generation for Feature-93 collaborative lunar flash watching.
// Strictly preserves observing evidence (read-only links to existing local
// clips/SERs; zero videos copied; zero bearer tokens or exact GPS logged).
// Plain Qt Core code with no Qt Widgets, display, or recording dependencies.

#include "collab/collab_field.h"
#include "collab/collab_types.h"

#include <QtCore/QByteArray>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>

// Strictly local observing context recorded in client_session.jsonl and
// client_report.html (never transmitted to the collaboration server).
struct CollabLocalContext
{
    QString watchFolder;
    QString sourceName;
    bool isPlaybackOrTestSource{false};
    QString cameraSummary;
    QString clockOffsetNote;
    QString activeContinuousSerPath;
    bool lunarCoordsLocked{false};
    QString lunarCoordsSummary;
    QString lunarSolverName;

    [[nodiscard]] bool operator==(const CollabLocalContext& o) const = default;
};

// The files of one saved clip, as far as they exist.
struct CollabClipFiles
{
    QString folder;
    QString serPath;
    QString worksheetPath;
    QString overviewPath;
};

// Maps one collaborative observation or event_id to this observer's local
// files on disk, and where the event falls in this station's image.
struct CollabLocalEvidenceLink
{
    QString observationId;
    QString eventId;
    QString mode; // "immediate_locked", "post_clip_solved", "manual", "remote_only"
    QString captureUtc;
    bool hasCoord{false};
    double latDeg{0.0};
    double lonDeg{0.0};
    double peakSigma{0.0};
    QString watchFolder;
    // The report's own clip first, then a clip saved by a recovery check.
    QList<CollabClipFiles> clips;
    QString continuousSerPath;
    CollabFieldAnswer field;
    // "reported", a check's result ("supporting_signal", "checked_negative",
    // "inconclusive", "unable_to_check"), or "none".
    QString myContribution{QStringLiteral("none")};
    QString localClockNote;
    bool simulatedOrPlayback{false};
    QString sourceSummary;
};

// Everything a group watch's report is made from, taken when the watch ends and
// kept until the report is saved.
struct CollabWatchRecord
{
    CollabSnapshot snapshot;
    QByteArray mapPngB64;
    bool hasSimulatedNodes{false};
    // What had begun before the end and is not in the report, in plain words.
    QStringList unfinished;

    // The host's report.
    QJsonObject serverExport;

    // The observer's report.
    QString stationId;
    QString nickname;
    QString siteGroup;
    CollabRole role{CollabRole::Follow};
};

// Append-only JSONL session logger and offline HTML/CSV/JSON report generator
// used independently by the Host (group_report.html) and Client (client_report.html)
// tabs inside CollabDialog. All writes are atomic or flushed line-by-line on the
// GUI thread; no raw video frames are ever copied or modified.
class CollabSessionLogger
{
public:
    enum class Mode
    {
        Host,
        Client
    };

    explicit CollabSessionLogger(Mode mode);
    ~CollabSessionLogger();

    CollabSessionLogger(const CollabSessionLogger&) = delete;
    CollabSessionLogger& operator=(const CollabSessionLogger&) = delete;

    // Creates sessionDir (if needed) and opens host_session.jsonl or client_session.jsonl.
    bool startSession(const QString& sessionDir, const QJsonObject& header);
    // Closes the active JSONL stream cleanly.
    void closeSession();

    [[nodiscard]] bool isActive() const { return active_; }
    [[nodiscard]] QString sessionDir() const { return sessionDir_; }
    [[nodiscard]] QString logFilePath() const { return logFilePath_; }
    [[nodiscard]] QString lastReportPath() const { return lastReportPath_; }
    [[nodiscard]] const CollabLocalContext& localContext() const { return context_; }
    [[nodiscard]] QStringList linkedWatchFolders() const;

    // Appends one secret-free JSON record with a UTC timestamp and flushes immediately.
    void appendRecord(const QString& kind, const QJsonObject& fields = {});

    // Client-side local context and evidence indexing.
    void updateLocalContext(const CollabLocalContext& ctx);
    void recordOutgoingReport(const QString& observationId, const QString& mode,
        const QString& captureUtc, bool hasCoord, double latDeg, double lonDeg,
        double peakSigma, const QString& clipFolder = {});
    void recordReportAck(const QString& observationId, const QString& eventId,
        bool ambiguous, const QStringList& relatedEventIds);
    // A clip saved by a recovery check carries its event ID and belongs to that
    // event. Any other clip goes to the nearest report within 2.5 s that has none.
    void recordLocalClipSaved(const QString& clipFolder, const QString& captureUtcIso, const QString& eventId = {});
    // What this station's own recovery check found, whether or not it could be sent.
    void recordCheckResult(const QString& eventId, const QString& result,
        double peakSigma, double limitSigma, double controlMaxSigma);
    // Where an event falls in this station's image. Asked again while unknown;
    // an answer is never changed.
    using FieldOf = std::function<CollabFieldAnswer(const QString& eventUtc, double lonDeg, double latDeg)>;
    void syncEventsFromSnapshot(const CollabSnapshot& snap, const QString& myStationId, const FieldOf& fieldOf);
    // "In my field (x, y)", "Outside my field" or "Unknown", for the event list and the report.
    [[nodiscard]] QString fieldText(const QString& eventId) const;
    bool writeEvidenceIndex(QString* errorOut = nullptr) const;

    // Generates group_summary.json, events.csv, observations.csv, and self-contained
    // offline group_report.html. Returns absolute path to group_report.html or empty on error.
    QString writeHostReport(const CollabWatchRecord& watch, QString& error);

    // Generates evidence_index.json, my_evidence.csv, self-contained offline client_report.html,
    // and <watchFolder>/collab_summary.json for every linked Moon Flashes watch folder.
    // Returns absolute path to client_report.html or empty on error.
    QString writeClientReport(const CollabWatchRecord& watch, QStringList* updatedWatchFoldersOut, QString& error);

private:
    // One clip saved during the watch, and whether a report or event has it.
    struct SavedClip
    {
        QString folder;
        QString captureUtc;
        bool linked{false};
    };

    // An entry with the local context of this moment.
    [[nodiscard]] CollabLocalEvidenceLink newLink() const;
    // The event's entry, made when there is none.
    CollabLocalEvidenceLink& eventLink(const QString& eventId);
    void addClip(CollabLocalEvidenceLink& link, const QString& clipFolder) const;
    // Adds this station's report to its event's entry, which keeps its field and clips.
    void addReportToEvent(const CollabLocalEvidenceLink& report);
    void unlinkClip(const QString& clipFolder);
    [[nodiscard]] bool writeAtomicFile(const QString& path, const QByteArray& bytes, QString* errorOut) const;
    [[nodiscard]] bool writeWatchFolderSummary(const QString& watchFolder, const CollabWatchRecord& watch,
        QString* errorOut) const;

    Mode mode_;
    bool active_{false};
    QString sessionDir_;
    QString logFilePath_;
    QString lastReportPath_;
    QFile logFile_;
    CollabLocalContext context_;
    QStringList seenWatchFolders_;
    QMap<QString, CollabLocalEvidenceLink> byObsId_; // This station's own reports.
    QMap<QString, CollabLocalEvidenceLink> byEventId_;
    QList<SavedClip> savedLocalClips_;
};
