#include "tools/detection_probe.h"

#include "core/frame_intensity.h"
#include "detection/target_defaults.h"
#include "recording/recording_reader.h"
#include "selenewatch_version.h"
#include "session/blip_injector.h"
#include "session/frame_stabilizer.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <vector>

namespace {

// A checkpoint includes the alignment template and all learned detector state.
// Every injected trial starts just before the same original frame.
struct Replay
{
    FrameStabilizer stabilizer;
    FlashDetector detector;
    bool aligned;

    Replay(const DetectionSettings& settings, bool warmup)
        : detector(settings), aligned(settings.stabilizeDetection)
    {
        detector.setWarmupEnabled(warmup);
    }

    bool observe(const Frame& frame, double interval, DetectionDisplayRequest probe)
    {
        FrameShift shift;
        bool reset = false;
        if (aligned)
        {
            const auto step = stabilizer.step(frame, interval);
            shift = step.shift;
            reset = step.resetDetector;
            if (reset) detector.reset(false);
            else if (step.recenterStepX || step.recenterStepY)
                detector.recenterReference(step.recenterStepX, step.recenterStepY, frame, shift);
        }
        detector.analyze(frame, probe, shift);
        detector.updateReference(frame);
        return reset;
    }
};

// One or two consecutive frames at one camera position. All amplitudes in
// native ADU are tried separately, with no learning between trials.
struct Window
{
    int position;
    BlipSettings flash;
    QJsonArray amplitudes;
};

void checkKeys(const QJsonObject& object, const QStringList& allowed)
{
    for (const auto& key : object.keys())
        if (!allowed.contains(key)) throw std::runtime_error("Unknown benchmark field: " + key.toStdString());
}

std::map<int, Window> schedule(const QJsonArray& windows, int count)
{
    std::map<int, Window> result;
    int end = 0;
    for (const auto value : windows)
    {
        const auto w = value.toObject();
        checkKeys(w, {"atFrame", "x", "y", "frames", "fwhm", "amplitudes"});
        Window trial{w["atFrame"].toInt(-1),
            {w["x"].toInt(-1), w["y"].toInt(-1), w["fwhm"].toDouble(), 0, w["frames"].toInt()},
            w["amplitudes"].toArray()};
        if (trial.position < end || trial.flash.frames < 1 || trial.flash.frames > 2
            || trial.position > count - trial.flash.frames || trial.amplitudes.empty())
            throw std::runtime_error("Expected ordered, non-overlapping 1 or 2 frame windows within the recording and amplitudes.");
        for (const auto a : trial.amplitudes)
        {
            BlipInjector validator;
            trial.flash.amplitude = a.toDouble();
            if (!validator.request(trial.flash)) throw std::runtime_error("Invalid flash position, width or amplitude.");
        }
        end = trial.position + trial.flash.frames;
        result.emplace(trial.position, trial);
    }
    return result;
}

// One control frame, with source cadence and any competing detection at the test location.
struct Sample
{
    Frame frame;
    double interval{};
    bool competing{};
};

bool nearFlash(const DetectionSummary& candidate, const BlipSettings& flash)
{
    return candidate.change == ChangeKind::Rise
        && std::hypot(candidate.peakX - flash.x, candidate.peakY - flash.y) <= std::max(1.0, flash.fwhm);
}

QJsonObject peak(const DetectionSummary& c)
{
    return {{"sourceIndex", static_cast<qint64>(c.frameIndex)}, {"x", c.peakX}, {"y", c.peakY},
        {"pixels", c.brightPixels}, {"sigma", c.peakSigma}};
}

QJsonObject inject(Replay trial, const std::vector<Sample>& samples, BlipSettings flash, int position)
{
    BlipInjector injector;
    if (!injector.request(flash)) throw std::runtime_error("Invalid test flash.");
    QJsonObject match;
    QJsonArray measurements;
    bool competing = false;
    for (const auto& sample : samples)
    {
        Frame changed = sample.frame;
        injector.apply(changed);
        trial.observe(changed, sample.interval, {DetectionOverlay::None, flash.x, flash.y, false});
        const auto& s = trial.detector.summary();
        competing |= sample.competing;
        const double added = frameIntensity(changed, flash.x, flash.y) - frameIntensity(sample.frame, flash.x, flash.y);
        measurements.append(QJsonObject{{"addedCentreAdu", added}, {"noiseAdu", s.probeNoise},
            {"ready", s.ready}, {"aboveCeiling", s.probeAboveCeiling}, {"limited", s.patchSearchLimited},
            {"lock", stabilizationStateName(s.stabilizationState)}, {"candidates", static_cast<qint64>(s.newCandidates)}});
        for (const auto& c : trial.detector.candidates())
        {
            if (match.empty() && nearFlash(c, flash) && c.onsetFrameIndex >= samples.front().frame.frameIndex
                && frameIntensity(changed, c.peakX, c.peakY) > frameIntensity(sample.frame, c.peakX, c.peakY))
                match = peak(c);
        }
    }
    return {{"atFrame", position}, {"x", flash.x}, {"y", flash.y}, {"fwhm", flash.fwhm},
        {"amplitude", flash.amplitude}, {"frames", flash.frames}, {"measurements", measurements},
        {"controlCoincidence", competing}, {"match", match}, {"recovered", !competing && !match.empty()}};
}

// Only the uninterrupted original replay contributes candidates, coverage and
// timing. Keep a bounded list of peaks even on very noisy recordings.
struct Control
{
    int learning{}, limited{}, locked{}, grace{}, fallback{}, firing{}, triggered{};
    qint64 candidates{}, missing{};
    double span{}, searched{};
    std::vector<double> milliseconds;
    QJsonArray peaks, resetPositions;
    int resets{}, firstSearched{-1}, lastSearched{-1};

