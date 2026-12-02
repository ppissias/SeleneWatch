#include "cli/cli_runner.h"

#include "autotune/auto_tune.h"
#include "autotune/auto_tune_watch.h"
#include "cli/cli_options.h"
#include "cli/cli_report.h"
#include "detection/target_defaults.h"
#include "display/local_lunar_solver.h"
#include "recording/metadata_text.h"
#include "recording/recording_reader.h"
#include "selenewatch_version.h"
#include "session/session.h"
#include "settings/detection_profiles.h"
#include "sources/recording_source.h"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QObject>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace {

// Outcome of running AutoTuneWatch + chooseK on a single recording.
struct AutoTuneOutcome
{
    std::optional<double> recommendedK;
    QString note;
    QString error;
    std::vector<CliTuneRowRecord> rows;
};

QString changeKindName(ChangeKind kind)
{
    switch (kind)
    {
    case ChangeKind::Rise: return QStringLiteral("rise");
    case ChangeKind::Fall: return QStringLiteral("fall");
    case ChangeKind::LargeRise: return QStringLiteral("large_rise");
    case ChangeKind::LargeFall: return QStringLiteral("large_fall");
    }
    return QStringLiteral("rise");
}

QString formatAutoTuneLog(const QString& inputPath, const AutoTuneOutcome& outcome)
{
    QString text;
    QTextStream s(&text);
    s << utcText(std::chrono::system_clock::now())
      << " cli_auto_tune_k source=\"" << QDir::toNativeSeparators(inputPath) << "\"";
    if (outcome.recommendedK)
        s << " chosen_k=" << QString::number(*outcome.recommendedK, 'g', 6);
    else
        s << " chosen_k=none";
    s << " note=\"" << outcome.note << "\"\n";
    for (const CliTuneRowRecord& row : outcome.rows)
    {
        s << utcText(std::chrono::system_clock::now())
          << " cli_auto_tune_row k=" << QString::number(row.k, 'g', 6)
          << " frames=" << row.frames
          << " seconds=" << QString::number(row.seconds, 'f', 3)
          << " events=" << row.events
          << " limited_frames=" << row.limitedFrames;
        if (!row.stopped.isEmpty()) s << " stopped=\"" << row.stopped << "\"";
        s << "\n";
    }
    return text;
}

void mergeTuneRows(std::vector<CliTuneRowRecord>& dest, const std::vector<KRowResult>& rows)
{
    for (const KRowResult& row : rows)
    {
        CliTuneRowRecord rec;
        rec.k = row.k;
        rec.frames = row.frames;
        rec.seconds = row.seconds;
        rec.limitedFrames = row.limitedFrames;
        rec.events = row.events;
        rec.stopped = QString::fromStdString(row.stopped);
        auto it = std::find_if(dest.begin(), dest.end(), [&](const CliTuneRowRecord& existing) {
            return std::abs(existing.k - rec.k) < 1e-9;
        });
        if (it == dest.end()) dest.push_back(std::move(rec));
        else *it = std::move(rec);
    }
    std::sort(dest.begin(), dest.end(), [](const CliTuneRowRecord& a, const CliTuneRowRecord& b) {
        return a.k < b.k;
    });
}

bool inspectRecordingHeader(const QString& path, double fallbackFps,
    std::shared_ptr<RecordingReader>& readerOut, CliRecordingResult& metaOut, QString& error)
{
    std::string stdErr;
    auto reader = openRecordingReader(std::filesystem::path(path.toStdWString()), fallbackFps, stdErr);
    if (!reader)
    {
        error = QString::fromStdString(stdErr);
        return false;
    }
    metaOut.framesTotal = reader->frameCount();
    if (metaOut.framesTotal > 1)
    {
        const auto span = reader->frameTime(metaOut.framesTotal - 1) - reader->frameTime(0);
        metaOut.durationSeconds = std::max(0.0, std::chrono::duration<double>(span).count());
    }
    Frame first;
    first.data.resize(reader->frameBytes());
    if (!reader->readFrame(0, first, stdErr))
    {
        error = QString::fromStdString(stdErr);
        return false;
    }
    metaOut.width = first.width;
    metaOut.height = first.height;
    metaOut.pixelFormat = QString::fromLatin1(pixelFormatName(first.format));
    metaOut.significantBits = first.significantBits;
    readerOut = std::move(reader);
    return true;
}

