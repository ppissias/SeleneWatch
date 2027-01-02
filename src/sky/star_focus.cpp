#include "sky/star_focus.h"

#include "sky/star_light.h"

#include <QtCore/QRect>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr double kFwhmPerSigma = 2.3548;
// Half the side of the square around a star, in blocks, and where its sky begins.
constexpr int kHalf = 24, kSkyFrom = 17;
// A mean of 3 x 3 stands so many times above the noise of such means.
constexpr double kStandsOut = 8;
// A single pixel so far above its neighbours, in noise, is a hot one.
constexpr double kHot = 5;
// A star in perfect focus lights the pixels beside it too, along and across: so much of its
// light at least.
constexpr double kBeside = 0.08;
constexpr double kWidest = 22; // In blocks.
// A wider one leaves too little sky around it to tell it from a lit roof.
constexpr double kWidestToFind = 16;
constexpr double kNarrowest = 0.45; // As sigma, in blocks.

// A part of the frame as brightness above the sky, in units of its noise.
struct Map
{
    QRect area; // In blocks.
    BudgetVector<float> values;
    [[nodiscard]] float& at(int x, int y) { return values[size_t(y) * area.width() + x]; }
    [[nodiscard]] float at(int x, int y) const { return values[size_t(y) * area.width() + x]; }
};

// The sky is measured in tiles and followed evenly from one to the next, because lights near
// the ground brighten it unevenly.
Map mapOf(const FrameLight& light, const QRect& area, const MemoryBudget& budget)
{
    constexpr int kTile = 24;
    const int columns = std::max(1, area.width() / kTile), rows = std::max(1, area.height() / kTile);
    std::vector<double> samples, levels(size_t(columns) * rows), noises(levels);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c)
        {
            samples.clear();
            for (int y = area.height() * r / rows; y < area.height() * (r + 1) / rows; ++y)
                for (int x = area.width() * c / columns + y % 2; x < area.width() * (c + 1) / columns; x += 2)
                    samples.push_back(light.at(area.x() + x, area.y() + y));
            const SkyLevel sky = skyOf(samples);
            levels[size_t(r) * columns + c] = sky.level;
            noises[size_t(r) * columns + c] = sky.noise;
        }
    // A wide star fills a tile. Those around it know better.
    const auto smooth = [&](const std::vector<double>& tiles) {
        std::vector<double> result(tiles.size()), around;
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < columns; ++c)
            {
                around.clear();
                for (int j = std::max(0, r - 1); j <= std::min(rows - 1, r + 1); ++j)
                    for (int i = std::max(0, c - 1); i <= std::min(columns - 1, c + 1); ++i) around.push_back(tiles[size_t(j) * columns + i]);
                result[size_t(r) * columns + c] = middleOf(around);
            }
        return result;
    };
    levels = smooth(levels);
    noises = smooth(noises);
    // Black ground shows no noise of its own, and every speck on it would stand out.
    std::vector<double> sorted = noises;
    const double usual = middleOf(sorted);
    for (double& noise : noises) noise = std::max(noise, usual);

    Map map{area, BudgetVector<float>(size_t(area.width()) * area.height(), 0.0f, BudgetAllocator<float>(budget))};
    for (int y = 0; y < area.height(); ++y)
    {
        const double v = std::clamp((y + 0.5) * rows / area.height() - 0.5, 0.0, rows - 1.0);
        const int r = std::min(static_cast<int>(v), std::max(0, rows - 2)), below = std::min(r + 1, rows - 1);
        for (int x = 0; x < area.width(); ++x)
        {
            const double u = std::clamp((x + 0.5) * columns / area.width() - 0.5, 0.0, columns - 1.0);
            const int c = std::min(static_cast<int>(u), std::max(0, columns - 2)), right = std::min(c + 1, columns - 1);
            const auto between = [&](const std::vector<double>& tiles) {
                return std::lerp(std::lerp(tiles[size_t(r) * columns + c], tiles[size_t(r) * columns + right], u - c),
                    std::lerp(tiles[size_t(below) * columns + c], tiles[size_t(below) * columns + right], u - c), v - r);
            };
            map.at(x, y) = static_cast<float>((light.at(area.x() + x, area.y() + y) - between(levels)) / between(noises));
        }
    }
    return map;
}

