#include "detection/faint_flash_search.h"

#include "core/row_bands.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace {

constexpr int kLearningFrames = 40;
constexpr double kLearningSeconds = 2.0;
constexpr int kPrepareEvery = 10;
constexpr int kSpotsPerFrame = 25;
constexpr int kSamePlacePixels = 12;
constexpr int kSameSpotPixels = 8;
constexpr int kGapFrames = 4;
constexpr int kLeastEarlier = 4; // Frames that give the background of a spot.
constexpr float kStillLit = 6.0F; // The score from which a place counts as lit beside the brightest frame.
constexpr int kBorder = 8; // Half-size pixels left out at the picture's edge.
constexpr int kRoam = 6;   // Half-size pixels the scene may move before the maps are moved.
// How far moving air shifts a detail from frame to frame, in half-size
// pixels, after the average over a spot. Measured on the two nights of
// December 2026 (docs/fainter-live-detection.md).
constexpr float kAirShift = 0.5F;
// The assumed flicker counts as much as this many measured frames, and the
// measured one is an average over about the last kFlickerFrames.
constexpr int kAssumedFrames = 40, kFlickerFrames = 300;
constexpr float kLeastFlicker = 0.65F; // A variance: less was never measured on a real picture.
// Ground that flickers more than plain noise, and steep ground such as the
// Moon's edge, needs up to this share more than FaintSearchSettings::minScore.
constexpr float kRestlessShare = 8.0F / 7;
// The flicker expected from the steepness alone, in multiples of the noise,
// from which ground counts as steep: the Moon's edge has 11 to 13, the ground
// inside the disc at most about 3 (docs/fainter-live-detection.md).
constexpr float kSteepGround = 4.0F;
// Spots too weak to be listed can still show that a find moves, from this score on. A satellite
// shines about evenly, so only spots with this share of the find's own score count, and those
// from kClearTrace on always: noise and compressed video have many weak spots, three of them soon on a line.
constexpr float kTraceScore = 6.0F;
constexpr double kTraceShare = 0.85, kClearTrace = 8;
constexpr float kLongestStep = 5.0F; // Noise units one frame can teach the background.
constexpr double kFwhm = 2.3548;     // Of a Gaussian, in standard deviations.
// Shares of a point's width: the widest spot still called too sharp, and the narrowest that is not.
constexpr double kWidestSharp = 0.45, kNarrowestPoint = 0.7;
constexpr double kOverexposed = 0.98; // Of full scale.

// Persistent sensor hot-pixel detection (Feature-133 Part A).
constexpr float kHotSigma = 6.0F;
constexpr float kDarkNeighborSigma = 3.5F;
constexpr int kDarkNeighborsNeeded = 6;
constexpr uint8_t kHotConfirmHits = 3;
constexpr int kHotFullScanFrames = 8;
constexpr int kHotScanCycle = 64;
constexpr size_t kMaxHotCandidates = 8192;
constexpr size_t kMaxHotPixels = 16384;

float sampleAt(const Frame& frame, size_t i, int shift)
{
    if (frame.format == PixelFormat::Mono8) return frame.data[i];
    return static_cast<float>((frame.data[2 * i] | (frame.data[2 * i + 1] << 8)) >> shift);
}

// Robust frame-wide pixel noise estimated on a deterministic stride from 2x2
// checkerboards, excluding dead-zero and saturated quads.
float framePixelNoise(const Frame& frame, int shift)
{
    const int cols = frame.width - 1, rows = frame.height - 1;
    if (cols < 2 || rows < 2) return 0.5F;
    const int stepX = std::max(1, cols / 64);
    const int stepY = std::max(1, rows / 64);
    const float full = static_cast<float>(kOverexposed * frameMaxCode(frame));
    const size_t stride = static_cast<size_t>(frame.width);
    std::vector<float> diffs;
    diffs.reserve(4300);
    for (int y = 0; y < rows; y += stepY)
    {
        const size_t row = static_cast<size_t>(y) * stride;
        for (int x = 0; x < cols; x += stepX)
        {
            const size_t i = row + static_cast<size_t>(x);
            const float a = sampleAt(frame, i, shift);
            const float b = sampleAt(frame, i + 1, shift);
            const float c = sampleAt(frame, i + stride, shift);
            const float d = sampleAt(frame, i + stride + 1, shift);
            if (a == 0.0F && b == 0.0F && c == 0.0F && d == 0.0F) continue;
            if (a >= full || b >= full || c >= full || d >= full) continue;
            diffs.push_back(0.5F * std::abs(a - b - c + d));
        }
    }
    if (diffs.empty()) return 0.5F;
    const size_t mid = diffs.size() / 2;
    std::nth_element(diffs.begin(), diffs.begin() + static_cast<std::ptrdiff_t>(mid), diffs.end());
    float median = diffs[mid];
    if ((diffs.size() & 1U) == 0 && mid > 0)
    {
        const float lower = *std::max_element(diffs.begin(), diffs.begin() + static_cast<std::ptrdiff_t>(mid));
        median = 0.5F * (lower + median);
    }
    return std::max(0.5F, 1.4826F * median);
}

// Work on a map in bands of rows, each on its own thread (Feature-130).
template <class Work> // work(firstRow, endRow)
void inBands(int width, int height, const Work& work)
{
    forEachRowBand(rowBands(width, height, BandShare::Quarter), 0, height, [&](int, int firstRow, int endRow) { work(firstRow, endRow); });
}

// The same where the places do not depend on one another.
template <class Work> // work(place)
void atEachPlace(int width, int height, const Work& work)
{
    inBands(width, height, [&](int firstRow, int endRow) {
        const size_t end = static_cast<size_t>(endRow) * static_cast<size_t>(width);
        for (size_t i = static_cast<size_t>(firstRow) * static_cast<size_t>(width); i < end; ++i) work(i);
    });
}

// A separable Gaussian. Outside the picture counts as zero.
void blur(const std::vector<float>& in, std::vector<float>& out, std::vector<float>& work, int width, int height, double sigma)
{
    const int radius = std::max(1, static_cast<int>(std::ceil(3 * sigma)));
    std::vector<float> weight(static_cast<size_t>(radius) + 1);
    float sum = 0;
    for (int k = 0; k <= radius; ++k)
    {
        weight[static_cast<size_t>(k)] = static_cast<float>(std::exp(-0.5 * k * k / (sigma * sigma)));
        sum += (k ? 2 : 1) * weight[static_cast<size_t>(k)];
    }
    for (float& w : weight) w /= sum;
    const auto rowAt = [width](auto& map, int y) { return map.data() + static_cast<size_t>(y) * static_cast<size_t>(width); };
    work.resize(in.size());
    out.resize(in.size());
    inBands(width, height, [&](int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
        {
            const float* from = rowAt(in, y);
            float* to = rowAt(work, y);
            std::fill_n(to, width, 0.0F);
            for (int k = -radius; k <= radius; ++k)
            {
                const float w = weight[static_cast<size_t>(std::abs(k))];
                for (int x = std::max(0, -k), end = std::min(width, width - k); x < end; ++x) to[x] += w * from[x + k];
            }
        }
    });
    inBands(width, height, [&](int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
        {
            float* to = rowAt(out, y);
            std::fill_n(to, width, 0.0F);
            for (int k = std::max(-radius, -y); k <= std::min(radius, height - 1 - y); ++k)
            {
                const float w = weight[static_cast<size_t>(std::abs(k))];
                const float* from = rowAt(work, y + k);
                for (int x = 0; x < width; ++x) to[x] += w * from[x];
            }
        }
    });
}

