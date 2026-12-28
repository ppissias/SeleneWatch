#include "detection/flash_detector.h"
#include "core/statistics.h"

#include "core/frame_intensity.h"
#include "core/row_bands.h"
#include "core/sample_grid.h"
#include "detection/lunar_limb.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace {

// On sparse-buffer overflow, keep complete low-density tiles within the
// original pixel budget. Equal-density tiles are always treated alike.
struct SearchTiles
{
    static constexpr int side = 16;
    std::array<size_t, side * side> counts{};
    int tileWidth, tileHeight;

    SearchTiles(int width, int height)
        : tileWidth((width + side - 1) / side), tileHeight((height + side - 1) / side) {}

    size_t index(int x, int y) const { return (y / tileHeight) * side + x / tileWidth; }

    size_t cutoff(size_t budget) const
    {
        auto sorted = counts;
        std::sort(sorted.begin(), sorted.end());
        for (const size_t count : sorted)
        {
            if (count > budget) return count;
            budget -= count;
        }
        return std::numeric_limits<size_t>::max();
    }
};

// What the search for bright pixels finds in one band of rows (Feature-130).
struct SearchBand
{
    // Pixels of the reference and how far each stands out, in raster order.
    struct Pixels
    {
        explicit Pixels(const MemoryBudget& budget) : places(BudgetAllocator<size_t>(budget)), sigmas(BudgetAllocator<float>(budget)) {}
        void add(size_t place, double sigma)
        {
            places.push_back(place);
            sigmas.push_back(static_cast<float>(sigma));
        }
        BudgetVector<size_t> places;
        BudgetVector<float> sigmas;
    };
    explicit SearchBand(const MemoryBudget& budget) : bright(budget), moving(budget) {}
    std::vector<float> row; // Work space for one row.
    Pixels bright, moving;
    std::array<size_t, SearchTiles::side * SearchTiles::side> tileCounts{};
    int brightPixels{0};
    int left{std::numeric_limits<int>::max()}, top{std::numeric_limits<int>::max()}, right{-1}, bottom{-1};
    double peakSigma{0}, peakAdu{0};
    int peakX{0}, peakY{0}; // In the reference.
};
constexpr int kSearchBlock = 64;

// A derived scalar view of a frame at an optional shift (Feature-50), never
// modifying the stored evidence. Raw Bayer mosaics step by 2 pixels so
// interpolation stays strictly within each colour sub-plane.
struct ShiftedView
{
    const uint8_t* data{nullptr};
    int width{0};
    int height{0};
    PixelFormat format{PixelFormat::Mono8};
    int bitShift{0};
    ShiftMode mode{ShiftMode::Off};
    int step{1};
    int ox{0};
    int oy{0};
    int dxStep{0};
    int dyStep{0};
    float w00{1.0f};
    float w10{0.0f};
    float w01{0.0f};
    float w11{0.0f};
    int rxMin{0};
    int rxMax{0};
    int ryMin{0};
    int ryMax{0};
    int nativeDx{0};
    int nativeDy{0};

    ShiftedView(const Frame& frame, FrameShift shift)
        : data(frame.data.data()), width(frame.width), height(frame.height), format(frame.format),
          bitShift(frameBitShift(frame))
    {
        if (shift.mode == ShiftMode::Off || !std::isfinite(shift.dx) || !std::isfinite(shift.dy))
        {
            rxMax = width;
            ryMax = height;
            return;
        }
        const bool bayer = frame.bayer != BayerPattern::None && frame.format != PixelFormat::RGB888;
        step = bayer ? 2 : 1;
        if (shift.mode == ShiftMode::Integer)
        {
            mode = ShiftMode::Integer;
            ox = bayer ? 2 * static_cast<int>(std::lround(shift.dx / 2.0)) : static_cast<int>(std::lround(shift.dx));
            oy = bayer ? 2 * static_cast<int>(std::lround(shift.dy / 2.0)) : static_cast<int>(std::lround(shift.dy));
            nativeDx = ox;
            nativeDy = oy;
            rxMin = std::clamp(-ox, 0, width);
            rxMax = std::clamp(width - ox, 0, width);
            ryMin = std::clamp(-oy, 0, height);
            ryMax = std::clamp(height - oy, 0, height);
            return;
        }

        const double ux = shift.dx / step;
        const double uy = shift.dy / step;
        int kx = static_cast<int>(std::floor(ux));
        int ky = static_cast<int>(std::floor(uy));
        double wx = ux - kx;
        double wy = uy - ky;
        if (wx < 1e-6) wx = 0.0;
        else if (wx > 1.0 - 1e-6) { wx = 0.0; ++kx; }
        if (wy < 1e-6) wy = 0.0;
        else if (wy > 1.0 - 1e-6) { wy = 0.0; ++ky; }

        ox = kx * step;
        oy = ky * step;
        nativeDx = static_cast<int>(std::lround(shift.dx));
        nativeDy = static_cast<int>(std::lround(shift.dy));
        if (wx == 0.0 && wy == 0.0)
        {
            mode = ShiftMode::Integer;
            rxMin = std::clamp(-ox, 0, width);
            rxMax = std::clamp(width - ox, 0, width);
            ryMin = std::clamp(-oy, 0, height);
            ryMax = std::clamp(height - oy, 0, height);
            return;
        }

        mode = ShiftMode::Subpixel;
        dxStep = wx > 0.0 ? step : 0;
        dyStep = wy > 0.0 ? step : 0;
        w00 = static_cast<float>((1.0 - wx) * (1.0 - wy));
        w10 = static_cast<float>(wx * (1.0 - wy));
        w01 = static_cast<float>((1.0 - wx) * wy);
        w11 = static_cast<float>(wx * wy);
        rxMin = std::clamp(-ox, 0, width);
        rxMax = std::clamp(width - ox - dxStep, 0, width);
        ryMin = std::clamp(-oy, 0, height);
        ryMax = std::clamp(height - oy - dyStep, 0, height);
    }

    [[nodiscard]] bool valid(int rx, int ry) const
    {
        return rx >= rxMin && rx < rxMax && ry >= ryMin && ry < ryMax;
    }

    [[nodiscard]] bool samplesMaskedPixel(int rx, int ry, const BudgetVector<uint8_t>& mask) const
    {
        if (mask.empty()) return false;
        const size_t first = static_cast<size_t>(ry + oy) * width + (rx + ox);
        const size_t lastRow = first + static_cast<size_t>(dyStep) * width;
        return mask[first] || mask[first + dxStep] || mask[lastRow] || mask[lastRow + dxStep];
    }

    [[nodiscard]] float rawAt(size_t i) const
    {
        return frameIntensitySample(data, format, bitShift, i);
    }

    [[nodiscard]] float sampleOne(int rx, int ry) const
    {
        const size_t base = static_cast<size_t>(ry + oy) * static_cast<size_t>(width) + static_cast<size_t>(rx + ox);
        if (mode != ShiftMode::Subpixel) return rawAt(base);
        const size_t row1 = base + static_cast<size_t>(dyStep) * static_cast<size_t>(width);
        return w00 * rawAt(base) + w10 * rawAt(base + dxStep)
             + w01 * rawAt(row1) + w11 * rawAt(row1 + dxStep);
    }

