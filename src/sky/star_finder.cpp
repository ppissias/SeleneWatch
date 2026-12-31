#include "sky/star_finder.h"

#include "core/frame_intensity.h"
#include "sky/star_lookup.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace {

constexpr double kDegree = std::numbers::pi / 180;
// The mean of 3 x 3 pixels stands so many times above its noise.
constexpr double kStandsOut = 5;
// A star spreads over some pixels, a hot pixel does not.
constexpr double kLeastSpread = 0.08;
constexpr int kMaxRadius = 24;
constexpr double kHoldSeconds = 15;
constexpr double kDriftPixelsPerSecond = 1;
constexpr size_t kMostAnchors = 60;

double length(QPointF p) { return std::hypot(p.x(), p.y()); }

double medianOf(std::vector<double>& values)
{
    if (values.empty()) return 0;
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::ranges::nth_element(values, middle);
    return *middle;
}

// The frame as brightness: pixel by pixel, or in the blocks of a colour sensor.
class Light
{
public:
    explicit Light(const Frame& frame)
        : frame_(frame), step_(isRawBayer(frame) ? 2 : 1), width_(frame.width / step_), height_(frame.height / step_)
        , burntOut_(frameBurntOutCode(frame))
    {
    }
    [[nodiscard]] int step() const { return step_; }
    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }
    [[nodiscard]] double at(int x, int y) const
    {
        if (step_ == 1) return frameIntensity(frame_, x, y);
        return 0.25 * (frameIntensity(frame_, 2 * x, 2 * y) + frameIntensity(frame_, 2 * x + 1, 2 * y)
            + frameIntensity(frame_, 2 * x, 2 * y + 1) + frameIntensity(frame_, 2 * x + 1, 2 * y + 1));
    }
    // The highest single sample there.
    [[nodiscard]] double highest(int x, int y) const
    {
        double high = 0;
        for (int j = 0; j < step_; ++j)
            for (int i = 0; i < step_; ++i)
            {
                const int px = step_ * x + i, py = step_ * y + j;
                if (frame_.format == PixelFormat::RGB888)
                {
                    const uint8_t* rgb = &frame_.data[3 * (static_cast<size_t>(py) * frame_.width + px)];
                    high = std::max({high, double(rgb[0]), double(rgb[1]), double(rgb[2])});
                }
                else high = std::max(high, double(frameIntensity(frame_, px, py)));
            }
        return high;
    }
    [[nodiscard]] double burntOut() const { return burntOut_; }
    [[nodiscard]] double range() const { return frameMaxCode(frame_); }
    [[nodiscard]] QPointF native(double x, double y) const { return {(x + 0.5) * step_, (y + 0.5) * step_}; }
    [[nodiscard]] QPointF block(QPointF native) const { return {native.x() / step_ - 0.5, native.y() / step_ - 0.5}; }

private:
    const Frame& frame_;
    int step_, width_, height_;
    double burntOut_;
};

struct Sky
{
    double level{0}, noise{0};
};

// The mean and the scatter without the stars, which only make pixels brighter. Begins
// with the middle value and the scatter below it.
Sky skyOf(std::vector<double>& values)
{
    Sky sky;
    sky.level = medianOf(values);
    double sum = 0;
    size_t count = 0;
    for (const double v : values)
        if (v < sky.level) { sum += (v - sky.level) * (v - sky.level); ++count; }
    // Whole numbers cannot show less noise than their own steps.
    constexpr double kLeast = 0.3;
    sky.noise = std::max(kLeast, count ? std::sqrt(sum / count) : 0.0);
    for (int pass = 0; pass < 3; ++pass)
    {
        double mean = 0, squares = 0;
        count = 0;
        for (const double v : values)
            if (std::abs(v - sky.level) <= 2.5 * sky.noise) { mean += v; squares += v * v; ++count; }
        if (count < 8) break;
        mean /= count;
        // What was cut off at 2.5 times the scatter belongs to it: 6 percent.
        sky.noise = std::max(kLeast, 1.06 * std::sqrt(std::max(0.0, squares / count - mean * mean)));
        sky.level = mean;
    }
    return sky;
}

