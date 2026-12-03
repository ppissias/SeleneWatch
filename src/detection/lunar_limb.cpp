#include "detection/lunar_limb.h"

#include "core/frame_intensity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

namespace {

struct Point
{
    double x{}, y{};
    Point operator+(Point p) const { return {x + p.x, y + p.y}; }
    Point operator-(Point p) const { return {x - p.x, y - p.y}; }
    Point operator*(double k) const { return {x * k, y * k}; }
    double dot(Point p) const { return x * p.x + y * p.y; }
};

struct Arc
{
    Point origin, tangent, inward;
    double contrast{};
};

constexpr double missing = std::numeric_limits<double>::quiet_NaN();
constexpr int extent = 54;
using Profile = std::array<double, 2 * extent + 1>;
using Curve = std::array<double, 3>;

double quantile(std::vector<double> values, double fraction)
{
    const auto at = values.begin() + static_cast<ptrdiff_t>(fraction * (values.size() - 1));
    std::nth_element(values.begin(), at, values.end());
    return *at;
}

double sample(const Frame& frame, Point p)
{
    if (p.x < 0 || p.y < 0 || p.x > frame.width - 1 || p.y > frame.height - 1) return missing;
    const int x = static_cast<int>(p.x), y = static_cast<int>(p.y);
    const int x1 = std::min(x + 1, frame.width - 1), y1 = std::min(y + 1, frame.height - 1);
    return std::lerp(std::lerp(frameIntensity(frame, x, y), frameIntensity(frame, x1, y), p.x - x),
        std::lerp(frameIntensity(frame, x, y1), frameIntensity(frame, x1, y1), p.x - x), p.y - y);
}

double sample(const Frame& frame, const Arc& arc, double t, double z)
{
    return sample(frame, arc.origin + arc.tangent * t + arc.inward * z);
}

std::optional<Arc> findArc(const Frame& frame, Point peak)
{
    constexpr int radius = 66;
    const int x0 = std::max(0, static_cast<int>(peak.x) - radius);
    const int y0 = std::max(0, static_cast<int>(peak.y) - radius);
    const int width = std::min(frame.width, static_cast<int>(peak.x) + radius + 1) - x0;
    const int height = std::min(frame.height, static_cast<int>(peak.y) + radius + 1) - y0;
    if (width < 18 || height < 18) return {};
    const size_t size = static_cast<size_t>(width) * height;
    const auto index = [width](int x, int y) { return static_cast<size_t>(y) * width + x; };
    constexpr std::array<double, 5> weights{0.092, 0.241, 0.334, 0.241, 0.092};
    std::vector<double> horizontal(size), smooth(size);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (int k = -2; k <= 2; ++k)
                horizontal[index(x, y)] += weights[k + 2] * frameIntensity(frame, x0 + std::clamp(x + k, 0, width - 1), y0 + y);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (int k = -2; k <= 2; ++k)
                smooth[index(x, y)] += weights[k + 2] * horizontal[index(x, std::clamp(y + k, 0, height - 1))];
    const double lo = quantile(smooth, 0.15), span = quantile(smooth, 0.85) - lo;
    if (span <= std::max(8.0, 3 * lo)) return {};

    // Trace bright-to-dark boundaries, leaving the crop's artificial sides out.
    const double level = lo + 0.45 * span;
    std::vector<uint8_t> boundary(size);
    for (int y = 1; y < height - 1; ++y)
        for (int x = 1; x < width - 1; ++x)
            if (smooth[index(x, y)] > level && (smooth[index(x - 1, y)] <= level || smooth[index(x + 1, y)] <= level
                || smooth[index(x, y - 1)] <= level || smooth[index(x, y + 1)] <= level))
                boundary[index(x, y)] = 1;

    std::optional<Arc> best;
    double bestDistance = 24 * 24;
    std::vector<size_t> pending;
    std::vector<Point> local;
    for (size_t seed = 0; seed < boundary.size(); ++seed)
    {
        if (!boundary[seed]) continue;
        pending.assign(1, seed);
        boundary[seed] = 0;
        local.clear();
        double nearest = bestDistance;
        Point sum;
        for (size_t item = 0; item < pending.size(); ++item)
        {
            const int x = static_cast<int>(pending[item] % width), y = static_cast<int>(pending[item] / width);
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i)
                    if (const size_t at = index(x + i, y + j); boundary[at])
                    {
                        boundary[at] = 0;
                        pending.push_back(at);
                    }
            if (x <= 3 || y <= 3 || x >= width - 4 || y >= height - 4) continue;
            const Point p{static_cast<double>(x + x0), static_cast<double>(y + y0)};
            const Point offset = p - peak;
            const double distance = offset.dot(offset);
            nearest = std::min(nearest, distance);
            if (distance < 51 * 51) { local.push_back(p); sum = sum + p; }
        }
        if (local.size() < 46 || nearest >= bestDistance) continue;
        const Point centre = sum * (1.0 / local.size());
        double xx = 0, xy = 0, yy = 0;
        for (const Point p : local)
        {
            const Point d = p - centre;
            xx += d.x * d.x; xy += d.x * d.y; yy += d.y * d.y;
        }
        const double axis = std::hypot(xx - yy, 2 * xy);
        if (xx + yy - axis > 0.18 * 0.18 * (xx + yy + axis)) continue;
        const double angle = 0.5 * std::atan2(2 * xy, xx - yy);
        const Point tangent{std::cos(angle), std::sin(angle)};
        Arc arc{centre, tangent, {-tangent.y, tangent.x}};
        std::vector<double> a, b;
        for (int t = -35; t <= 35; t += 4)
        {
            const double near = sample(frame, arc, t, 14), far = sample(frame, arc, t, -14);
            if (std::isfinite(near) && std::isfinite(far)) { a.push_back(near); b.push_back(far); }
        }
        if (a.size() < 10) continue;
        if (quantile(a, 0.5) < quantile(b, 0.5)) { a.swap(b); arc.inward = arc.inward * -1; }
        const double sky = quantile(b, 0.5);
        arc.contrast = quantile(a, 0.5) - sky;
        if (arc.contrast < 0.65 * span || sky > lo + 0.13 * span
            || quantile(b, 0.90) - quantile(b, 0.10) > 0.10 * arc.contrast) continue;
        bestDistance = nearest;
        best = arc;
    }
    return best;
}

