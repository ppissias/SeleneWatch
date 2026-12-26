#include "sky/point_spread.h"

#include "core/frame_intensity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <random>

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

// The average of several frames, with sums over rectangles.
class AveragePicture
{
public:
    explicit AveragePicture(const std::vector<FramePtr>& frames)
        : width_(frames.front()->width), height_(frames.front()->height), values_(static_cast<size_t>(width_) * height_, 0.0f),
          sums_((static_cast<size_t>(width_) + 1) * (static_cast<size_t>(height_) + 1), 0.0)
    {
        for (const FramePtr& frame : frames)
            for (int y = 0; y < height_; ++y)
                for (int x = 0; x < width_; ++x) values_[at(x, y)] += frameIntensity(*frame, x, y) / static_cast<float>(frames.size());
        const size_t stride = static_cast<size_t>(width_) + 1;
        for (int y = 0; y < height_; ++y)
        {
            double row = 0;
            for (int x = 0; x < width_; ++x)
            {
                row += values_[at(x, y)];
                sums_[(y + 1) * stride + x + 1] = sums_[y * stride + x + 1] + row;
            }
        }
    }
    [[nodiscard]] bool contains(double x, double y, int margin = 0) const
    {
        return x >= margin && y >= margin && x <= width_ - 1 - margin && y <= height_ - 1 - margin;
    }
    [[nodiscard]] double value(int x, int y) const { return values_[at(x, y)]; }
    // The mean of the 9 x 9 pixels around a place, which must lie 4 px inside.
    static constexpr int kReach = 4;
    [[nodiscard]] double smooth(double px, double py) const
    {
        const size_t stride = static_cast<size_t>(width_) + 1;
        const auto x = static_cast<size_t>(std::lround(px)), y = static_cast<size_t>(std::lround(py));
        const size_t x0 = x - kReach, x1 = x + kReach + 1, y0 = (y - kReach) * stride, y1 = (y + kReach + 1) * stride;
        return (sums_[y1 + x1] - sums_[y0 + x1] - sums_[y1 + x0] + sums_[y0 + x0]) / ((2 * kReach + 1) * (2 * kReach + 1));
    }

private:
    [[nodiscard]] size_t at(int x, int y) const { return static_cast<size_t>(y) * width_ + x; }
    int width_, height_;
    std::vector<float> values_;
    std::vector<double> sums_;
};

// A place where the picture gets brighter fast; nx, ny point to the bright side.
struct SoftEdge
{
    double x, y, nx, ny;
};

struct Arc
{
    double x{0}, y{0}, r{0};
    [[nodiscard]] double distance(double px, double py) const { return r - std::hypot(px - x, py - y); }
};

std::optional<Arc> arcThrough(const SoftEdge& a, const SoftEdge& b, const SoftEdge& c)
{
    const double bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y, d = 2 * (bx * cy - by * cx);
    if (std::abs(d) < 1e-6) return std::nullopt;
    const double b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
    const double ux = (cy * b2 - by * c2) / d, uy = (bx * c2 - cx * b2) / d;
    return Arc{a.x + ux, a.y + uy, std::hypot(ux, uy)};
}

// The blurs that are tried on the earthlit limb, as sigmas in pixels.
std::vector<double> limbSigmas()
{
    std::vector<double> sigmas;
    for (double s = 0.6; s < 7; s *= 1.08) sigmas.push_back(s);
    return sigmas;
}