Sky skyAround(const Light& light, int x, int y, int inner)
{
    const int outer = inner + 6;
    std::vector<double> values;
    for (int j = std::max(0, y - outer); j <= std::min(light.height() - 1, y + outer); ++j)
        for (int i = std::max(0, x - outer); i <= std::min(light.width() - 1, x + outer); ++i)
            if (std::abs(i - x) > inner || std::abs(j - y) > inner) values.push_back(light.at(i, j));
    return skyOf(values);
}

// Measures the star whose brightest part is at x, y (blocks). Empty for a hot pixel.
std::optional<FrameStar> measured(const Light& light, double x, double y, bool force)
{
    const auto inside = [&](int i, int j) { return i >= 0 && j >= 0 && i < light.width() && j < light.height(); };
    int cx = static_cast<int>(std::lround(x)), cy = static_cast<int>(std::lround(y));
    if (!inside(cx - 2, cy - 2) || !inside(cx + 2, cy + 2)) return {};
    if (!force)
    {
        // The place is that of the brightest 3 x 3 pixels. Go to the brightest pixel in it.
        const int left = cx, up = cy;
        for (int j = up - 1; j <= up + 1; ++j)
            for (int i = left - 1; i <= left + 1; ++i)
                if (light.at(i, j) > light.at(cx, cy)) { cx = i; cy = j; }
        x = cx;
        y = cy;
    }
    // An overexposed star is wide. Its sky lies outside of it.
    Sky sky = skyAround(light, cx, cy, 6);
    const auto ring = [&](int radius) {
        // The middle value, so that a hot pixel or another star on the ring does not count.
        std::vector<double> values;
        constexpr int kSteps = 16;
        for (int k = 0; k < kSteps; ++k)
        {
            const double a = 2 * std::numbers::pi * k / kSteps;
            const int i = cx + static_cast<int>(std::lround(radius * std::cos(a))), j = cy + static_cast<int>(std::lround(radius * std::sin(a)));
            if (inside(i, j)) values.push_back(light.at(i, j));
        }
        return medianOf(values);
    };
    int radius = 3;
    if (!force)
    {
        const double top = light.at(cx, cy);
        while (radius < kMaxRadius && ring(radius) - sky.level > std::max(3 * sky.noise, 0.15 * (top - sky.level)))
        {
            ++radius;
            if (radius >= 6 && radius % 4 == 2) sky = skyAround(light, cx, cy, radius + 4);
        }
        double around = 0;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i)
                if (i || j) around += light.at(cx + i, cy + j) - sky.level;
        if (radius == 3 && around / 8 < kLeastSpread * (top - sky.level)) return {};
        for (int pass = 0; pass < 5; ++pass)
        {
            double sum = 0, sx = 0, sy = 0;
            const int left = static_cast<int>(std::lround(x)), up = static_cast<int>(std::lround(y));
            for (int j = -radius; j <= radius; ++j)
                for (int i = -radius; i <= radius; ++i)
                {
                    if (i * i + j * j > radius * radius + 1 || !inside(left + i, up + j)) continue;
                    const double v = light.at(left + i, up + j) - sky.level - sky.noise;
                    if (v <= 0) continue;
                    sum += v; sx += v * (left + i); sy += v * (up + j);
                }
            if (sum <= 0) return {};
            const double nx = sx / sum, ny = sy / sum, moved = std::hypot(nx - x, ny - y);
            x = nx; y = ny;
            if (moved < 0.02) break;
        }
        cx = static_cast<int>(std::lround(x));
        cy = static_cast<int>(std::lround(y));
    }
    FrameStar star;
    int count = 0;
    double high = 0;
    const int reach = radius + 1;
    for (int j = -reach; j <= reach; ++j)
        for (int i = -reach; i <= reach; ++i)
        {
            if (i * i + j * j > reach * reach + 1 || !inside(cx + i, cy + j)) continue;
            star.light += light.at(cx + i, cy + j) - sky.level;
            high = std::max(high, light.highest(cx + i, cy + j));
            ++count;
        }
    star.place = light.native(x, y);
    star.noise = sky.noise * std::sqrt(double(count));
    star.peak = high / light.range();
    star.overexposed = high >= light.burntOut();
    if (!force && star.light <= 3 * star.noise) return {};
    return star;
}