    // Fills dst[rxMin..rxMax) for reference row ry without per-pixel format branching.
    void fillRow(int ry, float* dst) const
    {
        if (rxMin >= rxMax) return;
        const size_t row0 = static_cast<size_t>(ry + oy) * static_cast<size_t>(width) + static_cast<size_t>(ox);
        if (mode != ShiftMode::Subpixel)
        {
            switch (format)
            {
            case PixelFormat::Mono8:
            {
                const uint8_t* src = data + row0;
                for (int rx = rxMin; rx < rxMax; ++rx) dst[rx] = static_cast<float>(src[rx]);
                break;
            }
            case PixelFormat::Mono16:
            {
                const uint8_t* src = data + 2 * row0;
                if (bitShift == 0)
                {
                    for (int rx = rxMin; rx < rxMax; ++rx)
                    {
                        uint16_t v = 0;
                        std::memcpy(&v, src + 2 * static_cast<size_t>(rx), sizeof(v));
                        dst[rx] = static_cast<float>(v);
                    }
                }
                else
                {
                    for (int rx = rxMin; rx < rxMax; ++rx)
                    {
                        uint16_t v = 0;
                        std::memcpy(&v, src + 2 * static_cast<size_t>(rx), sizeof(v));
                        dst[rx] = static_cast<float>(v >> bitShift);
                    }
                }
                break;
            }
            case PixelFormat::RGB888:
            {
                const uint8_t* src = data + 3 * row0;
                for (int rx = rxMin; rx < rxMax; ++rx)
                {
                    const size_t p = 3 * static_cast<size_t>(rx);
                    dst[rx] = (src[p] + src[p + 1] + src[p + 2]) / 3.0f;
                }
                break;
            }
            }
            return;
        }

        const size_t row1 = static_cast<size_t>(ry + oy + dyStep) * static_cast<size_t>(width) + static_cast<size_t>(ox);
        switch (format)
        {
        case PixelFormat::Mono8:
        {
            const uint8_t* r0 = data + row0;
            const uint8_t* r1 = data + row1;
            const int dxs = dxStep;
            for (int rx = rxMin; rx < rxMax; ++rx)
                dst[rx] = w00 * r0[rx] + w10 * r0[rx + dxs] + w01 * r1[rx] + w11 * r1[rx + dxs];
            break;
        }
        case PixelFormat::Mono16:
        {
            const uint8_t* r0 = data + 2 * row0;
            const uint8_t* r1 = data + 2 * row1;
            const size_t dxBytes = 2 * static_cast<size_t>(dxStep);
            if (bitShift == 0)
            {
                for (int rx = rxMin; rx < rxMax; ++rx)
                {
                    const size_t b = 2 * static_cast<size_t>(rx);
                    uint16_t v00 = 0, v10 = 0, v01 = 0, v11 = 0;
                    std::memcpy(&v00, r0 + b, 2);
                    std::memcpy(&v10, r0 + b + dxBytes, 2);
                    std::memcpy(&v01, r1 + b, 2);
                    std::memcpy(&v11, r1 + b + dxBytes, 2);
                    dst[rx] = w00 * v00 + w10 * v10 + w01 * v01 + w11 * v11;
                }
            }
            else
            {
                for (int rx = rxMin; rx < rxMax; ++rx)
                {
                    const size_t b = 2 * static_cast<size_t>(rx);
                    uint16_t v00 = 0, v10 = 0, v01 = 0, v11 = 0;
                    std::memcpy(&v00, r0 + b, 2);
                    std::memcpy(&v10, r0 + b + dxBytes, 2);
                    std::memcpy(&v01, r1 + b, 2);
                    std::memcpy(&v11, r1 + b + dxBytes, 2);
                    dst[rx] = w00 * (v00 >> bitShift) + w10 * (v10 >> bitShift)
                            + w01 * (v01 >> bitShift) + w11 * (v11 >> bitShift);
                }
            }
            break;
        }
        case PixelFormat::RGB888:
        {
            const uint8_t* r0 = data + 3 * row0;
            const uint8_t* r1 = data + 3 * row1;
            const size_t dxBytes = 3 * static_cast<size_t>(dxStep);
            constexpr float inv3 = 1.0f / 3.0f;
            for (int rx = rxMin; rx < rxMax; ++rx)
            {
                const size_t b = 3 * static_cast<size_t>(rx);
                const float v00 = (r0[b] + r0[b + 1] + r0[b + 2]) * inv3;
                const float v10 = (r0[b + dxBytes] + r0[b + dxBytes + 1] + r0[b + dxBytes + 2]) * inv3;
                const float v01 = (r1[b] + r1[b + 1] + r1[b + 2]) * inv3;
                const float v11 = (r1[b + dxBytes] + r1[b + dxBytes + 1] + r1[b + dxBytes + 2]) * inv3;
                dst[rx] = w00 * v00 + w10 * v10 + w01 * v01 + w11 * v11;
            }
            break;
        }
        }
    }
};


} // namespace

FlashDetector::FlashDetector(DetectionSettings settings, MemoryBudget budget)
    : budget_(std::move(budget)), motion_(budget_), mean_(BudgetAllocator<float>(budget_)), variance_(BudgetAllocator<float>(budget_)),
      grid_(BudgetAllocator<float>(budget_)), thresholdPixels_(BudgetAllocator<size_t>(budget_)),
      thresholdSigma_(BudgetAllocator<float>(budget_)), visited_(BudgetAllocator<uint8_t>(budget_)),
      pending_(BudgetAllocator<size_t>(budget_)), protected_(BudgetAllocator<uint8_t>(budget_)),
      masked_(BudgetAllocator<uint8_t>(budget_)), referenceAge_(BudgetAllocator<uint8_t>(budget_)),
      glare_(BudgetAllocator<uint8_t>(budget_))
{
    setSettings(settings);
}

void FlashDetector::setSettings(const DetectionSettings& settings)
{
    if (!settings.valid()) throw std::invalid_argument("invalid detection settings");
    // Pending confirmation cannot combine different settings. Already firing
    // patches remain firing until absent, so an edit cannot duplicate them.
    // Feature-45: a patch of the other direction does not continue at all.
    if (settings != settings_) motion_.reset(!settings.enhancedShadows);
    if (settings.darkening != settings_.darkening)
    {
        active_.clear();
        largeChange_ = {};
    }
    else if (settings != settings_)
        std::erase_if(active_, [](const Patch& patch) { return !patch.measured.firing; });
    settings_ = settings;
}

void FlashDetector::rearm()
{
    motion_.reset();
    active_.clear();
    largeChange_ = {};
    candidates_.clear();
}

void FlashDetector::reset(bool releaseBuffers)
{
    motion_.reset(releaseBuffers);
    previousFrame_.reset();
    referenceAge_.clear();
    trackSamples_ = false;
    if (releaseBuffers)
    {
        referenceAge_ = BudgetVector<uint8_t>(referenceAge_.get_allocator());
        mean_ = BudgetVector<float>(mean_.get_allocator());
        variance_ = BudgetVector<float>(variance_.get_allocator());
        grid_ = BudgetVector<float>(grid_.get_allocator());
        thresholdPixels_ = BudgetVector<size_t>(thresholdPixels_.get_allocator());
        thresholdSigma_ = BudgetVector<float>(thresholdSigma_.get_allocator());
        visited_ = BudgetVector<uint8_t>(visited_.get_allocator());
        pending_ = BudgetVector<size_t>(pending_.get_allocator());
        protected_ = BudgetVector<uint8_t>(protected_.get_allocator());
        masked_ = BudgetVector<uint8_t>(masked_.get_allocator());
        glare_ = BudgetVector<uint8_t>(glare_.get_allocator());
        rowBuf_.clear();
        rowBuf_.shrink_to_fit();
    }
    maskBuiltFor_ = {}; maskWidth_ = maskHeight_ = 0; unmaskedPixels_ = 0;
    largeChange_ = {}; holdAll_ = false;
    active_.clear(); candidates_.clear(); awaitingUpdate_ = false;
    framePatches_.clear(); framePatchesOmitted_ = 0;
    recenteredX_ = recenteredY_ = 0;
    groundPosition_.reset();
    lastShift_ = {};
    history_.clear(); map_.reset();
    learnedFrames_ = 0;
    learnedSeconds_ = 0;
    firstFrame_ = false;
    width_ = height_ = bits_ = 0;
    previousTime_ = {};
    summary_ = {};
    strongest_ = {};
}

bool FlashDetector::analyze(const Frame& frame, DetectionDisplayRequest display, FrameShift shift)
{
    previousFrame_.reset();
    return analyzeFrame(frame, display, shift, nullptr);
}

bool FlashDetector::analyze(const FramePtr& frame, DetectionDisplayRequest display, FrameShift shift)
{
    const bool triggered = analyzeFrame(*frame, display, shift, previousFrame_.get());
    previousFrame_ = settings_.darkening ? frame : FramePtr{};
    return triggered;
}

