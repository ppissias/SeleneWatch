#pragma once

#include "capture/event_clip.h"
#include "display/local_lunar_solver.h"
#include "display/lunar_atlas.h"
#include <QtCore/QDir>
#include <QtCore/QStringList>

// Deferred offline lunar plate-solve job emitted by writeFlashPhotometry when
// asynchronous post-clip solving is enabled, keeping EventWriter non-blocking.
struct PendingFlashSolve
{
    QStringList htmlPaths;
    MoonSolveStack stack;
    LocalLunarSolveOptions options;
};

// Writes one offline research worksheet per localized lunar flash trigger from native frames.
// When pendingSolveOut is non-null, writes the worksheets immediately and populates
// *pendingSolveOut so a low-priority worker can solve and atomically update the HTML
// without delaying EventWriter. Otherwise solves synchronously using localSolver (if given).
// The optional support list is indexed like clip.triggers. Only committed
// worksheets contribute a measurement to the session report.
// The returned note describes any failure independently of the immutable SER evidence.
QString writeFlashPhotometry(const QDir& folder, const EventClip& clip,
    LocalLunarSolver* localSolver = nullptr, PendingFlashSolve* pendingSolveOut = nullptr,
    QStringList* support = nullptr);

// Runs the offline solver on a PendingFlashSolve job and atomically updates each
// worksheet HTML file via QSaveFile with the solved result or outcome status
// ("solved", "no_match", or "cancelled").
bool applyOfflineFlashSolve(const PendingFlashSolve& job, LocalLunarSolver& solver);

// Atomically stamps an offline lunar solve outcome status (e.g. "skipped_queue_full"
// or "cancelled") into each worksheet's solve_images JSON block without overwriting
// an already-completed solve.
bool updateFlashSolveStatus(const QStringList& htmlPaths, const QString& status, const QString& note = {});
