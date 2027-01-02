#include "detection/faint_streak_search.h"

#include "core/frame_intensity.h"
#include "core/row_bands.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <numeric>

namespace {

using std::chrono::nanoseconds;

constexpr double kSkySeconds = 2;       // The sky is learned over about this time.
constexpr double kFirstSkySeconds = 1.3; // So long nothing is searched,
constexpr uint64_t kFirstPictures = 12; // and on so many pictures at least.
constexpr double kMostAtOnce = 0.1;     // Seconds of learning that one picture stands for, also after a gap.
// A cell that stands out more counts only as this much, so that one cell alone makes no line.
constexpr float kMostExcess = 6, kLeastExcess = -3;
constexpr float kExcessUnit = 128, kLightUnit = 16; // Steps in one multiple of the noise.
constexpr float kSmoothing = 8;         // The smoothed excess has the weights of its neighbours over this.
// From the smoothed excess of one cell to its light. Its noise is the root of 36, over kSmoothing.
constexpr int kSpotScale = static_cast<int>(65536 * kLightUnit / (6 / kSmoothing * kExcessUnit));
constexpr double kSkyLitUp = 0.5;       // In multiples of the noise, on average over the whole picture.
constexpr float kLeastLight = 4;        // A place on one picture, in multiples of the noise.
constexpr int kBorder = 4;              // Half a line, and one more for the neighbours.
constexpr int kApart = 3;               // Cells between two places on one picture.
constexpr int kLongest = 12;            // Cells to each side of a place that belong to its streak,
constexpr float kStillLit = 0.7F;       // as long as they have this share of its light.
constexpr double kPeaksPerCell = 200.0 / 307'200; // The strongest 200 on 1.2 megapixels.
// Meteors through a wide lens, in sensor pixels a second.
constexpr double kSlowest = 120, kFastest = 1080;
constexpr float kLeastStep = 1.9F;      // Cells. Less is no movement.
constexpr float kBeside = 0.8F, kMostAlong = 2; // Cells by which a light may miss the middle, across its way and along it.
constexpr float kBesideLine = 25;       // Degrees between a line and the way it moves.
constexpr float kLitBefore = 0.6F;      // Of its light: the place was not dark shortly before.
constexpr double kStillOpenSeconds = 0.2; // A find goes on after a picture without it, for so long.

// By value, unlike std::min and std::max: with these the compiler works on many cells at once.
float lower(float a, float b) { return a < b ? a : b; }
float higher(float a, float b) { return a > b ? a : b; }

void keepLarger(int16_t* __restrict most, const int16_t* __restrict other, size_t count)
{
    for (size_t x = 0; x < count; ++x) most[x] = std::max(most[x], other[x]);
}

double seconds(nanoseconds time) { return std::chrono::duration<double>(time).count(); }

bool sameLayout(const FrameInfo& a, const FrameInfo& b)
{
    return a.width == b.width && a.height == b.height && a.format == b.format && a.significantBits == b.significantBits
        && a.alignment == b.alignment;
}

// The angle between two undirected lines, in degrees.
float between(float a, float b)
{
    const float apart = std::fmod(std::abs(a - b), 180.0F);
    return std::min(apart, 180.0F - apart);
}

float angleOf(float x, float y) { return std::atan2(y, x) * 180.0F / std::numbers::pi_v<float>; }

} // namespace

FaintStreakSearch::FaintStreakSearch(StreakSearchSettings settings) : settings_(std::move(settings)) {}

int FaintStreakSearch::framesTogether(double framesPerSecond)
{
    return std::max(1, static_cast<int>(framesPerSecond / 25));
}