bool FlashDetector::analyzeFrame(const Frame& frame, DetectionDisplayRequest display, FrameShift shift, const Frame* previousFrame)
{
    if (awaitingUpdate_) throw std::logic_error("update the detector reference before analyzing another frame");
    const auto started = std::chrono::steady_clock::now();
    if (frame.width <= 0 || frame.height <= 0 || bytesPerPixel(frame.format) == 0
        || frame.data.size() != frameBytes(frame.width, frame.height, frame.format)
        || frame.significantBits < 1 || frame.significantBits > 16)
        throw std::invalid_argument("frame data does not match its size and pixel layout");
    const size_t pixels = static_cast<size_t>(frame.width) * frame.height;
    const ShiftedView view(frame, shift);
    lastShift_ = shift;
    nativeDx_ = view.nativeDx; nativeDy_ = view.nativeDy;
    left_ = view.rxMin; right_ = view.rxMax;
    top_ = view.ryMin; bottom_ = view.ryMax;
    rowBuf_.resize(static_cast<size_t>(frame.width));

    summary_ = {};
    strongest_ = {};
    framePatches_.clear();
    framePatchesOmitted_ = 0;
    summary_.settings = settings_;
    summary_.frameIndex = frame.frameIndex;
    summary_.time = frame.timestamp;
    summary_.timestampKnown = frame.timestampKnown;
    summary_.fallbackTiming = frame.fallbackTiming;
    summary_.testFlash = hasTestFlash(frame);
    summary_.probeX = display.probeX; summary_.probeY = display.probeY;
    summary_.stabilizationState = shift.state;
    summary_.stabilizationMethod = shift.method;
    summary_.stabilizationSource = shift.source;
    summary_.sensorDx = view.nativeDx + recenteredX_;
    summary_.sensorDy = view.nativeDy + recenteredY_;
    summary_.stabilizationDx = shift.dx;
    summary_.stabilizationDy = shift.dy;
    if (shift.mode == ShiftMode::Off) groundPosition_.reset();
    else
    {
        const std::pair ground{shift.dx + recenteredX_, shift.dy + recenteredY_};
        if (groundPosition_)
        {
            summary_.stabilizationStepDx = ground.first - groundPosition_->first;
            summary_.stabilizationStepDy = ground.second - groundPosition_->second;
        }
        groundPosition_ = ground;
    }
    summary_.stabilizationMs = shift.estimatorMs;
    summary_.starDriftSpeed = shift.driftSpeed;
    summary_.stabilizationLockX = shift.lockX;
    summary_.stabilizationLockY = shift.lockY;
    summary_.stabilizationLockWidth = shift.lockWidth;
    summary_.stabilizationLockHeight = shift.lockHeight;
    map_.reset();
    candidates_.clear();
    protected_.assign(pixels, 0);
    frameInterval_ = previousTime_ ? std::chrono::duration<double>(frame.intervalTime() - *previousTime_).count() : 1.0 / 30;
    const double motionInterval = frameInterval_; // Use source time before bounding the learning step.
    const bool continuous = previousFrame && frame.frameIndex == previousFrame->frameIndex + 1
        && previousFrame->sourceDroppedFrames == frame.sourceDroppedFrames && frameInterval_ > 0;
    if (!(frameInterval_ > 0) || !std::isfinite(frameInterval_)) frameInterval_ = 1.0/30;
    frameInterval_ = std::min(frameInterval_, 10.0);

    const bool starsAligned = shift.method == StabilizationMethod::StarField && shift.mode != ShiftMode::Off;
    const auto syncMaskAndCeiling = [&](float& outCeiling) -> bool {
        if (settings_.mask != maskBuiltFor_ || maskWidth_ != width_ || maskHeight_ != height_)
        {
            masked_.assign(settings_.mask.empty() ? 0 : pixels, 0);
            if (!settings_.mask.empty()) settings_.mask.fill(width_, height_, masked_.data());
            unmaskedPixels_ = pixels - static_cast<size_t>(std::count(masked_.begin(), masked_.end(), uint8_t{1}));
            maskBuiltFor_ = settings_.mask; maskWidth_ = width_; maskHeight_ = height_;
        }
        outCeiling = settings_.ignoreAboveShare > 0
            ? static_cast<float>(settings_.ignoreAboveShare * (frameMaxCode(format_, bits_)))
            : std::numeric_limits<float>::infinity();
        return !masked_.empty();
    };
    size_t eligibleStarPixels = 0;
    const uint8_t starWarmup = referenceWarmupFrames();
    const bool newLayout = width_ != frame.width || height_ != frame.height || format_ != frame.format
        || bits_ != frame.significantBits || alignment_ != frame.alignment || bayer_ != frame.bayer;
    trackSamples_ = starsAligned || !settings_.mask.empty() || (!newLayout && trackSamples_);
    const bool shadowViews = countsViews(shift);
    // Decided again below, once this layout's learned frames are known.
    uint8_t matureShadowAge = 0;
    uint8_t sampleWarmup = starsAligned ? starWarmup : static_cast<uint8_t>(kMinWarmupFrames);
    const auto prepareReference = [&] {
        if (shadowViews)
        {
            matureShadowAge = matureAge();
            sampleWarmup = std::min(sampleWarmup, matureShadowAge);
        }
        if (!trackSamples_)
        {
            if (!shadowViews || referenceAge_.size() == pixels) return;
            // A reference that was learned without counting its views is taken as known.
            referenceAge_.assign(pixels, firstFrame_ ? 0 : 255);
            if (firstFrame_)
                for (int ry = view.ryMin; ry < view.ryMax; ++ry)
                {
                    const auto row = referenceAge_.begin() + static_cast<size_t>(ry) * width_;
                    std::fill(row + view.rxMin, row + view.rxMax, uint8_t{1});
                }
            return;
        }
        float ceiling;
        syncMaskAndCeiling(ceiling);
        if (referenceAge_.size() != pixels) referenceAge_.assign(pixels, firstFrame_ || starsAligned ? 0 : 255);
        for (int ry = 0; ry < height_; ++ry)
        {
            const size_t start = static_cast<size_t>(ry) * width_;
            const auto row = referenceAge_.begin() + start;
            if (ry < view.ryMin || ry >= view.ryMax)
            {
                if (starsAligned) std::fill(row, row + width_, 0);
                continue;
            }
            if (starsAligned)
            {
                std::fill(row, row + view.rxMin, 0);
                std::fill(row + view.rxMax, row + width_, 0);
            }
            for (int rx = view.rxMin; rx < view.rxMax; ++rx)
            {
                const size_t i = start + rx;
                if (view.samplesMaskedPixel(rx, ry, masked_))
                {
                    // A sensor defect crossing the Moon must never become
                    // terrain. Retain the last clean reference across the gap.
                    if (starsAligned) referenceAge_[i] = 0;
                    protected_[i] = kNotLearning;
                }
                else if (!referenceAge_[i])
                {
                    mean_[i] = view.sampleOne(rx, ry);
                    variance_[i] = 0;
                    referenceAge_[i] = firstFrame_ && !starsAligned && !shadowViews ? 255 : 1;
                    protected_[i] = kNotLearning;
                }
                else if (starsAligned && referenceAge_[i] >= starWarmup) ++eligibleStarPixels;
            }
        }
    };
    const auto fillMaskOverlay = [&] {
        if (!display.makeMap || display.overlay != DetectionOverlay::Mask) return;
        float ceiling = std::numeric_limits<float>::infinity();
        const bool masking = syncMaskAndCeiling(ceiling);
        try
        {
            buildGlare(ceiling);
            auto map = std::make_shared<DetectionMap>(budget_);
            map->width = width_; map->height = height_; map->kind = DetectionOverlay::Mask;
            map->values.assign(pixels, 0.5f);
            for (int ry = view.ryMin; ry < view.ryMax; ++ry)
            {
                const size_t rowOff = static_cast<size_t>(ry) * width_;
                const int ny = std::clamp(ry + view.nativeDy, 0, height_ - 1);
                const size_t mapRowOff = static_cast<size_t>(ny) * width_;
                for (int rx = view.rxMin; rx < view.rxMax; ++rx)
                {
                    const size_t i = rowOff + rx;
                    const int nx = std::clamp(rx + view.nativeDx, 0, width_ - 1);
                    const bool excluded = masking && view.samplesMaskedPixel(rx, ry, masked_);
                    map->values[mapRowOff + nx] = (excluded || aboveCeiling(i, ceiling)) ? 1.0f : 0.0f;
                }
            }
            map_ = std::move(map);
        }
        catch (const MemoryLimitError&) { summary_.overlaySkipped = true; }
    };

    if (newLayout)
    {
        width_ = frame.width; height_ = frame.height; format_ = frame.format;
        bits_ = frame.significantBits; alignment_ = frame.alignment; bayer_ = frame.bayer;
        mean_.assign(pixels, 0.0f);
        variance_.assign(pixels, 0.0f);
        learnedFrames_ = 1;
        learnedSeconds_ = 0;
        firstFrame_ = true;
        if (!trackSamples_)
        {
            for (int ry = view.ryMin; ry < view.ryMax; ++ry)
            {
                view.fillRow(ry, rowBuf_.data());
                float* dst = mean_.data() + static_cast<size_t>(ry) * width_;
                for (int rx = view.rxMin; rx < view.rxMax; ++rx) dst[rx] = rowBuf_[rx];
            }
        }
        active_.clear();
        history_.clear();
        largeChange_ = {}; holdAll_ = false;
        referenceAge_.clear();
        prepareReference();
        if (warmupEnabled_)
        {
            const double warmupTarget = std::clamp(settings_.referenceTimeConstantSeconds, 0.0, kMaxWarmupSeconds);
            summary_.warmingUp = true;
            summary_.warmupTotalSeconds = warmupTarget;
            summary_.warmupRemainingSeconds = warmupTarget;
        }
        fillMaskOverlay();
    }
    else
    {
        firstFrame_ = false;
        prepareReference();
        const double warmupTarget = warmupEnabled_
            ? std::clamp(settings_.referenceTimeConstantSeconds, 0.0, kMaxWarmupSeconds)
            : 0.0;
        const bool warming = warmupEnabled_
            && ((learnedFrames_ < kMinWarmupFrames) || (learnedSeconds_ < warmupTarget));
        if (warming)
        {
            summary_.ready = false;
            summary_.warmingUp = true;
            summary_.warmupTotalSeconds = warmupTarget;
            summary_.warmupRemainingSeconds = std::max(0.0, warmupTarget - learnedSeconds_);
            active_.clear();
            largeChange_ = {};
            holdAll_ = false;
            fillMaskOverlay();
        }
        else
        {
        summary_.ready = true;
        // Feature-11 & Feature-31: polygon mask plus brightness ceiling (sunlit side).
        // Feature-72: the mask is fixed to the camera in every watch, so with
        // a shift a reference pixel is left out while it samples a masked one.
        float ceiling = std::numeric_limits<float>::infinity();
        syncMaskAndCeiling(ceiling);
        ceiling_ = ceiling;
        buildGlare(ceiling);
        const auto isMasked = [&](size_t i) {
            return (trackSamples_ && protected_[i] != 0)
                || ((trackSamples_ || shadowViews) && referenceAge_[i] < sampleWarmup)
                || aboveCeiling(i, ceiling);
        };

        // Use only eligible samples, including when most of the view is masked.
        grid_.clear();
        grid_.reserve(4096);
        sampleGrid(view.rxMax - view.rxMin, view.ryMax - view.ryMin, 4096, [&](int x, int y) {
            const int rx = view.rxMin + x, ry = view.ryMin + y;
            const size_t i = static_cast<size_t>(ry) * width_ + rx;
            if (isMasked(i)) return false;
            grid_.push_back(view.sampleOne(rx, ry) - mean_[i]);
            return true;
        });
        const float centre = upperMedian(grid_);
        for (float& value : grid_) value = std::abs(value - centre);
        summary_.noiseFloor = std::max(settings_.minNoiseAdu, 1.4826 * upperMedian(grid_));

        // Feature-45: one direction of change is looked for, a rise or, with
        // darkening, a fall. A pixel's sigma below is its change in that
        // direction over its noise, so every measurement is of that direction.
        const bool falls = settings_.darkening;
        const bool enhanced = falls && settings_.enhancedShadows;
        const bool searchMotion = enhanced && continuous && settings_.stabilizeDetection
            && shift.state == StabilizationState::Locked && view.mode != ShiftMode::Off && !shift.referenceReset;
        if (searchMotion) motion_.begin(motionInterval);
        const double direction = falls ? -1.0 : 1.0;
        int left = width_, top = height_, right = -1, bottom = -1;
        thresholdPixels_.clear(); thresholdSigma_.clear();
        const size_t sparseLimit = std::min(pixels, std::max(size_t{4096}, static_cast<size_t>(settings_.patchMaxPixels()) * 4));
        SearchTiles tiles(width_, height_);
        const double floorVariance = summary_.noiseFloor * summary_.noiseFloor;
        std::shared_ptr<DetectionMap> map;
        if (display.makeMap && display.overlay != DetectionOverlay::None)
        {
            try
            {
                map = std::make_shared<DetectionMap>(budget_);
                map->width = width_; map->height = height_; map->kind = display.overlay;
                map->values.assign(pixels, display.overlay == DetectionOverlay::Mask ? 0.5f : 0.0f);
            }
            catch (const MemoryLimitError&) { map.reset(); summary_.overlaySkipped = true; }
        }
        const int probeRefX = display.probeX >= 0 ? display.probeX - view.nativeDx : -1;
        const int probeRefY = display.probeY >= 0 ? display.probeY - view.nativeDy : -1;
        if (view.valid(probeRefX, probeRefY))
        {
            const size_t i = static_cast<size_t>(probeRefY) * width_ + probeRefX;
            summary_.probeBackgroundShare = mean_[i] / static_cast<double>(frameMaxCode(format_, bits_));
            summary_.probeAboveCeiling = aboveCeiling(i, ceiling);
            if (!isMasked(i)) summary_.probeNoise = std::sqrt(std::max(static_cast<double>(variance_[i]), floorVariance));
        }
        const auto fillMap = [&](int ry, const float* row) {
            const size_t rowOff = static_cast<size_t>(ry) * width_;
            float* values = map->values.data() + static_cast<size_t>(std::clamp(ry + view.nativeDy, 0, height_ - 1)) * width_;
            for (int rx = view.rxMin; rx < view.rxMax; ++rx)
            {
                const size_t i = rowOff + rx;
                const double noise = std::sqrt(std::max(static_cast<double>(variance_[i]), floorVariance));
                const double delta = row[rx] - mean_[i];
                values[std::clamp(rx + view.nativeDx, 0, width_ - 1)] = display.overlay == DetectionOverlay::Mask
                    ? (isMasked(i) ? 1.0f : 0.0f)
                    : static_cast<float>(display.overlay == DetectionOverlay::Noise ? noise : std::max(0.0, direction * delta / noise));
            }
        };
        const auto searchRow = [&](SearchBand& found, int ry) {
            const size_t rowOff = static_cast<size_t>(ry) * width_;
            const float* row = found.row.data();
            const float* mean = mean_.data() + rowOff;
            const float* variance = variance_.data() + rowOff;
            const float sign = static_cast<float>(direction), floor = static_cast<float>(floorVariance);
            for (int first = view.rxMin; first < view.rxMax; first += kSearchBlock)
            {
                // Hardly any pixel can be a new peak or reach K. The root and the
                // division are worked out only where one can, with a small margin.
                const int end = std::min(first + kSearchBlock, view.rxMax);
                const double least = std::min({settings_.sigma, found.peakSigma,
                    searchMotion ? DetectionSettings::kMotionSigma : settings_.sigma});
                const float enough = static_cast<float>(0.999 * least * least);
                int possible = 0;
                for (int rx = first; rx < end; ++rx)
                {
                    const float change = sign * (row[rx] - mean[rx]);
                    const float spread = variance[rx] > floor ? variance[rx] : floor;
                    possible += (change > 0.0f ? change * change : -1.0f) > enough * spread ? 1 : 0;
                }
                if (!possible) continue;
                for (int rx = first; rx < end; ++rx)
                {
                    const size_t i = rowOff + rx;
                    const double noise = std::sqrt(std::max(static_cast<double>(variance[rx]), floorVariance));
                    const double delta = row[rx] - mean[rx];
                    const double sigma = direction * delta / noise;
                    const bool peak = sigma > found.peakSigma, bright = sigma >= settings_.sigma;
                    const bool moving = searchMotion && sigma >= DetectionSettings::kMotionSigma;
                    if (!(peak || bright || moving) || isMasked(i)) continue;
                    if (peak)
                    {
                        found.peakSigma = sigma; found.peakAdu = delta;
                        found.peakX = rx; found.peakY = ry;
                    }
                    // One more than the limit, so that motion_ notices it.
                    if (moving && found.moving.places.size() <= ShadowMotion::kPixelLimit) found.moving.add(i, sigma);
                    if (!bright) continue;
                    ++found.brightPixels;
                    ++found.tileCounts[tiles.index(rx, ry)];
                    if (found.bright.places.size() < sparseLimit) found.bright.add(i, sigma);
                    else protected_[i] = kOverflow;
                    found.left = std::min(found.left, rx); found.top = std::min(found.top, ry);
                    found.right = std::max(found.right, rx); found.bottom = std::max(found.bottom, ry);
                }
            }
        };
        std::vector<SearchBand> bands(static_cast<size_t>(rowBands(width_, view.ryMax - view.ryMin, BandShare::Half)), SearchBand(budget_));
        forEachRowBand(static_cast<int>(bands.size()), view.ryMin, view.ryMax, [&](int band, int firstRow, int endRow) {
            SearchBand& found = bands[static_cast<size_t>(band)];
            found.row.resize(static_cast<size_t>(width_));
            for (int ry = firstRow; ry < endRow; ++ry)
            {
                view.fillRow(ry, found.row.data());
                if (map) fillMap(ry, found.row.data());
                searchRow(found, ry);
            }
        });
        // From top to bottom, so that everything is as one pass would find it.
        for (const SearchBand& found : bands)
        {
            if (found.peakSigma > summary_.peakSigma)
            {
                summary_.peakSigma = found.peakSigma; summary_.peakAdu = found.peakAdu;
                summary_.peakX = std::clamp(found.peakX + view.nativeDx, 0, width_ - 1);
                summary_.peakY = std::clamp(found.peakY + view.nativeDy, 0, height_ - 1);
            }
            for (size_t i = 0; i < found.moving.places.size() && !motion_.limited; ++i)
                motion_.collect(found.moving.places[i], found.moving.sigmas[i]);
            const auto& places = found.bright.places;
            const auto kept = static_cast<std::ptrdiff_t>(std::min(places.size(), sparseLimit - thresholdPixels_.size()));
            thresholdPixels_.insert(thresholdPixels_.end(), places.begin(), places.begin() + kept);
            thresholdSigma_.insert(thresholdSigma_.end(), found.bright.sigmas.begin(), found.bright.sigmas.begin() + kept);
            std::for_each(places.begin() + kept, places.end(), [&](size_t place) { protected_[place] = kOverflow; });
            summary_.brightPixels += found.brightPixels;
            for (size_t i = 0; i < tiles.counts.size(); ++i) tiles.counts[i] += found.tileCounts[i];
            left = std::min(left, found.left); top = std::min(top, found.top);
            right = std::max(right, found.right); bottom = std::max(bottom, found.bottom);
        }
        if (summary_.brightPixels > 0)
        {
            const int nx0 = std::clamp(left + view.nativeDx, 0, width_ - 1);
            const int ny0 = std::clamp(top + view.nativeDy, 0, height_ - 1);
            const int nx1 = std::clamp(right + view.nativeDx, 0, width_ - 1);
            const int ny1 = std::clamp(bottom + view.nativeDy, 0, height_ - 1);
            summary_.boxX = nx0; summary_.boxY = ny0;
            summary_.boxWidth = nx1 - nx0 + 1; summary_.boxHeight = ny1 - ny0 + 1;
        }
        // The whole frame's measurement, before it is replaced by the best patch.
        DetectionSummary whole = summary_;
        size_t newlyReleased = 0;
        int rejectedPixels = 0;
        DetectionSummary best = summary_;
        int bestPriority = -1;
        // A global bounding box lets an unrelated hot pixel veto a real
        // flash. Split the sparse threshold pixels into 8-connected patches.
        // The connected component search remains bounded by max(4096,
        // four times the observer's maximum patch size).
        // Feature-45: it searches the one direction looked for, with that
        // direction's limits and its patches from the frame before.
        const bool limited = static_cast<size_t>(whole.brightPixels) > sparseLimit;
        whole.patchSearchLimited = limited;
        // Feature-76. Compute optional fits once, before patch protection.
        // Match by the component's peak so an agreement is one observation.
        FlashFits fits;
        if (settings_.enhancedFlashes && !falls && !settings_.compensateStarDrift && settings_.brighteningShare == 0)
        {
            whole.flash.unsupported = bayer_ != BayerPattern::None;
            if (!limited && !whole.flash.unsupported && !thresholdPixels_.empty())
            {
                const auto fitStart = std::chrono::steady_clock::now();
                fits = fitFlashes(frame, settings_.minFlashScore, false);
                whole.flashFitMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fitStart).count();
            }
            whole.flash.limited = limited || fits.limited;
        }
        constexpr int kMaxLimbChecksPerFrame = 32;
        int limbChecks = 0;
        const auto checkLimb = [&](DetectionSummary& patch) {
            if (!previousFrame || limbChecks >= kMaxLimbChecksPerFrame)
            {
                patch.limbUnchecked = true;
                return;
            }
            ++limbChecks;
            patch.limbMotion = followsLunarLimb(*previousFrame, frame, patch);
        };
        // Feature-85: seeing moves the ground by a pixel or two, and the bright
        // ground beside a crater's shadow is then in the shadow for a frame. It
        // is no darker than the reference is right beside it. Something in front
        // of the Moon is, at least in part: a quarter of the smallest patch is
        // enough, since a thin shadow on rough ground has darker ground close by.
        // Measured in docs/shadow-motion.md. Looks at the patch in pending_.
        const auto movedGround = [&](const BudgetVector<size_t>& threshold, double k, int smallestPatch) {
            // In a raw colour picture two steps, so that each colour is compared with itself.
            const int reach = view.step == 1 ? 3 : 2 * view.step;
            const int needed = (smallestPatch + 3) / 4;
            int darker = 0;
            for (const size_t item : pending_)
            {
                const size_t pixel = threshold[item];
                const int x = static_cast<int>(pixel % static_cast<size_t>(width_));
                const int y = static_cast<int>(pixel / static_cast<size_t>(width_));
                float darkest = mean_[pixel];
                for (int dy = -reach; dy <= reach; dy += view.step)
                    for (int dx = -reach; dx <= reach; dx += view.step)
                        if (view.valid(x + dx, y + dy))
                            darkest = std::min(darkest, mean_[static_cast<size_t>(y + dy) * width_ + (x + dx)]);
                const double noise = std::sqrt(std::max(static_cast<double>(variance_[pixel]), floorVariance));
                if (darkest - view.sampleOne(x, y) >= k * noise && ++darker == needed) return false;
            }
            return true;
        };
        const auto searchPatches = [&](const BudgetVector<size_t>& threshold, const BudgetVector<float>& strength,
            ChangeKind change, int maxPixels, double maxBoxRatio, const std::vector<Patch>& previous, std::vector<Patch>& current, bool motion = false)
        {
            visited_.assign(threshold.size(), 0);
            for (size_t seed = 0; seed < threshold.size(); ++seed)
            {
                if (visited_[seed]) continue;
                pending_.clear(); pending_.push_back(seed); visited_[seed] = 1;
                int count = 0, x0 = width_, y0 = height_, x1 = -1, y1 = -1;
                double sumX = 0, sumY = 0, sumXX = 0, sumYY = 0, sumXY = 0;
                bool incomplete = false;
                double peak = 0; size_t peakAt = 0;
                // Keep the component's indices so a rejected patch can also
                // be removed from the frame-wide measurement.
                for (size_t cursor = 0; cursor < pending_.size(); ++cursor)
                {
                    const size_t item = pending_[cursor];
                    const size_t pixel = threshold[item];
                    const int x = static_cast<int>(pixel % static_cast<size_t>(width_));
                    const int y = static_cast<int>(pixel / static_cast<size_t>(width_));
                    ++count;
                    sumX += x; sumY += y; sumXX += static_cast<double>(x) * x; sumYY += static_cast<double>(y) * y;
                    sumXY += static_cast<double>(x) * y;
                    x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y);
                    if (strength[item] > peak) { peak = strength[item]; peakAt = pixel; }
                    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx)
                    {
                        if ((!dx && !dy) || x + dx < 0 || x + dx >= width_ || y + dy < 0 || y + dy >= height_) continue;
                        const size_t neighbor = static_cast<size_t>(y + dy) * width_ + x + dx;
                        if (limited && (protected_[neighbor] & kOverflow)) incomplete = true;
                        const auto at = std::lower_bound(threshold.begin(), threshold.end(), neighbor);
                        if (at == threshold.end() || *at != neighbor) continue;
                        const size_t pos = static_cast<size_t>(at - threshold.begin());
                        if (!visited_[pos]) { visited_[pos] = 1; pending_.push_back(pos); }
                    }
                }
                // A piece cut from a large disturbance must never become a
                // compact candidate simply because its other pixels were omitted.
                if (incomplete) continue;
                const bool geometry = count <= maxPixels
                    && static_cast<double>(x1 - x0 + 1) * (y1 - y0 + 1) <= maxBoxRatio * count;
                const bool standard = geometry && count >= (motion ? DetectionSettings::kMotionMinPixels : settings_.minPixels);
                const int peakRx = static_cast<int>(peakAt % static_cast<size_t>(width_));
                const int peakRy = static_cast<int>(peakAt / static_cast<size_t>(width_));
                const int nx0 = std::clamp(x0 + view.nativeDx, 0, width_ - 1);
                const int ny0 = std::clamp(y0 + view.nativeDy, 0, height_ - 1);
                const int nx1 = std::clamp(x1 + view.nativeDx, 0, width_ - 1);
                const int ny1 = std::clamp(y1 + view.nativeDy, 0, height_ - 1);
                DetectionSummary measured = whole;
                measured.change = change;
                if (geometry && !fits.peaks.empty())
                {
                    for (const auto& fit : fits.peaks)
                    {
                        if (fit.x != peakRx + nativeDx_ || fit.y != peakRy + nativeDy_) continue;
                        measured.flash.score = fit.score;
                        measured.flash.width = fit.width;
                        measured.flash.enhancedOnly = !standard;
                        break;
                    }
                }
                const bool passes = standard || measured.flash.enhancedOnly;
                measured.passed = passes;
                measured.brightPixels = count;
                measured.boxX = nx0; measured.boxY = ny0;
                measured.boxWidth = nx1 - nx0 + 1; measured.boxHeight = ny1 - ny0 + 1;
                measured.peakSigma = peak;
                measured.peakX = std::clamp(peakRx + view.nativeDx, 0, width_ - 1);
                measured.peakY = std::clamp(peakRy + view.nativeDy, 0, height_ - 1);
                measured.peakAdu = view.sampleOne(peakRx, peakRy) - mean_[peakAt];
                // Feature-75: the shape, from the spread of the pixels, each a
                // square of its own (1/12 px^2 across any axis).
                const double centreX = sumX / count, centreY = sumY / count;
                {
                    const double xx = sumXX / count - centreX * centreX + 1.0 / 12;
                    const double yy = sumYY / count - centreY * centreY + 1.0 / 12;
                    const double xy = sumXY / count - centreX * centreY;
                    const double mid = (xx + yy) / 2, spread = std::sqrt(std::max(0.0, (xx - yy) * (xx - yy) / 4 + xy * xy));
                    const double longAxis = mid + spread, shortAxis = std::max(mid - spread, 1.0 / 12);
                    measured.patchLength = std::sqrt(12 * longAxis);
                    measured.patchElongation = std::sqrt(longAxis / shortAxis);
                }
                // The supplemental pass only borrows component measurements.
                // Never let it change the standard patches, holds or limb budget.
                if (motion)
                {
                    if (!passes || (!referenceAge_.empty() && referenceAge_[peakAt] < matureShadowAge)) continue;
                    if (movedGround(threshold, DetectionSettings::kMotionSigma, DetectionSettings::kMotionMinPixels)) continue;
                    if (motion_.limbChecks == ShadowMotion::kLimbLimit)
                    {
                        motion_.limited = true;
                        return;
                    }
                    ++motion_.limbChecks;
                    if (!followsLunarLimb(*previousFrame, frame, measured)) motion_.consider(measured, x0, y0);
                    continue;
                }
                if (passes && change == ChangeKind::Fall)
                {
                    measured.freshReference = shadowViews && referenceAge_[peakAt] < matureShadowAge;
                    if (settings_.filterLunarArtifacts)
                    {
                        if (!measured.freshReference) measured.groundMotion = movedGround(threshold, settings_.sigma, settings_.minPixels);
                        if (!measured.freshReference && !measured.groundMotion) checkLimb(measured);
                        if (measured.freshReference || measured.groundMotion || measured.limbMotion)
                        {
                            rejectedPixels += count;
                            for (const size_t index : pending_) visited_[index] = 2;
                            continue;
                        }
                    }
                }
                if (passes)
                {
                    Patch patch{measured, x0, y0, x1 - x0 + 1, y1 - y0 + 1, 1, 0};
                    patch.measured.onsetFrameIndex = frame.frameIndex;
                    for (const auto& prior : previous)
                    {
                        const auto& p = prior.measured;
                        if (!p.firing && frame.frameIndex != p.frameIndex + 1) continue;
                        // Adjacent/overlapping boxes in reference coordinates follow a
                        // moving patch while keeping stationary patches locked across drift.
                        if (x0 > prior.refBoxX + prior.refBoxWidth || prior.refBoxX > x1 + 1
                            || y0 > prior.refBoxY + prior.refBoxHeight || prior.refBoxY > y1 + 1) continue;
                        patch.consecutive = std::max(patch.consecutive, std::min(2, prior.consecutive + 1));
                        // Feature-75: it continues the oldest chain it touches.
                        if (p.track && (!patch.measured.track || p.track < patch.measured.track))
                            patch.measured.track = p.track;
                        patch.measured.onsetFrameIndex = std::min(patch.measured.onsetFrameIndex, p.onsetFrameIndex);
                        patch.measured.firing = patch.measured.firing || p.firing;
                        patch.seconds = std::max(patch.seconds, prior.seconds + frameInterval_);
                    }
                    patch.measured.triggered = !patch.measured.firing && (settings_.oneFrame || patch.consecutive >= 2);
                    patch.measured.firing = patch.measured.firing || patch.measured.triggered;
                    // When lunar edge filtering is off, limbMotion is only an informational
                    // label: defer the limb fit to triggered patches and cap checks per
                    // frame so a noisy frame cannot stall live acquisition.
                    if (!settings_.filterLunarArtifacts && change == ChangeKind::Fall && patch.measured.triggered)
                    {
                        if (!patch.measured.freshReference)
                            patch.measured.groundMotion = movedGround(threshold, settings_.sigma, settings_.minPixels);
                        checkLimb(patch.measured);
                    }
                    if (!patch.measured.track) patch.measured.track = nextTrack_++;
                    measured = patch.measured;
                    framePatches_.push_back({measured.track, measured.peakX, measured.peakY,
                        centreX - recenteredX_, centreY - recenteredY_,
                        measured.boxX, measured.boxY, measured.boxWidth, measured.boxHeight, count, measured.peakSigma,
                        measured.patchLength, measured.patchElongation, measured.triggered});
                    // Strongest passing patch on this frame (rise or fall, matching the watch).
                    if (!strongest_.passed || measured.peakSigma > strongest_.peakSigma) strongest_ = measured;
                    if (measured.triggered) candidates_.push_back(measured);
                    // Feature-11: past the release limit a patch is learned
                    // like the background. A star drifting past a fixed camera
                    // then fades; a plane moves on faster than it is learned.
                    const double release = settings_.releaseSeconds;
                    const bool released = release > 0 && patch.seconds >= release;
                    if (released && patch.seconds - frameInterval_ < release) ++newlyReleased;
                    current.push_back(std::move(patch));
                    if (!released)
                        for (int py = std::max(0, y0 - 1); py <= std::min(height_ - 1, y1 + 1); ++py)
                            for (int px = std::max(0, x0 - 1); px < std::min(width_, x1 + 2); ++px)
                                protected_[static_cast<size_t>(py) * width_ + px] |= kProtectedPatch;
                }
                const int priority = measured.triggered ? 3 : measured.firing ? 2 : passes ? 1 : 0;
                if (priority > bestPriority || (priority == bestPriority && measured.peakSigma > best.peakSigma))
                { best = measured; bestPriority = priority; }
            }
            if (!motion && !settings_.filterLunarArtifacts && change == ChangeKind::Fall && bestPriority > 0
                && !best.triggered && !best.limbMotion) checkLimb(best);
        };
        const double largeShare = falls ? settings_.darkeningShare : settings_.brighteningShare;
        const size_t eligible = starsAligned ? eligibleStarPixels : unmaskedPixels_;
        // Without lunar artifact filtering, nothing can reduce whole.brightPixels
        // below the large-darkening share; skip compact patch search and limb
        // checks on frames already covered by LargeFall.
        const bool skipPatchesForLargeFall = falls && !settings_.filterLunarArtifacts
            && largeShare > 0 && eligible > 0
            && static_cast<double>(whole.brightPixels) >= largeShare * static_cast<double>(eligible);
        std::vector<Patch> patches;
        // Preserve the independent frame-wide path at overload. Otherwise
        // rebuild the sorted sparse list from the quiet tiles. The temporary
        // bit on omitted pixels lets the search recognise truncated patches.
        const bool wideAtLimit = limited && largeShare > 0 && eligible > 0
            && whole.brightPixels >= largeShare * static_cast<double>(eligible);
        if (limited && !wideAtLimit)
        {
            const size_t cutoff = tiles.cutoff(sparseLimit);
            for (const auto i : thresholdPixels_) protected_[i] = kOverflow;
            thresholdPixels_.clear();
            thresholdSigma_.clear();
            for (int y = view.ryMin; y < view.ryMax; ++y)
                for (int x = view.rxMin; x < view.rxMax; ++x)
                {
                    const size_t i = static_cast<size_t>(y) * width_ + x;
                    if (protected_[i] != kOverflow || tiles.counts[tiles.index(x, y)] >= cutoff) continue;
                    protected_[i] = 0;
                    const double noise = std::sqrt(std::max(static_cast<double>(variance_[i]), floorVariance));
                    thresholdPixels_.push_back(i);
                    thresholdSigma_.push_back(static_cast<float>(direction * (view.sampleOne(x, y) - mean_[i]) / noise));
                }
        }
        if (!wideAtLimit && !skipPatchesForLargeFall && !thresholdPixels_.empty())
            searchPatches(thresholdPixels_, thresholdSigma_, falls ? ChangeKind::Fall : ChangeKind::Rise,
                settings_.patchMaxPixels(), settings_.patchMaxBoxRatio(), active_, patches);
        // A discarded compact patch contributes neither its pixels nor its
        // peak to a frame-wide darkening trigger.
        if (!limited && rejectedPixels > 0 && (settings_.darkeningShare > 0 || bestPriority < 0))
        {
            whole.brightPixels -= rejectedPixels;
            whole.peakSigma = 0;
            whole.peakAdu = 0;
            whole.peakX = whole.peakY = 0;
            int x0 = width_, y0 = height_, x1 = -1, y1 = -1;
            for (size_t i = 0; i < thresholdPixels_.size(); ++i)
            {
                if (visited_[i] == 2) continue;
                const size_t pixel = thresholdPixels_[i];
                const int rx = static_cast<int>(pixel % width_), ry = static_cast<int>(pixel / width_);
                const int x = std::clamp(rx + view.nativeDx, 0, width_ - 1);
                const int y = std::clamp(ry + view.nativeDy, 0, height_ - 1);
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
                if (thresholdSigma_[i] > whole.peakSigma)
                {
                    whole.peakSigma = thresholdSigma_[i];
                    whole.peakAdu = view.sampleOne(rx, ry) - mean_[pixel];
                    whole.peakX = x; whole.peakY = y;
                }
            }
            whole.boxX = x0 <= x1 ? x0 : 0;
            whole.boxY = y0 <= y1 ? y0 : 0;
            whole.boxWidth = std::max(0, x1 - x0 + 1); whole.boxHeight = std::max(0, y1 - y0 + 1);
        }
        summary_ = bestPriority >= 0 ? best : whole;
        summary_.patchSearchLimited = limited;

        // Feature-11, Feature-13 and Feature-45: a large brightening or, with
        // darkening, a large darkening, when a set share of the unmasked
        // frame is at K at once. One frame is enough: a lightning stroke can
        // be one frame. While it lasts the whole frame is held from learning,
        // so a flash does not raise the noise of the frames after it.
        holdAll_ = false;
        if (largeShare > 0 && eligible > 0
            && static_cast<double>(whole.brightPixels) >= largeShare * static_cast<double>(eligible))
        {
            LargeChange& state = largeChange_;
            if (!state.active) { state.onset = frame.frameIndex; state.seconds = 0; }
            else state.seconds += frameInterval_;
            DetectionSummary measured = whole;
            measured.change = falls ? ChangeKind::LargeFall : ChangeKind::LargeRise;
            measured.share = static_cast<double>(whole.brightPixels) / static_cast<double>(eligible);
            measured.medianDifferenceAdu = centre;
            measured.passed = true;
            measured.triggered = !state.active;
            measured.firing = true;
            measured.onsetFrameIndex = state.onset;
            state.active = true;
            const double release = settings_.releaseSeconds;
            const bool released = release > 0 && state.seconds >= release;
            if (released && state.seconds - frameInterval_ < release) ++newlyReleased;
            if (measured.triggered) candidates_.push_back(measured);
            summary_ = measured;
            summary_.patchSearchLimited = limited;
            holdAll_ = !released;
        }
        else largeChange_.active = false;
        // Run after the standard pass has finished using visited_ and pending_.
        if (searchMotion && !limited && !motion_.limited && !motion_.pixels.empty())
            searchPatches(motion_.pixels, motion_.strengths, ChangeKind::Fall,
                settings_.patchMaxPixels(), settings_.patchMaxBoxRatio(), active_, patches, true);
        summary_.motionSkipped = enhanced && (!searchMotion || limited || motion_.limited);
        if (searchMotion && !summary_.motionSkipped && !largeChange_.active)
        {
            for (auto& hit : motion_.confirmed)
            {
                // A standard trigger for this patch takes precedence. Keep
                // simultaneous detections in other parts of the frame.
                if (std::any_of(candidates_.begin(), candidates_.end(), [&](const DetectionSummary& other) {
                    return hit.boxX < other.boxX + other.boxWidth && other.boxX < hit.boxX + hit.boxWidth
                        && hit.boxY < other.boxY + other.boxHeight && other.boxY < hit.boxY + hit.boxHeight;
                })) continue;
                hit.triggered = hit.firing = hit.motionOnly = true;
                hit.onsetFrameIndex = frame.frameIndex - 2;
                candidates_.push_back(hit);
                if (!summary_.triggered || (summary_.motionOnly && hit.peakSigma > summary_.peakSigma)) summary_ = hit;
                if (!strongest_.passed || hit.peakSigma > strongest_.peakSigma) strongest_ = hit;
            }
        }
        summary_.limbChecks = limbChecks;
        summary_.newlyReleased = newlyReleased;
        active_ = std::move(patches);
        // Feature-75: keep the strongest, and say how many more there were.
        if (framePatches_.size() > kMaxRecordedPatches)
        {
            std::partial_sort(framePatches_.begin(), framePatches_.begin() + kMaxRecordedPatches, framePatches_.end(),
                [](const PatchRecord& a, const PatchRecord& b) { return a.peakSigma > b.peakSigma; });
            framePatchesOmitted_ = static_cast<int>(framePatches_.size() - kMaxRecordedPatches);
            framePatches_.resize(kMaxRecordedPatches);
        }
        map_ = std::move(map);
        }
    }
    if (!summary_.ready || summary_.motionSkipped) motion_.reset();
    summary_.newCandidates = candidates_.size(); summary_.activePatches = active_.size();
    // A held brightening protects every pixel, so nothing learns this frame.
    if (holdAll_) summary_.protectedPixels = mean_.size();
    else if (!active_.empty())
        summary_.protectedPixels = static_cast<size_t>(std::count_if(protected_.begin(), protected_.end(),
            [](uint8_t flags) { return flags & kProtectedPatch; }));
    else summary_.protectedPixels = 0;
    summary_.learningFrames = learnedFrames_;
    for (const auto& patch : active_) summary_.longestActiveSeconds = std::max(summary_.longestActiveSeconds, patch.seconds);
    const auto copyContext = [this](DetectionSummary& candidate) {
        candidate.motionSkipped = summary_.motionSkipped;
        candidate.limbChecks = summary_.limbChecks;
        candidate.newCandidates = summary_.newCandidates; candidate.activePatches = summary_.activePatches;
        candidate.protectedPixels = summary_.protectedPixels; candidate.learningFrames = summary_.learningFrames;
        candidate.longestActiveSeconds = summary_.longestActiveSeconds;
        candidate.stabilizationState = summary_.stabilizationState;
        candidate.stabilizationMethod = summary_.stabilizationMethod;
        candidate.stabilizationSource = summary_.stabilizationSource;
        candidate.sensorDx = summary_.sensorDx;
        candidate.sensorDy = summary_.sensorDy;
        candidate.stabilizationDx = summary_.stabilizationDx;
        candidate.stabilizationDy = summary_.stabilizationDy;
        candidate.stabilizationStepDx = summary_.stabilizationStepDx;
        candidate.stabilizationStepDy = summary_.stabilizationStepDy;
        candidate.stabilizationMs = summary_.stabilizationMs;
        candidate.starDriftSpeed = summary_.starDriftSpeed;
    };
    for (auto& candidate : candidates_) copyContext(candidate);
    copyContext(strongest_);
    awaitingUpdate_ = true;
    previousTime_ = frame.intervalTime();
    if (summary_.ready)
    {
        history_.push_back({frame.intervalTime(), summary_.peakSigma, summary_.patchSearchLimited ? 0 : summary_.brightPixels});
        while (!history_.empty() && (history_.size() > 4096
            || frame.intervalTime() - history_.front().time > std::chrono::seconds{10})) history_.pop_front();
    }
    summary_.processingMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    strongest_.processingMs = summary_.processingMs;
    return summary_.triggered;
}

