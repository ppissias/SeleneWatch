#include "sky/point_spread.h"

#include "core/frame_intensity.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double kFwhmPerSigma = 2.3548200450309493;
constexpr double kMinSigma = 0.25, kMaxSigma = 8;

bool isMono(const Frame& frame)
{
    return (frame.format == PixelFormat::Mono8 || frame.format == PixelFormat::Mono16)
        && frame.bayer == BayerPattern::None && frame.width > 0 && frame.height > 0;
}

double fullScale(const Frame& frame)
{
    return frame.format == PixelFormat::Mono8 ? 255.0 : std::ldexp(1.0, std::clamp(frame.significantBits, 8, 16)) - 1;
}

double quantile(std::vector<double> values, double q)
{
    if (values.empty()) return 0;
    const auto at = static_cast<size_t>(std::clamp(q, 0.0, 1.0) * static_cast<double>(values.size() - 1));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(at), values.end());
    return values[at];
}

// Pixel-to-pixel noise from horizontal neighbours, robust to edges.
double neighbourNoise(const Frame& frame, const QRect& r)
{
    std::vector<double> d;
    const int step = std::max(1, static_cast<int>(std::sqrt(static_cast<double>(r.width()) * r.height() / 40000.0)));
    for (int y = r.top(); y <= r.bottom(); y += step)
        for (int x = r.left(); x < r.right(); x += step)
            d.push_back(std::abs(frameIntensity(frame, x + 1, y) - frameIntensity(frame, x, y)));
    return std::max(0.5, 1.4826 * quantile(d, 0.5) / std::sqrt(2.0));
}

struct Sample
{
    double d, v;
};

// Fits v = a + b * F((d - d0) / s) over d0 and s, by grids, fine after
// coarse. Returns the s with the smallest residual, b > 0.
struct StepFit
{
    double s{0}, d0{0}, a{0}, b{0}, rms{0};
};

template <typename Model>
std::optional<StepFit> fitByGrid(const std::vector<Sample>& samples, double d0Span, Model model)
{
    if (samples.size() < 20) return std::nullopt;
    double sv = 0, svv = 0;
    for (const auto& p : samples) { sv += p.v; svv += p.v * p.v; }
    const double n = static_cast<double>(samples.size());
    std::optional<StepFit> best;
    double bestSse = 0;
    const auto tryOne = [&](double s, double d0) {
        double sx = 0, sxx = 0, sxv = 0;
        for (const auto& p : samples)
        {
            const double x = model(p.d - d0, s);
            sx += x; sxx += x * x; sxv += x * p.v;
        }
        const double vx = sxx - sx * sx / n, cxv = sxv - sx * sv / n;
        if (vx <= 1e-12) return;
        const double b = cxv / vx;
        if (b <= 0) return;
        const double sse = (svv - sv * sv / n) - b * cxv;
        if (!best || sse < bestSse)
        {
            bestSse = sse;
            best = StepFit{s, d0, (sv - b * sx) / n, b, 0};
        }
    };
    for (int i = 0; i < 24; ++i)
        for (double d0 = -d0Span; d0 <= d0Span + 1e-9; d0 += 0.25)
            tryOne(kMinSigma * std::pow(kMaxSigma / kMinSigma, i / 23.0), d0);
    if (!best) return std::nullopt;
    const double s0 = best->s, c0 = best->d0;
    for (int i = -6; i <= 6; ++i)
        for (int j = -5; j <= 5; ++j)
            tryOne(std::clamp(s0 * std::pow(1.16, i / 6.0), kMinSigma, kMaxSigma), c0 + 0.05 * j);
    best->rms = std::sqrt(std::max(0.0, bestSse) / n);
    return best;
}

double stepModel(double d, double s) { return 0.5 * (1 + std::erf(d / (s * std::sqrt(2.0)))); }

} // namespace