bool isNew(const std::vector<FrameStar>& stars, const FrameStar& star, double apart)
{
    return std::ranges::none_of(stars, [&](const FrameStar& s) { return length(s.place - star.place) < apart; });
}

} // namespace

std::vector<FrameStar> findStars(const Frame& frame, size_t most)
{
    std::vector<FrameStar> stars;
    if (!frameIsWhole(frame)) return stars;
    const Light light(frame);
    const int w = light.width(), h = light.height();
    constexpr int kTile = 48;
    if (w < 16 || h < 16) return stars;
    const int across = (w + kTile - 1) / kTile, down = (h + kTile - 1) / kTile;
    std::vector<Sky> skies;
    std::vector<double> values;
    for (int ty = 0; ty < down; ++ty)
        for (int tx = 0; tx < across; ++tx)
        {
            values.clear();
            for (int y = ty * kTile; y < std::min(h, (ty + 1) * kTile); y += 3)
                for (int x = tx * kTile; x < std::min(w, (tx + 1) * kTile); x += 3) values.push_back(light.at(x, y));
            skies.push_back(skyOf(values));
        }
    // Sums of three rows and three columns, kept for five rows.
    std::array<std::vector<double>, 5> rows;
    std::array<std::vector<double>, 3> raw;
    for (auto& row : rows) row.assign(w, 0);
    for (auto& row : raw) row.assign(w, 0);
    struct Peak { double above; int x, y; };
    std::vector<Peak> peaks;
    for (int y = 0; y < h; ++y)
    {
        auto& line = raw[y % 3];
        for (int x = 0; x < w; ++x) line[x] = light.at(x, y);
        if (y < 2) continue;
        auto& sum = rows[(y - 1) % 5]; // Centred on row y - 1.
        for (int x = 1; x < w - 1; ++x)
            sum[x] = (raw[0][x - 1] + raw[0][x] + raw[0][x + 1] + raw[1][x - 1] + raw[1][x] + raw[1][x + 1]
                + raw[2][x - 1] + raw[2][x] + raw[2][x + 1]) / 9;
        const int middle = y - 3;
        if (middle < 3) continue;
        const auto& own = rows[middle % 5];
        for (int x = 3; x < w - 3; ++x)
        {
            const Sky& sky = skies[static_cast<size_t>(middle / kTile) * across + x / kTile];
            const double above = own[x] - sky.level;
            if (above < kStandsOut * sky.noise / 3) continue;
            bool highest = true;
            for (int j = -2; j <= 2 && highest; ++j)
            {
                const auto& other = rows[(middle + j + 5) % 5];
                for (int i = -2; i <= 2; ++i)
                    if ((i || j) && (other[x + i] > own[x] || (other[x + i] == own[x] && (j < 0 || (!j && i < 0))))) { highest = false; break; }
            }
            if (highest) peaks.push_back({above / sky.noise, x, middle});
        }
    }
    std::ranges::sort(peaks, std::ranges::greater{}, &Peak::above);
    if (peaks.size() > 4 * most) peaks.resize(4 * most);
    for (const Peak& peak : peaks)
    {
        const auto star = measured(light, peak.x, peak.y, false);
        if (star && isNew(stars, *star, 3 * light.step())) stars.push_back(*star);
        if (stars.size() >= most) break;
    }
    std::ranges::sort(stars, std::ranges::greater{}, &FrameStar::light);
    return stars;
}