void FlashDetector::updateReference(const Frame& frame)
{
    if (!awaitingUpdate_ || frame.frameIndex != summary_.frameIndex || frame.timestamp != summary_.time
        || frame.width != width_ || frame.height != height_ || frame.format != format_
        || frame.significantBits != bits_ || frame.alignment != alignment_ || frame.bayer != bayer_
        || frame.data.size() != mean_.size() * static_cast<size_t>(bytesPerPixel(format_)))
        throw std::logic_error("reference update requires the frame just analyzed");
    if (!firstFrame_ && summary_.protectedPixels < mean_.size())
    {
        const auto started = std::chrono::steady_clock::now();
        const ShiftedView view(frame, lastShift_);
        const float alpha = static_cast<float>(std::max(1.0 / static_cast<double>(learnedFrames_ + 1),
            -std::expm1(-frameInterval_ / settings_.referenceTimeConstantSeconds)));
        const float keep = 1.0f - alpha;
        // A sky pixel new to the aligned view averages its first frames
        // evenly, so its own mean and noise are known before it may trigger.
        const bool starsAligned = lastShift_.method == StabilizationMethod::StarField
            && lastShift_.mode != ShiftMode::Off && !referenceAge_.empty();
        const uint8_t sampleWarmup = starsAligned ? referenceWarmupFrames() : static_cast<uint8_t>(kMinWarmupFrames);
        const bool shadowViews = countsViews(lastShift_) && !referenceAge_.empty();
        const bool averagesNewPixels = trackSamples_ || shadowViews;
        const uint8_t evenFrames = shadowViews ? std::max(sampleWarmup, referenceWarmupFrames()) : sampleWarmup;
        if (shadowViews)
        {
            // What is out of view is slowly forgotten: after as many frames
            // away as it was watched, a pixel is learned like a new one.
            const auto forget = [](uint8_t age) { return static_cast<uint8_t>(age > 0 ? age - 1 : 0); };
            for (int ry = 0; ry < height_; ++ry)
            {
                const auto row = referenceAge_.begin() + static_cast<size_t>(ry) * width_;
                const bool validRow = ry >= view.ryMin && ry < view.ryMax;
                const int start = validRow ? view.rxMin : width_;
                const int end = validRow ? view.rxMax : width_;
                std::transform(row, row + start, row, forget);
                std::transform(row + end, row + width_, row + end, forget);
            }
        }
        const auto learnRow = [&](int ry, const float* row) {
            const size_t rowOff = static_cast<size_t>(ry) * width_;
            float* mean = mean_.data() + rowOff;
            float* variance = variance_.data() + rowOff;
            const uint8_t* held = protected_.data() + rowOff;
            int anyHeld = 0;
            for (int rx = view.rxMin; rx < view.rxMax; ++rx) anyHeld |= held[rx];
            if (!averagesNewPixels && !(anyHeld & (kProtectedPatch | kNotLearning)))
            {
                for (int rx = view.rxMin; rx < view.rxMax; ++rx)
                {
                    const float delta = row[rx] - mean[rx];
                    mean[rx] += alpha * delta;
                    variance[rx] = keep * (variance[rx] + alpha * delta * delta);
                }
                return;
            }
            for (int rx = view.rxMin; rx < view.rxMax; ++rx)
            {
                const size_t i = rowOff + rx;
                if (held[rx] & (kProtectedPatch | kNotLearning)) continue;
                float rate = alpha, remain = keep;
                if (averagesNewPixels && referenceAge_[i] < 255)
                {
                    if (referenceAge_[i] < evenFrames)
                        rate = std::max(alpha, 1.0f / static_cast<float>(referenceAge_[i] + 1));
                    remain = 1.0f - rate;
                    ++referenceAge_[i];
                }
                const float delta = row[rx] - mean[rx];
                mean[rx] += rate * delta;
                variance[rx] = remain * (variance[rx] + rate * delta * delta);
            }
        };
        forEachRowBand(rowBands(width_, view.ryMax - view.ryMin, BandShare::Half), view.ryMin, view.ryMax, [&](int, int firstRow, int endRow) {
            std::vector<float> row(static_cast<size_t>(width_));
            for (int ry = firstRow; ry < endRow; ++ry)
            {
                view.fillRow(ry, row.data());
                learnRow(ry, row.data());
            }
        });
        if (learnedFrames_ < 1'000'000) ++learnedFrames_;
        learnedSeconds_ += frameInterval_;
        summary_.processingMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    }
    awaitingUpdate_ = false;
}