// Puts the middle value of its neighbourhood in the place of each single bright pixel. A very
// sharp star is not single.
void removeHotPixels(Map& map)
{
    const int w = map.area.width(), h = map.area.height();
    if (w < 3 || h < 3) return;
    std::vector<float> above(map.values.begin(), map.values.begin() + w), own(above);
    for (int y = 1; y < h - 1; ++y)
    {
        std::copy_n(map.values.begin() + ptrdiff_t(y) * w, w, own.begin());
        for (int x = 1; x < w - 1; ++x)
        {
            if (own[x] <= kHot) continue;
            const double beside = std::max(3.0, kBeside * own[x]);
            if (std::max(own[x - 1], own[x + 1]) > beside && std::max(above[x], map.at(x, y + 1)) > beside) continue;
            std::array<float, 9> around{above[x - 1], above[x], above[x + 1], own[x - 1], own[x], own[x + 1],
                map.at(x - 1, y + 1), map.at(x, y + 1), map.at(x + 1, y + 1)};
            std::ranges::nth_element(around, around.begin() + 4);
            if (own[x] - around[4] > kHot) map.at(x, y) = around[4];
        }
        std::swap(above, own);
    }
}

// Something that stands out. Its place in blocks of the frame, and the width to begin with.
struct Spot
{
    double x, y, clear, sigma;
};

// Sharp stars are found pixel by pixel, those out of focus in sums of 2 x 2 and 4 x 4.
std::vector<Spot> spotsIn(const Map& map, size_t most)
{
    std::vector<Spot> all;
    for (const int bin : {1, 2, 4})
    {
        const int w = map.area.width() / bin, h = map.area.height() / bin;
        if (w < 7 || h < 7) break;
        const BudgetAllocator<float> charged = map.values.get_allocator();
        BudgetVector<float> sums(size_t(w) * h, 0.0f, charged), means(size_t(w) * h, 0.0f, charged);
        for (int y = 0; y < h * bin; ++y)
            for (int x = 0; x < w * bin; ++x) sums[size_t(y / bin) * w + x / bin] += map.at(x, y);
        for (int y = 1; y < h - 1; ++y)
            for (int x = 1; x < w - 1; ++x)
            {
                float sum = 0;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i) sum += sums[size_t(y + j) * w + x + i];
                means[size_t(y) * w + x] = sum / 9;
            }
        // Their own noise: a camera's rows and columns are not as even as single pixels suggest.
        std::vector<double> samples;
        const int stride = std::max(1, static_cast<int>(std::sqrt(double(w) * h / 20000)));
        for (int y = 1; y < h - 1; y += stride)
            for (int x = 1; x < w - 1; x += stride) samples.push_back(means[size_t(y) * w + x]);
        const SkyLevel sky = skyOf(samples);
        const double noise = std::max(sky.noise, bin / 3.0);
        std::vector<Spot> spots;
        for (int y = 3; y < h - 3; ++y)
            for (int x = 3; x < w - 3; ++x)
            {
                const float own = means[size_t(y) * w + x];
                const double clear = (own - sky.level) / noise;
                if (clear < kStandsOut) continue;
                bool highest = true;
                for (int j = -2; j <= 2 && highest; ++j)
                    for (int i = -2; i <= 2; ++i)
                    {
                        const float other = means[size_t(y + j) * w + x + i];
                        if (other > own || (other == own && (j < 0 || (!j && i < 0)))) { highest = false; break; }
                    }
                if (highest)
                    spots.push_back({map.area.x() + (x + 0.5) * bin - 0.5, map.area.y() + (y + 0.5) * bin - 0.5, clear, 0.5 + bin});
            }
        std::ranges::sort(spots, std::ranges::greater{}, &Spot::clear);
        if (spots.size() > most) spots.resize(most);
        all.insert(all.end(), spots.begin(), spots.end());
    }
    std::ranges::sort(all, std::ranges::greater{}, &Spot::clear);
    std::vector<Spot> different;
    for (const Spot& spot : all)
        if (std::ranges::none_of(different, [&](const Spot& s) { return std::abs(s.x - spot.x) <= 6 && std::abs(s.y - spot.y) <= 6; }))
            different.push_back(spot);
    return different;
}

