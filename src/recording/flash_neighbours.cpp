#include "recording/flash_neighbours.h"

#include "core/frame_intensity.h"
#include "core/statistics.h"
#include "display/lunar_atlas.h"
#include "recording/spot_checks.h"

#include <QtCore/QJsonArray>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {
constexpr int kRadius = 13; // 17 px display plus a margin for registration and interpolation
constexpr int kSide = 2 * kRadius + 1;
constexpr int kReach = 75;
constexpr int kGuard = 6;
constexpr int kHalf = 3;
constexpr double kMaxShift = 4;
constexpr double kFwhm = 3; // Fixed trial width, not an estimate of the seeing.

// Small sensor-coordinate window. Photometric measurements use native
// samples; the aligned control background and displayed tiles are resampled.
struct Patch
{
    std::array<double, kSide * kSide> pixels{};
    double& at(int x, int y) { return pixels[(y + kRadius) * kSide + x + kRadius]; }
    double get(int x, int y) const { return pixels[(y + kRadius) * kSide + x + kRadius]; }

    double sample(double x, double y) const
    {
        const int u = static_cast<int>(std::floor(x)), v = static_cast<int>(std::floor(y));
        return std::lerp(std::lerp(get(u, v), get(u + 1, v), x - u),
                         std::lerp(get(u, v + 1), get(u + 1, v + 1), x - u), y - v);
    }
};

// A subpixel position relative to the logged peak, in native pixels.
struct Offset { double x = 0, y = 0; };

// Bilinear frame intensity in native ADU at a subpixel sensor position.
double frameAt(const Frame& frame, double x, double y)
{
    x = std::clamp(x, 0.0, static_cast<double>(frame.width - 1));
    y = std::clamp(y, 0.0, static_cast<double>(frame.height - 1));
    const int u = static_cast<int>(std::floor(x));
    const int v = static_cast<int>(std::floor(y));
    const int u1 = std::min(u + 1, frame.width - 1);
    const int v1 = std::min(v + 1, frame.height - 1);
    const double fx = x - u;
    const double fy = y - v;
    const double top = std::lerp(frameIntensity(frame, u, v), frameIntensity(frame, u1, v), fx);
    const double bottom = std::lerp(frameIntensity(frame, u, v1), frameIntensity(frame, u1, v1), fx);
    return std::lerp(top, bottom, fy);
}

// A patch sampled into the trigger frame's coordinates. shift is the frame
// shift returned by measureFrameShiftToReference(ref, frame): a feature at
// reference position p appears in this frame at p + shift.
Patch alignedPatch(const Frame& frame, int x, int y, Offset shift)
{
    Patch patch;
    for (int v = -kRadius; v <= kRadius; ++v)
        for (int u = -kRadius; u <= kRadius; ++u)
            patch.at(u, v) = frameAt(frame, x + u + shift.x, y + v + shift.y);
    return patch;
}

// Removes the aligned background and then the upper-median sky of the ring.
Patch subtractBackground(Patch patch, const Patch& background)
{
    std::vector<double> ring;
    ring.reserve(128);
    for (int v = -kRadius; v <= kRadius; ++v)
        for (int u = -kRadius; u <= kRadius; ++u)
        {
            const double value = patch.get(u, v) - background.get(u, v);
            patch.at(u, v) = value;
            const int r2 = u * u + v * v;
            if (r2 >= 49 && r2 <= 121) ring.push_back(value);
        }
    const double sky = upperMedian(ring);
    for (double& value : patch.pixels) value -= sky;
    return patch;
}

Patch alignedResidual(const Frame& frame, int x, int y, const Patch& background, Offset shift)
{
    return subtractBackground(alignedPatch(frame, x, y, shift), background);
}

