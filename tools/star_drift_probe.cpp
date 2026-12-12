#include "tools/star_drift_probe.h"

#include "detection/flash_detector.h"
#include "detection/target_defaults.h"
#include "recording/recording_reader.h"
#include "session/star_drift_tracker.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {

// Candidates before this are the detector's start-up, not counted.
constexpr double kStartupSeconds = 5.0;
// The synthetic sky: common and single seeing wobble in pixels, and the turn
// of the field in radians per second (an alt-azimuth tripod at mid altitude).
constexpr double kWobble = 0.3;
constexpr double kStarWobble = 0.1;
constexpr double kRotation = 1e-4;
// Three trails, 20 pixels a frame for 3 frames, starting at these seconds.
constexpr std::array<double, 3> kTrailSeconds{10, 25, 40};
constexpr int kTrailFrames = 3;
constexpr double kTrailLight = 30;

// The share of white light a pixel of the colour mosaic records.
double filterGain(BayerPattern pattern, int x, int y)
{
    constexpr const char* layouts[] = {"", "RGGB", "GRBG", "GBRG", "BGGR"};
    if (pattern == BayerPattern::None) return 1.0;
    const char colour = layouts[static_cast<int>(pattern)][(y % 2) * 2 + x % 2];
    return colour == 'R' ? 0.6 : colour == 'B' ? 0.75 : 1.0;
}

// Adds light, in 8-bit units, to one pixel of a Mono8 or Mono16 frame.
void addLight(Frame& frame, int x, int y, double light)
{
    if (x < 0 || y < 0 || x >= frame.width || y >= frame.height) return;
    light *= filterGain(frame.bayer, x, y);
    const size_t i = static_cast<size_t>(y) * frame.width + x;
    if (frame.format == PixelFormat::Mono8)
    {
        frame.data[i] = static_cast<uint8_t>(std::clamp(std::lround(frame.data[i] + light), 0L, 255L));
        return;
    }
    uint16_t word = 0;
    std::memcpy(&word, frame.data.data() + 2 * i, 2);
    const int shift = frame.alignment == BitAlignment::High ? 16 - frame.significantBits : 0;
    const long highest = (1L << frame.significantBits) - 1;
    const long value = (word >> shift) + std::lround(light * std::ldexp(1.0, frame.significantBits - 8));
    word = static_cast<uint16_t>(std::clamp(value, 0L, highest) << shift);
    std::memcpy(frame.data.data() + 2 * i, &word, 2);
}

// The synthetic field. A star at sky position s appears at
// c + R(kRotation t)(s - c) + d(t), with d carrying the drift through the
// turn so that the sky at the frame centre c moves at the drift speed.
struct Sky
{
    double drift{0};
    int width{0}, height{0};

    [[nodiscard]] double dx(double t) const { return drift * t + kWobble * std::sin(11 * t); }
    [[nodiscard]] double dy(double t) const { return 0.19 * drift * t + kWobble * std::cos(9 * t); }

    void draw(Frame& frame, double t) const
    {
        const double cx = width / 2.0, cy = height / 2.0;
        const double turn = kRotation * t, c = std::cos(turn), s = std::sin(turn);
        const double vx = drift, vy = 0.19 * drift;
        const double along = std::sin(turn) / kRotation, across = (1 - std::cos(turn)) / kRotation;
        const double ix = along * vx + across * vy, iy = -across * vx + along * vy;
        const double shiftX = c * ix - s * iy + dx(t) - vx * t, shiftY = s * ix + c * iy + dy(t) - vy * t;
        // The sky position now at the centre, and the lattice cells around it.
        const double skyX = cx - c * shiftX - s * shiftY, skyY = cy + s * shiftX - c * shiftY;
        const double reach = std::hypot(width, height) / 2 + 20;
        constexpr double spacingX = 97, spacingY = 71;
        for (int row = static_cast<int>(std::floor((skyY - reach) / spacingY)) - 1; row * spacingY < skyY + reach; ++row)
            for (int column = static_cast<int>(std::floor((skyX - reach - 13 * row) / spacingX)) - 1;
                 column * spacingX + 13 * row < skyX + reach; ++column)
            {
                const double phase = 3.7 * row + 8.1 * column;
                const double sx = column * spacingX + 13 * row - cx, sy = row * spacingY + 7 * (((column % 5) + 5) % 5) - cy;
                const double x = cx + c * sx - s * sy + shiftX + kStarWobble * std::sin(17 * t + phase);
                const double y = cy + s * sx + c * sy + shiftY + kStarWobble * std::cos(15 * t + phase);
                if (x < -8 || y < -8 || x > width + 8 || y > height + 8) continue;
                const double peak = 40 + 110 * (0.5 + 0.5 * std::cos(1.3 * phase));
                const double spread = 1.4 + 0.2 * std::sin(8 * t + phase);
                for (int py = static_cast<int>(y) - 6; py <= static_cast<int>(y) + 6; ++py)
                    for (int px = static_cast<int>(x) - 6; px <= static_cast<int>(x) + 6; ++px)
                        addLight(frame, px, py, peak * std::exp(-((px - x) * (px - x) + (py - y) * (py - y)) / (2 * spread * spread)));
            }
    }
};

