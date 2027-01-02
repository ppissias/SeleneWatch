#pragma once

#include "core/capture_settings.h"
#include "detection/detection_settings.h"
#include "recording/batch_summary.h"

#include <QtCore/QString>
#include <QtCore/QStringList>

#include <optional>
#include <vector>

// Feature-62: command-line option parsing, read-only settings resolution, and
// recording discovery for SeleneWatchCli. Everything here is pure logic with no
// Qt Widgets and no writes to QSettings.

// Top-level action requested on the SeleneWatchCli command line.
enum class CliCommand
{
    Help,
    Version,
    Scan,
    Tune,
    Inspect,
    Profiles,
    Live // Feature-119: a question from the observer's agent to the open window.
};

// Parsed command-line options for one SeleneWatchCli invocation.
struct CliOptions
{
    CliCommand command{CliCommand::Help};
    QStringList inputs;
    // Live: the code from the observer's prompt, and the words for the window, which alone reads them.
    QString liveCode;
    QStringList liveArgs;
    bool recursive{false};
    Watch watch{Watch::MoonFlashes};
    bool watchExplicit{false};
    QString outputDir;
    QString stopFile; // A caller can create this file to stop between recordings.
    bool scanOnly{false};
    bool keepEmpty{false};
    bool resume{false};
    bool noLunarSolve{false};
    bool faintSearch{false}; // Feature-105, Feature-148: list flashes or meteors too faint for the detector.
    std::optional<double> pointWidthPixels; // Feature-105: width of a point of light in the recordings.
    bool noWarmup{false};
    double fallbackFps{30.0};
    bool quiet{false};
    bool jsonStdout{false};

    // Optional read-only settings base (at most one may be set).
    bool useSaved{false};
    QString profileName;
    QString configPath;

    // Explicit detection overrides applied on top of the base settings.
    std::optional<double> sigma;
    std::optional<int> minPixels;
    std::optional<int> maxPixels;
    std::optional<double> maxBoxRatio;
    std::optional<bool> oneFrame;
    std::optional<bool> enhancedFlashes;
    std::optional<bool> enhancedShadows;
    std::optional<double> minFlashScore;
    std::optional<double> refTimeSeconds;
    std::optional<double> minNoiseAdu;
    std::optional<double> ignoreAboveShare;
    std::optional<int> ignoreMarginPixels;
    std::optional<double> darkeningShare;
    std::optional<bool> stabilizeDetection;
    std::optional<bool> filterLunarArtifacts;
    std::optional<double> brighteningShare;
    std::optional<double> releaseSeconds;
    std::optional<bool> compensateStarDrift;
    std::optional<QString> maskSpec;

    // Explicit capture / clip overrides.
    std::optional<double> historySeconds;
    std::optional<double> postSeconds;
    std::optional<double> maxPostSeconds;
    std::optional<int> memoryMiB;
    std::optional<int> diskReserveGiB;
    std::optional<bool> clipVideo; // Feature-106: event.ser in each clip folder.

    // Opt-in: K, and for flashes the minimum patch, from each recording's noise level (Feature-109).
    bool autoTuneK{false};
    bool autoTunePatch{false};
    double autoTuneSeconds{20.0};
    bool tuneOnce{false};
    QString tuneFromPath;
    QString kFromPath; // Optional previous batch_summary.json supplying each recording's measured settings.
};

// File facts recorded with a result so a replacement at the same path is scanned again.
using CliFileIdentity = BatchFileIdentity;

[[nodiscard]] inline CliFileIdentity cliFileIdentity(const QString& path)
{
    return batchFileIdentity(path);
}

// One discovered .ser or .avi recording ready for CLI processing.
struct DiscoveredRecording
{
    QString absolutePath;
    QString relativePath;
};

// Returns full usage and option help text for SeleneWatchCli.
[[nodiscard]] QString cliUsageText();

// Parses a watch name or alias ("flashes", "crossings", "shadows", "transits",
// "moon-flashes", "moon-shadows", "sky", "sky-slow").
[[nodiscard]] std::optional<Watch> parseWatchName(const QString& text);

// Parses argv (including argv[0]) into CliOptions. Returns false with a concise
// message in error on invalid usage.
[[nodiscard]] bool parseCliArguments(const QStringList& args, CliOptions& out, QString& error);

// Resolves DetectionSettings and CaptureSettings strictly read-only in the order:
//   defaults -> (--use-saved | --profile | --config) -> explicit CLI flags -> settingsForWatch().
// Never writes to QSettings.
[[nodiscard]] bool resolveCliSettings(const CliOptions& opts, DetectionSettings& detection, CaptureSettings& capture,
    QString& settingsSource, QString& error);

// Finds .ser and .avi files from inputs (single files or folders, optionally
// recursive), sorted deterministically and deduplicated. Automatically skips
// excludeOutputDir and any directory containing event.txt or session.txt.
[[nodiscard]] bool discoverRecordings(const QStringList& inputs, bool recursive, const QString& excludeOutputDir,
    std::vector<DiscoveredRecording>& recordingsOut, QStringList& warningsOut, QString& error);
