#include "autotune/planet_exposure.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numeric>

namespace {

// The code of one sample, without the empty low bits.
class Samples
{
public:
    explicit Samples(const Frame& frame)
        : bytes_(frame.data.data()), words_(reinterpret_cast<const uint16_t*>(frame.data.data())),
          wide_(frame.format == PixelFormat::Mono16), shift_(frameBitShift(frame)) {}
    [[nodiscard]] int operator[](size_t i) const { return wide_ ? words_[i] >> shift_ : bytes_[i]; }

private:
    const uint8_t* bytes_;
    const uint16_t* words_;
    bool wide_;
    int shift_;
};

double middleOf(std::vector<double> values)
{
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

int codeAtRank(const std::vector<size_t>& histogram, size_t rank)
{
    size_t code = 0;
    for (size_t seen = histogram[0]; seen <= rank && code + 1 < histogram.size(); seen += histogram[code]) ++code;
    return static_cast<int>(code);
}

// The least squares fit of a surface with six terms. False when the places do not determine it.
template <typename Places, typename Terms>
bool fitSurface(const Places& places, const Terms& terms, std::array<double, 6>& result)
{
    double m[6][7]{};
    for (const auto& place : places)
    {
        const std::array<double, 6> row = terms(place.x, place.y);
        for (int i = 0; i < 6; ++i)
        {
            for (int j = 0; j < 6; ++j) m[i][j] += row[i] * row[j];
            m[i][6] += row[i] * place.value;
        }
    }
    for (int i = 0; i < 6; ++i)
    {
        int pivot = i;
        for (int k = i + 1; k < 6; ++k)
            if (std::abs(m[k][i]) > std::abs(m[pivot][i])) pivot = k;
        if (std::abs(m[pivot][i]) < 1e-9) return false;
        std::swap(m[i], m[pivot]);
        for (int k = 0; k < 6; ++k)
        {
            if (k == i) continue;
            const double factor = m[k][i] / m[i][i];
            for (int j = i; j < 7; ++j) m[k][j] -= factor * m[i][j];
        }
    }
    for (int i = 0; i < 6; ++i) result[i] = m[i][6] / m[i][i];
    return true;
}

} // namespace

std::optional<PlanetExposure> measurePlanet(const Frame& frame, double exposureSeconds)
{
    if (!frameIsWhole(frame) || exposureSeconds <= 0) return std::nullopt;
    const Samples samples(frame);
    const int channels = frame.format == PixelFormat::RGB888 ? 3 : 1;
    // A large frame is measured on a grid. Its step is odd, so that it meets every colour of a Bayer pattern.
    int step = 1;
    while (static_cast<double>(frame.width) * frame.height / (step * step) > 1.2e6) step += 2;
    const int columns = frame.width / step, rows = frame.height / step;
    const int maxCode = frameMaxCode(frame);
    std::vector<uint16_t> codes(static_cast<size_t>(columns) * rows);
    std::vector<size_t> histogram(static_cast<size_t>(maxCode) + 1, 0);
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x)
        {
            const size_t at = (static_cast<size_t>(y) * step * frame.width + static_cast<size_t>(x) * step) * channels;
            int code = samples[at];
            for (int c = 1; c < channels; ++c) code = std::max(code, samples[at + c]);
            code = std::min(code, maxCode);
            codes[static_cast<size_t>(y) * columns + x] = static_cast<uint16_t>(code);
            ++histogram[static_cast<size_t>(code)];
        }
    if (codes.size() < 1000) return std::nullopt;

    const int background = codeAtRank(histogram, codes.size() / 2);
    // Two thirds of the noise lie within one standard deviation of the background.
    const double noise = std::max(1.0, static_cast<double>(background - codeAtRank(histogram, codes.size() * 16 / 100)));
    const int bright = codeAtRank(histogram, codes.size() - 8); // A few hot pixels are not the planet.
    if (bright - background < 8 * noise) return std::nullopt;

    // The largest connected area above a quarter of the way.
    const int level = background + std::max(1, (bright - background) / 4);
    std::vector<uint8_t> seen(codes.size(), 0);
    std::vector<int> area, largest;
    for (size_t start = 0; start < codes.size(); ++start)
    {
        if (seen[start] || codes[start] <= level) continue;
        area.assign(1, static_cast<int>(start));
        seen[start] = 1;
        for (size_t i = 0; i < area.size(); ++i)
        {
            const int x0 = area[i] % columns, y0 = area[i] / columns;
            for (int y = std::max(0, y0 - 1); y <= std::min(rows - 1, y0 + 1); ++y)
                for (int x = std::max(0, x0 - 1); x <= std::min(columns - 1, x0 + 1); ++x)
                {
                    const int next = y * columns + x;
                    if (seen[static_cast<size_t>(next)] || codes[static_cast<size_t>(next)] <= level) continue;
                    seen[static_cast<size_t>(next)] = 1;
                    area.push_back(next);
                }
        }
        if (area.size() > largest.size()) largest.swap(area);
    }
    if (largest.size() < 9) return std::nullopt;