void FlashDetector::recenterReference(int stepX, int stepY, const Frame& frame, FrameShift newShift)
{
    if (awaitingUpdate_) throw std::logic_error("cannot recenter reference while awaiting updateReference");
    motion_.reset();
    if (learnedFrames_ == 0 || frame.width != width_ || frame.height != height_ || frame.format != format_
        || frame.significantBits != bits_ || frame.alignment != alignment_ || frame.bayer != bayer_)
        return;
    const bool bayer = bayer_ != BayerPattern::None && format_ != PixelFormat::RGB888;
    if (bayer)
    {
        stepX = 2 * (stepX / 2);
        stepY = 2 * (stepY / 2);
    }
    if (stepX == 0 && stepY == 0) return;
    recenteredX_ += stepX;
    recenteredY_ += stepY;

    if (referenceAge_.empty() && (!settings_.mask.empty() || (settings_.darkening && settings_.stabilizeDetection
        && newShift.method != StabilizationMethod::StarField)))
        referenceAge_.assign(static_cast<size_t>(width_) * height_, 255);
    const ShiftedView newView(frame, newShift);
    const int yStart = stepY > 0 ? height_ - 1 : 0;
    const int yEnd = stepY > 0 ? -1 : height_;
    const int yInc = stepY > 0 ? -1 : 1;
    const int xStart = stepX > 0 ? width_ - 1 : 0;
    const int xEnd = stepX > 0 ? -1 : width_;
    const int xInc = stepX > 0 ? -1 : 1;

    for (int ry = yStart; ry != yEnd; ry += yInc)
    {
        const int srcY = ry - stepY;
        const bool yInside = srcY >= 0 && srcY < height_;
        const size_t dstRow = static_cast<size_t>(ry) * width_;
        const size_t srcRow = yInside ? static_cast<size_t>(srcY) * width_ : 0;
        for (int rx = xStart; rx != xEnd; rx += xInc)
        {
            const int srcX = rx - stepX;
            const size_t dstIdx = dstRow + rx;
            if (yInside && srcX >= 0 && srcX < width_)
            {
                const size_t srcIdx = srcRow + srcX;
                mean_[dstIdx] = mean_[srcIdx];
                variance_[dstIdx] = variance_[srcIdx];
                if (!referenceAge_.empty()) referenceAge_[dstIdx] = referenceAge_[srcIdx];
            }
            else
            {
                if (settings_.mask.empty() && newView.rxMin < newView.rxMax && newView.ryMin < newView.ryMax)
                {
                    const int cx = std::clamp(rx, newView.rxMin, newView.rxMax - 1);
                    const int cy = std::clamp(ry, newView.ryMin, newView.ryMax - 1);
                    mean_[dstIdx] = newView.sampleOne(cx, cy);
                }
                else
                {
                    mean_[dstIdx] = 0.0f;
                }
                variance_[dstIdx] = 0.0f;
                if (!referenceAge_.empty()) referenceAge_[dstIdx] = 0;
            }
        }
    }

    std::erase_if(active_, [&](Patch& patch) {
        patch.refBoxX += stepX;
        patch.refBoxY += stepY;
        return patch.refBoxX + patch.refBoxWidth <= 0 || patch.refBoxX >= width_
            || patch.refBoxY + patch.refBoxHeight <= 0 || patch.refBoxY >= height_;
    });
}