// The square around a star, without its sky. Town lights make the sky brighter towards one
// side, so its slope is taken away too.
class Stamp
{
public:
    Stamp(const FrameLight& light, double x, double y)
        : left_(static_cast<int>(std::lround(x)) - kHalf), top_(static_cast<int>(std::lround(y)) - kHalf), light_(light)
    {
        const auto sky = [&](double right, double down) {
            std::vector<double> around;
            for (int j = 0; j < kSide; ++j)
                for (int i = 0; i < kSide; ++i)
                    if (isSky(i, j)) around.push_back(light.at(left_ + i, top_ + j) - right * (i - kHalf) - down * (j - kHalf));
            return skyOf(around);
        };
        sky_ = sky(0, 0);
        double right = 0, down = 0, rightSquares = 0, downSquares = 0;
        for (int j = 0; j < kSide; ++j)
            for (int i = 0; i < kSide; ++i)
            {
                // Each pixel with the one opposite, so that only a slope counts.
                if (!isSky(i, j) || !isSky(kSide - 1 - i, kSide - 1 - j)) continue;
                const double above = light.at(left_ + i, top_ + j) - sky_.level;
                if (std::abs(above) > 4 * sky_.noise) continue;
                right += above * (i - kHalf);
                down += above * (j - kHalf);
                rightSquares += (i - kHalf) * (i - kHalf);
                downSquares += (j - kHalf) * (j - kHalf);
            }
        if (rightSquares > 0 && downSquares > 0) { right /= rightSquares; down /= downSquares; }
        sky_ = sky(right, down);
        for (int j = 0; j < kSide; ++j)
            for (int i = 0; i < kSide; ++i)
                values_[size_t(j) * kSide + i] = light.has(left_ + i, top_ + j)
                    ? light.at(left_ + i, top_ + j) - sky_.level - right * (i - kHalf) - down * (j - kHalf) : 0;
    }

    // A Gaussian window takes the size and the place of the star step by step. Noise far
    // from the star then hardly counts, whatever the width of the star.
    [[nodiscard]] std::optional<StarWidth> measure(double sigma) const
    {
        double x = kHalf, y = kHalf;
        bool found = false;
        for (int pass = 0; pass < 60 && !found; ++pass)
        {
            double sum = 0, sx = 0, sy = 0;
            const auto inWindow = [&](auto&& take) {
                const int reach = static_cast<int>(std::ceil(4 * sigma));
                for (int j = std::max(0, static_cast<int>(y) - reach); j <= std::min(kSide - 1, static_cast<int>(y) + reach + 1); ++j)
                    for (int i = std::max(0, static_cast<int>(x) - reach); i <= std::min(kSide - 1, static_cast<int>(x) + reach + 1); ++i)
                        take(i, j, at(i, j) * std::exp(-((i - x) * (i - x) + (j - y) * (j - y)) / (2 * sigma * sigma)));
            };
            inWindow([&](int i, int j, double v) { sum += v; sx += v * i; sy += v * j; });
            if (sum <= 0) return {};
            const double nx = sx / sum, ny = sy / sum;
            if (std::abs(nx - kHalf) > kSkyFrom || std::abs(ny - kHalf) > kSkyFrom) return {};
            double squares = 0;
            inWindow([&](int i, int j, double v) { squares += v * ((i - nx) * (i - nx) + (j - ny) * (j - ny)); });
            const double seen = squares / sum / 2; // What the window lets through.
            const double narrower = seen > 0 ? 1 / seen - 1 / (sigma * sigma) : 0;
            // All the light in one pixel has no width at all, apart from the noise around it.
            const double next = seen <= 0 ? kNarrowest : std::clamp(narrower > 0 ? 1 / std::sqrt(narrower) : 1.5 * sigma, kNarrowest, 14.0);
            found = std::abs(next - sigma) < 1e-3 && std::hypot(nx - x, ny - y) < 1e-3;
            sigma = 0.5 * (sigma + next);
            x = nx;
            y = ny;
        }
        const double width = kFwhmPerSigma * sigma;
        StarWidth star;
        star.block = light_.step();
        star.width = width * star.block;
        star.place = light_.native(left_ + x, top_ + y);
        const double radius = std::clamp(1.3 * width, 3.0, double(kSkyFrom));
        int count = 0;
        double high = 0;
        for (int j = 0; j < kSide; ++j)
            for (int i = 0; i < kSide; ++i)
            {
                const double away = std::hypot(i - x, j - y);
                if (away > radius || !light_.has(left_ + i, top_ + j)) continue;
                star.light += at(i, j);
                ++count;
                if (away <= std::max(2.0, width)) high = std::max(high, light_.highest(left_ + i, top_ + j));
            }
        star.clear = star.light / (sky_.noise * std::sqrt(double(std::max(1, count))));
        star.light /= light_.range();
        star.peak = high / light_.range();
        star.overexposed = high >= light_.burntOut();
        return star;
    }