FrameWidth measureLimbWidth(const Frame& frame, const QRect& region)
{
    FrameWidth result;
    if (!isMono(frame)) { result.problem = "A mono frame is needed."; return result; }
    constexpr int kHalf = 9, kAlong = 5, kAcross = 8, kSpacing = 12;
    const QRect whole(0, 0, frame.width, frame.height);
    const QRect area = region.isEmpty() ? whole : region.intersected(whole);
    const QRect r = area.adjusted(kHalf + 1, kHalf + 1, -kHalf - 1, -kHalf - 1);
    if (r.width() < 4 || r.height() < 4) { result.problem = "The area is too small."; return result; }

    // The sky and the disk, from the area's darkest and brightest pixels.
    std::vector<double> values;
    const int step = std::max(1, static_cast<int>(std::sqrt(static_cast<double>(r.width()) * r.height() / 200000.0)));
    for (int y = r.top(); y <= r.bottom(); y += step)
        for (int x = r.left(); x <= r.right(); x += step) values.push_back(frameIntensity(frame, x, y));
    const double low = quantile(values, 0.02), high = quantile(values, 0.98), noise = neighbourNoise(frame, r);
    const double contrast = high - low, full = fullScale(frame);
    if (contrast < 10 * noise)
    {
        result.problem = "No edge of the Moon in the area: it needs both the disk and the sky.";
        return result;
    }
    const double mid = (low + high) / 2;
    const auto smooth = [&](int x, int y) {
        double sum = 0;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) sum += frameIntensity(frame, x + dx, y + dy);
        return sum / 9;
    };

    // The sky: pixels near the darkest level, joined to the area's border.
    // A crater's shadow is as dark, but lit ground closes it in; the dim
    // ground near a limb is lighter than the sky.
    const QRect inner = area.adjusted(1, 1, -1, -1);
    std::vector<uint8_t> sky(static_cast<size_t>(inner.width()) * inner.height(), 0);
    const auto cell = [&](int x, int y) { return static_cast<size_t>(y - inner.top()) * inner.width() + (x - inner.left()); };
    for (int y = inner.top(); y <= inner.bottom(); ++y)
        for (int x = inner.left(); x <= inner.right(); ++x)
            if (smooth(x, y) < low + 0.1 * contrast) sky[cell(x, y)] = 1;
    std::vector<QPoint> queue;
    const auto reach = [&](int x, int y) {
        if (!inner.contains(x, y) || sky[cell(x, y)] != 1) return;
        sky[cell(x, y)] = 2;
        queue.emplace_back(x, y);
    };
    for (int x = inner.left(); x <= inner.right(); ++x) { reach(x, inner.top()); reach(x, inner.bottom()); }
    for (int y = inner.top(); y <= inner.bottom(); ++y) { reach(inner.left(), y); reach(inner.right(), y); }
    while (!queue.empty())
    {
        const QPoint p = queue.back();
        queue.pop_back();
        reach(p.x() + 1, p.y()); reach(p.x() - 1, p.y()); reach(p.x(), p.y() + 1); reach(p.x(), p.y() - 1);
    }
    const auto isSky = [&](double x, double y) {
        const int ix = static_cast<int>(std::lround(x)), iy = static_cast<int>(std::lround(y));
        return inner.contains(ix, iy) && sky[cell(ix, iy)] == 2;
    };

    // Places on the limb: near the middle level, with a steep slope, sky 6
    // and 9 px out on the dark side and lit ground 10 px into the bright side.
    // Edges inside the disk (craters, ridges) and the terminator fail.
    struct Edge
    {
        int x, y;
        double gx, gy, g;
    };
    std::vector<Edge> found;
    for (int y = r.top(); y <= r.bottom(); y += 2)
        for (int x = r.left(); x <= r.right(); x += 2)
        {
            if (std::abs(smooth(x, y) - mid) > 0.2 * contrast) continue;
            const double gx = smooth(x + 2, y) - smooth(x - 2, y), gy = smooth(x, y + 2) - smooth(x, y - 2);
            const double g = std::hypot(gx, gy);
            if (g <= 0.1 * contrast) continue;
            const double nx = gx / g, ny = gy / g;
            if (!isSky(x - 6 * nx, y - 6 * ny) || !isSky(x - 9 * nx, y - 9 * ny)) continue;
            const QPoint lit(static_cast<int>(std::lround(x + 10 * nx)), static_cast<int>(std::lround(y + 10 * ny)));
            if (!inner.contains(lit) || smooth(lit.x(), lit.y()) < mid) continue;
            found.push_back({x, y, nx, ny, g});
        }
    std::sort(found.begin(), found.end(), [](const Edge& a, const Edge& b) { return a.g > b.g; });
    std::vector<Edge> edges;
    for (const Edge& e : found)
    {
        if (edges.size() >= 60) break;
        if (std::none_of(edges.begin(), edges.end(), [&](const Edge& o) { return std::hypot(o.x - e.x, o.y - e.y) < kSpacing; }))
            edges.push_back(e);
    }

    std::vector<double> widths;
    for (const Edge& e : edges)
    {
        std::vector<Sample> samples;
        bool clipped = false;
        for (int dy = -kHalf; dy <= kHalf; ++dy)
            for (int dx = -kHalf; dx <= kHalf; ++dx)
            {
                const double d = dx * e.gx + dy * e.gy, u = -dx * e.gy + dy * e.gx;
                if (std::abs(u) > kAlong || std::abs(d) > kAcross) continue;
                const double v = frameIntensity(frame, e.x + dx, e.y + dy);
                if (v >= 0.98 * full) clipped = true;
                samples.push_back({d, v});
            }
        if (clipped) { ++result.saturated; continue; }
        const auto fit = fitByGrid(samples, 3, stepModel);
        if (!fit || fit->b < 10 * noise || fit->rms > 3 * noise + 0.05 * fit->b) continue;
        if (fit->s <= kMinSigma * 1.01 || fit->s >= kMaxSigma * 0.99) continue;
        // Both sides of the edge must be in the strip.
        const auto side = [&](int sign) {
            return std::count_if(samples.begin(), samples.end(), [&](const Sample& p) { return sign * (p.d - fit->d0) > 1; });
        };
        if (side(-1) < 15 || side(1) < 15) continue;
        // The strip's pixels add their own width, 1/12 px^2 across any edge.
        const double sigma = std::sqrt(std::max(fit->s * fit->s - 1.0 / 12, 0.01));
        widths.push_back(kFwhmPerSigma * sigma);
        result.places.emplace_back(e.x + fit->d0 * e.gx, e.y + fit->d0 * e.gy);
    }
    result.used = static_cast<int>(widths.size());
    // Where most of the edge is saturated, the few edges left are likely not
    // the limb (glare, a crater wall): no width rather than a wrong one.
    if (result.saturated > result.used)
    {
        result.problem = "The limb is saturated: shorten the exposure until the disk is below full scale.";
        return result;
    }
    if (widths.size() < 5)
    {
        result.problem = QString("Only %1 clear stretches of the limb were found; at least 5 are needed. Put the area "
                                 "across the edge between the lit disk and the sky.").arg(widths.size());
        return result;
    }
    result.fwhmPixels = quantile(widths, 0.5);
    return result;
}