// The map read between its pixels, by up to half a pixel, with a cubic that keeps small craters sharp.
void readBetween(const std::vector<float>& in, std::vector<float>& out, std::vector<float>& work, int width, int height, double dx, double dy)
{
    constexpr int reach = 2;
    const auto weights = [](double t) {
        std::array<float, 2 * reach + 1> w{};
        for (int k = -reach; k <= reach; ++k)
        {
            const double r = std::abs(k - t);
            w[static_cast<size_t>(k + reach)] = static_cast<float>(r < 1 ? (1.5 * r - 2.5) * r * r + 1 : r < 2 ? ((2.5 - 0.5 * r) * r - 4) * r + 2 : 0);
        }
        return w;
    };
    const auto wx = weights(dx), wy = weights(dy);
    const auto rowAt = [width](auto& map, int y) { return map.data() + static_cast<size_t>(y) * static_cast<size_t>(width); };
    work.resize(in.size());
    out.resize(in.size());
    inBands(width, height, [&](int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
        {
            const float* from = rowAt(in, y);
            float* to = rowAt(work, y);
            std::fill_n(to, width, 0.0F);
            for (int k = -reach; k <= reach; ++k)
            {
                const float w = wx[static_cast<size_t>(k + reach)];
                for (int x = reach; x < width - reach; ++x) to[x] += w * from[x + k];
            }
            for (const int x : {0, 1, width - 2, width - 1}) to[x] = from[x];
        }
    });
    inBands(width, height, [&](int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
        {
            float* to = rowAt(out, y);
            std::fill_n(to, width, 0.0F);
            for (int k = -reach; k <= reach; ++k)
            {
                const float w = wy[static_cast<size_t>(k + reach)];
                const float* from = rowAt(work, std::clamp(y + k, 0, height - 1));
                for (int x = 0; x < width; ++x) to[x] += w * from[x];
            }
        }
    });
}

} // namespace

const char* faintVerdictName(FaintVerdict verdict)
{
    switch (verdict)
    {
    case FaintVerdict::Possible: return "possible";
    case FaintVerdict::TooSharp: return "sharp";
    case FaintVerdict::Irregular: return "irregular";
    case FaintVerdict::Moving: return "moving";
    case FaintVerdict::Lasting: return "lasting";
    }
    return "possible";
}

FaintFlashSearch::FaintFlashSearch(FaintSearchSettings settings) : settings_(settings)
{
    settings_.pointWidthPixels = std::clamp(settings_.pointWidthPixels, 3.0, 12.0);
}

bool FaintFlashSearch::supports(const Frame& frame)
{
    return frame.format != PixelFormat::RGB888 && !isRawBayer(frame) && frameIsWhole(frame)
        && frame.width >= 2 * kCropSide && frame.height >= 2 * kCropSide;
}

void FaintFlashSearch::restart()
{
    now_ = 0;
    disturbedInARow_ = 0;
    previousTime_.reset();
    matched_.clear();
    recent_.clear();
    seen_.clear();
    open_.clear();
    hotCell_.clear();
    hotHits_.clear();
    hotCount_ = 0;
    hotScanRow_ = 2;
}

void FaintFlashSearch::resize(const Frame& frame)
{
    width_ = frame.width / 2;
    height_ = frame.height / 2;
    sensorWidth_ = frame.width;
    sensorHeight_ = frame.height;
    hotCell_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    hotHits_.clear();
    hotCount_ = 0;
    hotScanRow_ = 2;
    markMasked();
}

void FaintFlashSearch::markMasked()
{
    masked_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    if (settings_.mask.empty()) return;
    std::vector<uint8_t> sensor(static_cast<size_t>(sensorWidth_) * static_cast<size_t>(sensorHeight_));
    settings_.mask.fill(sensorWidth_, sensorHeight_, sensor.data());
    for (int y = 0; y < 2 * height_; ++y)
        for (int x = 0; x < 2 * width_; ++x)
            if (sensor[static_cast<size_t>(y) * static_cast<size_t>(sensorWidth_) + static_cast<size_t>(x)])
                masked_[static_cast<size_t>(y / 2) * static_cast<size_t>(width_) + static_cast<size_t>(x / 2)] = 1;
}

void FaintFlashSearch::leaveOut(const DetectionMask& mask, double ignoreAboveShare, int ignoreMarginPixels)
{
    settings_.mask = mask;
    settings_.ignoreAboveShare = ignoreAboveShare;
    settings_.ignoreMarginPixels = ignoreMarginPixels;
    if (width_ > 0) markMasked();
    // The sum of three frames would still hold light from a place that is left out now.
    matched_.clear();
    leftOutChanged_ = true;
}

bool FaintFlashSearch::maskedOnMap(int column, int row) const
{
    const int x = column + atX_, y = row + atY_;
    return x >= 0 && y >= 0 && x < width_ && y < height_
        && masked_[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)];
}

bool FaintFlashSearch::follow(double sceneX, double sceneY)
{
    sceneX_ = sceneX;
    sceneY_ = sceneY;
    if (now_ == 0)
    {
        originX_ = 0.5 * sceneX;
        originY_ = 0.5 * sceneY;
    }
    restX_ = 0.5 * sceneX - originX_;
    restY_ = 0.5 * sceneY - originY_;
    const bool move = std::max(std::abs(restX_), std::abs(restY_)) > kRoam;
    if (move)
    {
        const double columns = std::round(restX_), rows = std::round(restY_);
        if (std::abs(columns) < width_ && std::abs(rows) < height_) moveMaps(static_cast<int>(columns), static_cast<int>(rows));
        else restart();
        originX_ += columns;
        originY_ += rows;
        restX_ -= columns;
        restY_ -= rows;
    }
    atX_ = static_cast<int>(std::lround(restX_));
    atY_ = static_cast<int>(std::lround(restY_));
    restX_ -= atX_;
    restY_ -= atY_;
    return move;
}

// Places that come into view start with what was at the border, and learn from the beginning.
void FaintFlashSearch::moveMaps(int columns, int rows)
{
    const auto move = [&](auto& map) {
        if (map.size() != half_.size()) return;
        const auto before = map;
        inBands(width_, height_, [&](int firstRow, int endRow) {
            for (int y = firstRow; y < endRow; ++y)
            {
                const auto* from = before.data() + static_cast<size_t>(std::clamp(y - rows, 0, height_ - 1)) * static_cast<size_t>(width_);
                auto* to = map.data() + static_cast<size_t>(y) * static_cast<size_t>(width_);
                for (int x = 0; x < width_; ++x) to[x] = from[std::clamp(x - columns, 0, width_ - 1)];
            }
        });
    };
    for (Map* map : {&mean_, &variance_, &inverseNoise_, &flicker_, &flickerOfThree_, &scale_, &scaleOfThree_, &steepness_}) move(*map);
    for (Map& map : matched_) move(map);
    move(age_);
    for (int y = 0; y < height_; ++y)
        for (int x = 0; x < width_; ++x)
            if (x < columns || y < rows || x >= width_ + columns || y >= height_ + rows)
                age_[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)] = 0;
    for (Open& spot : open_)
    {
        spot.column += columns;
        spot.row += rows;
    }
}