AutoTuneOutcome runAutoTuneK(const QString& path, const std::shared_ptr<RecordingReader>& reader,
    int width, int height, Watch watch, const DetectionSettings& baseDetection,
    const CaptureSettings& capture, const CliOptions& opts)
{
    AutoTuneOutcome outcome;

    auto runRound = [&](const std::vector<double>& kValues, TuneWatchStatus& statusOut, QString& roundError) -> bool {
        DetectionSettings roundDetection = baseDetection;
        roundDetection.sigma = kValues.front();

        QObject context;
        QEventLoop loop;
        bool finished = false;
        QString failedError;
        Session* sessionPtr = nullptr;

        Session::Notifications notify;
        notify.autoTuneChanged = [&] {
            if (!sessionPtr || finished) return;
            const TuneWatchStatus st = sessionPtr->autoTuneStatus();
            if (st.state == TuneWatchStatus::State::Finished || st.state == TuneWatchStatus::State::Cancelled)
            {
                finished = true;
                loop.quit();
            }
        };
        notify.ended = [&] {
            finished = true;
            loop.quit();
        };
        notify.failed = [&](const QString& msg) {
            failedError = msg;
            finished = true;
            loop.quit();
        };

        Session session(&context, QDir::tempPath(), std::move(notify));
        sessionPtr = &session;
        session.setWatch(watch);
        session.setCaptureSettings(capture);
        session.setDetectionSettings(roundDetection);
        session.setDetectorWarmupEnabled(!opts.noWarmup);
        session.setClockCheck(false, {});

        auto source = std::make_unique<RecordingSource>(std::filesystem::path(path.toStdWString()), reader);
        source->setNominalFps(opts.fallbackFps);
        source->setSpeed(RecordingSource::Speed::Fast);
        session.setSource(std::move(source));

        TuneWatchRequest req;
        req.kind = TuneWatchRequest::Kind::Sensitivity;
        req.seconds = opts.autoTuneSeconds;
        req.settings = roundDetection;
        req.kValues = kValues;
        req.offline = true;
        if (watchTarget(watch) == Target::Sky)
            req.area = skyArea(roundDetection.mask, width, height);

        QString startErr;
        if (!session.start(startErr, Session::Mode::Preview, req))
        {
            roundError = startErr;
            return false;
        }
        if (!finished) loop.exec();
        session.stop("auto-tune finished");

        if (!failedError.isEmpty())
        {
            roundError = failedError;
            return false;
        }
        statusOut = session.autoTuneStatus();
        return true;
    };

    std::vector<double> currentKs = kValuesToTest(baseDetection.sigma, 4);
    for (int round = 0; round < 32; ++round)
    {
        TuneWatchStatus status;
        QString roundError;
        if (!runRound(currentKs, status, roundError))
        {
            outcome.error = roundError;
            return outcome;
        }
        mergeTuneRows(outcome.rows, status.rows);

        const auto groups = groupEvents(status.rows);
        const std::vector<bool> excluded(groups.size(), false);
        const KChoice choice = chooseK(status.rows, groups, excluded, opts.autoTuneSeconds);
        if (choice.k)
        {
            outcome.recommendedK = *choice.k;
            outcome.note = QString("Auto-tuned K=%1 (quiet over %2 s)")
                               .arg(*choice.k, 0, 'g', 6)
                               .arg(opts.autoTuneSeconds, 0, 'f', 1);
            return outcome;
        }

        // Only step upward if --auto-tune-max-k was explicitly set and at least one
        // row actually covered the required watch span cleanly (so stepping higher
        // has a chance of finding a quiet threshold).
        const bool anyEligible = std::any_of(status.rows.begin(), status.rows.end(), [&](const KRowResult& r) {
            return r.frames > 0 && r.seconds >= 0.8 * opts.autoTuneSeconds && r.limitedFrames == 0 && r.stopped.empty();
        });
        if (!opts.autoTuneMaxK || !anyEligible)
        {
            QString reason = QString::fromStdString(choice.reason);
            if (!status.note.empty())
                reason += QString(" (%1)").arg(QString::fromStdString(status.note));
            outcome.note = reason;
            return outcome;
        }

        double highestTested = currentKs.front();
        for (const KRowResult& r : status.rows) highestTested = std::max(highestTested, r.k);
        const double maxCap = *opts.autoTuneMaxK;
        if (highestTested >= maxCap - 1e-9)
        {
            outcome.note = QString("No quiet K found up to --auto-tune-max-k %1. %2")
                               .arg(maxCap, 0, 'g', 6)
                               .arg(QString::fromStdString(choice.reason));
            return outcome;
        }

        std::vector<double> nextKs;
        double nextK = std::floor(highestTested) + 1.0;
        while (nextKs.size() < 4 && nextK <= maxCap + 1e-9)
        {
            nextKs.push_back(std::min(nextK, maxCap));
            nextK += 1.0;
        }
        if (nextKs.empty())
        {
            outcome.note = QString::fromStdString(choice.reason);
            return outcome;
        }
        currentKs = std::move(nextKs);
    }

    outcome.note = QStringLiteral("Auto-tune reached its round limit without finding a quiet K.");
    return outcome;
}