Profile edgePositions(const Frame& frame, const Arc& arc)
{
    Profile result;
    result.fill(missing);
    constexpr int samples = 105; // -26 to +26 pixels, in half-pixel steps.
    constexpr std::array<double, 5> weights{0.030, 0.235, 0.470, 0.235, 0.030};
    for (int t = -extent; t <= extent; ++t)
    {
        if (!std::isfinite(sample(frame, arc, t, -26)) || !std::isfinite(sample(frame, arc, t, 26))) continue;
        std::array<double, samples> values{}, smooth{};
        for (int i = 0; i < samples; ++i) values[i] = sample(frame, arc, t, -26 + 0.5 * i);
        const double sky = quantile(std::vector<double>(values.begin(), values.begin() + 9), 0.5);
        const double disk = quantile(std::vector<double>(values.end() - 9, values.end()), 0.5);
        if (disk - sky <= 8) continue;
        const double middle = (sky + disk) / 2;
        int at = 8;
        for (int i = 7; i <= samples - 8; ++i)
        {
            for (int k = -2; k <= 2; ++k) smooth[i] += weights[k + 2] * values[i + k];
            if (i >= 8 && i < samples - 8 && std::abs(smooth[i] - middle) < std::abs(smooth[at] - middle)) at = i;
        }
        const double slope = smooth[at + 1] - smooth[at - 1];
        if (slope > (disk - sky) / 18)
            result[t + extent] = -26 + 0.5 * at - (smooth[at] - middle) / slope;
    }
    return result;
}

double at(const Curve& curve, double t)
{
    t /= extent;
    return curve[0] + t * (curve[1] + t * curve[2]);
}

std::optional<Curve> fit(const Profile& edge, double low, double high)
{
    std::vector<int> points;
    for (int t = -extent; t <= extent; ++t)
        if ((t < low || t > high) && std::isfinite(edge[t + extent])) points.push_back(t);
    if (points.size() < 12 || std::count_if(points.begin(), points.end(), [](int t) { return t < 0; }) < 4
        || std::count_if(points.begin(), points.end(), [](int t) { return t > 0; }) < 4) return {};
    Curve curve{};
    for (int round = 0; round < 3; ++round)
    {
        // A three-parameter normal equation in a coordinate scaled to [-1, 1].
        double m[3][4]{};
        for (int t : points)
        {
            const double u = static_cast<double>(t) / extent;
            const Curve basis{1, u, u * u};
            for (int i = 0; i < 3; ++i)
            {
                for (int j = 0; j < 3; ++j) m[i][j] += basis[i] * basis[j];
                m[i][3] += basis[i] * edge[t + extent];
            }
        }
        for (int i = 0; i < 3; ++i)
        {
            const double pivot = m[i][i];
            if (std::abs(pivot) < 1e-8) return {};
            for (int j = i; j <= 3; ++j) m[i][j] /= pivot;
            for (int k = 0; k < 3; ++k)
            {
                if (k == i) continue;
                const double factor = m[k][i];
                for (int j = i; j <= 3; ++j) m[k][j] -= factor * m[i][j];
            }
        }
        for (int i = 0; i < 3; ++i) curve[i] = m[i][3];
        std::vector<double> errors;
        for (int t : points) errors.push_back(std::abs(edge[t + extent] - at(curve, t)));
        const double limit = std::max(0.8, 2.7 * 1.4826 * quantile(std::move(errors), 0.5));
        std::erase_if(points, [&](int t) { return std::abs(edge[t + extent] - at(curve, t)) >= limit; });
        if (points.size() < 10) return {};
    }
    return curve;
}

} // namespace