bool FaintFlashSearch::isHotPixel(int x, int y) const
{
    const int cx = x / 2, cy = y / 2;
    if (cx < 0 || cy < 0 || cx >= width_ || cy >= height_) return false;
    const uint8_t bit = static_cast<uint8_t>(1U << (((y & 1) << 1) | (x & 1)));
    return (hotCell_[static_cast<size_t>(cy) * static_cast<size_t>(width_) + static_cast<size_t>(cx)] & bit) != 0;
}

void FaintFlashSearch::updateHotPixels(const Frame& frame)
{
    if (width_ <= 2 || height_ <= 2 || sensorWidth_ < 5 || sensorHeight_ < 5) return;
    const size_t cellCount = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    if (hotCell_.size() != cellCount) hotCell_.assign(cellCount, 0);
    if (hotCount_ >= kMaxHotPixels) return;

    const int shift = frameBitShift(frame);
    const float pixelNoise = framePixelNoise(frame, shift);
    const float preThresh = (kHotSigma - kDarkNeighborSigma) * pixelNoise;
    const size_t stride = static_cast<size_t>(frame.width);

    const bool fullScan = now_ < static_cast<uint64_t>(kHotFullScanFrames);
    const int rowBegin = fullScan ? 2 : hotScanRow_;
    const int rowsPerFrame = std::max(1, (sensorHeight_ - 4 + kHotScanCycle - 1) / kHotScanCycle);
    const int rowEnd = fullScan ? (sensorHeight_ - 2) : std::min(sensorHeight_ - 2, hotScanRow_ + rowsPerFrame);
    bool wrapped = false;
    if (!fullScan)
    {
        hotScanRow_ = rowEnd;
        if (hotScanRow_ >= sensorHeight_ - 2)
        {
            hotScanRow_ = 2;
            wrapped = true;
        }
    }

    const auto scanRange = [&](int firstRow, int endRow, std::vector<size_t>& found) {
        const int xEnd = sensorWidth_ - 2;
        for (int y = firstRow; y < endRow; ++y)
        {
            const size_t row = static_cast<size_t>(y) * stride;
            for (int x = 2; x < xEnd; ++x)
            {
                const size_t i = row + static_cast<size_t>(x);
                const float v = sampleAt(frame, i, shift);
                // Fast orthogonal pre-filter: a pixel with >= 6 of 8 dark neighbours
                // always has at least 2 dark orthogonal neighbours.
                const int highOrth = (v - sampleAt(frame, i - 1, shift) >= preThresh)
                    + (v - sampleAt(frame, i + 1, shift) >= preThresh)
                    + (v - sampleAt(frame, i - stride, shift) >= preThresh)
                    + (v - sampleAt(frame, i + stride, shift) >= preThresh);
                if (highOrth < 2) continue;
                if (x < 2 * width_ && y < 2 * height_ && isHotPixel(x, y)) continue;

                std::array<float, 16> outer{};
                size_t o = 0;
                for (int dx = -2; dx <= 2; ++dx) outer[o++] = sampleAt(frame, i - 2 * stride + dx, shift);
                outer[o++] = sampleAt(frame, i - stride - 2, shift);
                outer[o++] = sampleAt(frame, i - stride + 2, shift);
                outer[o++] = sampleAt(frame, i - 2, shift);
                outer[o++] = sampleAt(frame, i + 2, shift);
                outer[o++] = sampleAt(frame, i + stride - 2, shift);
                outer[o++] = sampleAt(frame, i + stride + 2, shift);
                for (int dx = -2; dx <= 2; ++dx) outer[o++] = sampleAt(frame, i + 2 * stride + dx, shift);
                std::sort(outer.begin(), outer.end());
                const float outerMed = 0.5F * (outer[7] + outer[8]);
                const float outerIqrSigma = 0.7413F * (outer[11] - outer[3]);
                const float localNoise = std::max(pixelNoise, outerIqrSigma);

                std::array<float, 8> neighbors{
                    sampleAt(frame, i - stride - 1, shift),
                    sampleAt(frame, i - stride, shift),
                    sampleAt(frame, i - stride + 1, shift),
                    sampleAt(frame, i - 1, shift),
                    sampleAt(frame, i + 1, shift),
                    sampleAt(frame, i + stride - 1, shift),
                    sampleAt(frame, i + stride, shift),
                    sampleAt(frame, i + stride + 1, shift),
                };
                const float darkLimit = outerMed + kDarkNeighborSigma * localNoise;
                int darkCount = 0;
                for (const float n : neighbors)
                    if (n <= darkLimit) ++darkCount;
                if (darkCount < kDarkNeighborsNeeded) continue;
                std::sort(neighbors.begin(), neighbors.end());
                const float med = 0.5F * (neighbors[3] + neighbors[4]);
                if (v - med >= kHotSigma * localNoise) found.push_back(i);
            }
        }
    };

    std::vector<size_t> hits;
    if (fullScan)
    {
        std::array<std::vector<size_t>, kMostRowBands> bands;
        forEachRowBand(rowBands(sensorWidth_, rowEnd - rowBegin, BandShare::Quarter), rowBegin, rowEnd,
            [&](int band, int firstRow, int endRow) { scanRange(firstRow, endRow, bands[static_cast<size_t>(band)]); });
        for (const auto& band : bands) hits.insert(hits.end(), band.begin(), band.end());
    }
    else scanRange(rowBegin, rowEnd, hits);

    for (const size_t key : hits)
    {
        const int y = static_cast<int>(key / stride);
        const int x = static_cast<int>(key - static_cast<size_t>(y) * stride);
        if (x >= 2 * width_ || y >= 2 * height_) continue;
        const size_t cell = static_cast<size_t>(y / 2) * static_cast<size_t>(width_) + static_cast<size_t>(x / 2);
        const uint8_t bit = static_cast<uint8_t>(1U << (((y & 1) << 1) | (x & 1)));
        if (hotCell_[cell] & bit) continue;
        auto it = hotHits_.find(key);
        if (it == hotHits_.end())
        {
            if (hotHits_.size() >= kMaxHotCandidates) continue;
            hotHits_.emplace(key, HotHits{});
            continue;
        }
        it->second.thisRound = true;
        if (++it->second.count >= kHotConfirmHits && hotCount_ < kMaxHotPixels)
        {
            hotCell_[cell] |= bit;
            ++hotCount_;
            hotHits_.erase(it);
            if (now_ > 0 && now_ < static_cast<uint64_t>(kLearningFrames) && age_.size() == cellCount)
            {
                const int mx = x / 2 - atX_, my = y / 2 - atY_;
                if (mx >= 0 && my >= 0 && mx < width_ && my < height_)
                    age_[static_cast<size_t>(my) * static_cast<size_t>(width_) + static_cast<size_t>(mx)] = 0;
            }
        }
    }
    // A round looks at each pixel once. A hot pixel that appears during the watch is
    // seen again in every round, and one that a round did not see again is forgotten.
    if (wrapped)
        std::erase_if(hotHits_, [](auto& entry) { return !std::exchange(entry.second.thisRound, false); });
}