    std::vector<int> inside;
    for (const int i : largest) inside.push_back(codes[static_cast<size_t>(i)]);
    std::sort(inside.begin(), inside.end());
    PlanetExposure out;
    const double range = maxCode;
    out.level = inside[inside.size() * 95 / 100] / range;
    out.background = background / range;
    const auto burnt = inside.end() - std::lower_bound(inside.begin(), inside.end(), frameBurntOutCode(frame));
    out.burntOut = 100 * static_cast<size_t>(burnt) > inside.size();
    out.secondsForAim = out.burntOut ? exposureSeconds / 2
        : exposureSeconds * (PlanetExposure::kAim - out.background) / (out.level - out.background);
    return out;
}

double LongBurstPlan::frames(double exposureSeconds) const
{
    const double perFrame = std::max(exposureSeconds, 1 / std::max(0.1, fastestFramesPerSecond));
    return std::clamp(std::floor(windowSeconds / perFrame), 1.0, static_cast<double>(mostFrames));
}

bool SpotMeasurement::add(const Frame& frame)
{
    if (!frameIsWhole(frame)) return false;
    const int channels = frame.format == PixelFormat::RGB888 ? 3 : 1;
    if (cell_ == 0)
    {
        cell_ = isRawBayer(frame) ? 2 : 1;
        layout_ = frame;
        left_ = static_cast<int>(x_ / cell_) - kReach;
        top_ = static_cast<int>(y_ / cell_) - kReach;
        // Near the edge the box is moved inside, as long as the place itself keeps some sky around it.
        left_ = std::clamp(left_, 0, std::max(0, frame.width / cell_ - kSide));
        top_ = std::clamp(top_, 0, std::max(0, frame.height / cell_ - kSide));
        mean_.assign(static_cast<size_t>(kSide) * kSide, 0);
        squares_.assign(mean_.size(), 0);
        burntOut_.assign(mean_.size(), 0);
    }
    if (frame.width != layout_.width || frame.height != layout_.height || frame.format != layout_.format
        || frame.significantBits != layout_.significantBits
        || frame.width / cell_ < kSide || frame.height / cell_ < kSide) return false;
    const Samples samples(frame);
    const double range = frameMaxCode(frame);
    const int burntOut = frameBurntOutCode(frame);
    ++frames_;
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x)
        {
            double sum = 0;
            bool burnt = false;
            for (int v = 0; v < cell_; ++v)
                for (int u = 0; u < cell_; ++u)
                    for (int c = 0; c < channels; ++c)
                    {
                        const int code = samples[((static_cast<size_t>(top_ + y) * cell_ + v) * frame.width
                            + static_cast<size_t>(left_ + x) * cell_ + u) * channels + c];
                        sum += code;
                        burnt |= code >= burntOut;
                    }
            const double value = sum / (cell_ * cell_ * channels) / range;
            const size_t i = static_cast<size_t>(y) * kSide + x;
            const double away = value - mean_[i];
            mean_[i] += away / frames_;
            squares_[i] += away * (value - mean_[i]);
            burntOut_[i] += burnt;
        }
    return true;
}