std::optional<FrameStar> starNear(const Frame& frame, QPointF place, double within)
{
    if (!frameIsWhole(frame)) return {};
    const Light light(frame);
    const QPointF p = light.block(place);
    const double reach = within / light.step();
    const int cx = static_cast<int>(std::lround(p.x())), cy = static_cast<int>(std::lround(p.y())), r = static_cast<int>(std::ceil(reach));
    if (cx - r < 1 || cy - r < 1 || cx + r >= light.width() - 1 || cy + r >= light.height() - 1) return {};
    const Sky sky = skyAround(light, cx, cy, r + 3);
    struct Peak { double above; int x, y; };
    std::vector<Peak> peaks;
    for (int y = cy - r; y <= cy + r; ++y)
        for (int x = cx - r; x <= cx + r; ++x)
        {
            if (std::hypot(x - p.x(), y - p.y()) > reach + 0.8) continue;
            double sum = 0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) sum += light.at(x + i, y + j);
            const double above = sum / 9 - sky.level;
            if (above >= kStandsOut * sky.noise / 3) peaks.push_back({above, x, y});
        }
    std::ranges::sort(peaks, std::ranges::greater{}, &Peak::above);
    // A hot pixel may be the brightest, with the star beside it.
    for (size_t i = 0; i < std::min<size_t>(peaks.size(), 25); ++i)
        if (const auto star = measured(light, peaks[i].x, peaks[i].y, false); star && length(star->place - place) <= within + light.step())
            return star;
    return {};
}

std::optional<FrameStar> lightAt(const Frame& frame, QPointF place)
{
    if (!frameIsWhole(frame)) return {};
    const Light light(frame);
    const QPointF p = light.block(place);
    return measured(light, p.x(), p.y(), true);
}

std::optional<FrameStar> guideStar(const std::vector<FrameStar>& stars, QPointF chosen, int width, int height, double reach)
{
    constexpr double kClear = 20;     // Its light against the noise of the sky.
    constexpr double kNearlyFull = 0.9;
    // Another star with less than this share of its light does no harm. Behind a cloud the lock
    // moved to a star four times as bright, and never to one as bright as its own.
    constexpr double kFaint = 0.5;
    const auto near = [&](QPointF a, QPointF b) { return std::abs(a.x() - b.x()) < reach && std::abs(a.y() - b.y()) < reach; };
    for (const FrameStar& star : stars)
    {
        const QPointF p = star.place;
        if (star.overexposed || star.peak > kNearlyFull || star.light < kClear * star.noise) continue;
        if (p.x() < reach || p.y() < reach || p.x() > width - reach || p.y() > height - reach || near(p, chosen)) continue;
        if (std::ranges::none_of(stars, [&](const FrameStar& other) { return &other != &star && other.light > kFaint * star.light && near(other.place, p); })) return star;
    }
    return {};
}