void FaintFlashSearch::halve(const Frame& frame)
{
    const int shift = frameBitShift(frame);
    const size_t stride = static_cast<size_t>(frame.width);
    half_.resize(static_cast<size_t>(width_) * static_cast<size_t>(height_));
    inBands(width_, height_, [&](int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
        {
            const int sy = std::clamp(y + atY_, 0, height_ - 1);
            const size_t top = 2 * static_cast<size_t>(sy) * stride;
            const size_t hotRow = static_cast<size_t>(sy) * static_cast<size_t>(width_);
            float* row = half_.data() + static_cast<size_t>(y) * static_cast<size_t>(width_);
            for (int x = 0; x < width_; ++x)
            {
                const int sx = std::clamp(x + atX_, 0, width_ - 1);
                const size_t i = top + 2 * static_cast<size_t>(sx);
                const uint8_t hot = hotCell_[hotRow + static_cast<size_t>(sx)];
                if (hot == 0)
                {
                    row[x] = 0.25F * (sampleAt(frame, i, shift) + sampleAt(frame, i + 1, shift)
                        + sampleAt(frame, i + stride, shift) + sampleAt(frame, i + stride + 1, shift));
                    continue;
                }
                float sum = 0.0F;
                int count = 0;
                if (!(hot & 1U)) { sum += sampleAt(frame, i, shift); ++count; }
                if (!(hot & 2U)) { sum += sampleAt(frame, i + 1, shift); ++count; }
                if (!(hot & 4U)) { sum += sampleAt(frame, i + stride, shift); ++count; }
                if (!(hot & 8U)) { sum += sampleAt(frame, i + stride + 1, shift); ++count; }
                if (count > 0)
                {
                    row[x] = sum / static_cast<float>(count);
                    continue;
                }
                // All 4 pixels in the 2x2 cell are hot: average non-hot pixels on the 12-pixel perimeter.
                const int x0 = 2 * sx, y0 = 2 * sy;
                for (int dy = -1; dy <= 2; ++dy)
                    for (int dx = -1; dx <= 2; ++dx)
                    {
                        if (dx >= 0 && dx <= 1 && dy >= 0 && dy <= 1) continue;
                        const int px = x0 + dx, py = y0 + dy;
                        if (px < 0 || py < 0 || px >= frame.width || py >= frame.height) continue;
                        if (px < 2 * width_ && py < 2 * height_ && isHotPixel(px, py)) continue;
                        sum += sampleAt(frame, static_cast<size_t>(py) * stride + static_cast<size_t>(px), shift);
                        ++count;
                    }
                row[x] = count > 0 ? sum / static_cast<float>(count)
                    : 0.25F * (sampleAt(frame, i, shift) + sampleAt(frame, i + 1, shift)
                        + sampleAt(frame, i + stride, shift) + sampleAt(frame, i + stride + 1, shift));
            }
        }
    });
}

void FaintFlashSearch::subtractMean()
{
    difference_ = half_;
    if (mean_.size() != half_.size()) return;
    const bool between = std::max(std::abs(restX_), std::abs(restY_)) > 0.01;
    if (between) readBetween(mean_, score_, work_, width_, height_, -restX_, -restY_);
    const float* expected = between ? score_.data() : mean_.data();
    atEachPlace(width_, height_, [expected, to = difference_.data()](size_t i) { to[i] -= expected[i]; });
    if (settings_.mask.empty()) return;
    // What is under the mask says nothing about the ground beside it.
    for (int y = 0; y < height_; ++y)
        for (int x = 0; x < width_; ++x)
            if (maskedOnMap(x, y)) difference_[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)] = 0;
}

// A flash teaches the background very little: one frame counts for at most
// kLongestStep. A picture that has changed for good is still learned. Ground under
// the mask cannot be seen: it is forgotten in as many frames as it was learned, and
// learned again when it comes out.
void FaintFlashSearch::learn(double rate)
{
    const auto learnRow = [&](int y) {
        for (int x = std::max(0, -atX_); x < std::min(width_, width_ - atX_); ++x)
        {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
            if (maskedOnMap(x, y))
            {
                if (age_[i] > 0) --age_[i];
                continue;
            }
            if (age_[i] == 0)
            {
                mean_[i] = half_[i];
                variance_[i] = 0;
                age_[i] = 1;
                continue;
            }
            const bool young = age_[i] < kLearningFrames;
            const float a = young ? 1.0F / static_cast<float>(++age_[i]) : static_cast<float>(rate);
            const float limit = kLongestStep * std::sqrt(variance_[i]) + 1.0F;
            const float r = std::clamp(difference_[i], -limit, limit);
            mean_[i] += a * r;
            variance_[i] += a * (r * r - variance_[i]);
        }
    };
    inBands(width_, height_, [&](int firstRow, int endRow) {
        for (int y = std::max(firstRow, -atY_); y < std::min(endRow, height_ - atY_); ++y) learnRow(y);
    });
}

void FaintFlashSearch::fillHidden()
{
    if (settings_.mask.empty()) return;
    constexpr double reach = 2.0;       // Half-size pixels.
    constexpr float fromAfar = 0.001F;  // Deep under the mask, the average of the whole picture.
    const size_t size = half_.size();
    Map known(size), weight, ground(size), smooth;
    double count = 0;
    for (int y = 0; y < height_; ++y)
        for (int x = 0; x < width_; ++x)
        {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
            known[i] = age_[i] == 0 && maskedOnMap(x, y) ? 0.0F : 1.0F;
            count += known[i];
        }
    if (count == 0 || count == static_cast<double>(size)) return;
    blur(known, weight, work_, width_, height_, reach);
    for (Map* map : {&mean_, &variance_})
    {
        double sum = 0;
        for (size_t i = 0; i < size; ++i) sum += ground[i] = known[i] * (*map)[i];
        const float average = static_cast<float>(sum / count);
        blur(ground, smooth, work_, width_, height_, reach);
        for (size_t i = 0; i < size; ++i)
            if (known[i] == 0) (*map)[i] = (smooth[i] + fromAfar * average) / (weight[i] + fromAfar);
    }
}

bool FaintFlashSearch::inView(int column, int row) const
{
    const int x = column + atX_, y = row + atY_;
    return x >= kBorder && y >= kBorder && x < width_ - kBorder && y < height_ - kBorder && !maskedOnMap(column, row);
}

// What changes slowly: the noise and the part of the picture that is watched.
void FaintFlashSearch::prepare()
{
    fillHidden();
    const size_t size = mean_.size();
    Map noise(size);
    atEachPlace(width_, height_, [&](size_t i) { noise[i] = std::max(0.25F, variance_[i]); });
    blur(noise, inverseNoise_, work_, width_, height_, 4.0);
    // Near the picture's border the blurred noise is too small; the border is not watched.
    atEachPlace(width_, height_, [&](size_t i) { inverseNoise_[i] = 1.0F / std::sqrt(std::max(noise[i], inverseNoise_[i])); });

    const float ceiling = settings_.ignoreAboveShare > 0 && !recent_.empty()
        ? static_cast<float>(settings_.ignoreAboveShare * frameMaxCode(*recent_.back())) : 1e30F;
    watched_.resize(size);
    const int margin = (settings_.ignoreMarginPixels + 1) / 2;
    inBands(width_, height_, [&](int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
            for (int x = 0; x < width_; ++x)
            {
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
                watched_[i] = x >= kBorder && y >= kBorder && x < width_ - kBorder && y < height_ - kBorder && inView(x, y) && age_[i] >= kLearningFrames;
            }
        // A bright place just outside the band reaches into it.
        for (int y = std::max(0, firstRow - margin); y < std::min(height_, endRow + margin); ++y)
            for (int x = 0; x < width_; ++x)
            {
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
                if (mean_[i] <= ceiling) continue;
                // Only the rim of a bright area needs to be grown.
                const bool inside = x > 0 && y > 0 && x + 1 < width_ && y + 1 < height_ && mean_[i - 1] > ceiling && mean_[i + 1] > ceiling
                    && mean_[i - static_cast<size_t>(width_)] > ceiling && mean_[i + static_cast<size_t>(width_)] > ceiling;
                const int grow = inside ? 0 : margin;
                for (int v = std::max(firstRow, y - grow); v <= std::min(endRow - 1, y + grow); ++v)
                    for (int u = std::max(0, x - grow); u <= std::min(width_ - 1, x + grow); ++u)
                        watched_[static_cast<size_t>(v) * static_cast<size_t>(width_) + static_cast<size_t>(u)] = 0;
            }
    });
}