// The fixed-sensor residual used by the photometric measurement, unchanged
// from Feature-81 so the stored sigma and support values keep their definition.
Patch residual(const Frame& frame, int x, int y, const Patch& background)
{
    Patch patch;
    std::vector<double> ring;
    ring.reserve(128);
    for (int v = -kRadius; v <= kRadius; ++v)
        for (int u = -kRadius; u <= kRadius; ++u)
        {
            const double value = frameIntensity(frame, x + u, y + v) - background.get(u, v);
            patch.at(u, v) = value;
            const int r2 = u * u + v * v;
            if (r2 >= 49 && r2 <= 121) ring.push_back(value);
        }
    const double sky = upperMedian(ring);
    for (double& value : patch.pixels) value -= sky;
    return patch;
}

Offset coreCentre(const Patch& patch, double floor)
{
    Offset sum;
    double weight = 0;
    for (int y = -3; y <= 3; ++y)
        for (int x = -3; x <= 3; ++x)
        {
            if (x * x + y * y > 10) continue;
            const double w = std::max(0., patch.get(x, y) - floor);
            weight += w;
            sum.x += x * w;
            sum.y += y * w;
        }
    return weight ? Offset{sum.x / weight, sum.y / weight} : Offset{};
}

// Least-squares peak amplitude in native ADU at a specified position.
// Never pick the brightest neighbour or recenter the fit on noise.
double amplitude(const Patch& patch, Offset p)
{
    double sum = 0, norm = 0;
    for (int y = -kRadius; y <= kRadius; ++y)
        for (int x = -kRadius; x <= kRadius; ++x)
        {
            const double r2 = (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y);
            if (r2 > 36) continue;
            const double w = std::exp((-4 * std::log(2.) / (kFwhm * kFwhm)) * r2);
            sum += w * patch.get(x, y);
            norm += w * w;
        }
    return sum / norm;
}

double spread(const std::vector<double>& values, double centre)
{
    std::vector<double> errors;
    for (double x : values) errors.push_back(std::abs(x - centre));
    const double mad = 1.4826 * upperMedian(errors);
    double sum = 0, sq = 0;
    for (double x : values)
    {
        const double clipped = std::clamp(x - centre, -4 * mad, 4 * mad);
        sum += clipped;
        sq += clipped * clipped;
    }
    const double n = static_cast<double>(values.size());
    return std::max(mad, std::sqrt(std::max(0., (sq - sum * sum / n) / (n - 1))));
}

QJsonArray tile(const Patch& patch, Offset shift)
{
    QJsonArray values;
    for (int y = -8; y <= 8; ++y)
        for (int x = -8; x <= 8; ++x)
            values.append(std::round(patch.sample(x + shift.x, y + shift.y) * 10) / 10);
    return values;
}

double quantileOfSorted(const std::vector<double>& sorted, double fraction)
{
    if (sorted.empty()) return 0.0;
    const double index = std::clamp(fraction, 0.0, 1.0) * static_cast<double>(sorted.size() - 1);
    const size_t low = static_cast<size_t>(std::floor(index));
    const size_t high = std::min(low + 1, sorted.size() - 1);
    return std::lerp(sorted[low], sorted[high], index - static_cast<double>(low));
}

QJsonObject unavailable(const QString& reason)
{
    return {{"support", "unavailable"}, {"reason", reason}};
}
} // namespace

