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

CliTuneMeasurement runAutoTuneK(const QString& path, const std::shared_ptr<RecordingReader>& reader,
    int width, int height, Watch watch, const DetectionSettings& baseDetection,
    const CaptureSettings& capture, const CliOptions& opts)
{
    CliTuneMeasurement outcome;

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

    const double centre = opts.autoTuneMaxK ? std::min(baseDetection.sigma, *opts.autoTuneMaxK) : baseDetection.sigma;
    std::vector<double> currentKs = kValuesToTest(centre, 4);
    if (opts.autoTuneMaxK)
        std::erase_if(currentKs, [&](double k) { return k > *opts.autoTuneMaxK; });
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
            return r.frames > 0 && r.seconds >= minimumTuneCoverage(opts.autoTuneSeconds) && r.limitedFrames == 0 && r.stopped.empty();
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
        if (highestTested >= maxCap)
        {
            outcome.note = QString("No quiet K found up to --auto-tune-max-k %1. %2")
                               .arg(maxCap, 0, 'g', 6)
                               .arg(QString::fromStdString(choice.reason));
            return outcome;
        }

        std::vector<double> nextKs;
        double last = highestTested;
        while (nextKs.size() < 4 && last < maxCap)
        {
            const double nextInteger = std::floor(last) + 1.0;
            last = nextInteger > last ? std::min(nextInteger, maxCap) : maxCap;
            nextKs.push_back(last);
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
    QStringList writerErrors;

    Session::Notifications notify;
    notify.candidatesDetected = [&](std::vector<DetectionSummary> detected) {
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
    }

    const QString watchFolder = session.lastWatchFolder();
    if (!opts.scanOnly && !watchFolder.isEmpty())
    {
        const bool emptyRun = result.candidateCount == 0 && result.clipsSaved == 0 && result.clipsNotSaved == 0;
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

// Cached per-recording K value and file identity loaded from --k-from.
struct PriorKEntry
{
    double k{0.0};
    qint64 sizeBytes{-1};
    qint64 modifiedUtcMs{0};
};

bool loadPriorKMap(const QString& path, std::map<QString, PriorKEntry>& mapOut, QString& hashOut, QString& error)
{
    mapOut.clear();
    hashOut.clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = QString("Could not read --k-from file %1: %2").arg(path, file.errorString());
        return false;
    }
    const QByteArray bytes = file.readAll();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()
        || !doc.object().value(QStringLiteral("recordings")).isArray())
    {
        error = QString("--k-from file %1 must be a batch summary JSON with a 'recordings' array.").arg(path);
        return false;
    }
    hashOut = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    for (const QJsonValue& value : doc.object().value(QStringLiteral("recordings")).toArray())
    {
        const QJsonObject row = value.toObject();
        const QString status = row.value(QStringLiteral("status")).toString();
        if (!status.isEmpty() && status != QStringLiteral("ok")) continue;
        const double usedK = row.value(QStringLiteral("used_k")).toDouble(0.0);
        if (!std::isfinite(usedK) || usedK <= 0.0) continue;
        QString key = row.value(QStringLiteral("canonical_key")).toString();
        if (key.isEmpty())
        {
            const QString inputPath = row.value(QStringLiteral("input_path")).toString();
            if (!inputPath.isEmpty()) key = cliFileIdentity(inputPath).canonicalKey;
        }
        if (key.isEmpty()) continue;
        mapOut[key] = PriorKEntry{
            usedK,
            row.value(QStringLiteral("file_size_bytes")).toInteger(-1),
            row.value(QStringLiteral("file_modified_utc_ms")).toInteger(0),
        };
    }
    return true;
}

std::optional<double> lookupReusedK(const std::map<QString, PriorKEntry>& priorKs, const CliFileIdentity& identity)
{
    const auto it = priorKs.find(identity.canonicalKey);
    if (it == priorKs.end()) return std::nullopt;
    const PriorKEntry& entry = it->second;
    if (entry.sizeBytes >= 0 && (entry.sizeBytes != identity.sizeBytes || entry.modifiedUtcMs != identity.modifiedUtcMs))
        return std::nullopt;
    return entry.k;
}

CliRecordingResult processRecording(const DiscoveredRecording& rec, const CliFileIdentity& identity,
    const CliOptions& opts, const QString& outputDir, const std::shared_ptr<LocalLunarSolver>& solver,
    const std::map<QString, PriorKEntry>& priorKs, CliBatchReport& batch)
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
    const double minimumSpan = minimumTuneCoverage(opts.autoTuneSeconds);
    if (const auto reusedK = lookupReusedK(priorKs, identity))
    {
        effectiveDetection.sigma = *reusedK;
        result.reusedK = true;
        result.autoTuneNote = QString("Reused K=%1 from previous batch").arg(QString::number(*reusedK, 'g', 6));
        autoTuneLogText = utcText(std::chrono::system_clock::now())
            + " cli_reused_k k=" + QString::number(*reusedK, 'g', 6) + "\n";
    }
    else if (opts.shortRecordingFallback && result.durationSeconds < minimumSpan)
    {
        result.usedFallbackK = true;
        result.autoTuneNote = QString("Used configured K=%1. The %2 s recording is shorter than the %3 s minimum tuning span.")
            .arg(QString::number(effectiveDetection.sigma, 'g', 6))
            .arg(QString::number(result.durationSeconds, 'f', 2), QString::number(minimumSpan, 'f', 2));
        autoTuneLogText = utcText(std::chrono::system_clock::now()) + " cli_short_recording_fallback note=\"" + result.autoTuneNote + "\"\n";
    }
    else if (opts.autoTuneK)
    {
        CliTuneMeasurement localMeasurement;
        if (!batch.sharedCalibration)
        {
            localMeasurement = runAutoTuneK(rec.absolutePath, reader, result.width, result.height,
                opts.watch, batch.detection, batch.capture, opts);
            if (cliFileIdentity(rec.absolutePath) != identity)
                localMeasurement.error = QStringLiteral("The recording changed during calibration. Retry when it is complete.");
            if (opts.tuneOnce && localMeasurement.error.isEmpty())
                batch.sharedCalibration = CliSharedCalibration{rec.absolutePath, identity, std::move(localMeasurement)};
        }
        const auto& measurement = batch.sharedCalibration ? batch.sharedCalibration->measurement : localMeasurement;
        const QString tunePath = batch.sharedCalibration ? batch.sharedCalibration->referencePath : rec.absolutePath;
        result.autoTuned = true;
        result.tuneRows = measurement.rows;
        result.autoTuneNote = measurement.note;
        if (!measurement.error.isEmpty())
        {
            result.status = QStringLiteral("error");
            result.error = measurement.error;
            return result;
        }
        if (!measurement.recommendedK)
        {
            result.status = QStringLiteral("needs_manual_k");
            if (tunePath != rec.absolutePath)
                result.autoTuneNote = QString("Reference recording (%1) needed manual K: %2")
                                          .arg(QFileInfo(tunePath).fileName(), measurement.note);
            return result;
        }
        effectiveDetection.sigma = *measurement.recommendedK;
        autoTuneLogText = formatAutoTuneLog(tunePath, measurement);
    }

    result.usedK = effectiveDetection.sigma;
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

void printTuneRows(QTextStream& progress, const std::vector<CliTuneRowRecord>& rows)
{
    for (const CliTuneRowRecord& row : rows)
    {
        progress << "    K=" << QString::number(row.k, 'g', 6)
                 << "  events=" << row.events
                 << "  frames=" << row.frames
                 << "  span=" << QString::number(row.seconds, 'f', 1) << "s";
        if (row.limitedFrames > 0) progress << "  limited=" << row.limitedFrames;
        progress << "\n";
    }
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

    std::map<QString, PriorKEntry> priorKs;
    QString priorKHash;
    if (!opts.kFromPath.isEmpty())
    {
        QString kErr;
        if (!loadPriorKMap(opts.kFromPath, priorKs, priorKHash, kErr))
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
    batch.autoTuneK = opts.autoTuneK;
    batch.shortRecordingFallback = opts.shortRecordingFallback;
    batch.autoTuneSeconds = opts.autoTuneSeconds;
    batch.autoTuneMaxK = opts.autoTuneMaxK;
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

    if (!referencePath.isEmpty() && (!batch.sharedCalibration || !batch.sharedCalibration->measurement.recommendedK))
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
        if (!batch.sharedCalibration)
        {
            if (!opts.quiet) progress << "Auto-tuning K from reference recording: " << fileName << "...\n";
            auto measurement = runAutoTuneK(referencePath, reader, refMeta.width, refMeta.height,
                opts.watch, batch.detection, batch.capture, opts);
            if (cliFileIdentity(referencePath) != referenceIdentity)
                measurement.error = QStringLiteral("The reference recording changed during calibration.");
            if (!measurement.error.isEmpty())
            {
                err << "Error: Auto-tune failed on --tune-from recording: " << measurement.error << "\n";
                return CliExitCode::Error;
            }
            batch.sharedCalibration = CliSharedCalibration{referencePath, referenceIdentity, std::move(measurement)};
        }

        const auto& measurement = batch.sharedCalibration->measurement;
        if (!measurement.recommendedK)
        {
            err << "Needs manual K: --tune-from recording '" << fileName << "': " << measurement.note << "\n";
            refMeta.inputPath = referencePath;
            refMeta.relativePath = fileName;
            refMeta.identity = referenceIdentity;
            refMeta.status = QStringLiteral("needs_manual_k");
            refMeta.watch = QString::fromLatin1(watchName(opts.watch));
            refMeta.scanOnly = opts.scanOnly;
            refMeta.autoTuned = true;
            refMeta.autoTuneNote = measurement.note;
            refMeta.tuneRows = measurement.rows;
            batch.results.push_back(std::move(refMeta));
            if (!outputDir.isEmpty() && !writeCliBatchOutputs(outputDir, batch, outputError))
            {
                err << "Error: " << outputError << "\n";
                return CliExitCode::Error;
            }
            if (opts.jsonStdout)
                out << QString::fromUtf8(QJsonDocument(batchReportToJson(batch)).toJson(QJsonDocument::Indented));
            return CliExitCode::NeedsManualK;
        }
        if (!opts.quiet)
            progress << "Reference K=" << QString::number(*measurement.recommendedK, 'g', 6) << " (" << measurement.note << ")\n";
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
            else if (result.status == QStringLiteral("needs_manual_k"))
            {
                progress << "NEEDS MANUAL K: " << rec.relativePath << " — " << result.autoTuneNote << "\n";
                printTuneRows(progress, result.tuneRows);
            }
            else if (isTuneCommand)
            {
                progress << "OK: " << rec.relativePath
                         << " — recommended K=" << QString::number(result.usedK, 'g', 6) << "\n";
                printTuneRows(progress, result.tuneRows);
            }
            else
            {
                progress << "OK: " << rec.relativePath << "  frames=" << result.framesProcessed
                         << "  K=" << QString::number(result.usedK, 'g', 6)
                         << "  candidates=" << result.candidateCount;
                if (result.reusedK) progress << "  (reused K)";
                else if (result.usedFallbackK) progress << "  (short recording, configured K)";
                if (!opts.scanOnly) progress << "  clips=" << result.clipsSaved;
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
        out << (batch.interrupted ? "Stopped: " : "Done: ") << batch.results.size() << " recording(s), "
            << okCount << " ok, "
            << totalCandidates << " candidate(s)";
        if (!isTuneCommand && !opts.scanOnly) out << ", " << totalClips << " clip(s) saved";
        if (manualKCount > 0) out << ", " << manualKCount << " needs_manual_k";
        if (errorCount > 0) out << ", " << errorCount << " error(s)";
        out << ".\n";
        if (!outputDir.isEmpty())
            out << "Report: " << QDir::toNativeSeparators(QDir(outputDir).filePath(QStringLiteral("batch_report.html"))) << "\n";
    }

    if (batch.interrupted) return CliExitCode::Stopped;
    if (errorCount > 0) return CliExitCode::Error;
    if (manualKCount > 0) return CliExitCode::NeedsManualK;
    return CliExitCode::Ok;
}
