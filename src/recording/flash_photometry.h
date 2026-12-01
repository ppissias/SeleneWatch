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
// The returned note describes any failure independently of the immutable SER evidence.
QString writeFlashPhotometry(const QDir& folder, const EventClip& clip,
    LocalLunarSolver* localSolver = nullptr, PendingFlashSolve* pendingSolveOut = nullptr);

// Runs the offline solver on a PendingFlashSolve job and atomically updates each
// worksheet HTML file via QSaveFile when an acceptable lunar match is found.
bool applyOfflineFlashSolve(const PendingFlashSolve& job, LocalLunarSolver& solver);