QJsonObject flashNeighbours(const std::vector<FramePtr>& frames, const ClipTrigger& trigger)
try
{
    const auto at = std::find_if(frames.begin(), frames.end(), [&](const FramePtr& f) {
        return f && f->frameIndex == trigger.triggerFrameIndex;
    });
    if (at == frames.end() || !frameIsWhole(**at)) return unavailable("Missing or incomplete trigger frame.");
    const Frame& ref = **at;
    if (ref.bayer != BayerPattern::None || (ref.format != PixelFormat::Mono8 && ref.format != PixelFormat::Mono16))
        return unavailable("This measurement needs monochrome frames.");
    const int x = trigger.peakX, y = trigger.peakY;
    if (x < kRadius || y < kRadius || x >= ref.width - kRadius || y >= ref.height - kRadius)
        return unavailable("Too close to the sensor edge for a full background ring.");

    // Stop at the first discontinuity in each direction. Never average across a gap.
    std::vector<const Frame*> controls;
    for (int direction : {-1, 1})
    {
        auto it = at;
        int n = 0;
        for (; n < kReach; ++n)
        {
            if (direction < 0 ? it == frames.begin() : it + 1 == frames.end()) break;
            const auto next = it + direction;
            if (!*next || !sameFrameLayout(**next, ref)) break;
            const auto later = direction < 0 ? it : next;
            if ((*(later - 1))->frameIndex + 1 != (*later)->frameIndex) break;
            it = next;
            if (n >= kGuard) controls.push_back(it->get());
        }
        if (n < kHalf) return unavailable("Need three consecutive frames on both sides of the trigger.");
    }
    if (controls.size() < 24) return unavailable("Need at least 24 background frames outside the flash window.");

    // Photometric measurement: the fixed-sensor background and residuals keep
    // the Feature-81 definition and values.
    Patch background;
    std::vector<double> samples(controls.size());
    for (int v = -kRadius; v <= kRadius; ++v)
        for (int u = -kRadius; u <= kRadius; ++u)
        {
            for (size_t j = 0; j < controls.size(); ++j)
                samples[j] = frameIntensity(*controls[j], x + u, y + v);
            background.at(u, v) = upperMedian(samples);
        }
    const Patch peak = residual(ref, x, y, background);
    const Offset centre = coreCentre(peak, 2 * std::max(0.5, trigger.noiseFloor));
    std::vector<double> amplitudes;
    amplitudes.reserve(controls.size());
    for (const Frame* frame : controls)
        amplitudes.push_back(amplitude(residual(*frame, x, y, background), centre));
    auto sorted = amplitudes;
    const double baseline = upperMedian(sorted);
    const double noise = spread(amplitudes, baseline);
    if (noise < 0.1) return unavailable("No reliable variation in the background samples.");

    std::array<Offset, 7> shifts{};
    bool aligned = true;
    for (int d = -kHalf; d <= kHalf; ++d)
    {
        Offset& shift = shifts[d + kHalf];
        double response = 0;
        if (!measureFrameShiftToReference(ref, **(at + d), shift.x, shift.y, response)
            || std::hypot(shift.x, shift.y) > kMaxShift)
        {
            aligned = false;
            shifts.fill({});
            break;
        }
    }

    // Display rows: align the control frames and the seven sequence frames to
    // the trigger frame before removing the background. The background count,
    // noise and support above stay unchanged; these aligned tiles and the raw
    // aligned surface tiles make the same lunar place look consistent.
    std::vector<Offset> controlShifts;
    std::vector<Patch> controlPatches;
    Patch alignedBackground;
    if (aligned)
    {
        controlShifts.resize(controls.size());
        controlPatches.resize(controls.size());
        for (size_t j = 0; j < controls.size(); ++j)
        {
            double response = 0;
            if (!measureFrameShiftToReference(ref, *controls[j], controlShifts[j].x, controlShifts[j].y, response)
                || std::hypot(controlShifts[j].x, controlShifts[j].y) > kMaxShift)
                controlShifts[j] = {};
            controlPatches[j] = alignedPatch(*controls[j], x, y, controlShifts[j]);
        }
        for (int v = -kRadius; v <= kRadius; ++v)
            for (int u = -kRadius; u <= kRadius; ++u)
            {
                for (size_t j = 0; j < controlPatches.size(); ++j)
                    samples[j] = controlPatches[j].get(u, v);
                alignedBackground.at(u, v) = upperMedian(samples);
            }
    }

    QJsonArray sequence;
    QJsonArray surface;
    std::array<double, 7> z{};
    std::array<Patch, 2> stacks{};
    std::vector<double> quietSurface;
    quietSurface.reserve(6 * 17 * 17);
    for (int d = -kHalf; d <= kHalf; ++d)
    {
        const Frame& frame = **(at + d);
        const Offset shift = shifts[d + kHalf];
        const Patch sensorPatch = d == 0 ? peak : residual(frame, x, y, background);
        const double value = amplitude(sensorPatch, {centre.x + shift.x, centre.y + shift.y}) - baseline;
        z[d + kHalf] = value / noise;
        const Patch displayResidual = aligned
            ? alignedResidual(frame, x, y, alignedBackground, shift)
            : sensorPatch;
        const Patch surfacePatch = alignedPatch(frame, x, y, shift);
        sequence.append(QJsonObject{{"frame", QString::number(frame.frameIndex)}, {"adu", value},
            {"sigma", value / noise}, {"dx", shift.x}, {"dy", shift.y}, {"tile", tile(displayResidual, {})}});
        surface.append(tile(surfacePatch, {}));
        for (int v = -8; v <= 8; ++v)
            for (int u = -8; u <= 8; ++u)
            {
                if (d != 0)
                    quietSurface.push_back(std::round(surfacePatch.get(u, v) * 10) / 10);
                if (d == 0 || !aligned) continue;
                stacks[d > 0 ? 1 : 0].at(u, v) += displayResidual.get(u, v) / kHalf;
            }
    }
    std::sort(quietSurface.begin(), quietSurface.end());
    double surfaceLow = quantileOfSorted(quietSurface, 0.005);
    double surfaceHigh = quantileOfSorted(quietSurface, 0.995);
    if (!(surfaceHigh > surfaceLow))
    {
        surfaceLow = quietSurface.empty() ? 0.0 : quietSurface.front();
        surfaceHigh = (quietSurface.empty() ? 1.0 : quietSurface.back() + 1.0);
        if (!(surfaceHigh > surfaceLow)) surfaceHigh = surfaceLow + 1.0;
    }
    const double surfacePad = (surfaceHigh - surfaceLow) * 0.05;
    surfaceLow -= surfacePad;
    surfaceHigh += surfacePad;

    const double adjacent = std::max(z[2], z[4]);
    const bool bump = z[2] > z[1] && z[1] > 0 && z[4] > z[5] && z[5] > 0;
    const bool fading = z[4] > z[5] && z[5] > z[6] && z[6] > 0;
    const auto exceed = std::count_if(amplitudes.begin(), amplitudes.end(),
        [&](double v) { return (v - baseline) / noise >= adjacent; });
    // Show one ordinary sample and the strongest fluctuation at the same
    // detector location. Neither sample contributes to a displayed stack.
    QJsonArray examples;
    for (double value : {baseline, *std::max_element(amplitudes.begin(), amplitudes.end())})
    {
        const auto i = std::find(amplitudes.begin(), amplitudes.end(), value) - amplitudes.begin();
        const size_t j = static_cast<size_t>(i);
        const Frame& frame = *controls[j];
        const Patch displayResidual = aligned
            ? alignedResidual(frame, x, y, alignedBackground, controlShifts[j])
            : residual(frame, x, y, background);
        examples.append(QJsonObject{{"frame", QString::number(frame.frameIndex)},
            {"sigma", (value - baseline) / noise}, {"tile", tile(displayResidual, {})}});
    }
    QJsonObject result{{"aligned", aligned}, {"sequence", sequence}, {"surface", surface},
        {"surfaceLow", surfaceLow}, {"surfaceHigh", surfaceHigh}, {"noise", noise},
        {"examples", examples}, {"cx", centre.x}, {"cy", centre.y}, {"width", kFwhm},
        {"bump", bump}, {"fading", fading},
        {"controls", static_cast<int>(controls.size())}, {"exceed", static_cast<int>(exceed)},
        {"support", !aligned ? "unregistered" : adjacent >= 4 ? "bright" : adjacent >= 2 ? "weak" : "low"}};
    if (aligned)
    {
        result["before"] = tile(stacks[0], {});
        result["after"] = tile(stacks[1], {});
    }
    return result;
}
catch (const std::exception&)
{
    return unavailable("The neighbouring frames could not be measured.");
}