void FaintStreakSearch::resize(const Frame& frame)
{
    const int cell = settings_.cellPixels;
    columns_ = frame.width / cell;
    rows_ = frame.height / cell;
    stride_ = columns_ + 2 * kBorder;
    cells_ = static_cast<size_t>(stride_) * static_cast<size_t>(rows_ + 2 * kBorder);
    for (size_t d = 0; d < line_.size(); ++d)
        for (int i = 0; i < kLine; ++i)
        {
            const double angle = static_cast<double>(d) * std::numbers::pi / kDirections, along = i - (kLine - 1) / 2.0;
            line_[d][static_cast<size_t>(i)] = std::lround(along * std::sin(angle)) * ptrdiff_t{stride_} + std::lround(along * std::cos(angle));
        }
    // How much of the noise comes together in a line depends a little on its direction.
    for (size_t d = 0; d < line_.size(); ++d)
    {
        std::map<ptrdiff_t, int> parts;
        for (const ptrdiff_t step : line_[d])
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) parts[step + dy * ptrdiff_t{stride_} + dx] += (2 - std::abs(dy)) * (2 - std::abs(dx));
        double squares = 0;
        for (const auto& [place, part] : parts) squares += part * part;
        lineScale_[d] = static_cast<int16_t>(std::lround(65536 * kLightUnit / (std::sqrt(squares) / kSmoothing * kExcessUnit)));
    }
    hidden_.clear();
    if (!settings_.mask.empty())
    {
        std::vector<uint8_t> pixels(static_cast<size_t>(frame.width) * static_cast<size_t>(frame.height));
        settings_.mask.fill(frame.width, frame.height, pixels.data());
        // One masked pixel hides its cell.
        for (int y = 0; y < rows_; ++y)
            for (int x = 0; x < columns_; ++x)
            {
                bool hidden = false;
                for (int dy = 0; dy < cell; ++dy)
                    for (int dx = 0; dx < cell; ++dx)
                        hidden = hidden || pixels[static_cast<size_t>(y * cell + dy) * static_cast<size_t>(frame.width) + static_cast<size_t>(x * cell + dx)];
                if (hidden) hidden_.push_back(static_cast<size_t>(y + kBorder) * static_cast<size_t>(stride_) + static_cast<size_t>(x + kBorder));
            }
    }
    sum_.assign(cells_, 0);
    mean_.assign(cells_, 0);
    variance_.assign(cells_, 0);
    excess_.assign(cells_, 0);
    smooth_.assign(cells_, 0);
    forgetSky();
}

void FaintStreakSearch::forgetSky()
{
    for (auto& light : light_) light.assign(cells_, 0);
    std::fill(sum_.begin(), sum_.end(), 0U);
    added_ = 0;
    picture_ = 0;
    learned_ = {};
    previousPicture_.reset();
    row_.clear();
    open_.clear();
}

std::vector<FaintStreak> FaintStreakSearch::add(const Frame& frame)
{
    std::vector<FaintStreak> finds;
    const nanoseconds time = frame.intervalTime();
    if (!last_ || !sameLayout(*last_, frame)) resize(frame);
    else if (const double passed = seconds(time - last_->intervalTime()); passed <= 0 || passed > kSkySeconds) forgetSky();
    else if (frame.frameIndex != last_->frameIndex + 1 || frame.sourceDroppedFrames != last_->sourceDroppedFrames)
    {
        std::fill(sum_.begin(), sum_.end(), 0U);
        added_ = 0;
        row_.clear();
    }
    last_ = static_cast<const FrameInfo&>(frame);

    if (added_ == 0)
    {
        now_ = {};
        now_.firstFrame = frame.frameIndex;
        now_.firstTime = frame.timestamp;
        now_.begin = time;
        now_.timestampKnown = frame.timestampKnown;
    }
    now_.testFrames = now_.testFrames || isTestFrame(frame);
    now_.lastFrame = frame.frameIndex;
    now_.lastTime = frame.timestamp;
    addToSum(frame);
    if (++added_ < settings_.framesTogether) return finds;
    searchPicture(finds);
    std::fill(sum_.begin(), sum_.end(), 0U);
    added_ = 0;
    return finds;
}