// The same three-pixel-wide segment is used for painting and scoring each step.
struct Trail
{
    int first{-1};
    int left{0}, top{0};

    bool matches(const DetectionSummary& candidate, int position) const
    {
        const int step = position - first;
        if (first < 0 || step < 0 || step >= kTrailFrames || candidate.change != ChangeKind::Rise)
            return false;
        const int row = candidate.peakY - top;
        const int column = candidate.peakX - left - 20 * step - row;
        return row >= 0 && row < 16 && column >= 0 && column < 3;
    }
};

void drawTrail(Frame& frame, const Trail& trail, int step)
{
    for (int k = 0; k < 16; ++k)
        for (int w = 0; w < 3; ++w)
            addLight(frame, trail.left + 20 * step + k + w, trail.top + k, kTrailLight);
}

// One detector's count over the replay.
struct Count
{
    int falseCandidates{0};
    int searched{}, limited{};
    double detectorMs{};
    std::vector<bool> trails = std::vector<bool>(kTrailSeconds.size(), false);
    int locked{0};
};

} // namespace

int runStarDriftProbe(const QStringList& args)
{
    const bool slow = args.last() == "--slow";
    const auto positional = args.size() - (slow ? 1 : 0);
    if (positional < 4 || positional > 6)
        throw std::invalid_argument("usage: SeleneWatchProbe star-drift INPUT OUTPUT.json [STARS_DRIFT [FRAME_LIMIT]] [--slow]");
    const bool stars = positional >= 5;
    const double drift = stars ? args[4].toDouble() : 0;
    std::string error;
    auto reader = openRecordingReader(std::filesystem::path(args[2].toStdWString()), 30, error);
    if (!reader) throw std::runtime_error(error);
    const int count = positional == 6 ? std::min(reader->frameCount(), args[5].toInt()) : reader->frameCount();
    if (count < 2) throw std::runtime_error("the recording needs at least two frames");
    QFile report(args[3]);
    if (!report.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        throw std::runtime_error("cannot create a new output file: " + args[3].toStdString());

    const auto start = reader->frameTime(0);
    const auto secondsAt = [&](int i) { return std::chrono::duration<double>(reader->frameTime(i) - start).count(); };
    auto frame = std::make_shared<Frame>();
    frame->data.resize(reader->frameBytes());
    if (!reader->readFrame(0, *frame, error)) throw std::runtime_error(error);
    if (frame->format == PixelFormat::RGB888 && stars) throw std::runtime_error("synthetic stars need a mono or raw colour recording");
    const Sky sky{drift, frame->width, frame->height};

    std::vector<Trail> trails;
    for (size_t k = 0; k < kTrailSeconds.size(); ++k)
    {
        Trail trail;
        for (int i = 0; i < count; ++i)
            if (secondsAt(i) >= kTrailSeconds[k] + (slow ? 10 : 0)) { trail.first = i; break; }
        if (trail.first < 0 || trail.first + kTrailFrames > count || !stars) trail.first = -1;
        trail.left = frame->width / 4 + static_cast<int>(k) * frame->width / 6;
        trail.top = frame->height / 4 + static_cast<int>(k) * frame->height / 6;
        trails.push_back(trail);
    }

    DetectionSettings settings = defaultDetectionSettings(slow ? Watch::SkySlow : Watch::Sky);
    FlashDetector ordinary(settings);
    settings.compensateStarDrift = true;
    FlashDetector compensated(settings);
    ordinary.setWarmupEnabled(true);
    compensated.setWarmupEnabled(true);
    StarDriftTracker tracker;
    Count before, after;
    double movedX = 0, movedY = 0, speedSum = 0, trackerMs = 0;
    std::array<double, 2> errorSum{}, errorSquares{};
    int errorFrames = 0;

    QTextStream console(stdout);
    for (int i = 0; i < count; ++i)
    {
        if (!reader->readFrame(i, *frame, error)) throw std::runtime_error(error);
        frame->frameIndex = reader->frameNumber(i);
        frame->timestamp = reader->frameTime(i);
        const double t = secondsAt(i);
        if (stars)
        {
            sky.draw(*frame, t);
            for (const Trail& trail : trails)
                if (trail.first >= 0 && i >= trail.first && i < trail.first + kTrailFrames) drawTrail(*frame, trail, i - trail.first);
        }
        const auto step = tracker.step(*frame, settings.mask);
        trackerMs += step.shift.estimatorMs;
        if (step.resetDetector) compensated.reset(false);
        if (step.recenterStepX || step.recenterStepY)
        {
            movedX += step.recenterStepX; movedY += step.recenterStepY;
            compensated.recenterReference(step.recenterStepX, step.recenterStepY, *frame, step.shift);
        }
        if (step.shift.state == StabilizationState::Locked)
        {
            ++after.locked;
            speedSum += step.shift.driftSpeed;
            const std::array<double, 2> e{step.shift.dx + movedX - sky.dx(t), step.shift.dy + movedY - sky.dy(t)};
            for (size_t axis = 0; axis < 2; ++axis) { errorSum[axis] += e[axis]; errorSquares[axis] += e[axis] * e[axis]; }
            ++errorFrames;
        }
        const auto score = [&](FlashDetector& detector, const FrameShift& shift, Count& tally) {
            const auto begin = std::chrono::steady_clock::now();
            detector.analyze(*frame, {}, shift);
            detector.updateReference(*frame);
            tally.detectorMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
            tally.searched += detector.summary().ready && !detector.summary().patchSearchLimited;
            tally.limited += detector.summary().patchSearchLimited;
            for (const auto& candidate : detector.candidates())
            {
                bool trail = false;
                for (size_t k = 0; k < trails.size(); ++k)
                    if (trails[k].matches(candidate, i))
                        trail = tally.trails[k] = true;
                if (!trail && t >= kStartupSeconds) ++tally.falseCandidates;
            }
        };
        score(ordinary, {}, before);
        score(compensated, step.shift, after);
        if (i % 100 == 0) console << "frame " << i << " of " << count << "\n" << Qt::flush;
    }

    double variance = 0;
    for (size_t axis = 0; axis < 2 && errorFrames; ++axis)
    {
        const double mean = errorSum[axis] / errorFrames;
        variance += std::max(0.0, errorSquares[axis] / errorFrames - mean * mean);
    }
    const auto found = [](const Count& tally) { return static_cast<int>(std::count(tally.trails.begin(), tally.trails.end(), true)); };
    const int placed = static_cast<int>(std::count_if(trails.begin(), trails.end(), [](const Trail& trail) { return trail.first >= 0; }));
    const double seconds = secondsAt(count - 1);
    QJsonObject root{
        {"purpose", "Feature-54 replay; with stars, synthetic stars and trails are TEST data on the recording"},
        {"file", args[2]}, {"frames", count}, {"seconds", seconds},
        {"width", frame->width}, {"height", frame->height}, {"format", pixelFormatName(frame->format)},
        {"bayer", frame->bayer != BayerPattern::None}, {"syntheticStars", stars}, {"starDriftPxPerS", drift},
        {"trailsPlaced", placed}, {"slow", slow},
        {"off", QJsonObject{{"falseCandidates", before.falseCandidates}, {"trailsFound", found(before)},
            {"searchedFrames", before.searched}, {"limitedFrames", before.limited}, {"detectorMsPerFrame", before.detectorMs / count}}},
        {"on", QJsonObject{{"falseCandidates", after.falseCandidates}, {"trailsFound", found(after)},
            {"searchedFrames", after.searched}, {"limitedFrames", after.limited}, {"detectorMsPerFrame", after.detectorMs / count},
            {"lockedFrames", after.locked}, {"meanReportedSpeedPxPerS", after.locked ? speedSum / after.locked : 0.0},
            {"trackerMsPerFrame", trackerMs / count}}},
    };
    if (stars) root["registrationSpreadPx"] = std::sqrt(variance);
    report.write(QJsonDocument(root).toJson());
    console << QString("\n%1 frames over %2 s, %3x%4 %5%6\n").arg(count).arg(seconds, 0, 'f', 1).arg(frame->width)
        .arg(frame->height).arg(pixelFormatName(frame->format)).arg(frame->bayer != BayerPattern::None ? " raw colour" : "");
    console << QString("off: %1 false candidates after %2 s, trails %3 of %4\n")
        .arg(before.falseCandidates).arg(kStartupSeconds).arg(found(before)).arg(placed);
    console << QString("on:  %1 false candidates, trails %2 of %3, locked %4 of %5 frames, speed %6 px/s, tracker %7 ms/frame")
        .arg(after.falseCandidates).arg(found(after)).arg(placed).arg(after.locked).arg(count)
        .arg(after.locked ? speedSum / after.locked : 0.0, 0, 'f', 2).arg(trackerMs / count, 0, 'f', 2);
    if (stars) console << QString(", registration spread %1 px (true speed %2 px/s)")
        .arg(std::sqrt(variance), 0, 'f', 3).arg(std::hypot(drift, 0.19 * drift), 0, 'f', 2);
    console << "\n";
    return 0;
}