    void observe(Replay& replay, Sample& sample, int position, const Window* window)
    {
        const auto start = std::chrono::steady_clock::now();
        const bool reset = replay.observe(sample.frame, sample.interval, {});
        milliseconds.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        const auto& s = replay.detector.summary();
        if (reset)
        {
            ++resets;
            if (resetPositions.size() < 1000) resetPositions.append(position);
        }
        if (s.ready && !s.patchSearchLimited)
        {
            if (firstSearched < 0) firstSearched = position;
            lastSearched = position;
        }
        learning += !s.ready;
        limited += s.patchSearchLimited;
        firing += s.firing;
        triggered += !replay.detector.candidates().empty();
        locked += s.stabilizationState == StabilizationState::Locked;
        grace += s.stabilizationState == StabilizationState::GraceHold;
        fallback += s.stabilizationState == StabilizationState::LostFallback;
        for (const auto& c : replay.detector.candidates())
        {
            ++candidates;
            if (peaks.size() < 1000)
            {
                auto p = peak(c);
                p["position"] = position;
                peaks.append(p);
            }
            if (window && nearFlash(c, window->flash)) sample.competing = true;
        }
    }

    QJsonObject report()
    {
        std::sort(milliseconds.begin(), milliseconds.end());
        const auto percentile = [&](double q) {
            return milliseconds[static_cast<size_t>(std::ceil(q * milliseconds.size())) - 1];
        };
        const int frames = static_cast<int>(milliseconds.size());
        return {{"frames", frames}, {"sourceIndexGaps", missing}, {"spanSeconds", span},
            {"resets", resets}, {"resetPositions", resetPositions},
            {"firstSearched", firstSearched}, {"lastSearched", lastSearched},
            {"learningFrames", learning}, {"limitedFrames", limited}, {"searchedFrames", frames - learning - limited},
            {"searchedSeconds", searched}, {"lockedFrames", locked}, {"graceFrames", grace}, {"fallbackFrames", fallback},
            {"firingFrames", firing}, {"triggerFrames", triggered}, {"candidates", candidates}, {"peaks", peaks},
            {"candidatesPerSearchedHour", searched > 0 ? QJsonValue(3600.0 * candidates / searched) : QJsonValue::Null},
            {"p50Ms", percentile(0.50)}, {"p95Ms", percentile(0.95)}, {"p99Ms", percentile(0.99)}};
    }
};

QJsonObject measure(RecordingReader& reader, const QJsonObject& plan)
{
    checkKeys(plan, {"fallbackFps", "stabilize", "warmup", "k", "minPixels", "ignoreAbove", "refTime", "windows"});
    auto settings = defaultDetectionSettings(Watch::MoonFlashes);
    settings.sigma = plan["k"].toDouble();
    settings.minPixels = plan["minPixels"].toInt();
    settings.ignoreAboveShare = plan["ignoreAbove"].toDouble(-1);
    settings.referenceTimeConstantSeconds = plan["refTime"].toDouble();
    settings.stabilizeDetection = plan["stabilize"].toBool();
    if (!settings.valid() || !plan["stabilize"].isBool() || !plan["warmup"].isBool() || !plan["windows"].isArray())
        throw std::runtime_error("Missing or invalid benchmark settings.");
    const int count = reader.frameCount();
    if (count < 2) throw std::runtime_error("At least two frames are required.");
    const auto windows = schedule(plan["windows"].toArray(), count);
    Replay replay(settings, plan["warmup"].toBool());
    Control control;
    QJsonArray trials;
    QJsonObject layout;
    int recovered = 0, coincidences = 0;
    for (int i = 0; i < count;)
    {
        const auto found = windows.find(i);
        const Window* window = found == windows.end() ? nullptr : &found->second;
        std::optional<Replay> checkpoint;
        if (window) checkpoint.emplace(replay);
        const int length = window ? window->flash.frames : 1;
        std::vector<Sample> samples(static_cast<size_t>(length));
        for (int j = 0; j < length; ++j)
        {
            const int pos = i + j;
            auto& sample = samples[j];
            auto& frame = sample.frame;
            frame.data.resize(reader.frameBytes());
            std::string error;
            if (!reader.readFrame(pos, frame, error)) throw std::runtime_error(error);
            frame.replayed = true;
            frame.frameIndex = reader.frameNumber(pos);
            frame.timestamp = reader.frameTime(pos);
            frame.timestampKnown = reader.hasAbsoluteTime();
            frame.fallbackTiming = reader.usesFallbackRate();
            sample.interval = pos ? std::chrono::duration<double>(frame.timestamp - reader.frameTime(pos - 1)).count() : 1.0 / 30;
            if (pos == 0)
                layout = {{"width", frame.width}, {"height", frame.height}, {"format", pixelFormatName(frame.format)},
                    {"bits", frame.significantBits}, {"bayer", bayerPatternName(frame.bayer)},
                    {"fallback", frame.fallbackTiming}, {"absoluteTime", frame.timestampKnown}, {"testSource", frame.testSource}};
            else
            {
                const auto previous = reader.frameNumber(pos - 1);
                if (frame.frameIndex <= previous || sample.interval <= 0)
                    throw std::runtime_error("Non-increasing source index or timestamp.");
                const auto gap = frame.frameIndex - previous - 1;
                control.missing += static_cast<qint64>(gap);
                control.span += sample.interval;
                if (gap && j) throw std::runtime_error("A flash window crosses a source gap.");
            }
            if (window && (window->flash.x >= frame.width || window->flash.y >= frame.height))
                throw std::runtime_error("Flash centre outside frame.");
            control.observe(replay, sample, pos, window);
            const auto& s = replay.detector.summary();
            if (pos && s.ready && !s.patchSearchLimited)
                control.searched += sample.interval / static_cast<double>(frame.frameIndex - reader.frameNumber(pos - 1));
        }
        if (window)
        {
            for (const auto amplitude : window->amplitudes)
            {
                auto flash = window->flash;
                flash.amplitude = amplitude.toDouble();
                auto result = inject(*checkpoint, samples, flash, i);
                recovered += result["recovered"].toBool();
                coincidences += result["controlCoincidence"].toBool();
                trials.append(result);
            }
        }
        i += length;
    }
    const QJsonObject defaults{{"maxPixels", settings.maxPixels}, {"maxPatchBoxRatio", settings.maxPatchBoxRatio},
        {"oneFrame", settings.oneFrame}, {"minNoiseAdu", settings.minNoiseAdu}};
    return {{"software", SELENEWATCH_VERSION}, {"plan", plan}, {"defaults", defaults}, {"layout", layout},
        {"control", control.report()}, {"testFlashes", trials}, {"recovered", recovered},
        {"controlCoincidences", coincidences}, {"uncontaminatedTrials", trials.size() - coincidences}};
}

} // namespace

