#include "cli/cli_runner.h"

#include "autotune/auto_tune.h"
#include "autotune/auto_tune_watch.h"
#include "cli/cli_options.h"
#include "cli/cli_report.h"
#include "detection/target_defaults.h"
#include "display/local_lunar_solver.h"
#include "recording/metadata_text.h"
#include "recording/recording_reader.h"
#include "remote/agent_link.h"
#include "selenewatch_version.h"
#include "session/session.h"
#include "settings/detection_profiles.h"
#include "sources/recording_source.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QLockFile>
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

QString formatAutoTuneLog(const QString& inputPath, const CliTuneMeasurement& outcome)
{
    QString text;
    QTextStream s(&text);
    s << utcText(std::chrono::system_clock::now())
      << " cli_noise_level source=\"" << QDir::toNativeSeparators(inputPath) << "\"";
    if (outcome.suggestion)
        s << " chosen_k=" << QString::number(outcome.suggestion->sigma, 'g', 6) << " min_pixels=" << outcome.suggestion->minPixels;
    else s << " chosen_k=none";
    for (const NoiseLevel& level : outcome.levels)
        s << " noise_k_" << level.pixels << "px=" << QString::number(level.sigma, 'f', 2);
    s << " note=\"" << outcome.note << "\"\n";
    return text;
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

// Plays the recording once through a Preview session, which measures its noise (Feature-109).
CliTuneMeasurement measureNoise(const QString& path, const std::shared_ptr<RecordingReader>& reader,
    const DetectionSettings& detection, const CaptureSettings& capture, const CliOptions& opts)
{
    CliTuneMeasurement outcome;
    QObject context;
    QEventLoop loop;
    bool finished = false;
    Session* running = nullptr;
    const auto finish = [&] {
        finished = true;
        loop.quit();
    };

    Session::Notifications notify;
    notify.autoTuneChanged = [&] {
        if (!running || finished) return;
        const TuneWatchStatus::State state = running->autoTuneStatus().state;
        if (state == TuneWatchStatus::State::Finished || state == TuneWatchStatus::State::Cancelled) finish();
    };
    notify.ended = finish;
    notify.failed = [&](const QString& message) {
        outcome.error = message;
        finish();
    };
    Session session(&context, QDir::tempPath(), std::move(notify));
    running = &session;
    session.setWatch(opts.watch);
    session.setCaptureSettings(capture);
    session.setDetectionSettings(detection);
    session.setDetectorWarmupEnabled(!opts.noWarmup);
    session.setClockCheck(false, {});

    auto source = std::make_unique<RecordingSource>(std::filesystem::path(path.toStdWString()), reader);
    source->setNominalFps(opts.fallbackFps);
    source->setSpeed(RecordingSource::Speed::Fast);
    session.setSource(std::move(source));

    TuneWatchRequest request;
    request.kind = TuneWatchRequest::Kind::Noise;
    request.seconds = opts.autoTuneSeconds;
    request.settings = detection;
    request.offline = true;
    if (!session.start(outcome.error, Session::Mode::Preview, request)) return outcome;
    if (!finished) loop.exec();
    session.stop("auto-tune finished");
    if (!outcome.error.isEmpty()) return outcome;

    const TuneWatchStatus status = session.autoTuneStatus();
    outcome.levels = status.noiseLevels;
    outcome.suggestion = opts.autoTunePatch ? suggestSigmaAndPatch(status.noiseLevels, opts.pointWidthPixels.value_or(0))
        : suggestSigma(status.noiseLevels, detection.minPixels);
    outcome.note = outcome.suggestion
        ? QString("The noise reaches about K %2 with patches of %1 px, measured on %3 frames (%4 s).")
              .arg(outcome.suggestion->minPixels).arg(outcome.suggestion->noiseSigma, 0, 'f', 1)
              .arg(status.frames).arg(status.seconds, 0, 'f', 1)
        : QString("The noise could not be measured. %1").arg(QString::fromStdString(status.note));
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
    QStringList writerErrors;

    Session::Notifications notify;
    notify.candidatesDetected = [&](std::vector<DetectionSummary> detected, FlashMoment) {
        for (const DetectionSummary& s : detected)
        {
            CliCandidateRecord c;
            c.recordingPath = rec.absolutePath;
            c.relativePath = rec.relativePath;
            c.onsetFrameIndex = s.onsetFrameIndex;
            c.triggerFrameIndex = s.frameIndex;
            c.timeUtc = captureUtcText(s.time, s.timestampKnown);
            if (!s.timestampKnown) c.relativeSeconds = sourceOffsetText(s.time);
            c.timingEstimated = s.fallbackTiming;
            c.changeKind = changeKindName(s.change);
            c.pixels = s.brightPixels;
            c.peakSigma = s.peakSigma;
            if (watch == Watch::MoonFlashes)
            {
                c.flashMethod = s.flash.method();
                c.flashScore = s.flash.score;
                c.flashWidth = s.flash.width;
            }
            if (s.settings.enhancedShadows) c.shadowMethod = s.motionOnly ? "motion" : "standard";
            c.noiseFloorAdu = s.noiseFloor;
            c.peakX = s.peakX;
            c.peakY = s.peakY;
            c.boxX = s.boxX;
            c.boxY = s.boxY;
            c.boxWidth = s.boxWidth;
            c.boxHeight = s.boxHeight;
            c.share = s.share;
            c.freshReference = s.freshReference;
            c.limbMotion = s.limbMotion;
            c.groundMotion = s.groundMotion;
            c.limbUnchecked = s.limbUnchecked;
            c.patchSearchLimited = s.patchSearchLimited;
            result.candidates.push_back(std::move(c));
        }
        result.candidateCount = static_cast<int>(result.candidates.size());
    };
    notify.clipWritten = [&](const ClipWriteResult& clipRes) {
        if (!clipRes.folder.isEmpty()) ++result.clipsSaved;
        else if (!clipRes.notSaved.isEmpty()) ++result.clipsNotSaved;
        if (!clipRes.notSaved.isEmpty())
        {
            const QString reason = clipRes.diskReserve
                ? QString("Clip not saved because of the disk reserve (%1 bytes free).").arg(clipRes.freeBytes)
                : QString("Clip not saved: %1").arg(clipRes.notSaved);
            if (!writerErrors.contains(reason)) writerErrors.push_back(reason);
        }
        if (clipRes.recordFailed)
        {
            const QString reason = QStringLiteral("The monitoring journal could not be written.");
            if (!writerErrors.contains(reason)) writerErrors.push_back(reason);
        }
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
        session.setFaintSearch(opts.faintSearch);   // Only with a watch for flashes,
        session.setFaintMeteors(opts.faintSearch);  // and this one only with a watch for fast sky events.
        if (opts.pointWidthPixels) session.setPointWidth({*opts.pointWidthPixels, "typed", "given for the batch scan"});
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
    result.limitedFrames = session.limitedSearchFrames();
    result.skippedShadowFrames = session.skippedShadowFrames();
    result.limitedFlashFrames = session.limitedFlashFrames();
    result.unsupportedFlashFrames = session.unsupportedFlashFrames();
    session.stop(sourceError.isEmpty() ? "source ended" : "source failure");
    if (!opts.scanOnly)
    {
        session.waitForFlashSolves();
        session.waitForWriterIdle();
        const FaintFlashWatch::Status faint = session.faintSearchStatus();
        result.faintCount = static_cast<int>(faint.possible);
        result.faintNote = QStringList{faint.problem, faint.advice}.join(' ').trimmed();
        if (opts.faintSearch && opts.watch == Watch::Sky)
        {
            const FaintMeteorWatch::Status meteors = session.faintMeteorStatus();
            result.faintCount = meteors.finds;
            result.faintNote = meteors.problem.isEmpty() && meteors.framesTogether ? QString() : faintMeteorLine(meteors);
        }
    }

    const QString watchFolder = session.lastWatchFolder();
    if (!opts.scanOnly && !watchFolder.isEmpty())
    {
        const bool emptyRun = result.candidateCount == 0 && result.clipsSaved == 0 && result.clipsNotSaved == 0
            && result.faintCount == 0;
        if (emptyRun && !opts.keepEmpty && sourceError.isEmpty() && writerErrors.isEmpty() && reportError.isEmpty())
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

    if (!sourceError.isEmpty()) writerErrors.prepend(sourceError);
    if (!reportError.isEmpty()) writerErrors.push_back(QString("Nightly report failed: %1").arg(reportError));
    result.error = writerErrors.join(QStringLiteral("; "));
    result.status = result.error.isEmpty() ? QStringLiteral("ok") : QStringLiteral("error");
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
            if (p.settings.enhancedShadows) out << "  enhanced_shadows=yes";
            if (p.settings.enhancedFlashes) out << "  min_flash_score=" << p.settings.minFlashScore;
            if (p.hasMask) out << "  mask=yes";
            out << "\n";
            ++total;
        }
    }
    if (total == 0)
        out << "No saved detection profiles found.\n";
    return CliExitCode::Ok;
}

CliRecordingResult processRecording(const DiscoveredRecording& rec, const CliFileIdentity& identity,
    const CliOptions& opts, const QString& outputDir, const std::shared_ptr<LocalLunarSolver>& solver,
    const std::map<QString, BatchKRow>& priorKs, CliBatchReport& batch)
{
    CliRecordingResult result;
    result.inputPath = rec.absolutePath;
    result.relativePath = rec.relativePath;
    result.identity = identity;
    result.watch = QString::fromLatin1(watchName(opts.watch));
    result.scanOnly = opts.scanOnly;

    std::shared_ptr<RecordingReader> reader;
    if (!inspectRecordingHeader(rec.absolutePath, opts.fallbackFps, reader, result, result.error))
    {
        result.status = QStringLiteral("error");
        return result;
    }

    DetectionSettings effectiveDetection = batch.detection;
    QString autoTuneLogText;
    if (const auto reused = matchBatchKRow(priorKs, identity))
    {
        effectiveDetection.sigma = reused->usedK;
        result.reusedK = true;
        result.autoTuneNote = QString("Reused K=%1 from previous batch").arg(QString::number(reused->usedK, 'g', 6));
        // The K was measured for this patch, so they are taken over together.
        if (reused->tunedMinPixels > 0)
        {
            effectiveDetection.minPixels = result.tunedMinPixels = reused->tunedMinPixels;
            result.autoTuneNote += QString(", with a minimum patch of %1 px").arg(reused->tunedMinPixels);
        }
        autoTuneLogText = utcText(std::chrono::system_clock::now())
            + QString(" cli_reused_k k=%1 min_pixels=%2\n").arg(QString::number(reused->usedK, 'g', 6)).arg(effectiveDetection.minPixels);
    }
    else if (opts.autoTuneK)
    {
        CliTuneMeasurement localMeasurement;
        if (!batch.sharedCalibration)
        {
            localMeasurement = measureNoise(rec.absolutePath, reader, batch.detection, batch.capture, opts);
            if (cliFileIdentity(rec.absolutePath) != identity)
                localMeasurement.error = QStringLiteral("The recording changed during calibration. Retry when it is complete.");
            // A recording too short to measure must not decide for the others.
            if (opts.tuneOnce && localMeasurement.error.isEmpty() && localMeasurement.suggestion)
                batch.sharedCalibration = CliSharedCalibration{rec.absolutePath, identity, std::move(localMeasurement)};
        }
        const auto& measurement = batch.sharedCalibration ? batch.sharedCalibration->measurement : localMeasurement;
        const QString tunePath = batch.sharedCalibration ? batch.sharedCalibration->referencePath : rec.absolutePath;
        result.noiseLevels = measurement.levels;
        result.autoTuneNote = measurement.note;
        if (tunePath != rec.absolutePath) result.autoTuneNote.prepend(QString("Measured on %1. ").arg(QFileInfo(tunePath).fileName()));
        const QString problem = !measurement.error.isEmpty() ? measurement.error
            : opts.command == CliCommand::Tune && !measurement.suggestion ? measurement.note : QString();
        if (!problem.isEmpty())
        {
            result.status = QStringLiteral("error");
            result.error = problem;
            return result;
        }
        if (measurement.suggestion)
        {
            result.autoTuned = true;
            effectiveDetection.sigma = measurement.suggestion->sigma;
            effectiveDetection.minPixels = measurement.suggestion->minPixels;
            if (opts.autoTunePatch) result.tunedMinPixels = measurement.suggestion->minPixels;
        }
        else
        {
            // Scanning with the K that was set beats not scanning at all.
            result.usedFallbackK = true;
            result.autoTuneNote += QString(" Scanned with K=%1 as set.").arg(QString::number(effectiveDetection.sigma, 'g', 6));
        }
        autoTuneLogText = formatAutoTuneLog(tunePath, measurement);
    }

    result.usedK = effectiveDetection.sigma;
    result.usedMinPixels = effectiveDetection.minPixels;
    if (!effectiveDetection.valid())
    {
        result.status = QStringLiteral("error");
        result.error = QString("The measured minimum patch of %1 px is larger than --max-pixels %2.")
            .arg(effectiveDetection.minPixels).arg(effectiveDetection.patchMaxPixels());
        return result;
    }
    if (opts.command == CliCommand::Tune)
        result.status = QStringLiteral("ok");
    else
        runDetectionPass(rec, reader, opts, opts.watch, effectiveDetection, batch.capture,
            outputDir, solver, autoTuneLogText, result);
    if (cliFileIdentity(rec.absolutePath) != identity)
    {
        if (!result.error.isEmpty()) result.error += ' ';
        result.error += QStringLiteral("The recording changed during processing. Retry when it is complete.");
        result.status = QStringLiteral("error");
    }
    return result;
}

void printNoiseLevels(QTextStream& progress, const std::vector<NoiseLevel>& levels)
{
    for (const NoiseLevel& level : levels)
        progress << "    patch " << level.pixels << " px  noise reaches K " << QString::number(level.sigma, 'f', 1)
                 << "  K just above it " << QString::number(suggestSigma(levels, level.pixels)->sigma, 'f', 1) << "\n";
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
    if (opts.command == CliCommand::Live)
    {
        // The longest answer of the window comes after 90 s; see LiveAgent.
        QString error;
        QJsonObject answer = askWindow(opts.liveCode, opts.liveArgs, 120000, error);
        if (answer.isEmpty()) answer = QJsonObject{{"ok", false}, {"problem", error}};
        out << QString::fromUtf8(QJsonDocument(answer).toJson());
        return answer["ok"].toBool() ? CliExitCode::Ok : CliExitCode::Error;
    }
    if (opts.command == CliCommand::Profiles)
    {
        return runProfilesCommand(opts, out);
    }

    if (opts.command == CliCommand::Inspect)
    {
        std::vector<DiscoveredRecording> recordings;
        QStringList warnings;
        QString error;
        if (!discoverRecordings(opts.inputs, opts.recursive, opts.outputDir, recordings, warnings, error))
        {
            err << "Error: " << error << '\n';
            return CliExitCode::Error;
        }
        QJsonArray rows;
        for (const auto& recording : recordings)
        {
            CliRecordingResult facts;
            std::shared_ptr<RecordingReader> reader;
            const bool readable = inspectRecordingHeader(recording.absolutePath, opts.fallbackFps, reader, facts, facts.error);
            rows.append(QJsonObject{
                {"path", recording.absolutePath}, {"relative_path", recording.relativePath}, {"readable", readable},
                {"container", QFileInfo(recording.absolutePath).suffix().toUpper()}, {"error", facts.error},
                {"frames", facts.framesTotal}, {"duration_seconds", facts.durationSeconds}, {"width", facts.width},
                {"height", facts.height}, {"pixel_format", facts.pixelFormat}, {"significant_bits", facts.significantBits},
            });
        }
        out << QString::fromUtf8(QJsonDocument(QJsonObject{{"recordings", rows}, {"notes", QJsonArray::fromStringList(warnings)}}).toJson());
        return CliExitCode::Ok;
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

    std::optional<QLockFile> outputLock;
    if (!outputDir.isEmpty())
    {
        if (!QDir().mkpath(outputDir))
        {
            err << "Error: Could not create output directory: " << outputDir << "\n";
            return CliExitCode::Error;
        }
        outputLock.emplace(QDir(outputDir).filePath(QStringLiteral(".selenewatch-cli.lock")));
        outputLock->setStaleLockTime(0);
        if (!outputLock->tryLock())
        {
            err << "Error: Could not lock the batch output directory: " << outputDir << "\n";
            return CliExitCode::Error;
        }
    }

    std::map<QString, BatchKRow> priorKs;
    QString priorKHash;
    if (!opts.kFromPath.isEmpty())
    {
        QString kErr;
        if (!readBatchKRows(opts.kFromPath, priorKs, &priorKHash, kErr, /*allowMissingStatus=*/true))
        {
            err << "Error: " << kErr << "\n";
            return CliExitCode::Error;
        }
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
    batch.fallbackFps = opts.fallbackFps;
    batch.keepEmpty = !opts.scanOnly && !isTuneCommand && opts.keepEmpty;
    batch.lunarSolveEnabled = !opts.scanOnly && !isTuneCommand && !opts.noLunarSolve
        && watchTarget(opts.watch) == Target::Moon;
    batch.faintSearch = opts.faintSearch;
    batch.pointWidthPixels = opts.pointWidthPixels.value_or(0);
    batch.autoTuneK = opts.autoTuneK;
    batch.autoTunePatch = opts.autoTunePatch;
    batch.autoTuneSeconds = opts.autoTuneSeconds;
    batch.tuneOnce = opts.tuneOnce;
    batch.kFromHash = priorKHash;
    batch.kFromCount = priorKs.size();
    batch.selectedRecordings = recordings.size();

    const QString referencePath = opts.tuneFromPath.isEmpty() ? QString()
        : QDir::cleanPath(QFileInfo(opts.tuneFromPath).absoluteFilePath());
    CliFileIdentity referenceIdentity;
    if (!referencePath.isEmpty())
    {
        referenceIdentity = cliFileIdentity(referencePath);
        batch.tuneFromKey = referenceIdentity.canonicalKey;
    }

    QString outputError;
    if (opts.resume && !outputDir.isEmpty() && !loadCliBatchCheckpoint(outputDir, batch, outputError))
    {
        err << "Error: " << outputError << "\n";
        return CliExitCode::Error;
    }

    if (!referencePath.isEmpty() && !batch.sharedCalibration)
    {
        CliRecordingResult refMeta;
        std::shared_ptr<RecordingReader> reader;
        if (referenceIdentity.sizeBytes < 0
            || !inspectRecordingHeader(referencePath, opts.fallbackFps, reader, refMeta, refMeta.error))
        {
            err << "Error: Could not open --tune-from recording " << referencePath << ": "
                << (refMeta.error.isEmpty() ? QStringLiteral("file is missing or unreadable") : refMeta.error) << "\n";
            return CliExitCode::Error;
        }

        const QString fileName = QFileInfo(referencePath).fileName();
        if (!opts.quiet) progress << "Measuring the noise of the reference recording: " << fileName << "...\n";
        auto measurement = measureNoise(referencePath, reader, batch.detection, batch.capture, opts);
        if (cliFileIdentity(referencePath) != referenceIdentity)
            measurement.error = QStringLiteral("The reference recording changed during calibration.");
        if (!measurement.error.isEmpty() || !measurement.suggestion)
        {
            err << "Error: Auto-tune failed on --tune-from recording '" << fileName << "': "
                << (measurement.error.isEmpty() ? measurement.note : measurement.error) << "\n";
            return CliExitCode::Error;
        }
        if (!opts.quiet)
            progress << "Reference K=" << QString::number(measurement.suggestion->sigma, 'g', 6) << ", minimum patch "
                     << measurement.suggestion->minPixels << " px (" << measurement.note << ")\n";
        batch.sharedCalibration = CliSharedCalibration{referencePath, referenceIdentity, std::move(measurement)};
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
        progress.flush();
    }

    // Seed with completed rows before replacing any of them. Every incremental
    // checkpoint includes the completed recordings that come later in the input order.
    std::map<QString, size_t> rowByKey;
    for (size_t i = 0; i < batch.results.size(); ++i)
        rowByKey.emplace(batch.results[i].identity.canonicalKey, i);

    const size_t total = recordings.size();
    for (size_t i = 0; i < total; ++i)
    {
        if (!opts.stopFile.isEmpty() && QFileInfo::exists(opts.stopFile))
        {
            batch.interrupted = true;
            break;
        }
        const DiscoveredRecording& rec = recordings[i];
        const CliFileIdentity identity = cliFileIdentity(rec.absolutePath);
        const auto prior = rowByKey.find(identity.canonicalKey);
        if (prior != rowByKey.end() && batch.results[prior->second].identity == identity)
        {
            if (!opts.quiet)
            {
                progress << "[" << (i + 1) << "/" << total << "] SKIP (resumed ok): " << rec.relativePath << "\n";
                progress.flush();
            }
            continue;
        }

        QElapsedTimer timer;
        timer.start();
        CliRecordingResult result = processRecording(rec, identity, opts, outputDir, sharedSolver, priorKs, batch);
        result.elapsedSeconds = timer.elapsed() / 1000.0;

        if (!opts.quiet)
        {
            progress << "[" << (i + 1) << "/" << total << "] ";
            if (result.status == QStringLiteral("error"))
                progress << "ERROR: " << rec.relativePath << " — " << result.error << "\n";
            else if (isTuneCommand)
            {
                progress << "OK: " << rec.relativePath
                         << " — recommended K=" << QString::number(result.usedK, 'g', 6)
                         << ", minimum patch " << result.usedMinPixels << " px. " << result.autoTuneNote << "\n";
                printNoiseLevels(progress, result.noiseLevels);
            }
            else
            {
                progress << "OK: " << rec.relativePath << "  frames=" << result.framesProcessed
                         << "  K=" << QString::number(result.usedK, 'g', 6)
                         << "  patch=" << result.usedMinPixels
                         << "  candidates=" << result.candidateCount;
                if (result.reusedK) progress << "  (reused K)";
                else if (result.usedFallbackK) progress << "  (noise not measured, K as set)";
                if (!opts.scanOnly) progress << "  clips=" << result.clipsSaved;
                if (opts.faintSearch) progress << "  faint=" << result.faintCount;
                if (!result.faintNote.isEmpty()) progress << "  (" << result.faintNote << ")";
                progress << "  (" << QString::number(result.elapsedSeconds, 'f', 2) << " s)\n";
            }
        }

        if (prior != rowByKey.end())
            batch.results[prior->second] = std::move(result);
        else
            batch.results.push_back(std::move(result));
        if (!outputDir.isEmpty() && !writeCliBatchCheckpoint(outputDir, batch, outputError))
        {
            err << "Error: " << outputError << "\n";
            return CliExitCode::Error;
        }
        progress.flush();
    }

    std::sort(batch.results.begin(), batch.results.end(), [](const CliRecordingResult& a, const CliRecordingResult& b) {
        return QString::compare(a.inputPath, b.inputPath, Qt::CaseInsensitive) < 0;
    });
    if (!outputDir.isEmpty() && !writeCliBatchOutputs(outputDir, batch, outputError))
    {
        err << "Error: " << outputError << "\n";
        return CliExitCode::Error;
    }

    int okCount = 0;
    int errorCount = 0;
    int totalCandidates = 0;
    int totalClips = 0;
    int totalFaint = 0;
    for (const CliRecordingResult& r : batch.results)
    {
        if (r.status == QStringLiteral("ok")) ++okCount;
        else if (r.status == QStringLiteral("error")) ++errorCount;
        totalCandidates += r.candidateCount;
        totalClips += r.clipsSaved;
        totalFaint += r.faintCount;
    }

    if (opts.jsonStdout)
    {
        out << QString::fromUtf8(QJsonDocument(batchReportToJson(batch)).toJson(QJsonDocument::Indented));
    }
    else
    {
        out << (batch.interrupted ? "Stopped: " : "Done: ") << batch.results.size() << " recording(s), "
            << okCount << " ok, "
            << totalCandidates << " candidate(s)";
        if (!isTuneCommand && !opts.scanOnly) out << ", " << totalClips << " clip(s) saved";
        if (opts.faintSearch) out << ", " << totalFaint << (batch.watch == Watch::Sky ? " possible faint meteor(s)" : " possible faint flash(es)");
        if (errorCount > 0) out << ", " << errorCount << " error(s)";
        out << ".\n";
        if (!outputDir.isEmpty())
            out << "Report: " << QDir::toNativeSeparators(QDir(outputDir).filePath(QStringLiteral("batch_report.html"))) << "\n";
    }

    if (batch.interrupted) return CliExitCode::Stopped;
    if (errorCount > 0) return CliExitCode::Error;
    return CliExitCode::Ok;
}