void FaintStreakSearch::addToSum(const Frame& frame)
{
    forEachRowBand(rowBands(frame.width, frame.height, BandShare::Quarter), 0, rows_, [&](int, int firstRow, int endRow) {
        // Values of its own, so that the compiler works on many samples at once.
        const int cell = settings_.cellPixels, shift = frameBitShift(frame);
        const size_t width = static_cast<size_t>(frame.width), count = static_cast<size_t>(columns_);
        std::vector<uint32_t> samples(width);
        for (int row = firstRow; row < endRow; ++row)
        {
            std::fill(samples.begin(), samples.end(), 0U);
            uint32_t* __restrict to = samples.data();
            for (int k = 0; k < cell; ++k)
            {
                const size_t first = static_cast<size_t>(row * cell + k) * width;
                const uint8_t* from = frame.data.data() + first * static_cast<size_t>(bytesPerPixel(frame.format));
                switch (frame.format)
                {
                case PixelFormat::Mono8:
                    for (size_t x = 0; x < width; ++x) to[x] += from[x];
                    break;
                case PixelFormat::Mono16:
                    for (size_t x = 0; x < width; ++x) to[x] += static_cast<uint32_t>(mono16Sample(from + 2 * x, shift));
                    break;
                case PixelFormat::RGB888:
                    for (size_t x = 0; x < width; ++x) to[x] += static_cast<uint32_t>(from[3 * x] + from[3 * x + 1] + from[3 * x + 2]);
                    break;
                }
            }
            uint32_t* __restrict sum = sum_.data() + static_cast<size_t>(row + kBorder) * static_cast<size_t>(stride_) + kBorder;
            if (cell == 2)
                for (size_t x = 0; x < count; ++x) sum[x] += to[2 * x] + to[2 * x + 1];
            else
                for (size_t x = 0; x < count; ++x)
                    for (size_t k = 0; k < static_cast<size_t>(cell); ++k) sum[x] += to[static_cast<size_t>(cell) * x + k];
        }
    });
}

void FaintStreakSearch::searchPicture(std::vector<FaintStreak>& finds)
{
    ++picture_;
    const nanoseconds passed = previousPicture_ ? now_.begin - *previousPicture_ : nanoseconds{};
    previousPicture_ = now_.begin;
    learned_ += passed;
    const bool learning = picture_ <= kFirstPictures || seconds(learned_) < kFirstSkySeconds;
    // The first pictures count alike, later ones less the older they are.
    const double weight = std::max(std::min(seconds(passed), kMostAtOnce) / (2 * kSkySeconds), 1.0 / static_cast<double>(picture_));
    const double brighter = compareWithSky(static_cast<float>(weight), learning);
    smoothExcess();
    // Also while learning: the first finds need to know which places were dark before them.
    addUpAlongLines();
    if (learning) return;
    // Lightning, a lamp or a new exposure. Light is everywhere then, and the steps between its
    // brightest places mean nothing.
    if (brighter > kSkyLitUp)
    {
        row_.clear();
        return;
    }
    ++counts_.pictures;
    now_.peaks = findPeaks();
    if (row_.size() == 3) row_.erase(row_.begin());
    row_.push_back(std::move(now_));
    if (row_.size() < 3) return;
    counts_.ready += passed;
    std::erase_if(open_, [this](const Open& open) { return seconds(row_.back().begin - open.last) > kStillOpenSeconds; });
    for (const Triple& triple : triplesInARow()) follow(triple, finds);
}