bool followsLunarLimb(const Frame& previous, const Frame& current, const DetectionSummary& patch)
{
    // Leave large patches and frames without comparable adjacent samples alone.
    if (patch.boxWidth > 72 || patch.boxHeight > 72 || previous.frameIndex + 1 != current.frameIndex
        || previous.width != current.width || previous.height != current.height || previous.format != current.format
        || previous.alignment != current.alignment || previous.significantBits != current.significantBits
        || previous.bayer != current.bayer || previous.data.size() != current.data.size()) return false;
    const Point peak{static_cast<double>(patch.peakX), static_cast<double>(patch.peakY)};
    const auto arc = findArc(current, peak);
    if (!arc) return false;
    const double tPeak = (peak - arc->origin).dot(arc->tangent);
    double low = extent, high = -extent;
    for (const int x : {patch.boxX, patch.boxX + patch.boxWidth - 1})
        for (const int y : {patch.boxY, patch.boxY + patch.boxHeight - 1})
        {
            const double t = (Point{static_cast<double>(x), static_cast<double>(y)} - arc->origin).dot(arc->tangent);
            low = std::min(low, t - 5);
            high = std::max(high, t + 5);
        }
    const Profile now = edgePositions(current, *arc);
    const auto currentFit = fit(now, low, high);
    if (!currentFit || std::abs((peak - arc->origin).dot(arc->inward) - at(*currentFit, tPeak)) > 10) return false;
    const Profile before = edgePositions(previous, *arc);
    const auto previousFit = fit(before, low, high);
    if (!previousFit) return false;
    const auto retreat = [&](double t) { return at(*currentFit, t) - at(*previousFit, t); };
    if (retreat(tPeak) <= 0.2 || retreat(tPeak) > 10) return false;
    std::vector<double> errors;
    std::vector<int> flanks;
    for (int t = -extent; t <= extent; ++t)
        if ((t < low || t > high) && std::abs(t - tPeak) < 48
            && std::isfinite(now[t + extent]) && std::isfinite(before[t + extent]))
        {
            errors.push_back(std::abs(now[t + extent] - before[t + extent] - retreat(t)));
            flanks.push_back(t);
        }
    if (flanks.size() < 12 || quantile(std::move(errors), 0.5) > 1.3) return false;

    double rawFall = 0, alignedFall = 0;
    std::vector<double> deficits, samples;
    const int stride = std::max(1, std::max(patch.boxWidth, patch.boxHeight) / 24);
    for (int y = patch.boxY; y < patch.boxY + patch.boxHeight; y += stride)
        for (int x = patch.boxX; x < patch.boxX + patch.boxWidth; x += stride)
        {
            const Point offset = Point{static_cast<double>(x), static_cast<double>(y)} - arc->origin;
            const double t = offset.dot(arc->tangent), z = offset.dot(arc->inward);
            const double raw = sample(previous, *arc, t, z);
            const double aligned = sample(previous, *arc, t, z - retreat(t));
            if (!std::isfinite(raw) || !std::isfinite(aligned)) return false;
            const double value = frameIntensity(current, x, y);
            rawFall += std::max(0.0, raw - value);
            alignedFall += std::max(0.0, aligned - value);
            samples.clear();
            for (int flank : flanks)
            {
                const double v = sample(current, *arc, flank, z - at(*currentFit, t) + at(*currentFit, flank));
                if (std::isfinite(v)) samples.push_back(v);
            }
            if (samples.size() < 10) return false;
            deficits.push_back(std::max(0.0, quantile(samples, 0.5) - value));
        }
    return !deficits.empty() && rawFall > 0.018 * arc->contrast * deficits.size()
        && alignedFall < 0.65 * rawFall && quantile(std::move(deficits), 0.9) < 0.14 * arc->contrast;
}