// How badly each of those blurs fits one stretch of the limb: the sum of
// squares left over, in multiples of the noise. The stretch has its own place,
// tilt, sky and ground, and the ground may get brighter or darker away from the edge.
std::vector<double> misfitOfStretch(const std::vector<std::array<double, 3>>& samples, const std::vector<double>& sigmas, double noise)
{
    // samples: distance into the disk, place along the stretch from -1 to 1, value.
    constexpr double kMostTilt = 4, kReach = 22 + kMostTilt;
    constexpr int kBins = static_cast<int>(4 * kReach);
    std::vector<double> least(sigmas.size(), 1e300);
    double total = 0;
    for (const auto& p : samples) total += p[2] * p[2];
    for (double tilt = -kMostTilt; tilt <= kMostTilt; tilt += 0.5)
    {
        struct Bin { double n{0}, v{0}; };
        std::array<Bin, kBins> bins{};
        for (const auto& p : samples)
        {
            const int bin = std::clamp(static_cast<int>(std::floor((p[0] - tilt * p[1] + kReach) * 2)), 0, kBins - 1);
            bins[bin].n += 1; bins[bin].v += p[2];
        }
        for (size_t k = 0; k < sigmas.size(); ++k)
            for (double d0 = -6; d0 <= 6; d0 += 0.5)
            {
                // Value = a + b F + c F u, linear in a, b and c.
                double m[3][4]{};
                for (int i = 0; i < kBins; ++i)
                {
                    if (bins[i].n == 0) continue;
                    const double u = (i + 0.5) / 2 - kReach - d0, f = stepModel(u, sigmas[k]);
                    const double q[3]{1, f, f * std::max(u, 0.0)};
                    for (int r = 0; r < 3; ++r)
                    {
                        for (int c = 0; c < 3; ++c) m[r][c] += bins[i].n * q[r] * q[c];
                        m[r][3] += bins[i].v * q[r];
                    }
                }
                const double right[3]{m[0][3], m[1][3], m[2][3]};
                bool solved = true;
                for (int r = 0; r < 3 && solved; ++r)
                {
                    if (std::abs(m[r][r]) < 1e-9) { solved = false; break; }
                    for (int o = 0; o < 3; ++o)
                        if (o != r)
                        {
                            const double t = m[o][r] / m[r][r];
                            for (int c = r; c < 4; ++c) m[o][c] -= t * m[r][c];
                        }
                }
                if (!solved || m[1][3] / m[1][1] <= 0) continue;
                double rest = total;
                for (int r = 0; r < 3; ++r) rest -= m[r][3] / m[r][r] * right[r];
                least[k] = std::min(least[k], rest);
            }
    }
    const double smallest = *std::min_element(least.begin(), least.end());
    const double variance = std::max(noise * noise, smallest / static_cast<double>(samples.size()));
    for (double& value : least) value /= variance;
    return least;
}

// The blur that fits best, or none when it stays open by more than about 17%
// (two steps of limbSigmas()): both sides must be worse than chance explains, at 2 sigma.
std::optional<double> bestSigma(const std::vector<double>& misfit, const std::vector<double>& sigmas)
{
    const auto best = static_cast<size_t>(std::min_element(misfit.begin(), misfit.end()) - misfit.begin());
    if (best < 2 || best + 2 >= misfit.size()) return std::nullopt;
    if (std::min(misfit[best - 2], misfit[best + 2]) - misfit[best] < 4) return std::nullopt;
    // Between the steps, along a parabola.
    const double before = misfit[best - 1], after = misfit[best + 1], bend = before - 2 * misfit[best] + after;
    const double shift = bend > 0 ? std::clamp((before - after) / (2 * bend), -0.5, 0.5) : 0;
    return sigmas[best] * std::pow(sigmas[1] / sigmas[0], shift);
}

} // namespace

QString limbBoxProblem(const QRect& box, QSize frameSize)
{
    if (frameSize.width() <= 0 || frameSize.height() <= 0) return {};
    const QRect whole(QPoint(0, 0), frameSize);
    const QRect clipped = box.intersected(whole);
    if (clipped.isEmpty())
        return QString("Saved limb box (%1 × %2 px at %3, %4) lies outside this %5 × %6 frame. "
                       "Click Clear limb box or draw a new one.")
            .arg(box.width()).arg(box.height()).arg(box.x()).arg(box.y())
            .arg(frameSize.width()).arg(frameSize.height());
    const int shortSide = std::min(clipped.width(), clipped.height());
    const int longSide = std::max(clipped.width(), clipped.height());
    if (shortSide < kMinLimbBoxShortSide || longSide < kMinLimbBoxLongSide)
    {
        if (clipped != box)
            return QString("Only %1 × %2 px of the saved limb box falls inside this %3 × %4 frame "
                           "(at least %5 × %6 px is needed). Click Clear limb box or draw a new one.")
                .arg(clipped.width()).arg(clipped.height())
                .arg(frameSize.width()).arg(frameSize.height())
                .arg(kMinLimbBoxLongSide).arg(kMinLimbBoxShortSide);
        return QString("Limb box is too small (%1 × %2 px). Draw at least %3 × %4 px along the limb "
                       "so five stretches fit.")
            .arg(box.width()).arg(box.height()).arg(kMinLimbBoxLongSide).arg(kMinLimbBoxShortSide);
    }
    return {};
}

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