FrameWidth measureStarWidth(const Frame& frame, const std::vector<QPointF>& stars)
{
    FrameWidth result;
    if (!isMono(frame)) { result.problem = "A mono frame is needed."; return result; }
    constexpr int kFit = 6, kOuter = 12, kInner = 8;
    const double full = fullScale(frame);
    std::vector<double> widths;
    for (const QPointF& star : stars)
    {
        const int cx = static_cast<int>(std::lround(star.x())), cy = static_cast<int>(std::lround(star.y()));
        if (cx < kOuter || cy < kOuter || cx + kOuter >= frame.width || cy + kOuter >= frame.height) continue;
        // Another star nearby would widen the fit.
        if (std::any_of(stars.begin(), stars.end(), [&](const QPointF& o) {
                const double d = std::hypot(o.x() - star.x(), o.y() - star.y());
                return d > 0.5 && d < kOuter;
            }))
            continue;
        std::vector<double> ring;
        for (int dy = -kOuter; dy <= kOuter; ++dy)
            for (int dx = -kOuter; dx <= kOuter; ++dx)
                if (const double rr = std::hypot(dx, dy); rr >= kInner && rr <= kOuter) ring.push_back(frameIntensity(frame, cx + dx, cy + dy));
        const double background = quantile(ring, 0.5);
        std::vector<double> spread;
        for (double v : ring) spread.push_back(std::abs(v - background));
        const double noise = std::max(0.5, 1.4826 * quantile(spread, 0.5));
        // The centroid of the light above the background.
        double sum = 0, mx = 0, my = 0;
        bool clipped = false;
        for (int dy = -kFit; dy <= kFit; ++dy)
            for (int dx = -kFit; dx <= kFit; ++dx)
            {
                const double v = frameIntensity(frame, cx + dx, cy + dy);
                if (v >= 0.98 * full) clipped = true;
                const double e = v - background;
                if (e <= 3 * noise) continue;
                sum += e; mx += e * dx; my += e * dy;
            }
        if (clipped) { ++result.saturated; continue; }
        if (sum <= 0) continue;
        const double ox = mx / sum, oy = my / sum;
        // A circular Gaussian integrated over each pixel, at that centre.
        std::vector<double> light;
        for (int dy = -kFit; dy <= kFit; ++dy)
            for (int dx = -kFit; dx <= kFit; ++dx) light.push_back(frameIntensity(frame, cx + dx, cy + dy) - background);
        std::optional<StepFit> best;
        double bestSse = 0;
        for (int i = 0; i < 60; ++i)
        {
            const double s = kMinSigma * std::pow(kMaxSigma / kMinSigma, i / 59.0);
            double sx = 0, sxx = 0, sxv = 0, svv = 0;
            int k = 0;
            for (int dy = -kFit; dy <= kFit; ++dy)
                for (int dx = -kFit; dx <= kFit; ++dx, ++k)
                {
                    const double q = s * std::sqrt(2.0);
                    const double gx = 0.5 * (std::erf((dx - ox + 0.5) / q) - std::erf((dx - ox - 0.5) / q));
                    const double gy = 0.5 * (std::erf((dy - oy + 0.5) / q) - std::erf((dy - oy - 0.5) / q));
                    const double x = gx * gy, v = light[static_cast<size_t>(k)];
                    sx += x; sxx += x * x; sxv += x * v; svv += v * v;
                }
            if (sxx <= 0) continue;
            // Background already removed: v = A * x, no constant.
            const double amplitude = sxv / sxx, sse = svv - amplitude * sxv;
            if (amplitude <= 0) continue;
            if (!best || sse < bestSse)
            {
                bestSse = sse;
                best = StepFit{s, 0, 0, amplitude, std::sqrt(std::max(0.0, sse) / static_cast<double>(light.size()))};
            }
        }
        if (!best || best->s <= kMinSigma * 1.01 || best->s >= kMaxSigma * 0.99) continue;
        // The star's own peak pixel must stand well clear of the noise.
        const double q = best->s * std::sqrt(2.0), centre = std::erf(0.5 / q);
        if (best->b * centre * centre < 10 * noise) continue;
        widths.push_back(kFwhmPerSigma * best->s);
        result.places.emplace_back(cx + ox, cy + oy);
    }
    result.used = static_cast<int>(widths.size());
    if (widths.size() < 3)
    {
        result.problem = result.saturated > 0 && widths.empty()
            ? "The stars are saturated: shorten the exposure."
            : QString("Only %1 clear single stars; at least 3 are needed.").arg(widths.size());
        return result;
    }
    result.fwhmPixels = quantile(widths, 0.5);
    return result;
}

std::optional<WidthSummary> summarizeWidths(std::vector<double> widths)
{
    std::erase_if(widths, [](double w) { return !(w > 0); });
    if (static_cast<int>(widths.size()) < kMinWidthFrames) return std::nullopt;
    return WidthSummary{quantile(widths, 0.25), quantile(widths, 0.5), quantile(widths, 0.75), static_cast<int>(widths.size())};
}