double FaintStreakSearch::compareWithSky(float weight, bool learning)
{
    const int channels = last_->format == PixelFormat::RGB888 ? 3 : 1;
    const float pixels = static_cast<float>(settings_.cellPixels * settings_.cellPixels * settings_.framesTogether);
    const float scale = 1 / (pixels * static_cast<float>(channels));
    // Even a picture without noise has the steps of its numbers.
    const float leastVariance = 0.35F / pixels;
    // What lights up for a moment teaches little about the sky.
    const float mostStep = learning ? 1e9F : 10.0F, mostSquare = learning ? 1e18F : 16.0F;
    std::array<int64_t, kMostRowBands> sums{};
    forEachRowBand(rowBands(last_->width, last_->height, BandShare::Quarter), kBorder, rows_ + kBorder,
        [this, weight, scale, leastVariance, mostStep, mostSquare, &sums](int band, int firstRow, int endRow) {
        std::vector<float> excess(static_cast<size_t>(columns_));
        for (int row = firstRow; row < endRow; ++row)
        {
            const size_t first = static_cast<size_t>(row) * static_cast<size_t>(stride_) + kBorder, count = static_cast<size_t>(columns_);
            const uint32_t* sum = sum_.data() + first;
            float* __restrict mean = mean_.data() + first;
            float* __restrict variance = variance_.data() + first;
            int16_t* out = excess_.data() + first;
            if (picture_ == 1)
            {
                for (size_t x = 0; x < count; ++x) mean[x] = static_cast<float>(static_cast<int32_t>(sum[x])) * scale;
                std::fill_n(variance, count, 0.0F);
                std::fill_n(out, count, int16_t{0});
                continue;
            }
            float* __restrict more = excess.data();
            for (size_t x = 0; x < count; ++x)
            {
                const float noise2 = higher(variance[x], leastVariance), noise = std::sqrt(noise2);
                const float difference = static_cast<float>(static_cast<int32_t>(sum[x])) * scale - mean[x];
                const float step = mostStep * noise;
                more[x] = higher(lower(difference / noise, kMostExcess), kLeastExcess) * kExcessUnit;
                mean[x] += weight * higher(lower(difference, step), -step);
                variance[x] = noise2 + weight * (lower(difference * difference, mostSquare * noise2) - noise2);
            }
            for (size_t x = 0; x < count; ++x) out[x] = static_cast<int16_t>(static_cast<int>(more[x]));
            int ofRow = 0;
            for (size_t x = 0; x < count; ++x) ofRow += out[x];
            sums[static_cast<size_t>(band)] += ofRow;
        }
    });
    int64_t all = std::accumulate(sums.begin(), sums.end(), int64_t{0});
    for (const size_t place : hidden_)
    {
        all -= excess_[place];
        excess_[place] = 0;
    }
    const double seen = static_cast<double>(columns_) * rows_ - static_cast<double>(hidden_.size());
    return static_cast<double>(all) / (std::max(1.0, seen) * kExcessUnit);
}

// The light of a streak is a little wider than one cell and seldom in the middle of it. So each
// cell first gets a part of its neighbours, with the weights 1 2 1 in both directions.
void FaintStreakSearch::smoothExcess()
{
    forEachRowBand(rowBands(last_->width, last_->height, BandShare::Quarter), kBorder, rows_ + kBorder, [this](int, int firstRow, int endRow) {
        const size_t count = static_cast<size_t>(columns_);
        for (int row = firstRow; row < endRow; ++row)
        {
            const size_t first = static_cast<size_t>(row) * static_cast<size_t>(stride_) + kBorder;
            const int16_t *here = excess_.data() + first, *above = here - stride_, *below = here + stride_;
            const int16_t *hereLeft = here - 1, *aboveLeft = above - 1, *belowLeft = below - 1;
            const int16_t *hereRight = here + 1, *aboveRight = above + 1, *belowRight = below + 1;
            int16_t* __restrict out = smooth_.data() + first;
            for (size_t x = 0; x < count; ++x)
                out[x] = static_cast<int16_t>((4 * here[x] + 2 * (hereLeft[x] + hereRight[x] + above[x] + below[x])
                    + aboveLeft[x] + aboveRight[x] + belowLeft[x] + belowRight[x]) >> 3);
        }
    });
}