FaintFlashSearch::Map FaintFlashSearch::assumedFlicker()
{
    Map smooth, flicker(mean_.size(), 0.0F), steepness;
    blur(mean_, smooth, work_, width_, height_, 1.5);
    inBands(width_, height_, [&](int firstRow, int endRow) {
        for (int y = std::max(1, firstRow); y < std::min(height_ - 1, endRow); ++y)
            for (int x = 1; x + 1 < width_; ++x)
            {
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
                const float dx = 0.5F * (smooth[i + 1] - smooth[i - 1]);
                const float dy = 0.5F * (smooth[i + static_cast<size_t>(width_)] - smooth[i - static_cast<size_t>(width_)]);
                flicker[i] = kAirShift * std::sqrt(dx * dx + dy * dy) * inverseNoise_[i];
            }
    });
    const double sigma = 0.5 * settings_.pointWidthPixels / kFwhm;
    const float gain = static_cast<float>(2 * std::sqrt(std::numbers::pi) * sigma);
    blur(flicker, steepness, work_, width_, height_, sigma);
    atEachPlace(width_, height_, [&](size_t i) { steepness[i] = 1.0F + gain * steepness[i] * gain * steepness[i]; });
    return steepness;
}

// A flash teaches the flicker very little: it counts for at most kLongestStep.
void FaintFlashSearch::learnFlicker(const Map& matched, Map& flicker) const
{
    const float a = 1.0F / static_cast<float>(std::min(kFlickerFrames, kAssumedFrames + flickerFrames_));
    atEachPlace(width_, height_, [&](size_t i) {
        if (watched_[i]) flicker[i] += a * (std::min(matched[i] * matched[i], kLongestStep * kLongestStep * flicker[i]) - flicker[i]);
    });
}

float FaintFlashSearch::leastScore(const Map& scale, size_t place) const
{
    const float restless = std::max(1.0F / scale[place], std::sqrt(steepness_[place]) / kSteepGround);
    return static_cast<float>(settings_.minScore) * std::clamp(restless, 1.0F, kRestlessShare);
}

// A place counts at least as restless as its surroundings, so that no spot
// passes only because its own flicker was measured a little too small.
void FaintFlashSearch::scaleByFlicker(const Map& flicker, Map& scale)
{
    blur(flicker, scale, work_, width_, height_, 2.0);
    atEachPlace(width_, height_, [&](size_t i) { scale[i] = 1.0F / std::sqrt(std::max({kLeastFlicker, scale[i], flicker[i]})); });
}

void FaintFlashSearch::match()
{
    Map difference(half_.size());
    atEachPlace(width_, height_, [&](size_t i) { difference[i] = watched_[i] ? std::clamp(difference_[i] * inverseNoise_[i], -4.0F, 40.0F) : 0.0F; });
    const double sigma = 0.5 * settings_.pointWidthPixels / kFwhm;
    const float gain = static_cast<float>(2 * std::sqrt(std::numbers::pi) * sigma);
    // Slow changes of brightness, such as thin cloud, are wider than a spot.
    Map around, spot;
    blur(difference, around, work_, width_, height_, 3 * sigma);
    atEachPlace(width_, height_, [&](size_t i) { difference[i] -= around[i]; });
    blur(difference, spot, work_, width_, height_, sigma);
    atEachPlace(width_, height_, [&](size_t i) { spot[i] = watched_[i] ? spot[i] * gain : 0.0F; });
    matched_.push_back(std::move(spot));
    if (matched_.size() > 3) matched_.pop_front();
}

void FaintFlashSearch::collect(const FramePtr& frame)
{
    struct Peak
    {
        float score;
        int column, row, summed;
    };
    struct Found
    {
        std::vector<Peak> peaks, traces;
    };
    std::vector<Peak> peaks, traces;
    const float least = std::min(kTraceScore, static_cast<float>(settings_.minScore));
    const auto searchRows = [&](const Map& map, const Map& scale, int summed, int firstRow, int endRow, Found& found) {
        constexpr int r = 3;
        for (int y = std::max(kBorder, firstRow); y < std::min(height_ - kBorder, endRow); ++y)
            for (int x = kBorder; x < width_ - kBorder; ++x)
            {
                const size_t place = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
                const float value = map[place];
                if (value < least) continue;
                const bool listed = value >= leastScore(scale, place);
                if (!listed && summed > 1) continue;
                bool highest = true;
                for (int v = y - r; highest && v <= y + r; ++v)
                    for (int u = x - r; highest && u <= x + r; ++u)
                        highest = map[static_cast<size_t>(v) * static_cast<size_t>(width_) + static_cast<size_t>(u)] <= value;
                if (highest && inView(x, y)) (listed ? found.peaks : found.traces).push_back({value, x, y, summed});
            }
    };
    const auto search = [&](const Map& map, const Map& scale, int summed) {
        std::array<Found, kMostRowBands> bands;
        forEachRowBand(rowBands(width_, height_, BandShare::Quarter), 0, height_, [&](int band, int firstRow, int endRow) {
            searchRows(map, scale, summed, firstRow, endRow, bands[static_cast<size_t>(band)]);
        });
        // From top to bottom, as in one pass.
        for (const Found& found : bands)
        {
            peaks.insert(peaks.end(), found.peaks.begin(), found.peaks.end());
            traces.insert(traces.end(), found.traces.begin(), found.traces.end());
        }
    };
    if (flickerFrames_ % kPrepareEvery == 0)
    {
        steepness_ = assumedFlicker();
        // Ground that comes out from under the mask begins with the flicker assumed for it.
        if (!settings_.mask.empty())
            for (size_t i = 0; i < age_.size(); ++i)
                if (age_[i] < kLearningFrames) flicker_[i] = flickerOfThree_[i] = steepness_[i];
        scaleByFlicker(flicker_, scale_);
        scaleByFlicker(flickerOfThree_, scaleOfThree_);
    }
    score_.resize(half_.size());
    const Map& latest = matched_.back();
    atEachPlace(width_, height_, [&](size_t i) { score_[i] = latest[i] * scale_[i]; });
    search(score_, scale_, 1);
    learnFlicker(matched_.back(), flicker_);
    if (matched_.size() == 3)
    {
        const Map& first = matched_[0];
        const Map& second = matched_[1];
        atEachPlace(width_, height_, [&](size_t i) { score_[i] = (first[i] + second[i] + latest[i]) * std::numbers::inv_sqrt3_v<float>; });
        learnFlicker(score_, flickerOfThree_);
        atEachPlace(width_, height_, [&](size_t i) { score_[i] *= scaleOfThree_[i]; });
        search(score_, scaleOfThree_, 3);
    }
    ++flickerFrames_;
    if (peaks.size() > kSpotsPerFrame)
    {
        ++counts_.disturbed;
        // The picture has changed for good: learn it again.
        if (++disturbedInARow_ >= kLearningFrames) restart();
        return;
    }
    disturbedInARow_ = 0;
    ++counts_.searched;
    std::sort(peaks.begin(), peaks.end(), [](const Peak& a, const Peak& b) { return a.score > b.score; });
    for (const Peak& peak : peaks) see(frame, peak.column, peak.row, peak.score, peak.summed);
    if (traces.size() > kSpotsPerFrame) return;
    for (const Peak& trace : traces)
    {
        const int x = 2 * (trace.column + atX_) + 1, y = 2 * (trace.row + atY_) + 1;
        if (openAt(x, y) == open_.end() && shapeAt(x, y, 1, 0).verdict != FaintVerdict::TooSharp) seen_.push_back({now_, x, y, trace.score});
    }
}

