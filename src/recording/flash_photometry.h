#pragma once

#include "capture/event_clip.h"
#include "display/local_lunar_solver.h"
#include "display/lunar_atlas.h"
#include <QtCore/QDir>
#include <QtCore/QStringList>

#include <chrono>
#include <optional>

// Pre-solved lunar coordinates anchored to a stabilized reference frame during
// Flashes mode ("Determine Lunar Coordinates"). Passed alongside EventClip so
// flash worksheets skip redundant post-clip offline solving while locked.
struct LockedLunarSolve
{
    LunarView view;
    double baseSensorDx{0.0};
    double baseSensorDy{0.0};
    std::chrono::system_clock::time_point solvedAtUtc{};
};

// Outcome reported when a background post-clip offline lunar solve finishes,
// enabling unlocked collaboration sessions to publish a solved report or cancel.
struct FlashSolveOutcome
{
    QString clipFolder;
    bool solved{false};
    double latitudeDeg{0.0};
    double longitudeDeg{0.0};
    double positionErrorKm{12.0};
    std::optional<std::chrono::system_clock::time_point> captureUtc;
    double exposureMs{33.0};
    double durationMs{66.0};
    int frameCount{1};
    double peakSigma{5.0};
    uint64_t runId{0};
    uint64_t clipNumber{0}; // EventClip::number
};

// Deferred offline lunar plate-solve job emitted by writeFlashPhotometry when
// asynchronous post-clip solving is enabled, keeping EventWriter non-blocking.
struct PendingFlashSolve
{
    QStringList htmlPaths;
    MoonSolveStack stack;
    LocalLunarSolveOptions options;
    QString clipFolder;
    int triggerX{0};
    int triggerY{0};
    std::optional<std::chrono::system_clock::time_point> captureUtc;
    double exposureMs{33.0};
    double durationMs{66.0};
    int frameCount{1};
    double peakSigma{5.0};
    uint64_t runId{0};
    uint64_t clipNumber{0}; // EventClip::number
};

// Writes one offline research worksheet per localized lunar flash trigger from native frames.
// When lockedSolve is supplied and valid for a stabilized trigger, stamps the drift- and
// libration-adjusted LunarView directly and skips queued post-clip solving.
// When pendingSolveOut is non-null, writes the worksheets immediately and populates
// *pendingSolveOut so a low-priority worker can solve and atomically update the HTML
// without delaying EventWriter. Otherwise solves synchronously using localSolver (if given).
// The optional support list is indexed like clip.triggers. Only committed
// worksheets contribute a measurement to the session report.
// The returned note describes any failure independently of the immutable SER evidence.
QString writeFlashPhotometry(const QDir& folder, const EventClip& clip,
    LocalLunarSolver* localSolver = nullptr, PendingFlashSolve* pendingSolveOut = nullptr,
    QStringList* support = nullptr,
    const LockedLunarSolve* lockedSolve = nullptr,
    QString* lockedCoordNoteOut = nullptr);

// Runs the offline solver on a PendingFlashSolve job and atomically updates each
// worksheet HTML file via QSaveFile with the solved result or outcome status
// ("solved", "no_match", or "cancelled"). Optionally fills *outcomeOut.
bool applyOfflineFlashSolve(const PendingFlashSolve& job, LocalLunarSolver& solver,
    FlashSolveOutcome* outcomeOut = nullptr);

// Atomically stamps an offline lunar solve outcome status (e.g. "skipped_queue_full"
// or "cancelled") into each worksheet's solve_images JSON block without overwriting
// an already-completed solve.
bool updateFlashSolveStatus(const QStringList& htmlPaths, const QString& status, const QString& note = {});