std::optional<QPointF> pixelOf(const StarSolution& s, StarPosition place, int width, int height)
{
    const SkyVector centre = vectorTo({s.raDeg, s.decDeg}), star = vectorTo(place);
    const double ra = s.raDeg * kDegree, dec = s.decDeg * kDegree, turn = s.upAngleDeg * kDegree;
    const SkyVector east{-std::sin(ra), std::cos(ra), 0}, north{-std::sin(dec) * std::cos(ra), -std::sin(dec) * std::sin(ra), std::cos(dec)};
    const auto dot = [](const SkyVector& a, const SkyVector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const double depth = dot(star, centre);
    if (depth < 0.1 || s.arcsecPerPixel <= 0) return {};
    const double scale = 3600 / kDegree / s.arcsecPerPixel / depth;
    const double e = dot(star, east) * scale, n = dot(star, north) * scale;
    const double up = e * std::sin(turn) + n * std::cos(turn);
    const double right = (s.mirrored ? 1 : -1) * (e * std::cos(turn) - n * std::sin(turn));
    return QPointF{width / 2.0 + right, height / 2.0 - up};
}

namespace {

// From calculated to measured places: a small correction of the solution.
struct Correction
{
    // x' = a[0] + a[1] x + a[2] y, and the same with b for y'. Relative to the middle.
    std::array<double, 3> a{0, 1, 0}, b{0, 0, 1};
    QPointF middle;
    double scatter{0};
    [[nodiscard]] QPointF operator()(QPointF p) const
    {
        const QPointF q = p - middle;
        return middle + QPointF{a[0] + a[1] * q.x() + a[2] * q.y(), b[0] + b[1] * q.x() + b[2] * q.y()};
    }
};

struct Pair
{
    QPointF calculated;
    const FrameStar* star;
    double magnitude;
};

// Three equations with three unknowns.
std::optional<std::array<double, 3>> solve(std::array<std::array<double, 4>, 3> m)
{
    for (int c = 0; c < 3; ++c)
    {
        int best = c;
        for (int r = c + 1; r < 3; ++r) if (std::abs(m[r][c]) > std::abs(m[best][c])) best = r;
        std::swap(m[c], m[best]);
        if (std::abs(m[c][c]) < 1e-9) return {};
        for (int r = 0; r < 3; ++r)
            if (r != c)
            {
                const double f = m[r][c] / m[c][c];
                for (int k = c; k < 4; ++k) m[r][k] -= f * m[c][k];
            }
    }
    return std::array{m[0][3] / m[0][0], m[1][3] / m[1][1], m[2][3] / m[2][2]};
}

Correction correctionFor(const std::vector<Pair>& pairs, QPointF middle)
{
    Correction c;
    c.middle = middle;
    QPointF shift;
    for (const Pair& p : pairs) shift += p.star->place - p.calculated;
    if (!pairs.empty()) shift /= double(pairs.size());
    c.a[0] = shift.x();
    c.b[0] = shift.y();
    if (pairs.size() >= 6)
    {
        std::array<std::array<double, 4>, 3> mx{}, my{};
        for (const Pair& p : pairs)
        {
            const std::array<double, 3> v{1, p.calculated.x() - middle.x(), p.calculated.y() - middle.y()};
            for (int i = 0; i < 3; ++i)
            {
                for (int k = 0; k < 3; ++k) { mx[i][k] += v[i] * v[k]; my[i][k] += v[i] * v[k]; }
                mx[i][3] += v[i] * (p.star->place.x() - middle.x());
                my[i][3] += v[i] * (p.star->place.y() - middle.y());
            }
        }
        const auto a = solve(mx), b = solve(my);
        // Only a small correction can be right.
        if (a && b && std::abs((*a)[1] - 1) < 0.03 && std::abs((*b)[2] - 1) < 0.03 && std::abs((*a)[2]) < 0.03 && std::abs((*b)[1]) < 0.03)
        {
            c.a = *a;
            c.b = *b;
        }
    }
    double sum = 0;
    for (const Pair& p : pairs) sum += std::pow(length(c(p.calculated) - p.star->place), 2);
    c.scatter = pairs.empty() ? 0 : std::sqrt(sum / pairs.size());
    return c;
}

// The shift that brings the most places onto stars. count: how many, and second the next best elsewhere.
struct Vote
{
    QPointF shift;
    int count{0}, second{0};
};

Vote commonShift(const std::vector<QPointF>& places, const std::vector<FrameStar>& stars, double reach, double within)
{
    struct Shift { QPointF by; int count; };
    std::vector<Shift> shifts;
    for (const QPointF& place : places)
        for (const FrameStar& star : stars)
        {
            const QPointF by = star.place - place;
            if (length(by) > reach) continue;
            int count = 0;
            for (const QPointF& other : places)
                count += std::ranges::any_of(stars, [&](const FrameStar& s) { return length(s.place - other - by) < within; });
            shifts.push_back({by, count});
        }
    Vote vote;
    for (const Shift& s : shifts) if (s.count > vote.count) { vote.count = s.count; vote.shift = s.by; }
    for (const Shift& s : shifts) if (length(s.by - vote.shift) > 3 * within) vote.second = std::max(vote.second, s.count);
    return vote;
}

} // namespace

StarMark markStar(const Frame& frame, const KnownStar& star, const StarSolution& solution,
    std::chrono::system_clock::time_point utc, const std::vector<CatalogueStar>& database)
{
    constexpr size_t kCompared = 150;
    StarMark mark;
    mark.width = frame.width;
    mark.height = frame.height;
    mark.rawBayer = isRawBayer(frame);
    mark.arcsecPerPixel = solution.arcsecPerPixel;
    const double unit = mark.rawBayer ? 2 : 1;
    const StarPosition tonight = placeOf(star, utc);
    const auto calculated = pixelOf(solution, tonight, frame.width, frame.height);
    const auto inside = [&](QPointF p) { return p.x() >= 0 && p.y() >= 0 && p.x() < frame.width && p.y() < frame.height; };
    if (!calculated || !inside(*calculated))
    {
        mark.reason = "The star is not in this picture.";
        return mark;
    }
    mark.inPicture = true;
    mark.place = *calculated;
    const std::vector<FrameStar> stars = findStars(frame);

    // The stars of the database in the picture, the brightest first.
    struct Known { QPointF place; double magnitude; };
    std::vector<Known> known;
    std::optional<double> expected;
    double expectedLight = 0;
    for (const CatalogueStar& c : database)
    {
        const StarPosition place = placeOf(c.direction);
        const double apart = arcsecBetween(place, tonight);
        // Whatever is closer than the picture can separate adds its light.
        if (apart < std::max(3.0, 2 * unit * solution.arcsecPerPixel)) expectedLight += std::pow(10, -0.4 * c.magnitude);
        if (const auto p = pixelOf(solution, place, frame.width, frame.height); p && inside(*p)) known.push_back({*p, c.magnitude});
    }
    if (expectedLight > 0) expected = -2.5 * std::log10(expectedLight);
    const bool blue = expected.has_value(); // Compared within the same database.
    if (!expected) expected = star.magnitude;
    std::ranges::sort(known, {}, &Known::magnitude);
    if (known.size() > kCompared) known.resize(kCompared);

    std::vector<QPointF> places;
    for (const Known& k : known) if (places.size() < 80) places.push_back(k.place);
    const std::vector<FrameStar> brightest(stars.begin(), stars.begin() + static_cast<std::ptrdiff_t>(std::min<size_t>(stars.size(), 80)));
    const double reach = std::max(12 * unit, 0.02 * std::hypot(frame.width, frame.height));
    const Vote vote = commonShift(places, brightest, reach, 3 * unit);
    Correction correction;
    correction.middle = {frame.width / 2.0, frame.height / 2.0};
    correction.a[0] = vote.shift.x();
    correction.b[0] = vote.shift.y();
    std::vector<Pair> pairs;
    if (vote.count >= 3)
        for (const double within : {4 * unit, 3 * unit, 2.5 * unit})
        {
            pairs.clear();
            for (const Known& k : known)
            {
                const QPointF at = correction(k.place);
                const FrameStar* nearest = nullptr;
                for (const FrameStar& s : stars)
                    if (length(s.place - at) < within && (!nearest || length(s.place - at) < length(nearest->place - at))) nearest = &s;
                if (nearest && std::ranges::none_of(pairs, [&](const Pair& p) { return p.star == nearest; }))
                    pairs.push_back({k.place, nearest, k.magnitude});
            }
            correction = correctionFor(pairs, correction.middle);
        }
    mark.compared = static_cast<int>(pairs.size());
    const bool checked = mark.compared >= 3;
    if (checked) mark.place = correction(*calculated);

    // Which star stands there?
    const double within = checked ? std::clamp(3 * correction.scatter, 1.5 * unit, 4 * unit) : std::max(5 * unit, 0.004 * frame.width);
    const FrameStar* found = nullptr;
    int candidates = 0;
    for (const FrameStar& s : stars)
        if (length(s.place - mark.place) <= within)
        {
            ++candidates;
            if (!found || length(s.place - mark.place) < length(found->place - mark.place)) found = &s;
        }
    for (const FrameStar& s : stars)
        if (&s != found && length(s.place - mark.place) > 6 * unit && mark.others.size() < kMostAnchors) mark.others.push_back(s);

    if (!checked)
    {
        mark.reason = database.empty()
            ? "Without the star database of ASTAP nobody can check which star this is. The mark shows its calculated place."
            : "Fewer than 3 stars of the database are in this picture, so its star cannot be checked. The mark shows its calculated place.";
        return mark;
    }
    if (!found)
    {
        mark.reason = "No star stands out at its place in this picture. The mark shows the calculated place. Try a longer exposure.";
        return mark;
    }
    mark.seen = *found;
    if (candidates > 1)
    {
        mark.reason = "Two stars stand at its place. The mark shows the calculated place.";
        return mark;
    }
    // About as bright as expected? Measured with the other stars of the same picture.
    std::vector<double> zero;
    for (const Pair& p : pairs)
        if (p.star != found && !p.star->overexposed) zero.push_back(p.magnitude + 2.5 * std::log10(p.star->light));
    if (zero.size() < 3 || !expected)
    {
        mark.reason = expected ? "Too few stars to compare its brightness. The mark shows the calculated place."
                               : "The brightness of this star is not known, so it cannot be checked. The mark shows the calculated place.";
        return mark;
    }
    const double middle = medianOf(zero);
    for (double& z : zero) z = std::abs(z - middle);
    const double limit = std::clamp(4 * 1.4826 * medianOf(zero), 0.8, 1.5) + (blue ? 0 : 0.7);
    const double fainter = middle - 2.5 * std::log10(found->light) - *expected;
    // An overexposed star shows less light than it has.
    if (fainter < -limit || (fainter > limit && !found->overexposed))
    {
        mark.reason = QString("The star at its place is %1 magnitudes %2 than expected, so it may be another one. The mark shows the calculated place.")
            .arg(std::abs(fainter), 0, 'f', 1).arg(fainter > 0 ? "fainter" : "brighter");
        return mark;
    }
    mark.identified = true;
    mark.place = found->place;
    if (star.neighbours)
        for (const auto& n : *star.neighbours)
            if (n.arcsec < 3 * unit * solution.arcsecPerPixel)
            {
                mark.reason = QString("Another star of magnitude %1, %2″ away, shines in the same pixels. The star will not vanish completely.")
                    .arg(n.magnitude, 0, 'f', 1).arg(n.arcsec, 0, 'f', 1);
                break;
            }
    return mark;
}

StarFollower::StarFollower(StarMark mark, Clock::time_point taken)
    : mark_(std::move(mark)), unit_(mark_.rawBayer ? 2 : 1), reach_(std::hypot(mark_.width, mark_.height)), middle_(mark_.place), lastSeen_(taken)
{
    anchors_.push_back({mark_.place});
    for (const FrameStar& star : mark_.others) anchors_.push_back({star.place});
}

QPointF StarFollower::now(QPointF then) const
{
    const QPointF p = then - middle_;
    return middle_ + shift_ + QPointF{cos_ * p.x() - sin_ * p.y(), sin_ * p.x() + cos_ * p.y()};
}

std::optional<QPointF> StarFollower::place() const
{
    if (by_ == By::Nothing) return {};
    const QPointF p = now(mark_.place);
    if (p.x() < 0 || p.y() < 0 || p.x() >= mark_.width || p.y() >= mark_.height) return {};
    return p;
}

void StarFollower::lightChanged()
{
    for (Anchor& anchor : anchors_) anchor.light = 0;
}

void StarFollower::regionChanged(int width, int height)
{
    mark_.width = width;
    mark_.height = height;
    by_ = By::Nothing;
    lastSearch_ = {};
    lightChanged();
}

std::vector<StarFollower::Match> StarFollower::followed(const Frame& frame, double within) const
{
    std::vector<Match> matches;
    for (size_t i = 0; i < anchors_.size(); ++i)
    {
        // Without an identified star nothing is known to be there.
        if (i == 0 && !mark_.identified) continue;
        const auto star = starNear(frame, now(anchors_[i].then), within);
        if (!star) continue;
        // Another star does not take over when one is gone.
        const double before = anchors_[i].light;
        if (before > 0 && !star->overexposed && (star->light > 4 * before || star->light < before / 4)) continue;
        matches.push_back({i, *star});
    }
    // Those that agree. Most of them are right.
    std::vector<double> dx, dy;
    for (const Match& m : matches)
    {
        const QPointF by = m.star.place - now(anchors_[m.anchor].then);
        dx.push_back(by.x());
        dy.push_back(by.y());
    }
    const QPointF common{medianOf(dx), medianOf(dy)};
    std::erase_if(matches, [&](const Match& m) { return length(m.star.place - now(anchors_[m.anchor].then) - common) > 2.5 * unit_; });
    return matches;
}

void StarFollower::fit(const std::vector<Match>& matches)
{
    QPointF from, to;
    double weights = 0;
    // A bright star has a better place, up to a limit.
    const auto weight = [](const Match& m) { return std::min(50.0, m.star.light / m.star.noise); };
    for (const Match& m : matches)
    {
        from += weight(m) * anchors_[m.anchor].then;
        to += weight(m) * m.star.place;
        weights += weight(m);
    }
    from /= weights;
    to /= weights;
    if (matches.size() >= 3)
    {
        double along = 0, across = 0, spread = 0;
        for (const Match& m : matches)
        {
            const QPointF p = anchors_[m.anchor].then - from, q = m.star.place - to;
            along += weight(m) * (p.x() * q.x() + p.y() * q.y());
            across += weight(m) * (p.x() * q.y() - p.y() * q.x());
            spread += weight(m) * (p.x() * p.x() + p.y() * p.y());
        }
        // Stars close together say nothing about a turn.
        if (spread / weights > std::pow(40 * unit_, 2) && std::hypot(along, across) > 0)
        {
            cos_ = along / std::hypot(along, across);
            sin_ = across / std::hypot(along, across);
        }
    }
    shift_ = {};
    shift_ = to - now(from);
}

bool StarFollower::recognise(const Frame& frame)
{
    std::vector<FrameStar> stars = findStars(frame, 80);
    std::vector<QPointF> places;
    for (size_t i = mark_.identified ? 0 : 1; i < anchors_.size() && places.size() < 40; ++i) places.push_back(now(anchors_[i].then));
    const Vote vote = commonShift(places, stars, reach_, 3 * unit_);
    const int visible = static_cast<int>(std::min(places.size(), stars.size()));
    // At least three, a good part of what can be seen, and no other place that fits nearly as well.
    if (vote.count < 3 || vote.count < 0.4 * visible || vote.second > 0.6 * vote.count) return false;
    const QPointF before = shift_;
    shift_ += vote.shift;
    lightChanged();
    const auto matches = followed(frame, 3 * unit_);
    if (std::ranges::count_if(matches, [](const Match& m) { return m.anchor > 0; }) < 2) { shift_ = before; return false; }
    fit(matches);
    return true;
}

void StarFollower::update(const Frame& frame, Clock::time_point taken)
{
    others_ = 0;
    if (!frameIsWhole(frame) || frame.width != mark_.width || frame.height != mark_.height || isRawBayer(frame) != mark_.rawBayer)
    {
        by_ = By::Nothing; // Another picture altogether. It has to be solved again.
        return;
    }
    const double unseen = std::chrono::duration<double>(taken - lastSeen_).count();
    const bool lost = by_ == By::Nothing || unseen > kHoldSeconds;
    if (lost)
    {
        by_ = By::Nothing;
        // Looking through the whole frame is slow, so not for every one.
        if (taken - lastSearch_ < std::chrono::seconds{1}) return;
        lastSearch_ = taken;
        if (!recognise(frame)) return;
    }
    const double within = (lost ? 3 : std::clamp(4 + kDriftPixelsPerSecond * unseen, 4.0, 4 + kHoldSeconds)) * unit_;
    const auto matches = followed(frame, within);
    if (matches.empty())
    {
        by_ = By::Memory;
        return;
    }
    fit(matches);
    lastSeen_ = taken;
    for (const Match& m : matches)
    {
        Anchor& anchor = anchors_[m.anchor];
        anchor.light = anchor.light > 0 ? 0.8 * anchor.light + 0.2 * m.star.light : m.star.light;
        others_ += m.anchor > 0;
    }
    by_ = others_ ? By::Others : By::Itself;
}