std::vector<FaintFlashSearch::Open>::iterator FaintFlashSearch::openAt(int x, int y)
{
    return std::find_if(open_.begin(), open_.end(), [&](const Open& o) {
        return std::abs(o.flash.x - x) <= o.reach && std::abs(o.flash.y - y) <= o.reach && now_ - o.last <= kGapFrames;
    });
}

// The strongest spots come first, so a weaker one beside them belongs to them.
void FaintFlashSearch::see(const FramePtr& frame, int column, int row, double score, int summed)
{
    const int x = 2 * (column + atX_) + 1, y = 2 * (row + atY_) + 1;
    const auto near = openAt(x, y);
    // A sum of three frames still holds the light of a frame that is over.
    if (near != open_.end() && near->last == now_) return;
    if (near != open_.end() && (summed == 3 || score <= near->flash.score))
    {
        if (summed == 1 || near->flash.framesSummed == 3) near->last = now_;
        return;
    }
    // A flash that is already lit is compared with the frames before it.
    const bool known = near != open_.end();
    const int lit = known ? static_cast<int>(now_ - near->first) : 0;
    if (known && static_cast<int>(recent_.size()) - summed - lit <= kLeastEarlier)
    {
        near->last = now_;
        return;
    }
    const Shape shape = shapeAt(x, y, summed, lit);
    if (shape.verdict != FaintVerdict::TooSharp) seen_.push_back({now_, x, y, score});

    Open spot = known ? std::move(*near) : Open{};
    if (!known) spot.first = now_;
    spot.last = now_;
    spot.peak = now_;
    spot.column = column;
    spot.row = row;
    // An overexposed flash is wide, and a shaking picture moves its middle.
    spot.reach = shape.overexposed ? std::max(kSameSpotPixels, static_cast<int>(std::lround(2 * shape.width))) : kSameSpotPixels;
    FaintFlash& flash = spot.flash;
    flash.verdict = shape.verdict;
    flash.frameIndex = frame->frameIndex;
    flash.timestamp = frame->timestamp;
    flash.timestampKnown = frame->timestampKnown;
    flash.x = x;
    flash.y = y;
    flash.groundX = static_cast<int>(std::lround(x - sceneX_));
    flash.groundY = static_cast<int>(std::lround(y - sceneY_));
    flash.score = score;
    flash.framesSummed = summed;
    flash.heightAdu = shape.height;
    flash.backgroundAdu = shape.background;
    flash.widthPixels = shape.width;
    const size_t place = static_cast<size_t>(row) * static_cast<size_t>(width_) + static_cast<size_t>(column);
    flash.searchWidthPixels = settings_.pointWidthPixels;
    flash.light.clear();
    flash.lightFrames.clear();
    for (size_t i = 0; i < matched_.size(); ++i)
    {
        flash.light.push_back(matched_[i][place] * scale_[place]);
        flash.lightFrames.push_back(recent_[recent_.size() - matched_.size() + i]->frameIndex);
    }
    spot.peakLight = flash.light.size() - 1;
    // The brightest frame need not be the first one.
    int before = std::max(lit, summed - 1), inARow = 0;
    while (static_cast<size_t>(inARow) < spot.peakLight && flash.light[spot.peakLight - 1 - static_cast<size_t>(inARow)] >= kStillLit) ++inARow;
    before = std::min(std::max(before, inARow), static_cast<int>(recent_.size()) - 1);
    spot.framesBefore = before;
    const Frame& firstLit = *recent_[recent_.size() - 1 - static_cast<size_t>(before)];
    flash.firstLitFrame = firstLit.frameIndex;
    flash.litBefore = frame->intervalTime() - firstLit.intervalTime();
    // Also for a spot that looked too sharp before: recent_ still has its frames.
    if (flash.crops.empty() && flash.verdict != FaintVerdict::TooSharp)
    {
        const int fullWidth = frame->width, fullHeight = frame->height;
        flash.cropX = std::clamp(x - kCropSide / 2, 0, fullWidth - kCropSide);
        flash.cropY = std::clamp(y - kCropSide / 2, 0, fullHeight - kCropSide);
        for (const FramePtr& earlier : recent_) addCrop(flash, *earlier);
    }
    if (!flash.crops.empty()) flash.peakCrop = flash.crops.size() - 1;
    if (known) *near = std::move(spot);
    else open_.push_back(std::move(spot));
}

