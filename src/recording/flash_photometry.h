#pragma once

#include "capture/event_clip.h"
#include "display/local_lunar_solver.h"
#include "display/lunar_atlas.h"
#include <QtCore/QDir>
#include <QtCore/QPointF>
#include <QtCore/QStringList>

#include <chrono>
#include <optional>
#include <vector>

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

// What a group's report says of one moment of a clip: its strongest real flash
// and, when found, the place on the Moon.
struct SolvedFlash
{
    uint64_t momentFrame{0};              // FlashMoment::frame
    std::chrono::nanoseconds delay{};     // From the first flash of the moment to this one.
    std::optional<QPointF> stackPixel;    // Its place in the stack that is solved, when known.
    bool solved{false};
    double latitudeDeg{0.0};
    double longitudeDeg{0.0};
    double positionErrorKm{12.0};
    std::optional<std::chrono::system_clock::time_point> captureUtc;
    double exposureMs{33.0};
    double durationMs{66.0};
    int frameCount{1};
    double peakSigma{5.0};
};

// The writer gives one outcome for each clip of the live detector, also when
// there is nothing to report. The flashes are in the order of their moments. A
// test flash, and the rest of a flash that the clip before holds, are not in it.
struct FlashSolveOutcome
{
    std::vector<SolvedFlash> flashes;
    uint64_t runId{0};
    uint64_t clipNumber{0}; // EventClip::number
};

// What writeFlashPhotometry leaves to do: the offline lunar solve, which runs
// later so that the writer goes on. Without htmlPaths there is nothing to
// solve and the outcome is final, with positions from locked coordinates or none.
struct PendingFlashSolve
{
    QStringList htmlPaths;
    MoonSolveStack stack;
    LocalLunarSolveOptions options;
    FlashSolveOutcome outcome; // What is known of the flashes before the solve.
};

// Writes one offline research worksheet per localized lunar flash trigger from native frames,
// and one per find of the faint search (Feature-104), which is never part of the outcome.
// When lockedSolve is supplied and valid for a stabilized trigger, stamps the drift- and
// libration-adjusted LunarView directly and skips queued post-clip solving.
// When pendingSolveOut is non-null, writes the worksheets immediately and populates
// *pendingSolveOut (its outcome always) so a low-priority worker can solve and
// atomically update the HTML without delaying EventWriter. Otherwise solves synchronously using localSolver (if given).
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
