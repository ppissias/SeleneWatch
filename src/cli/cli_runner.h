#pragma once

#include <QtCore/QStringList>
#include <QtCore/QTextStream>

// Feature-62: top-level CLI execution entry point for SeleneWatchCli.
// Drives SeleneWatch's existing Session, RecordingSource, AutoTuneWatch,
// EventWriter, LocalLunarSolver, and nightly report code without Qt Widgets.

// Exit codes returned by SeleneWatchCli.
namespace CliExitCode
{
inline constexpr int Ok = 0;
inline constexpr int Error = 1;
inline constexpr int Usage = 2;
inline constexpr int NeedsManualK = 3;
inline constexpr int Stopped = 4;
} // namespace CliExitCode

// Runs a full CLI command from argv (including argv[0]), writing normal output
// to out and diagnostics/errors to err. Requires an active QCoreApplication or
// QGuiApplication (so Session's queued notifications run on a local QEventLoop).
[[nodiscard]] int runCli(const QStringList& args, QTextStream& out, QTextStream& err);