    // Light above, below, left and right of the brightest pixel. A hot pixel has none, and two
    // of them side by side have it in one direction only.
    [[nodiscard]] bool spreads() const
    {
        int x = kHalf, y = kHalf;
        for (int j = kHalf - 2; j <= kHalf + 2; ++j)
            for (int i = kHalf - 2; i <= kHalf + 2; ++i)
                if (at(i, j) > at(x, y)) { x = i; y = j; }
        double all = 0, along = 0, across = 0;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i)
            {
                all += at(x + i, y + j);
                if (i) along += at(x + i, y + j);
                if (j) across += at(x + i, y + j);
            }
        return std::min(along, across) > std::max(kBeside * all, 4 * sky_.noise * std::sqrt(6.0));
    }

    // The sky around it is even, as it is not beside a roof or a cloud, and holds nothing
    // half as bright.
    [[nodiscard]] bool onClearSky(const StarWidth& star) const
    {
        const double width = star.width / star.block;
        const QPointF middle = light_.block(star.place) - QPointF(left_, top_);
        double top = 0, other = 0;
        std::array<double, 4> quarter{}, pixels{};
        for (int j = 1; j < kSide - 1; ++j)
            for (int i = 1; i < kSide - 1; ++i)
            {
                double mean = 0;
                for (int b = -1; b <= 1; ++b)
                    for (int a = -1; a <= 1; ++a) mean += at(i + a, j + b) / 9;
                const double away = std::hypot(i - middle.x(), j - middle.y());
                if (away <= 4) top = std::max(top, mean);
                else if (away > std::max(8.0, 1.6 * width)) other = std::max(other, mean);
                if (away <= std::max(4.0, 1.3 * width)) continue;
                const size_t q = (j > kHalf ? 2 : 0) + (i > kHalf ? 1 : 0);
                quarter[q] += at(i, j);
                ++pixels[q];
            }
        for (size_t q = 0; q < 4; ++q) quarter[q] /= std::max(1.0, pixels[q]);
        const auto [least, most] = std::ranges::minmax(quarter);
        return most - least <= std::max(0.26 * sky_.noise, 0.06 * top) && other <= 0.5 * top;
    }

private:
    static constexpr int kSide = 2 * kHalf + 1;
    [[nodiscard]] double at(int i, int j) const { return values_[size_t(j) * kSide + i]; }
    [[nodiscard]] bool isSky(int i, int j) const { return light_.has(left_ + i, top_ + j) && std::hypot(i - kHalf, j - kHalf) > kSkyFrom; }

    int left_, top_;
    const FrameLight& light_;
    SkyLevel sky_;
    std::array<double, size_t(kSide) * kSide> values_{};
};

} // namespace

std::vector<StarWidth> starsNear(const Frame& frame, QPointF place, double within)
{
    std::vector<StarWidth> stars;
    if (!frameIsWhole(frame)) return stars;
    const FrameLight light(frame);
    const QPointF middle = light.block(place);
    // Enough sky around it to know the noise, also where a wide star fills the middle.
    const int reach = static_cast<int>(std::ceil(within / light.step())) + kHalf;
    const QRect area = QRect(static_cast<int>(std::lround(middle.x())) - reach, static_cast<int>(std::lround(middle.y())) - reach, 2 * reach + 1, 2 * reach + 1)
        .intersected(QRect(0, 0, light.width(), light.height()));
    if (area.width() < 16 || area.height() < 16) return stars;
    for (const Spot& spot : spotsIn(mapOf(light, area, frame.data.get_allocator().budget), 20))
    {
        const auto star = Stamp(light, spot.x, spot.y).measure(spot.sigma);
        if (!star || star->clear < 3 || star->width > kWidest * star->block) continue;
        if (std::hypot(star->place.x() - place.x(), star->place.y() - place.y()) > within) continue;
        // Two sizes of sums can lead to the same star.
        if (std::ranges::none_of(stars, [&](const StarWidth& s) {
                return std::hypot(s.place.x() - star->place.x(), s.place.y() - star->place.y()) < std::max(2.0 * s.block, 0.5 * s.width); }))
            stars.push_back(*star);
    }
    return stars;
}