void FaintStreakSearch::addUpAlongLines()
{
    std::vector<int16_t>& light = lightOf(picture_);
    forEachRowBand(rowBands(last_->width, last_->height, BandShare::Quarter), kBorder, rows_ + kBorder, [&](int, int firstRow, int endRow) {
        const size_t count = static_cast<size_t>(columns_);
        std::vector<int16_t> line(count);
        for (int row = firstRow; row < endRow; ++row)
        {
            const size_t first = static_cast<size_t>(row) * static_cast<size_t>(stride_) + kBorder;
            const int16_t* from = smooth_.data() + first;
            int16_t* __restrict sum = line.data();
            int16_t* __restrict most = light.data() + first;
            // A slow light is a round spot rather than a line.
            for (size_t x = 0; x < count; ++x) most[x] = static_cast<int16_t>((from[x] * kSpotScale) >> 16);
            for (size_t i = 0; i < line_.size(); ++i)
            {
                // Written out, so that the compiler works on many cells at once.
                static_assert(kLine == 7);
                const auto& step = line_[i];
                const int16_t *a = from + step[0], *b = from + step[1], *c = from + step[2], *d = from + step[3], *e = from + step[4],
                              *f = from + step[5], *g = from + step[6];
                const int16_t scale = lineScale_[i];
                for (size_t x = 0; x < count; ++x) sum[x] = static_cast<int16_t>(a[x] + b[x] + c[x] + d[x] + e[x] + f[x] + g[x]);
                for (size_t x = 0; x < count; ++x) sum[x] = static_cast<int16_t>((sum[x] * scale) >> 16);
                keepLarger(most, sum, count);
            }
        }
    });
}

