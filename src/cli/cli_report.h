#pragma once

#include "core/capture_settings.h"
#include "detection/detection_settings.h"

#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

// Feature-62: structured batch records and atomic report writers (JSON, CSV,
// and offline HTML) for SeleneWatchCli. Derived files are replaced atomically
// via QSaveFile and always carry the software version.

// One detected candidate event recorded during a CLI scan.
struct CliCandidateRecord
{
    QString recordingPath;
    QString relativePath;
    uint64_t onsetFrameIndex{0};
    uint64_t triggerFrameIndex{0};
    QString timeUtc;
    QString changeKind; // "rise", "fall", "large_rise", "large_fall"
    int pixels{0};
    double peakSigma{0.0};
    double noiseFloorAdu{0.0};
    int peakX{0};
    int peakY{0};
    int boxX{0};
    int boxY{0};
    int boxWidth{0};
    int boxHeight{0};
    double share{0.0};
};

// One K row measured during CLI auto-tuning (from AutoTuneWatch / KRowResult).
struct CliTuneRowRecord
{
    double k{0.0};
    uint64_t frames{0};
    double seconds{0.0};
    uint64_t limitedFrames{0};
    uint64_t events{0};
    QString stopped;
};

// Summary outcome for one recording processed by SeleneWatchCli.
struct CliRecordingResult
{
    QString inputPath;
    QString relativePath;
    QString canonicalKey;
    QString status; // "ok", "needs_manual_k", "error", "skipped"
    QString watch;
    bool scanOnly{false};
    int framesTotal{0};
    uint64_t framesProcessed{0};
    double durationSeconds{0.0};
    int width{0};
    int height{0};
    QString pixelFormat;
    int significantBits{0};
    double usedK{0.0};
    bool autoTuned{false};
    QString autoTuneNote;
    std::vector<CliTuneRowRecord> tuneRows;
    int candidateCount{0};
    int clipsSaved{0};
    int clipsNotSaved{0};
    QString watchFolder; // Relative to batch outputDir when kept.
    QString reportPath;  // Relative path to per-recording report.html when kept.
    QString error;
    double elapsedSeconds{0.0};
    std::vector<CliCandidateRecord> candidates;
};

// Aggregate batch metadata and per-recording results written at the batch root.
struct CliBatchReport
{
    QString software;
    QString createdUtc;
    QString command; // "scan" or "tune"
    Watch watch{Watch::MoonFlashes};
    bool scanOnly{false};
    QString settingsSource;
    DetectionSettings detection;
    CaptureSettings capture;
    bool warmupEnabled{true};
    bool autoTuneK{false};
    double autoTuneSeconds{20.0};
    std::optional<double> autoTuneMaxK;
    std::vector<CliRecordingResult> results;
};

// Serializes a CliBatchReport to the canonical JSON object written to batch_summary.json.
[[nodiscard]] QJsonObject batchReportToJson(const CliBatchReport& report);

// Loads prior completed ("ok") recording results from <outputDir>/batch_summary.json
// so --resume can skip finished recordings and preserve them in merged reports.
[[nodiscard]] bool loadExistingBatchResults(const QString& outputDir,
    std::map<QString, CliRecordingResult>& completedByKeyOut, QString& warning);

// Atomically writes batch_summary.json, batch_summary.csv, batch_candidates.csv,
// and batch_report.html into outputDir using QSaveFile.
[[nodiscard]] bool writeCliBatchOutputs(const QString& outputDir, const CliBatchReport& report, QString& error);
