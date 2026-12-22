#pragma once

// Session audit logging, local evidence indexing, and offline HTML/CSV/JSON
// report generation for Feature-93 collaborative lunar flash watching.
// Strictly preserves observing evidence (read-only links to existing local
// clips/SERs; zero videos copied; zero bearer tokens or exact GPS logged).
// Plain Qt Core code with no Qt Widgets, display, or recording dependencies.

#include "collab/collab_types.h"

#include <QtCore/QByteArray>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QPointF>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>
#include <optional>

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

// Maps one collaborative observation or event_id to this observer's local
// files on disk and optional FOV coverage check when lunar coordinates were locked.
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
    QString clipFolder;
    QString serPath;
    QString worksheetPath;
    QString overviewPath;
    QString continuousSerPath;
    bool fovChecked{false};
    bool inMyFov{false};
    double predictedX{0.0};
    double predictedY{0.0};
    QString myContribution; // "reported", "supporting_signal", "checked_negative", "unable_to_check", "none"
    QString localClockNote;
    bool simulatedOrPlayback{false};
    QString sourceSummary;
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
    void recordLocalClipSaved(const QString& clipFolder, const QString& captureUtcIso);
    void recordCheckSent(const QString& eventId, const QString& result,
        double peakSigma, double limitSigma, double controlMaxSigma);
    void syncEventsFromSnapshot(const CollabSnapshot& snap, const QString& myStationId,
        const std::function<std::optional<QPointF>(double lonDeg, double latDeg)>& projectFov,
        int frameW, int frameH);
    bool writeEvidenceIndex(QString* errorOut = nullptr) const;

    // Generates group_summary.json, events.csv, observations.csv, and self-contained
    // offline group_report.html. Returns absolute path to group_report.html or empty on error.
    QString writeHostReport(const CollabSnapshot& snap, const QJsonObject& serverExportJson,
        const QByteArray& mapPngB64, bool hasSimulatedNodes, QString& error);

    // Generates evidence_index.json, my_evidence.csv, self-contained offline client_report.html,
    // and <watchFolder>/collab_summary.json for every linked Moon Flashes watch folder.
    // Returns absolute path to client_report.html or empty on error.
    QString writeClientReport(const CollabSnapshot& snap, const QString& myStationId,
        const QString& myNickname, const QString& mySiteGroup, CollabRole myRole,
        const QByteArray& mapPngB64, bool hasSimulatedNodes,
        QStringList* updatedWatchFoldersOut, QString& error);

private:
    void populateClipFiles(CollabLocalEvidenceLink& link, const QString& clipFolder) const;
    [[nodiscard]] bool writeAtomicFile(const QString& path, const QByteArray& bytes, QString* errorOut) const;
    [[nodiscard]] bool writeWatchFolderSummary(const QString& watchFolder, const CollabSnapshot& snap,
        const QString& myStationId, const QString& myNickname, const QString& mySiteGroup,
        CollabRole myRole, bool hasSimulatedNodes, QString* errorOut) const;

    Mode mode_;
    bool active_{false};
    QString sessionDir_;
    QString logFilePath_;
    QString lastReportPath_;
    QFile logFile_;
    CollabLocalContext context_;
    QStringList seenWatchFolders_;
    QMap<QString, CollabLocalEvidenceLink> byObsId_;
    QMap<QString, QString> eventToObsId_;
    QMap<QString, CollabLocalEvidenceLink> byEventId_;
    QList<QPair<QString, QString>> savedLocalClips_; // (clipFolder, captureUtcIso)
};