const std::vector<DetectionSummary>& FlashDetector::candidates() const { return candidates_; }
const DetectionSummary& FlashDetector::strongestPatch() const { return strongest_; }

bool FlashDetector::firing() const { return summary_.firing; }
const DetectionSummary& FlashDetector::summary() const { return summary_; }
DetectionView FlashDetector::view() const
{
    return {summary_, {history_.begin(), history_.end()}, map_};
}

void FlashDetector::difference(const Frame& frame, BudgetVector<float>& values) const
{
    if (!awaitingUpdate_ || frame.frameIndex != summary_.frameIndex || frame.timestamp != summary_.time)
        throw std::logic_error("copy the measured difference before updating the reference");
    if (frame.width != width_ || frame.height != height_ || frame.format != format_
        || frame.data.size() != frameBytes(width_, height_, format_))
        throw std::invalid_argument("difference requested for another frame layout");
    const ShiftedView view(frame, lastShift_);
    values.assign(mean_.size(), 0.0f);
    std::vector<float> row(static_cast<size_t>(width_));
    for (int ry = view.ryMin; ry < view.ryMax; ++ry)
    {
        view.fillRow(ry, row.data());
        const size_t refRow = static_cast<size_t>(ry) * width_;
        const int ny = std::clamp(ry + view.nativeDy, 0, height_ - 1);
        const size_t natRow = static_cast<size_t>(ny) * width_;
        for (int rx = view.rxMin; rx < view.rxMax; ++rx)
        {
            const int nx = std::clamp(rx + view.nativeDx, 0, width_ - 1);
            values[natRow + nx] = row[rx] - mean_[refRow + rx];
        }
    }
}