// Compares two explanations of the light around a place: a spot as wide as a
// point of light, and one that is too narrow to have come through the
// telescope. The background is the mean of earlier frames.
FaintFlashSearch::Shape FaintFlashSearch::shapeAt(int x, int y, int summed, int lit) const
{
    constexpr int reach = 12, side = 2 * reach + 1;
    Shape shape;
    const int count = static_cast<int>(recent_.size());
    const int earlier = count - summed - lit - 1; // One frame between, for a flash that began late in it.
    const Frame& last = *recent_.back();
    if (earlier < kLeastEarlier || x < reach || y < reach || x + reach >= last.width || y + reach >= last.height) return shape;
    const int shift = frameBitShift(last);
    const double full = kOverexposed * frameMaxCode(last);
    std::array<double, side * side> d{};
    double background = 0, spread = 0;
    for (int v = 0; v < side; ++v)
        for (int u = 0; u < side; ++u)
        {
            const size_t i = static_cast<size_t>(y + v - reach) * static_cast<size_t>(last.width) + static_cast<size_t>(x + u - reach);
            double sum = 0, squares = 0, light = 0;
            for (int k = 0; k < earlier; ++k)
            {
                const double value = sampleAt(*recent_[static_cast<size_t>(k)], i, shift);
                sum += value;
                squares += value * value;
            }
            for (int k = count - summed; k < count; ++k)
            {
                const double value = sampleAt(*recent_[static_cast<size_t>(k)], i, shift);
                light += value;
                shape.overexposed = shape.overexposed || value >= full;
            }
            const double mean = sum / earlier;
            d[static_cast<size_t>(v * side + u)] = light / summed - mean;
            background += mean;
            spread += (squares - earlier * mean * mean) / (earlier - 1);
        }
    shape.background = background / (side * side);
    const double noise = std::max(0.3, spread / (side * side)) * (1.0 / summed + 1.0 / earlier);
    double level = 0;
    int ring = 0;
    for (int v = 0; v < side; ++v)
        for (int u = 0; u < side; ++u)
            if (std::hypot(u - reach, v - reach) > reach - 2) { level += d[static_cast<size_t>(v * side + u)]; ++ring; }
    level /= ring;
    for (double& value : d) value -= level;

    struct Fit
    {
        double explained{0}, width{0}, height{0}, x{0}, y{0};
    };
    // The best spot of this width with its centre within range of the place.
    const auto fit = [&](Fit& best, double width, double range, double step) {
        const int support = std::max(2, static_cast<int>(std::ceil(1.3 * width)));
        const double k = 4 * std::numbers::ln2 / (width * width);
        for (double cy = -range; cy <= range; cy += step)
            for (double cx = -range; cx <= range; cx += step)
            {
                double product = 0, square = 0;
                const int u0 = std::max(0, static_cast<int>(std::floor(reach + cx)) - support), u1 = std::min(side - 1, static_cast<int>(std::ceil(reach + cx)) + support);
                const int v0 = std::max(0, static_cast<int>(std::floor(reach + cy)) - support), v1 = std::min(side - 1, static_cast<int>(std::ceil(reach + cy)) + support);
                for (int v = v0; v <= v1; ++v)
                    for (int u = u0; u <= u1; ++u)
                    {
                        const double du = u - reach - cx, dv = v - reach - cy, t = std::exp(-k * (du * du + dv * dv));
                        product += t * d[static_cast<size_t>(v * side + u)];
                        square += t * t;
                    }
                if (product <= 0) continue;
                const double explained = product * product / square / noise;
                if (explained > best.explained) best = {explained, width, product / square, cx, cy};
            }
    };
    const double w = settings_.pointWidthPixels;
    Fit wide, narrow;
    for (const double width : {kNarrowestPoint * w, w, 1.5 * w}) fit(wide, width, 3, 1);
    // The top of an overexposed flash is cut off, so it looks wider.
    if (shape.overexposed)
        for (const double width : {2 * w, 3 * w}) fit(wide, width, 3, 1);
    for (const double width : {1.0, 0.3 * w, kWidestSharp * w}) fit(narrow, width, 4, 0.5);
    shape.width = wide.width;
    shape.height = wide.height;
    if (narrow.explained > wide.explained)
    {
        shape.verdict = FaintVerdict::TooSharp;
        shape.width = narrow.width;
        shape.height = narrow.height;
        return shape;
    }
    // What the spot leaves over near it, beyond the noise.
    double rest = 0;
    int pixels = 0;
    const double k = 4 * std::numbers::ln2 / (wide.width * wide.width);
    for (int v = 0; v < side; ++v)
        for (int u = 0; u < side; ++u)
        {
            const double du = u - reach - wide.x, dv = v - reach - wide.y, r2 = du * du + dv * dv;
            if (r2 > 4 * w * w) continue;
            const double left = d[static_cast<size_t>(v * side + u)] - wide.height * std::exp(-k * r2);
            rest += left * left / noise;
            ++pixels;
        }
    if (rest - pixels > 0.5 * wide.explained + 4 * std::sqrt(2.0 * pixels)) shape.verdict = FaintVerdict::Irregular;
    return shape;
}

int FaintFlashSearch::stillLit(const Open& open)
{
    const std::vector<float>& light = open.flash.light;
    int lit = 0;
    for (size_t i = open.peakLight + 1; i < light.size() && light[i] >= kStillLit; ++i) ++lit;
    return lit;
}

// Three spots on different frames that one steady motion explains. It must have
// carried the light away from its place: a flash that shakes with the picture
// makes a short row too, and one that fades is still lit where it was.
bool FaintFlashSearch::moves(const Open& open) const
{
    const FaintFlash& flash = open.flash;
    const Seen spot{open.peak, flash.x, flash.y, flash.score};
    const double least = std::min(kClearTrace, kTraceShare * spot.score);
    const double away = 2 * std::max(settings_.pointWidthPixels, flash.widthPixels);
    const int lit = stillLit(open);
    for (const Seen& other : seen_)
    {
        const double frames = static_cast<double>(other.frame) - static_cast<double>(spot.frame);
        if (other.score < least || frames == 0 || std::abs(frames) > 15) continue;
        const double vx = (other.x - spot.x) / frames, vy = (other.y - spot.y) / frames, speed = std::hypot(vx, vy);
        if (speed < 2) continue;
        for (const Seen& third : seen_)
        {
            const double k = static_cast<double>(third.frame) - static_cast<double>(spot.frame);
            if (third.score < least || k == 0 || k == frames || std::abs(k) > kDecisionFrames) continue;
            // Beside its neighbour in time, a satellite's streak can still reach the place one frame later.
            const int still = std::min(std::abs(frames), std::abs(k)) <= 2 ? lit - 1 : lit;
            const double length = speed * (std::max({0.0, frames, k}) - std::min({0.0, frames, k}));
            if (still * speed > away || length <= away) continue;
            if (std::hypot(third.x - spot.x - k * vx, third.y - spot.y - k * vy) <= 6 + 0.25 * speed) return true;
        }
    }
    return false;
}

void FaintFlashSearch::addCrop(FaintFlash& flash, const Frame& frame) const
{
    Frame crop;
    static_cast<FrameInfo&>(crop) = frame;
    crop.width = crop.height = kCropSide;
    const size_t bytes = static_cast<size_t>(bytesPerPixel(frame.format)), rowBytes = kCropSide * bytes;
    crop.data.resize(kCropSide * rowBytes);
    for (int y = 0; y < kCropSide; ++y)
    {
        const size_t from = (static_cast<size_t>(flash.cropY + y) * static_cast<size_t>(frame.width) + static_cast<size_t>(flash.cropX)) * bytes;
        std::copy_n(frame.data.begin() + static_cast<std::ptrdiff_t>(from), rowBytes,
            crop.data.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(y) * rowBytes));
    }
    flash.crops.push_back(std::move(crop));
}