std::vector<StarWidth> starsToFocus(const Frame& frame, const DetectionMask& mask)
{
    std::vector<StarWidth> stars;
    if (!frameIsWhole(frame)) return stars;
    const FrameLight light(frame);
    if (light.width() < 2 * kHalf + 1 || light.height() < 2 * kHalf + 1) return stars;
    const MemoryBudget budget = frame.data.get_allocator().budget;
    Map map = mapOf(light, QRect(0, 0, light.width(), light.height()), budget);
    removeHotPixels(map);
    const std::vector<Spot> spots = spotsIn(map, 60);
    BudgetVector<uint8_t> masked{BudgetAllocator<uint8_t>(budget)};
    if (!mask.empty())
    {
        masked.resize(size_t(frame.width) * frame.height);
        mask.fill(frame.width, frame.height, masked.data());
    }
    const int reach = static_cast<int>(std::ceil(kFocusReach / light.step()));
    for (const Spot& spot : spots)
    {
        if (spot.x < reach || spot.y < reach || spot.x > light.width() - reach || spot.y > light.height() - reach) continue;
        const Stamp stamp(light, spot.x, spot.y);
        const auto star = stamp.measure(spot.sigma);
        // In the map without hot pixels: one beside the star does no harm.
        if (std::ranges::any_of(spots, [&](const Spot& other) {
                return std::abs(other.x - spot.x) < reach && std::abs(other.y - spot.y) < reach && other.clear > 0.5 * spot.clear
                    && std::hypot(other.x - spot.x, other.y - spot.y) > std::max(6.0, star ? star->width / star->block : 0.0); }))
            continue;
        if (!star || (star->tiny() && !stamp.spreads()) || star->width > kWidestToFind * star->block || !stamp.onClearSky(*star)) continue;
        const auto x = static_cast<size_t>(std::clamp(star->place.x(), 0.0, frame.width - 1.0)), y = static_cast<size_t>(std::clamp(star->place.y(), 0.0, frame.height - 1.0));
        if (!masked.empty() && masked[y * frame.width + x]) continue;
        stars.push_back(*star);
    }
    std::ranges::sort(stars, std::ranges::greater{}, &StarWidth::clear);
    return stars;
}

bool onPlainSky(const Frame& frame, const StarWidth& star)
{
    if (!frameIsWhole(frame)) return false;
    // Outside the star, compare the scatter of squares with the noise expected in a mean.
    constexpr int inner = 22, outer = 44, side = 4; // All in native pixels.
    constexpr size_t leastSquares = 20; // Also allow a star near the edge of the frame.
    constexpr double toSigma = 0.886, floor = 0.3; // From absolute differences, in camera units.
    const int step = isRawBayer(frame) ? 2 : 1; // Compare only samples of the same colour.
    const int cx = static_cast<int>(std::lround(star.place.x()));
    const int cy = static_cast<int>(std::lround(star.place.y()));
    std::vector<double> means;
    double differences = 0;
    int pairs = 0;
    for (int y = cy - outer; y + side <= cy + outer; y += side)
        for (int x = cx - outer; x + side <= cx + outer; x += side)
        {
            if (x < 0 || y < 0 || x + side > frame.width || y + side > frame.height) continue;
            const double r = std::hypot(x + side / 2 - star.place.x(), y + side / 2 - star.place.y());
            if (r < inner || r > outer) continue;
            double sum = 0;
            for (int j = y; j < y + side; ++j)
                for (int i = x; i < x + side; ++i)
                {
                    const double v = frameIntensity(frame, i, j);
                    sum += v;
                    if (i >= x + step) { differences += std::abs(v - frameIntensity(frame, i - step, j)); ++pairs; }
                    if (j >= y + step) { differences += std::abs(v - frameIntensity(frame, i, j - step)); ++pairs; }
                }
            means.push_back(sum / (side * side));
        }
    if (means.size() < leastSquares) return false;
    std::ranges::sort(means);
    const double spread = (means[84 * means.size() / 100] - means[16 * means.size() / 100]) / 2;
    return spread <= 2 * std::max(floor, toSigma * differences / pairs) / side;
}