std::optional<SpotExposure> SpotMeasurement::result(double exposureSeconds, const LongBurstPlan& plan) const
{
    if (frames_ < 3 || exposureSeconds <= 0) return std::nullopt;
    const auto at = [&](int x, int y) { return mean_[static_cast<size_t>(y) * kSide + x]; };
    const auto inBox = [](int x, int y) { return x >= 0 && y >= 0 && x < kSide && y < kSide; };

    // The spot is what stands out most from its own surroundings within a few pixels of the click.
    // Distances are in frame pixels, so that a colour camera sees the same sky as a mono one.
    const double clickX = x_ / cell_ - left_, clickY = y_ / cell_ - top_;
    const auto away = [&](double u, double v) { return cell_ * std::hypot(u, v); };
    int bestX = -1, bestY = -1;
    double best = 0;
    for (int cy = 1; cy < kSide - 1; ++cy)
        for (int cx = 1; cx < kSide - 1; ++cx)
        {
            if (away(cx - clickX, cy - clickY) > 5) continue;
            double near = 0, around = 0;
            int nearCells = 0, aroundCells = 0;
            for (int v = -10; v <= 10; ++v)
                for (int u = -10; u <= 10; ++u)
                {
                    if (!inBox(cx + u, cy + v)) continue;
                    const double r = away(u, v);
                    if (r < 2.1) { near += at(cx + u, cy + v); ++nearCells; }
                    else if (r >= 7 && r <= 10) { around += at(cx + u, cy + v); ++aroundCells; }
                }
            if (aroundCells < 100 / (cell_ * cell_)) continue; // too close to the edge of the picture
            const double above = near / nearCells - around / aroundCells;
            if (above > best) { best = above; bestX = cx; bestY = cy; }
        }
    SpotExposure out;
    if (bestX < 0) return out;
    out.x = (left_ + bestX + 0.5) * cell_ - 0.5;
    out.y = (top_ + bestY + 0.5) * cell_ - 0.5;

    // The sky around it is a curved surface, because of the planet's glow. What does not fit, such as
    // another moon, is left out in the next round.
    struct Place { int x, y; double value; };
    std::vector<Place> ring;
    for (int y = 1; y < kSide - 1; ++y)
        for (int x = 1; x < kSide - 1; ++x)
            if (const double r = away(x - bestX, y - bestY); r >= 7 && r <= 14 && burntOut_[static_cast<size_t>(y) * kSide + x] == 0)
                ring.push_back({x, y, at(x, y)});
    std::array<double, 6> sky{};
    const auto terms = [&](int x, int y) {
        const double u = x - bestX, v = y - bestY;
        return std::array<double, 6>{1, u, v, u * u, u * v, v * v};
    };
    const auto skyAt = [&](int x, int y) {
        const auto t = terms(x, y);
        return std::inner_product(t.begin(), t.end(), sky.begin(), 0.0);
    };
    for (int round = 0; round < 3; ++round)
    {
        if (ring.size() < 30 || !fitSurface(ring, terms, sky)) return out;
        double spread = 0;
        for (const Place& p : ring) spread += std::pow(p.value - skyAt(p.x, p.y), 2) / static_cast<double>(ring.size());
        if (round < 2) std::erase_if(ring, [&](const Place& p) { return std::pow(p.value - skyAt(p.x, p.y), 2) > 9 * spread; });
    }
    // The noise from place to place, from a difference of neighbours that no smooth slope or curve changes.
    double spatial = 0;
    for (const Place& p : ring)
    {
        const double difference = at(p.x - 1, p.y - 1) - 2 * at(p.x, p.y - 1) + at(p.x + 1, p.y - 1)
            - 2 * at(p.x - 1, p.y) + 4 * at(p.x, p.y) - 2 * at(p.x + 1, p.y)
            + at(p.x - 1, p.y + 1) - 2 * at(p.x, p.y + 1) + at(p.x + 1, p.y + 1);
        spatial += difference * difference / 36 / static_cast<double>(ring.size());
    }

    // Noise that changes from frame to frame becomes less in a stack; the pattern of the camera stays.
    std::vector<double> variances;
    for (const Place& p : ring) variances.push_back(squares_[static_cast<size_t>(p.y) * kSide + p.x] / (frames_ - 1));
    const double freedom = frames_ - 1;
    const double temporal = middleOf(std::move(variances)) / std::pow(1 - 2 / (9 * freedom), 3); // the mean from the middle value
    const double fixed = std::max(0.0, spatial - temporal / frames_);
    // Rounding to whole steps can hide all of the noise.
    const double step = 1.0 / frameMaxCode(layout_.format, layout_.significantBits);
    const double least = step * step / 12 / (cell_ * cell_);

    double light = 0, pixels = 1, now = 0;
    const auto noiseIn = [&](double frames) { return std::sqrt(std::max(least / frames, fixed + temporal / frames)); };
    int burnt = 0;
    for (const double radius : {1.5, 2.5, 3.5, 5.0})
    {
        double sum = 0;
        int count = 0;
        for (int v = -5; v <= 5; ++v)
            for (int u = -5; u <= 5; ++u)
            {
                if (away(u, v) > radius || !inBox(bestX + u, bestY + v)) continue;
                sum += at(bestX + u, bestY + v) - skyAt(bestX + u, bestY + v);
                ++count;
                if (radius == 3.5 && 10 * burntOut_[static_cast<size_t>(bestY + v) * kSide + bestX + u] > frames_) ++burnt;
            }
        if (const double snr = sum / std::sqrt(count) / noiseIn(frames_); snr > now) { now = snr; light = sum; pixels = count; }
    }
    const auto inStack = [&](double seconds) {
        return light * seconds / exposureSeconds / std::sqrt(pixels) / noiseIn(plan.frames(seconds));
    };
    out.signalToNoise = inStack(exposureSeconds);
    if (burnt * cell_ * cell_ >= 2)
    {
        // How far it is over the top cannot be measured.
        out.state = SpotExposure::State::BurntOut;
        out.secondsToTry = exposureSeconds / 2;
        return out;
    }
    if (now < 4) return out;
    out.state = out.signalToNoise >= SpotExposure::kClear ? SpotExposure::State::Clear : SpotExposure::State::TooFaint;
    if (out.state == SpotExposure::State::TooFaint)
        for (double seconds = exposureSeconds; seconds < plan.longestExposureSeconds && out.secondsToTry == 0;)
        {
            seconds = std::min(plan.longestExposureSeconds, seconds * 1.05);
            // The light of a faint spot is only known to about a fifth.
            if (inStack(seconds) >= 1.25 * SpotExposure::kClear) out.secondsToTry = seconds;
        }
    return out;
}