bool FaintFlashSearch::stays(const FaintFlash& flash)
{
    constexpr size_t many = 8;       // Frames averaged for the light before and after.
    constexpr size_t longest = 10;   // Frames after the brightest that may belong to any flash.
    constexpr int away = 20, reach = 2;
    if (flash.peakCrop < many + 2 || flash.crops.size() <= flash.peakCrop + kLeastAfter) return false;
    // The light in a small square on each frame.
    const auto lightAt = [&](int centreX, int centreY) {
        std::vector<double> light;
        for (const Frame& crop : flash.crops)
        {
            double sum = 0;
            for (int y = centreY - reach; y <= centreY + reach; ++y)
                for (int x = centreX - reach; x <= centreX + reach; ++x)
                    sum += sampleAt(crop, static_cast<size_t>(y) * kCropSide + static_cast<size_t>(x), frameBitShift(crop));
            light.push_back(sum);
        }
        return light;
    };
    const auto mean = [](const std::vector<double>& light, size_t first, size_t count) {
        double sum = 0;
        for (size_t k = first; k < first + count; ++k) sum += light[k];
        return sum / static_cast<double>(count);
    };
    const int x = flash.x - flash.cropX, y = flash.y - flash.cropY;
    const std::vector<double> here = lightAt(x, y);
    const double before = mean(here, 0, many), after = mean(here, here.size() - many, many);
    if (after - before > 0.4 * (here[flash.peakCrop] - before)) return true;

    // From frame to frame, so that a slow change of the sky does not count.
    const auto flicker = [&](const std::vector<double>& light, size_t firstLit, size_t lastLit) {
        double sum = 0;
        int count = 0;
        for (size_t k = 1; k < light.size(); ++k)
        {
            if (k >= firstLit && k <= lastLit) continue;
            sum += (light[k] - light[k - 1]) * (light[k] - light[k - 1]);
            ++count;
        }
        return std::sqrt(sum / std::max(1, count));
    };
    std::vector<double> around;
    for (const auto& [dx, dy] : {std::pair{-away, -away}, {0, -away}, {away, -away}, {-away, 0}, {away, 0}, {-away, away}, {0, away}, {away, away}})
        if (x + dx >= reach && y + dy >= reach && x + dx < kCropSide - reach && y + dy < kCropSide - reach)
            around.push_back(flicker(lightAt(x + dx, y + dy), flash.peakCrop - 2, flash.peakCrop + longest));
    if (around.size() < 3) return false;
    std::nth_element(around.begin(), around.begin() + static_cast<std::ptrdiff_t>(around.size() / 2), around.end());
    const double usual = around[around.size() / 2];
    // A bright flash fades for longer, and its last glow trembles with the
    // air. Then only the frames before it tell whether the place flickers.
    size_t firstLit = flash.peakCrop, lastLit = flash.peakCrop;
    while (firstLit > many && here[firstLit - 1] - before > 2 * usual) --firstLit;
    while (lastLit + 1 < here.size() && here[lastLit + 1] - before > 2 * usual) ++lastLit;
    firstLit = std::min(firstLit, flash.peakCrop - 2);
    // So few frames give only a rough value.
    if (lastLit > flash.peakCrop + longest) return flicker(here, firstLit, here.size()) > 2.2 * usual;
    return flicker(here, firstLit, flash.peakCrop + longest) > 1.6 * usual;
}

std::vector<FaintFlash> FaintFlashSearch::add(const FramePtr& frame, double sceneX, double sceneY)
{
    if (!frame || !supports(*frame)) return {};
    std::vector<FaintFlash> decided;
    if (width_ != frame->width / 2 || height_ != frame->height / 2 || (!recent_.empty() && !sameFrameLayout(*recent_.back(), *frame)))
    {
        decided = finish();
        restart();
        resize(*frame);
    }
    const bool moved = follow(sceneX, sceneY);
    updateHotPixels(*frame);
    halve(*frame);
    subtractMean();
    recent_.push_back(frame);
    if (recent_.size() > kFramesBefore) recent_.pop_front();
    const auto time = frame->intervalTime();
    const double seconds = previousTime_ ? std::chrono::duration<double>(time - *previousTime_).count() : 0;
    previousTime_ = time;
    ++now_;
    if (now_ == 1)
    {
        mean_ = half_;
        variance_.assign(half_.size(), 0.0F);
        age_.assign(half_.size(), 0);
        fillHidden();
    }
    const bool learning = now_ <= kLearningFrames;
    if (learning) ++counts_.learning;
    else
    {
        if (now_ == kLearningFrames + 1 || now_ % kPrepareEvery == 0 || moved || std::exchange(leftOutChanged_, false)) prepare();
        if (now_ == kLearningFrames + 1)
        {
            flicker_ = flickerOfThree_ = assumedFlicker();
            flickerFrames_ = 0;
        }
        match();
        // The frames after a spot belong to it, also when nothing is found on them.
        for (Open& spot : open_)
        {
            if (!spot.flash.crops.empty()) addCrop(spot.flash, *frame);
            const bool onMap = spot.column >= 0 && spot.row >= 0 && spot.column < width_ && spot.row < height_;
            const size_t place = onMap ? static_cast<size_t>(spot.row) * static_cast<size_t>(width_) + static_cast<size_t>(spot.column) : 0;
            spot.flash.light.push_back(onMap ? matched_.back()[place] * scale_[place] : 0.0F);
            spot.flash.lightFrames.push_back(frame->frameIndex);
        }
        collect(frame);
        if (now_ == 0) return decided; // collect() has started again.
    }
    learn(std::clamp(seconds / kLearningSeconds, 0.002, 0.2));
    std::vector<FaintFlash> more = decide(false);
    std::move(more.begin(), more.end(), std::back_inserter(decided));
    return decided;
}

std::vector<FaintFlash> FaintFlashSearch::decide(bool all)
{
    std::vector<FaintFlash> decided;
    std::erase_if(open_, [&](Open& spot) {
        if (!all && now_ - spot.first < kDecisionFrames) return false;
        FaintFlash& flash = spot.flash;
        if (flash.verdict != FaintVerdict::TooSharp && moves(spot)) flash.verdict = FaintVerdict::Moving;
        else if (stays(flash)) flash.verdict = FaintVerdict::Lasting;
        switch (flash.verdict)
        {
        case FaintVerdict::TooSharp:
            ++counts_.sharp;
            if (flash.widthPixels > 0.99 * kWidestSharp * settings_.pointWidthPixels) ++counts_.nearlyWide;
            break;
        case FaintVerdict::Irregular: ++counts_.irregular; break;
        case FaintVerdict::Lasting: ++counts_.lasting; break;
        case FaintVerdict::Moving:
            // One satellite is a row of spots.
            if (!lastMoving_ || spot.peak < *lastMoving_ || spot.peak - *lastMoving_ > kDecisionFrames) ++counts_.satellites;
            lastMoving_ = spot.peak;
            break;
        case FaintVerdict::Possible:
            ++counts_.possible;
            flash.framesLit = spot.framesBefore + 1 + stillLit(spot);
            flash.lastLitFrame = flash.lightFrames[spot.peakLight + static_cast<size_t>(stillLit(spot))];
            if (const int after = static_cast<int>(now_ - spot.peak); now_ - spot.first < kDecisionFrames && after < kLeastAfter)
                flash.endedAfter = after;
            flash.samePlace = static_cast<int>(std::count_if(places_.begin(), places_.end(), [&](const auto& earlier) {
                return std::abs(earlier.first - flash.groundX) <= kSamePlacePixels && std::abs(earlier.second - flash.groundY) <= kSamePlacePixels;
            }));
            places_.emplace_back(flash.groundX, flash.groundY);
            break;
        }
        decided.push_back(std::move(flash));
        return true;
    });
    while (!seen_.empty() && now_ - seen_.front().frame > 3 * kDecisionFrames) seen_.pop_front();
    return decided;
}

std::vector<FaintFlash> FaintFlashSearch::finish()
{
    return decide(true);
}

std::optional<double> FaintFlashSearch::likelierWidth() const
{
    constexpr uint64_t kEnough = 10;
    if (counts_.nearlyWide < kEnough || 2 * counts_.nearlyWide <= counts_.sharp) return std::nullopt;
    return std::sqrt(kWidestSharp * kNarrowestPoint) * settings_.pointWidthPixels;
}