std::vector<FaintStreakSearch::Peak> FaintStreakSearch::findPeaks() const
{
    const std::vector<int16_t>& light = light_[picture_ % kKept];
    const auto least = static_cast<int16_t>(kLeastLight * kLightUnit);
    std::array<std::vector<Peak>, kMostRowBands> parts;
    forEachRowBand(rowBands(last_->width, last_->height, BandShare::Quarter), kBorder, rows_ + kBorder, [&](int band, int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
            for (int x = kBorder; x < columns_ + kBorder; ++x)
            {
                const size_t place = static_cast<size_t>(y) * static_cast<size_t>(stride_) + static_cast<size_t>(x);
                const int16_t here = light[place];
                if (here < least) continue;
                // Of two that are alike, the first one counts.
                bool top = true;
                for (int dy = -kApart; dy <= kApart && top; ++dy)
                    for (int dx = -kApart; dx <= kApart; ++dx)
                    {
                        const int16_t other = light[place + static_cast<size_t>(dy * ptrdiff_t{stride_} + dx)];
                        if (other > here || (other == here && (dy < 0 || (dy == 0 && dx < 0)))) { top = false; break; }
                    }
                if (!top) continue;
                const int16_t* cell = smooth_.data() + place;
                const float spot = static_cast<float>(cell[0] * kSpotScale) / (65536 * kLightUnit);
                float line = 0;
                int direction = -1;
                for (size_t d = 0; d < line_.size(); ++d)
                {
                    int sum = 0;
                    for (const ptrdiff_t step : line_[d]) sum += cell[step];
                    if (const float along = static_cast<float>(sum * lineScale_[d]) / (65536 * kLightUnit); along > line)
                    {
                        line = along;
                        direction = static_cast<int>(d);
                    }
                }
                auto fx = static_cast<float>(x), fy = static_cast<float>(y);
                if (spot >= line)
                {
                    parts[static_cast<size_t>(band)].push_back({fx, fy, spot, -1});
                    continue;
                }
                // Along a streak the light is nearly the same everywhere, and the noise
                // decides where it is highest. The middle of the lit stretch stays in its place.
                const double angle = direction * std::numbers::pi / kDirections;
                const auto litCells = [&](int way) {
                    int cells = 0;
                    for (; cells < kLongest; ++cells)
                    {
                        const ptrdiff_t dx = std::lround(way * (cells + 1) * std::cos(angle)), dy = std::lround(way * (cells + 1) * std::sin(angle));
                        // The border is dark, so a stretch ends at the edge of the picture.
                        if (light[static_cast<size_t>(static_cast<ptrdiff_t>(place) + dy * stride_ + dx)] < kStillLit * here) break;
                    }
                    return cells;
                };
                const auto middle = static_cast<float>(litCells(1) - litCells(-1)) / 2;
                fx += middle * static_cast<float>(std::cos(angle));
                fy += middle * static_cast<float>(std::sin(angle));
                parts[static_cast<size_t>(band)].push_back({fx, fy, line, direction});
            }
    });
    std::vector<Peak> peaks;
    for (const auto& part : parts) peaks.insert(peaks.end(), part.begin(), part.end());
    const auto most = static_cast<size_t>(std::max(200.0, kPeaksPerCell * columns_ * rows_));
    if (peaks.size() > most)
    {
        std::nth_element(peaks.begin(), peaks.begin() + static_cast<ptrdiff_t>(most), peaks.end(), [](const Peak& a, const Peak& b) { return a.sigma > b.sigma; });
        peaks.resize(most);
    }
    std::sort(peaks.begin(), peaks.end(), [](const Peak& a, const Peak& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    return peaks;
}

float FaintStreakSearch::lightAt(const Peak& peak, int picturesAgo) const
{
    const std::vector<int16_t>& light = light_[(picture_ + kKept - static_cast<uint64_t>(picturesAgo)) % kKept];
    const ptrdiff_t place = static_cast<ptrdiff_t>(peak.y) * stride_ + static_cast<ptrdiff_t>(peak.x);
    int16_t most = 0;
    for (ptrdiff_t dy = -1; dy <= 1; ++dy)
        for (ptrdiff_t dx = -1; dx <= 1; ++dx) most = std::max(most, light[static_cast<size_t>(place + dy * stride_ + dx)]);
    return static_cast<float>(most) / kLightUnit;
}

std::vector<FaintStreakSearch::Triple> FaintStreakSearch::triplesInARow() const
{
    std::vector<Triple> triples;
    const double interval = seconds(row_[2].begin - row_[0].begin) / 2;
    const auto fastest = static_cast<float>(kFastest * interval / settings_.cellPixels);
    const auto slowest = std::max(kLeastStep, static_cast<float>(kSlowest * interval / settings_.cellPixels));
    const auto above = [](const Peak& peak, float y) { return peak.y < y; };
    const auto& firsts = row_[0].peaks;
    const auto& middles = row_[1].peaks;
    for (const Peak& last : row_[2].peaks)
    {
        for (auto first = std::lower_bound(firsts.begin(), firsts.end(), last.y - 2 * fastest, above);
             first != firsts.end() && first->y <= last.y + 2 * fastest; ++first)
        {
            const float dx = (last.x - first->x) / 2, dy = (last.y - first->y) / 2, step = std::hypot(dx, dy);
            if (step < slowest || step > fastest) continue;
            // In between, the light was in the middle. The place of a streak is less exact along its way than across it.
            const float x = first->x + dx, y = first->y + dy;
            const float along = std::clamp(0.5F * step, kBeside, kMostAlong);
            float nearest = 1;
            const Peak* middle = nullptr;
            for (auto peak = std::lower_bound(middles.begin(), middles.end(), y - along, above); peak != middles.end() && peak->y <= y + along; ++peak)
            {
                const float offX = peak->x - x, offY = peak->y - y;
                const float off = std::hypot((offX * dx + offY * dy) / (step * along), (offX * dy - offY * dx) / (step * kBeside));
                if (off > nearest) continue;
                nearest = off;
                middle = &*peak;
            }
            if (!middle) continue;
            const Triple triple{{&*first, middle, &last}, (first->sigma + middle->sigma + last.sigma) / std::sqrt(3.0F)};
            if (triple.sigma < settings_.minSigma) continue;
            const float way = angleOf(dx, dy);
            if (step >= 4 && std::any_of(triple.peaks.begin(), triple.peaks.end(), [&](const Peak* peak) {
                    return peak->direction >= 0 && between(static_cast<float>(peak->direction) * 180 / kDirections, way) > kBesideLine;
                })) continue;
            // Each place as it was three pictures before the light came by.
            if (lightAt(last, 3) > kLitBefore * last.sigma || lightAt(*middle, 4) > kLitBefore * middle->sigma
                || lightAt(*first, 5) > kLitBefore * first->sigma) continue;
            triples.push_back(triple);
        }
    }
    std::sort(triples.begin(), triples.end(), [](const Triple& a, const Triple& b) { return a.sigma > b.sigma; });
    return triples;
}

StreakPlace FaintStreakSearch::placeOf(const Peak& peak, const Picture& picture) const
{
    const auto onSensor = [this](float cell) { return (static_cast<double>(cell) - kBorder + 0.5) * settings_.cellPixels - 0.5; };
    return {picture.firstFrame, picture.lastFrame, picture.firstTime, picture.lastTime, onSensor(peak.x), onSensor(peak.y), static_cast<double>(peak.sigma)};
}

// Whether the triple lies where the find should be by now and moves the same way. A long
// line can be found at either end, so along the way the place may differ by its length.
bool FaintStreakSearch::goesOn(const Open& open, const Triple& triple) const
{
    const StreakPlace &first = open.streak.places.front(), &last = open.streak.places.back();
    const StreakPlace start = placeOf(*triple.peaks[0], row_[0]), end = placeOf(*triple.peaks[2], row_[2]);
    const double length = std::hypot(last.x - first.x, last.y - first.y);
    const double ux = (last.x - first.x) / length, uy = (last.y - first.y) / length;
    const double wayX = end.x - start.x, wayY = end.y - start.y, step = std::hypot(wayX, wayY) / 2;
    if (wayX * ux + wayY * uy < 2 * step * std::cos(kBesideLine * std::numbers::pi / 180)) return false;
    const double onX = end.x - last.x, onY = end.y - last.y;
    const double expected = open.streak.pixelsPerSecond * seconds(row_[2].begin - open.last);
    const double cell = settings_.cellPixels;
    return std::abs(onX * ux + onY * uy - expected) <= step + kLine * cell
        && std::abs(onX * uy - onY * ux) <= 3 * cell + 0.2 * expected;
}

void FaintStreakSearch::follow(const Triple& triple, std::vector<FaintStreak>& finds)
{
    auto open = std::find_if(open_.begin(), open_.end(), [&](const Open& other) { return goesOn(other, triple); });
    if (open == open_.end())
    {
        open = open_.insert(open_.end(), Open{{}, row_[0].begin, {}});
        open->streak.id = ++found_;
        open->streak.cellPixels = settings_.cellPixels;
        open->streak.timestampKnown = row_[0].timestampKnown;
        for (size_t i = 0; i < 2; ++i) open->streak.places.push_back(placeOf(*triple.peaks[i], row_[i]));
    }
    // The strongest place of each picture comes first and stays.
    else if (open->last == row_[2].begin) return;
    FaintStreak& streak = open->streak;
    streak.places.push_back(placeOf(*triple.peaks[2], row_[2]));
    open->last = row_[2].begin;
    streak.sigma = std::max(streak.sigma, static_cast<double>(triple.sigma));
    streak.testFrames = std::any_of(row_.begin(), row_.end(), [](const Picture& picture) { return picture.testFrames; }) || streak.testFrames;
    const StreakPlace &first = streak.places.front(), &last = streak.places.back();
    streak.pixelsPerSecond = std::hypot(last.x - first.x, last.y - first.y) / seconds(open->last - open->first);
    finds.push_back(streak);
}