FrameWidth measureEarthlitLimbWidth(const std::vector<FramePtr>& frames, const QRect& region)
{
    FrameWidth result;
    if (frames.empty() || std::any_of(frames.begin(), frames.end(), [&](const FramePtr& f) {
            return !f || !isMono(*f) || f->width != frames.front()->width || f->height != frames.front()->height; }))
    {
        result.problem = "Mono frames of one size are needed.";
        return result;
    }
    const Frame& first = *frames.front();
    const QRect whole(0, 0, first.width, first.height);
    const QRect area = region.isEmpty() ? whole : region.intersected(whole);
    const AveragePicture picture(frames);
    const double noise = neighbourNoise(first, area) / std::sqrt(static_cast<double>(frames.size()));
    const double bright = 0.6 * fullScale(first);

    // Edges: the steepest place across, seen 6 px to both sides.
    constexpr int kStep = 4, kSide = 6, kMargin = AveragePicture::kReach + kSide + 1;
    const auto slope = [&](double x, double y) {
        return QPointF(picture.smooth(x + kSide, y) - picture.smooth(x - kSide, y), picture.smooth(x, y + kSide) - picture.smooth(x, y - kSide));
    };
    std::vector<SoftEdge> edges;
    for (int y = area.top(); y <= area.bottom(); y += kStep)
        for (int x = area.left(); x <= area.right(); x += kStep)
        {
            if (!picture.contains(x, y, kMargin + 5)) continue;
            const QPointF s = slope(x, y);
            const double g = std::hypot(s.x(), s.y());
            if (g < 1.5 * noise) continue;
            const double nx = s.x() / g, ny = s.y() / g;
            const auto steeper = [&](double away) {
                const QPointF o = slope(x + away * nx, y + away * ny);
                return std::hypot(o.x(), o.y()) > g;
            };
            if (steeper(kStep) || steeper(-kStep)) continue;
            // Outside there is only sky: nothing as bright as the edge, up to the picture's border.
            const double level = picture.smooth(x, y);
            bool sky = level < bright;
            for (double away = 10; sky; away += 5)
            {
                const double ox = x - away * nx, oy = y - away * ny;
                if (!picture.contains(ox, oy, AveragePicture::kReach)) break;
                sky = picture.smooth(ox, oy) < level;
            }
            if (sky) edges.push_back({static_cast<double>(x), static_cast<double>(y), nx, ny});
        }

    // The limb is the arc that most of them share.
    const auto onArc = [](const Arc& arc, const SoftEdge& e) {
        const double dx = arc.x - e.x, dy = arc.y - e.y, d = std::hypot(dx, dy);
        return std::abs(arc.distance(e.x, e.y)) < 4 && (dx * e.nx + dy * e.ny) > 0.85 * d;
    };
    std::optional<Arc> limb;
    std::ptrdiff_t most = 0;
    if (edges.size() >= 20)
    {
        std::mt19937 random(110);
        std::uniform_int_distribution<size_t> pick(0, edges.size() - 1);
        for (int i = 0; i < 2000; ++i)
        {
            const auto arc = arcThrough(edges[pick(random)], edges[pick(random)], edges[pick(random)]);
            if (!arc || arc->r < 100 || arc->r > 20000) continue;
            const auto n = std::count_if(edges.begin(), edges.end(), [&](const SoftEdge& e) { return onArc(*arc, e); });
            if (n > most) { most = n; limb = arc; }
        }
    }
    // The limb does not stop: where the arc crosses the picture there is an
    // edge almost everywhere, unlike at crater walls that happen to share one.
    int crossed = 0, covered = 0;
    if (limb)
        for (double a = 0; a < 2 * std::numbers::pi; a += 8 / limb->r)
        {
            const double x = limb->x + limb->r * std::cos(a), y = limb->y + limb->r * std::sin(a);
            if (!area.contains(static_cast<int>(x), static_cast<int>(y)) || !picture.contains(x, y, kMargin + 5)
                || picture.smooth(x, y) >= bright) continue;
            ++crossed;
            covered += std::any_of(edges.begin(), edges.end(), [&](const SoftEdge& e) {
                return std::hypot(e.x - x, e.y - y) < 12 && onArc(*limb, e); });
        }
    if (most < 20 || covered < 0.7 * crossed)
    {
        result.problem = "No edge of the Moon against the sky was found.";
        return result;
    }

    // Stretches along the arc, each with the pixels up to 22 px to both sides.
    constexpr double kHalfStretch = 30, kAcross = 22;
    std::vector<double> places;
    for (const SoftEdge& e : edges)
        if (onArc(*limb, e)) places.push_back(std::atan2(e.y - limb->y, e.x - limb->x));
    const double origin = places.front();
    for (double& a : places) a = std::remainder(a - origin, 2 * std::numbers::pi);
    // They share one blur, so a limb too faint for one stretch can still be measured.
    const std::vector<double> sigmas = limbSigmas();
    std::vector<double> misfit(sigmas.size(), 0.0);
    const double halfAngle = kHalfStretch / limb->r;
    const auto [from, to] = std::minmax_element(places.begin(), places.end());
    for (double middle = *from + halfAngle; middle <= *to - halfAngle; middle += 2 * halfAngle)
    {
        // Most of the stretch must be edge.
        if (std::count_if(places.begin(), places.end(), [&](double a) { return std::abs(a - middle) < halfAngle; }) < 5) continue;
        const double cx = limb->x + limb->r * std::cos(middle + origin), cy = limb->y + limb->r * std::sin(middle + origin);
        const int reach = static_cast<int>(kHalfStretch + kAcross) + 1;
        std::vector<std::array<double, 3>> samples;
        bool usable = true;
        for (int y = static_cast<int>(cy) - reach; usable && y <= static_cast<int>(cy) + reach; ++y)
            for (int x = static_cast<int>(cx) - reach; x <= static_cast<int>(cx) + reach; ++x)
            {
                const double along = std::remainder(std::atan2(y - limb->y, x - limb->x) - origin - middle, 2 * std::numbers::pi) / halfAngle;
                const double inside = limb->distance(x, y);
                if (std::abs(along) > 1 || std::abs(inside) > kAcross) continue;
                usable = area.contains(x, y) && picture.value(x, y) < bright;
                if (!usable) break;
                samples.push_back({inside, along, picture.value(x, y)});
            }
        if (!usable) continue;
        const std::vector<double> one = misfitOfStretch(samples, sigmas, noise);
        for (size_t k = 0; k < misfit.size(); ++k) misfit[k] += one[k];
        result.places.emplace_back(cx, cy);
    }
    result.used = static_cast<int>(result.places.size());
    const auto sigma = result.used >= 2 ? bestSigma(misfit, sigmas) : std::nullopt;
    if (!sigma)
    {
        result.problem = "The Moon's dark edge is too faint here. Try a longer exposure or more gain, or put a box around a clear part of it.";
        return result;
    }
    // Without the pixel's own width and that of the half-pixel bins.
    result.fwhmPixels = kFwhmPerSigma * std::sqrt(std::max(*sigma * *sigma - 1.0 / 12 - 1.0 / 48, 0.01));
    return result;
}

std::optional<WidthSummary> summarizeWidths(std::vector<double> widths)
{
    std::erase_if(widths, [](double w) { return !(w > 0); });
    if (static_cast<int>(widths.size()) < kMinWidthFrames) return std::nullopt;
    return WidthSummary{quantile(widths, 0.25), quantile(widths, 0.5), quantile(widths, 0.75), static_cast<int>(widths.size())};
}