void FlashDetector::buildGlare(float ceiling)
{
    const int r = settings_.ignoreMarginPixels;
    if (r <= 0 || !std::isfinite(ceiling) || width_ <= 0 || height_ <= 0)
    {
        glare_.clear();
        return;
    }
    // A running distance along rows, then along columns, grows each pixel
    // above the ceiling into a square of side 2r+1.
    const size_t pixels = static_cast<size_t>(width_) * height_;
    glare_.assign(pixels, 0);
    const int bands = rowBands(width_, height_, BandShare::Half);
    forEachRowBand(bands, 0, height_, [&](int, int firstRow, int endRow) {
        for (int y = firstRow; y < endRow; ++y)
        {
            const float* mean = mean_.data() + static_cast<size_t>(y) * width_;
            uint8_t* row = glare_.data() + static_cast<size_t>(y) * width_;
            int above = 0;
            for (int x = 0; x < width_; ++x) above += mean[x] > ceiling ? 1 : 0;
            if (!above) continue;
            int last = -r - 1;
            for (int x = 0; x < width_; ++x)
            {
                if (mean[x] > ceiling) last = x;
                if (x - last <= r) row[x] = 1;
            }
            last = width_ + r + 1;
            for (int x = width_ - 1; x >= 0; --x)
            {
                if (mean[x] > ceiling) last = x;
                if (last - x <= r) row[x] = 1;
            }
        }
    });
    // Down the columns, then up. Bit 1 is the row pass's result, the only
    // source; bit 2 marks growth, so neither pass feeds on its own marks.
    // Here a band is a group of columns.
    forEachRowBand(bands, 0, width_, [&](int, int firstColumn, int endColumn) {
        std::vector<int> nearest(static_cast<size_t>(endColumn - firstColumn), -r - 1);
        for (int y = 0; y < height_; ++y)
        {
            uint8_t* row = glare_.data() + static_cast<size_t>(y) * width_;
            for (int x = firstColumn; x < endColumn; ++x)
            {
                int& lit = nearest[x - firstColumn];
                if (row[x] & 1) lit = y;
                else if (y - lit <= r) row[x] = 2;
            }
        }
        std::fill(nearest.begin(), nearest.end(), height_ + r + 1);
        for (int y = height_ - 1; y >= 0; --y)
        {
            uint8_t* row = glare_.data() + static_cast<size_t>(y) * width_;
            for (int x = firstColumn; x < endColumn; ++x)
            {
                int& lit = nearest[x - firstColumn];
                if (row[x] & 1) lit = y;
                else if (lit - y <= r) row[x] |= 2;
            }
        }
    });
}