int runFlashBench(const QStringList& args)
{
    if (args.size() != 5)
    {
        QTextStream(stderr) << "Usage: SeleneWatchProbe flash-bench INPUT OUTPUT.json PLAN.json\n";
        return 2;
    }
    QFile config(args[4]);
    if (!config.open(QIODevice::ReadOnly)) throw std::runtime_error("Cannot open benchmark plan.");
    const auto plan = QJsonDocument::fromJson(config.readAll()).object();
    const double fps = plan["fallbackFps"].toDouble();
    if (!(fps > 0)) throw std::runtime_error("Expected a positive fallbackFps.");
    QFile input(args[2]);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!input.open(QIODevice::ReadOnly) || !hash.addData(&input)) throw std::runtime_error("Cannot hash recording.");
    input.close();
    std::string error;
    auto reader = openRecordingReader(std::filesystem::path(args[2].toStdWString()), fps, error);
    if (!reader) throw std::runtime_error(error);
    auto report = measure(*reader, plan);
    report["inputSha256"] = QString::fromLatin1(hash.result().toHex());
    const auto json = QJsonDocument(report).toJson();
    QFile output(args[3]);
    if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly) || output.write(json) != json.size() || !output.flush())
        throw std::runtime_error("Cannot write benchmark report. Supply a new file in an existing directory.");
    QTextStream(stdout) << args[3] << " recovered " << report["recovered"].toInt() << "/"
        << report["uncontaminatedTrials"].toInteger() << " (excluded " << report["controlCoincidences"].toInt()
        << " coincident) control candidates "
        << report["control"].toObject()["candidates"].toInteger() << '\n';
    return 0;
}
