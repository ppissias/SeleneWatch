#pragma once

#include "detection/noise_level.h"
#include "cli/cli_options.h"

#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <cstdint>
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
    QString relativeSeconds;
    bool timingEstimated{false};
    QString changeKind; // "rise", "fall", "large_rise", "large_fall"
    int pixels{0};
    double peakSigma{0.0};
    QString flashMethod;
    QString shadowMethod;
    double flashScore{};
    int flashWidth{};
    double noiseFloorAdu{0.0};
    int peakX{0};
    int peakY{0};
    int boxX{0};
    int boxY{0};
    int boxWidth{0};
    int boxHeight{0};
    double share{0.0};
    bool freshReference{false};
    bool limbMotion{false};
    bool groundMotion{false};
    bool limbUnchecked{false};
    bool patchSearchLimited{false};
};

// One measurement of a recording's noise (Feature-109). Without a suggestion
// the note says why the noise could not be measured.
struct CliTuneMeasurement
{
    std::optional<NoiseSuggestion> suggestion;
    std::vector<NoiseLevel> levels;
    QString note;
    QString error;
};

// Batch-wide calibration saved with the input facts used to measure it.
struct CliSharedCalibration
{
    QString referencePath;
    CliFileIdentity identity;
    CliTuneMeasurement measurement;
};

// Summary outcome for one recording processed by SeleneWatchCli.
struct CliRecordingResult
{
    QString inputPath;
    QString relativePath;
    CliFileIdentity identity;
    QString status; // "ok", "error", "skipped"
    QString watch;
    bool scanOnly{false};
    int framesTotal{0};
    uint64_t framesProcessed{0};
    uint64_t skippedShadowFrames{};
    uint64_t limitedFlashFrames{}, unsupportedFlashFrames{};
    uint64_t limitedFrames{0};
    double durationSeconds{0.0};
    int width{0};
    int height{0};
    QString pixelFormat;
    int significantBits{0};
    double usedK{0.0};
    int usedMinPixels{0};
    int tunedMinPixels{0};     // The same when it was measured, otherwise 0.
    bool autoTuned{false};     // K came from the noise level.
    bool usedFallbackK{false}; // The noise could not be measured.
    bool reusedK{false};
    QString autoTuneNote;
    std::vector<NoiseLevel> noiseLevels;
    int candidateCount{0};
    int clipsSaved{0};
    int clipsNotSaved{0};
    int faintCount{0};  // Feature-105, Feature-148: finds of the watch's faint search, not counted as candidates.
    QString faintNote;  // Why the faint search ended early, and what to set differently, if anything.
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
    double fallbackFps{30.0};
    bool keepEmpty{false};
    bool lunarSolveEnabled{true};
    bool faintSearch{false};
    double pointWidthPixels{0}; // 0: not given.
    bool autoTuneK{false};
    bool autoTunePatch{false};
    double autoTuneSeconds{20.0};
    bool tuneOnce{false};
    bool interrupted{false};
    size_t selectedRecordings{0};
    QString tuneFromKey;
    QString kFromHash;
    size_t kFromCount{0};
    std::optional<CliSharedCalibration> sharedCalibration;
    std::vector<CliRecordingResult> results;
};

// Serializes a CliBatchReport to the canonical JSON object written to batch_summary.json.
[[nodiscard]] QJsonObject batchReportToJson(const CliBatchReport& report);

// Loads completed rows and the shared calibration after checking the current batch settings.
[[nodiscard]] bool loadCliBatchCheckpoint(const QString& outputDir, CliBatchReport& report, QString& error);

// The JSON checkpoint is saved after every recording. Each file is atomically replaced.
[[nodiscard]] bool writeCliBatchCheckpoint(const QString& outputDir, const CliBatchReport& report, QString& error);
// Saves the JSON checkpoint and regenerates the human-readable reports from it.
[[nodiscard]] bool writeCliBatchOutputs(const QString& outputDir, const CliBatchReport& report, QString& error);