double FlashDetector::pixelNoise(size_t pixel) const
{
    if (pixel >= variance_.size() || !summary_.ready) return 0;
    const int x = static_cast<int>(pixel % width_) - nativeDx_;
    const int y = static_cast<int>(pixel / width_) - nativeDy_;
    if (x < left_ || x >= right_ || y < top_ || y >= bottom_) return 0;
    pixel = static_cast<size_t>(y) * width_ + x;
    const bool stars = lastShift_.method == StabilizationMethod::StarField && lastShift_.mode != ShiftMode::Off;
    if (aboveCeiling(pixel, ceiling_) || (protected_[pixel] & kNotLearning)) return 0;
    if (trackSamples_ && (pixel >= referenceAge_.size()
        || referenceAge_[pixel] < (stars ? referenceWarmupFrames() : kMinWarmupFrames))) return 0;
    const double floor = summary_.noiseFloor;
    return std::sqrt(std::max(static_cast<double>(variance_[pixel]), floor * floor));
}

uint8_t FlashDetector::referenceWarmupFrames() const
{
    // About a second of frames, and at least as many as the whole detector's warm-up.
    const double frames = std::ceil(1.0 / (frameInterval_ > 0 ? frameInterval_ : 1.0 / 30));
    return static_cast<uint8_t>(std::clamp(frames, static_cast<double>(kMinWarmupFrames), 255.0));
}

size_t FlashDetector::workingBytes(size_t pixels, const DetectionSettings& settings)
{
    // Reference and variance, the protected and mask maps, and the bounded
    // sparse search for the patches of the one direction looked for.
    const size_t sparse = std::max(size_t{4096}, static_cast<size_t>(settings.patchMaxPixels()) * 4);
    const size_t glareBytes = settings.ignoreAboveShare > 0 && settings.ignoreMarginPixels > 0 ? pixels : 0;
    return glareBytes + pixels * (2 * sizeof(float) + 2 + static_cast<size_t>(settings.compensateStarDrift || !settings.mask.empty()
            || (settings.darkening && settings.stabilizeDetection)))
        + (settings.enhancedShadows ? ShadowMotion::kPixelLimit * (sizeof(size_t) + sizeof(float)) : 0)
        + sparse * (sizeof(size_t) + sizeof(float) + 1 + sizeof(size_t)) + 4096 * sizeof(float)
        // Each band of rows has a list of its own while a frame is searched.
        + kMostRowBands * sparse * (sizeof(size_t) + sizeof(float));
}