void removeEmptyParents(const QString& watchFolder, const QString& stopRoot)
{
    QDir dir(watchFolder);
    if (!dir.cdUp()) return;
    const QString stopClean = QDir::cleanPath(QFileInfo(stopRoot).absoluteFilePath());
    for (int depth = 0; depth < 3; ++depth)
    {
        const QString current = QDir::cleanPath(dir.absolutePath());
        if (current.compare(stopClean, Qt::CaseInsensitive) == 0) break;
        const QString name = dir.dirName();
        QDir parent = dir;
        if (!parent.cdUp() || !parent.rmdir(name)) break;
        dir = parent;
    }
}

void runDetectionPass(const DiscoveredRecording& rec, const std::shared_ptr<RecordingReader>& reader,
    const CliOptions& opts, Watch watch, const DetectionSettings& detection, const CaptureSettings& capture,
    const QString& outputDir, const std::shared_ptr<LocalLunarSolver>& sharedSolver,
    const QString& autoTuneLogText, CliRecordingResult& result)
{
    QObject context;
    QEventLoop loop;
    bool sourceDone = false;
    bool reportDone = opts.scanOnly;
    QString sourceError;
    QString reportPath;
    QString reportError;

    Session::Notifications notify;
    notify.candidatesDetected = [&](std::vector<DetectionSummary> detected) {
        for (const DetectionSummary& s : detected)
        {
            CliCandidateRecord c;
            c.recordingPath = rec.absolutePath;
            c.relativePath = rec.relativePath;
            c.onsetFrameIndex = s.onsetFrameIndex;
            c.triggerFrameIndex = s.frameIndex;
            c.timeUtc = utcText(s.time);
            c.changeKind = changeKindName(s.change);
            c.pixels = s.brightPixels;
            c.peakSigma = s.peakSigma;
            c.noiseFloorAdu = s.noiseFloor;
            c.peakX = s.peakX;
            c.peakY = s.peakY;
            c.boxX = s.boxX;
            c.boxY = s.boxY;
            c.boxWidth = s.boxWidth;
            c.boxHeight = s.boxHeight;
            c.share = s.share;
            result.candidates.push_back(std::move(c));
        }
        result.candidateCount = static_cast<int>(result.candidates.size());
    };
    notify.clipWritten = [&](const ClipWriteResult& clipRes) {
        if (!clipRes.folder.isEmpty()) ++result.clipsSaved;
        else if (!clipRes.notSaved.isEmpty()) ++result.clipsNotSaved;
    };
    notify.reportReady = [&](QString path, QString errText) {
        reportPath = std::move(path);
        reportError = std::move(errText);
        reportDone = true;
        if (sourceDone) loop.quit();
    };
    notify.ended = [&] {
        sourceDone = true;
        if (reportDone) loop.quit();
    };
    notify.failed = [&](const QString& msg) {
        sourceError = msg;
        sourceDone = true;
        if (reportDone) loop.quit();
    };

    Session session(&context, opts.scanOnly ? QDir::tempPath() : outputDir, std::move(notify));
    session.setWatch(watch);
    session.setCaptureSettings(capture);
    session.setDetectionSettings(detection);
    session.setDetectorWarmupEnabled(!opts.noWarmup);
    session.setClockCheck(false, {});
    if (!opts.scanOnly)
    {
        session.setOfflineBackpressure(true);
        session.setFlashSolveEnabled(!opts.noLunarSolve);
        if (sharedSolver) session.setLocalLunarSolver(sharedSolver);
        if (!autoTuneLogText.isEmpty()) session.logAutoTune(autoTuneLogText);
    }

    auto source = std::make_unique<RecordingSource>(std::filesystem::path(rec.absolutePath.toStdWString()), reader);
    source->setNominalFps(opts.fallbackFps);
    source->setSpeed(RecordingSource::Speed::Fast);
    session.setSource(std::move(source));

    QString startErr;
    const Session::Mode mode = opts.scanOnly ? Session::Mode::Preview : Session::Mode::Monitoring;
    if (!session.start(startErr, mode))
    {
        result.status = QStringLiteral("error");
        result.error = startErr;
        return;
    }

    if (!sourceDone || !reportDone) loop.exec();

    result.framesProcessed = session.acquiredFrames();
    session.stop(sourceError.isEmpty() ? "source ended" : "source failure");
    if (!opts.scanOnly)
    {
        session.waitForFlashSolves();
        session.waitForWriterIdle();
    }

    const QString watchFolder = session.lastWatchFolder();
    if (!opts.scanOnly && !watchFolder.isEmpty())
    {
        const bool emptyRun = result.candidateCount == 0 && result.clipsSaved == 0 && result.clipsNotSaved == 0;
        if (emptyRun && !opts.keepEmpty && sourceError.isEmpty())
        {
            QDir(watchFolder).removeRecursively();
            removeEmptyParents(watchFolder, outputDir);
        }
        else
        {
            const QDir outDir(outputDir);
            result.watchFolder = outDir.relativeFilePath(watchFolder);
            if (!reportPath.isEmpty() && QFileInfo::exists(reportPath))
                result.reportPath = outDir.relativeFilePath(reportPath);
        }
    }

    if (!sourceError.isEmpty())
    {
        result.status = QStringLiteral("error");
        result.error = sourceError;
    }
    else if (!reportError.isEmpty() && !result.watchFolder.isEmpty())
    {
        result.status = QStringLiteral("error");
        result.error = QString("Nightly report failed: %1").arg(reportError);
    }
    else
    {
        result.status = QStringLiteral("ok");
    }
}

int runProfilesCommand(const CliOptions& opts, QTextStream& out)
{
    const std::vector<Watch> watches = opts.watchExplicit
        ? std::vector<Watch>{opts.watch}
        : std::vector<Watch>{Watch::MoonFlashes, Watch::MoonShadows, Watch::Sky, Watch::SkySlow};

    int total = 0;
    for (const Watch w : watches)
    {
        const auto profiles = loadSavedDetectionProfiles(w);
        if (profiles.empty()) continue;
        out << "[" << watchName(w) << "]\n";
        for (const SavedDetectionProfile& p : profiles)
        {
            out << "  " << p.name
                << "  K=" << QString::number(p.settings.sigma, 'g', 6)
                << "  pixels=" << p.settings.minPixels << ".." << p.settings.patchMaxPixels()
                << "  box_ratio=" << QString::number(p.settings.patchMaxBoxRatio(), 'g', 6)
                << "  " << (p.settings.oneFrame ? "1-frame" : "2-frame");
            if (p.hasMask) out << "  mask=yes";
            out << "\n";
            ++total;
        }
    }
    if (total == 0)
        out << "No saved detection profiles found.\n";
    return CliExitCode::Ok;
}

} // namespace

int runCli(const QStringList& args, QTextStream& out, QTextStream& err)
{
    CliOptions opts;
    QString parseErr;
    if (!parseCliArguments(args, opts, parseErr))
    {
        err << "Error: " << parseErr << "\n";
        err << "Run 'SeleneWatchCli --help' for usage.\n";
        return CliExitCode::Usage;
    }

    if (opts.command == CliCommand::Help)
    {
        out << cliUsageText();
        return CliExitCode::Ok;
    }
    if (opts.command == CliCommand::Version)
    {
        out << SELENEWATCH_VERSION << "\n";
        return CliExitCode::Ok;
    }
    if (opts.command == CliCommand::Profiles)
    {
        return runProfilesCommand(opts, out);
    }

    DetectionSettings baseDetection;
    CaptureSettings capture;
    QString settingsSource;
    QString settingsErr;
    if (!resolveCliSettings(opts, baseDetection, capture, settingsSource, settingsErr))
    {
        err << "Error: " << settingsErr << "\n";
        return CliExitCode::Usage;
    }

    const bool isTuneCommand = (opts.command == CliCommand::Tune);
    QString outputDir = opts.outputDir;
    if (outputDir.isEmpty() && !isTuneCommand)
    {
        outputDir = QDir::current().filePath(QString("selenewatch-cli-%1").arg(utcStamp(std::chrono::system_clock::now())));
    }
    if (!outputDir.isEmpty())
    {
        outputDir = QDir::cleanPath(QFileInfo(outputDir).absoluteFilePath());
    }

    std::vector<DiscoveredRecording> recordings;
    QStringList warnings;
    QString discoverErr;
    if (!discoverRecordings(opts.inputs, opts.recursive, outputDir, recordings, warnings, discoverErr))
    {
        err << "Error: " << discoverErr << "\n";
        return CliExitCode::Error;
    }
    QTextStream& progress = opts.jsonStdout ? err : out;
    for (const QString& w : warnings)
    {
        if (!opts.quiet) progress << "Note: " << w << "\n";
    }
    if (recordings.empty())
    {
        err << "Error: No .ser or .avi recordings found in the specified input(s).\n";
        return CliExitCode::Error;
    }

    CliBatchReport batch;
    batch.software = QStringLiteral(SELENEWATCH_VERSION);
    batch.createdUtc = utcText(std::chrono::system_clock::now());
    batch.command = isTuneCommand ? QStringLiteral("tune") : QStringLiteral("scan");
    batch.watch = opts.watch;
    batch.scanOnly = opts.scanOnly;
    batch.settingsSource = settingsSource;
    batch.detection = baseDetection;
    batch.capture = capture;
    batch.warmupEnabled = !opts.noWarmup;
    batch.autoTuneK = opts.autoTuneK;
    batch.autoTuneSeconds = opts.autoTuneSeconds;
    batch.autoTuneMaxK = opts.autoTuneMaxK;

    std::map<QString, CliRecordingResult> resumedByKey;
    if (opts.resume && !outputDir.isEmpty())
    {
        QString resumeWarn;
        if (!loadExistingBatchResults(outputDir, resumedByKey, resumeWarn) && !resumeWarn.isEmpty())
            err << "Warning: " << resumeWarn << "\n";
    }

    // Optional --tune-from reference recording calibrated once before the batch.
    std::optional<AutoTuneOutcome> sharedTune;
    QString sharedTunePath;
    if (!opts.tuneFromPath.isEmpty())
    {
        const QFileInfo refInfo(opts.tuneFromPath);
        if (!refInfo.exists() || !refInfo.isFile())
        {
            err << "Error: --tune-from recording does not exist: " << opts.tuneFromPath << "\n";
            return CliExitCode::Error;
        }
        sharedTunePath = QDir::cleanPath(refInfo.absoluteFilePath());
        std::shared_ptr<RecordingReader> refReader;
        CliRecordingResult refMeta;
        QString refErr;
        if (!inspectRecordingHeader(sharedTunePath, opts.fallbackFps, refReader, refMeta, refErr))
        {
            err << "Error: Could not open --tune-from recording " << opts.tuneFromPath << ": " << refErr << "\n";
            return CliExitCode::Error;
        }
        if (!opts.quiet)
            progress << "Auto-tuning K from reference recording: " << refInfo.fileName() << "...\n";
        AutoTuneOutcome outcome = runAutoTuneK(sharedTunePath, refReader, refMeta.width, refMeta.height,
            opts.watch, baseDetection, capture, opts);
        if (!outcome.error.isEmpty())
        {
            err << "Error: Auto-tune failed on --tune-from recording: " << outcome.error << "\n";
            return CliExitCode::Error;
        }
        if (!outcome.recommendedK)
        {
            err << "Needs manual K: --tune-from recording '" << refInfo.fileName() << "': " << outcome.note << "\n";
            if (!outputDir.isEmpty())
            {
                CliRecordingResult refRec = refMeta;
                refRec.inputPath = sharedTunePath;
                refRec.relativePath = refInfo.fileName();
                refRec.status = QStringLiteral("needs_manual_k");
                refRec.watch = QString::fromLatin1(watchName(opts.watch));
                refRec.scanOnly = opts.scanOnly;
                refRec.autoTuned = true;
                refRec.autoTuneNote = outcome.note;
                refRec.tuneRows = outcome.rows;
                batch.results.push_back(std::move(refRec));
                QString writeErr;
                (void)writeCliBatchOutputs(outputDir, batch, writeErr);
            }
            return CliExitCode::NeedsManualK;
        }
        if (!opts.quiet)
            progress << "Reference K=" << QString::number(*outcome.recommendedK, 'g', 6) << " (" << outcome.note << ")\n";
        sharedTune = std::move(outcome);
    }

    // Share one LocalLunarSolver across the batch so NASA reference maps load at most once.
    std::shared_ptr<LocalLunarSolver> sharedSolver;
    if (!isTuneCommand && !opts.scanOnly && !opts.noLunarSolve && watchTarget(opts.watch) == Target::Moon)
    {
        sharedSolver = std::make_shared<LocalLunarSolver>();
    }

    if (!opts.quiet)
    {
        progress << "SeleneWatchCli " << batch.software << " | watch=" << watchName(opts.watch)
                 << " | mode=" << (isTuneCommand ? "tune" : (opts.scanOnly ? "scan-only" : "full"))
                 << " | recordings=" << recordings.size();
        if (!outputDir.isEmpty()) progress << " | output=" << QDir::toNativeSeparators(outputDir);
        progress << "\n";
    }

    bool tuneOnceDone = false;
    bool tuneOnceFailedManualK = false;
    AutoTuneOutcome tuneOnceOutcome;
    QString tuneOncePath;

    const size_t total = recordings.size();
    for (size_t i = 0; i < total; ++i)
    {
        const DiscoveredRecording& rec = recordings[i];
        if (const auto prior = resumedByKey.find(rec.canonicalKey); prior != resumedByKey.end())
        {
            if (!opts.quiet)
                progress << "[" << (i + 1) << "/" << total << "] SKIP (resumed ok): " << rec.relativePath << "\n";
            batch.results.push_back(prior->second);
            continue;
        }

        QElapsedTimer timer;
        timer.start();

        CliRecordingResult result;
        result.inputPath = rec.absolutePath;
        result.relativePath = rec.relativePath;
        result.canonicalKey = rec.canonicalKey;
        result.watch = QString::fromLatin1(watchName(opts.watch));
        result.scanOnly = opts.scanOnly;

        std::shared_ptr<RecordingReader> reader;
        QString openErr;
        if (!inspectRecordingHeader(rec.absolutePath, opts.fallbackFps, reader, result, openErr))
        {
            result.status = QStringLiteral("error");
            result.error = openErr;
            result.elapsedSeconds = timer.elapsed() / 1000.0;
            if (!opts.quiet)
                progress << "[" << (i + 1) << "/" << total << "] ERROR: " << rec.relativePath << " — " << openErr << "\n";
            batch.results.push_back(std::move(result));
            if (!outputDir.isEmpty())
            {
                QString writeErr;
                if (!writeCliBatchOutputs(outputDir, batch, writeErr))
                {
                    err << "Error: " << writeErr << "\n";
                    return CliExitCode::Error;
                }
            }
            continue;
        }

        DetectionSettings effectiveDetection = baseDetection;
        QString autoTuneLogText;

        if (opts.autoTuneK)
        {
            AutoTuneOutcome outcome;
            QString tuneSourcePath = rec.absolutePath;
            if (sharedTune)
            {
                outcome = *sharedTune;
                tuneSourcePath = sharedTunePath;
            }
            else if (opts.tuneOnce && tuneOnceDone)
            {
                outcome = tuneOnceOutcome;
                tuneSourcePath = tuneOncePath;
            }
            else
            {
                outcome = runAutoTuneK(rec.absolutePath, reader, result.width, result.height,
                    opts.watch, baseDetection, capture, opts);
                if (opts.tuneOnce)
                {
                    tuneOnceDone = true;
                    tuneOnceOutcome = outcome;
                    tuneOncePath = rec.absolutePath;
                    tuneOnceFailedManualK = !outcome.recommendedK && outcome.error.isEmpty();
                }
            }

            result.autoTuned = true;
            result.tuneRows = outcome.rows;
            result.autoTuneNote = outcome.note;

            if (!outcome.error.isEmpty())
            {
                result.status = QStringLiteral("error");
                result.error = outcome.error;
                result.elapsedSeconds = timer.elapsed() / 1000.0;
                if (!opts.quiet)
                    progress << "[" << (i + 1) << "/" << total << "] ERROR (auto-tune): " << rec.relativePath
                             << " — " << outcome.error << "\n";
                batch.results.push_back(std::move(result));
                if (!outputDir.isEmpty())
                {
                    QString writeErr;
                    if (!writeCliBatchOutputs(outputDir, batch, writeErr))
                    {
                        err << "Error: " << writeErr << "\n";
                        return CliExitCode::Error;
                    }
                }
                continue;
            }

            if (!outcome.recommendedK)
            {
                result.status = QStringLiteral("needs_manual_k");
                if (opts.tuneOnce && tuneOnceFailedManualK && tuneSourcePath != rec.absolutePath)
                    result.autoTuneNote = QString("Reference recording (%1) needed manual K: %2")
                                              .arg(QFileInfo(tuneSourcePath).fileName(), outcome.note);
                result.elapsedSeconds = timer.elapsed() / 1000.0;
                if (!opts.quiet)
                {
                    progress << "[" << (i + 1) << "/" << total << "] NEEDS MANUAL K: " << rec.relativePath
                             << " — " << result.autoTuneNote << "\n";
                    for (const CliTuneRowRecord& row : result.tuneRows)
                    {
                        progress << "    K=" << QString::number(row.k, 'g', 6)
                                 << "  events=" << row.events
                                 << "  frames=" << row.frames
                                 << "  span=" << QString::number(row.seconds, 'f', 1) << "s";
                        if (row.limitedFrames > 0) progress << "  limited=" << row.limitedFrames;
                        progress << "\n";
                    }
                }
                batch.results.push_back(std::move(result));
                if (!outputDir.isEmpty())
                {
                    QString writeErr;
                    if (!writeCliBatchOutputs(outputDir, batch, writeErr))
                    {
                        err << "Error: " << writeErr << "\n";
                        return CliExitCode::Error;
                    }
                }
                continue;
            }

            effectiveDetection.sigma = *outcome.recommendedK;
            autoTuneLogText = formatAutoTuneLog(tuneSourcePath, outcome);
        }

        result.usedK = effectiveDetection.sigma;

        if (isTuneCommand)
        {
            result.status = QStringLiteral("ok");
            result.elapsedSeconds = timer.elapsed() / 1000.0;
            if (!opts.quiet)
            {
                progress << "[" << (i + 1) << "/" << total << "] OK: " << rec.relativePath
                         << " — recommended K=" << QString::number(result.usedK, 'g', 6) << "\n";
                for (const CliTuneRowRecord& row : result.tuneRows)
                {
                    progress << "    K=" << QString::number(row.k, 'g', 6)
                             << "  events=" << row.events
                             << "  frames=" << row.frames
                             << "  span=" << QString::number(row.seconds, 'f', 1) << "s";
                    if (row.limitedFrames > 0) progress << "  limited=" << row.limitedFrames;
                    progress << "\n";
                }
            }
        }
        else
        {
            runDetectionPass(rec, reader, opts, opts.watch, effectiveDetection, capture,
                outputDir, sharedSolver, autoTuneLogText, result);
            result.elapsedSeconds = timer.elapsed() / 1000.0;
            if (!opts.quiet)
            {
                if (result.status == QStringLiteral("ok"))
                {
                    progress << "[" << (i + 1) << "/" << total << "] OK: " << rec.relativePath
                             << "  frames=" << result.framesProcessed
                             << "  K=" << QString::number(result.usedK, 'g', 6)
                             << "  candidates=" << result.candidateCount;
                    if (!opts.scanOnly) progress << "  clips=" << result.clipsSaved;
                    progress << "  (" << QString::number(result.elapsedSeconds, 'f', 2) << " s)\n";
                }
                else
                {
                    progress << "[" << (i + 1) << "/" << total << "] ERROR: " << rec.relativePath
                             << " — " << result.error << "\n";
                }
            }
        }

        batch.results.push_back(std::move(result));
        if (!outputDir.isEmpty())
        {
            QString writeErr;
            if (!writeCliBatchOutputs(outputDir, batch, writeErr))
            {
                err << "Error: " << writeErr << "\n";
                return CliExitCode::Error;
            }
        }
    }

    int okCount = 0;
    int manualKCount = 0;
    int errorCount = 0;
    int totalCandidates = 0;
    int totalClips = 0;
    for (const CliRecordingResult& r : batch.results)
    {
        if (r.status == QStringLiteral("ok")) ++okCount;
        else if (r.status == QStringLiteral("needs_manual_k")) ++manualKCount;
        else if (r.status == QStringLiteral("error")) ++errorCount;
        totalCandidates += r.candidateCount;
        totalClips += r.clipsSaved;
    }

    if (opts.jsonStdout)
    {
        out << QString::fromUtf8(QJsonDocument(batchReportToJson(batch)).toJson(QJsonDocument::Indented));
    }
    else
    {
        out << "Done: " << batch.results.size() << " recording(s), "
            << okCount << " ok, "
            << totalCandidates << " candidate(s)";
        if (!isTuneCommand && !opts.scanOnly) out << ", " << totalClips << " clip(s) saved";
        if (manualKCount > 0) out << ", " << manualKCount << " needs_manual_k";
        if (errorCount > 0) out << ", " << errorCount << " error(s)";
        out << ".\n";
        if (!outputDir.isEmpty())
            out << "Report: " << QDir::toNativeSeparators(QDir(outputDir).filePath(QStringLiteral("batch_report.html"))) << "\n";
    }

    if (errorCount > 0) return CliExitCode::Error;
    if (manualKCount > 0) return CliExitCode::NeedsManualK;
    return CliExitCode::Ok;
}
