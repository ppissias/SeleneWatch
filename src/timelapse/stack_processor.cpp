#include "timelapse/stack_processor.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/video.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include "display/preview_image.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace {

constexpr int kLanczosRadius = 4;

int bayerToCvRgbCode(BayerPattern pattern)
{
    // SeleneWatch names patterns by top-left 2x2 cell; OpenCV names by (1,1)-offset cell.
    switch (pattern)
    {
    case BayerPattern::RGGB: return cv::COLOR_BayerBG2RGB_EA;
    case BayerPattern::GRBG: return cv::COLOR_BayerGB2RGB_EA;
    case BayerPattern::GBRG: return cv::COLOR_BayerGR2RGB_EA;
    case BayerPattern::BGGR: return cv::COLOR_BayerRG2RGB_EA;
    case BayerPattern::None: break;
    }
    return -1;
}

QRect clampRect(const QRect& r, int w, int h)
{
    if (w <= 0 || h <= 0 || !r.isValid()) return QRect(0, 0, w, h);
    const QRect clamped = r.intersected(QRect(0, 0, w, h));
    return clamped.width() >= 8 && clamped.height() >= 8 ? clamped : QRect(0, 0, w, h);
}

// Converts planar FitsImage to interleaved CV_32FC1 or CV_32FC3 (owning copy).
cv::Mat fitsToMat(const FitsImage& img)
{
    if (!img.valid()) return {};
    const size_t plane = static_cast<size_t>(img.width) * img.height;
    if (img.channels == 1)
    {
        cv::Mat m(img.height, img.width, CV_32FC1);
        std::memcpy(m.data, img.pixels.data(), plane * sizeof(float));
        return m;
    }
    std::vector<cv::Mat> ch(3);
    for (int c = 0; c < 3; ++c)
    {
        ch[c] = cv::Mat(img.height, img.width, CV_32FC1,
            const_cast<float*>(img.pixels.data() + static_cast<size_t>(c) * plane));
    }
    cv::Mat merged;
    cv::merge(ch, merged);
    return merged;
}

FitsImage matToFits(const cv::Mat& m, const FitsMetadata& meta = {})
{
    FitsImage img;
    img.width = m.cols;
    img.height = m.rows;
    img.channels = m.channels() == 3 ? 3 : 1;
    img.meta = meta;
    const size_t plane = static_cast<size_t>(img.width) * img.height;
    img.pixels.resize(plane * img.channels);
    if (img.channels == 1)
    {
        cv::Mat cont = m.isContinuous() ? m : m.clone();
        std::memcpy(img.pixels.data(), cont.data, plane * sizeof(float));
    }
    else
    {
        std::vector<cv::Mat> ch;
        cv::split(m, ch);
        for (int c = 0; c < 3; ++c)
        {
            cv::Mat cont = ch[c].isContinuous() ? ch[c] : ch[c].clone();
            std::memcpy(img.pixels.data() + static_cast<size_t>(c) * plane, cont.data, plane * sizeof(float));
        }
    }
    return img;
}

// Feature-89: converts one raw recording Frame into normalized float CV_32FC1
// or CV_32FC3, with the same layout and Bayer demosaicing as burst frames.
cv::Mat frameToLinearMat(const Frame& frame)
{
    if (!frameIsWhole(frame) || frame.significantBits < 1 || frame.significantBits > 16
        || static_cast<int>(frame.bayer) < 0 || static_cast<int>(frame.bayer) > 4)
        return {};
    const int w = frame.width;
    const int h = frame.height;
    const int maxCode = frameMaxCode(frame);
    if (maxCode <= 0) return {};
    const int bitShift = frameBitShift(frame);
    const uint8_t* data = frame.data.data();
    if (frame.format == PixelFormat::RGB888)
    {
        const cv::Mat full(h, w, CV_8UC3, const_cast<uint8_t*>(data));
        cv::Mat out;
        full.convertTo(out, CV_32FC3, 1.0 / 255.0);
        return out;
    }
    if (frame.bayer != BayerPattern::None)
    {
        const int code = bayerToCvRgbCode(frame.bayer);
        if (code < 0) return {};
        cv::Mat raw;
        if (frame.format == PixelFormat::Mono8)
        {
            raw = cv::Mat(h, w, CV_8UC1, const_cast<uint8_t*>(data));
        }
        else
        {
            raw = cv::Mat(h, w, CV_16UC1);
            const auto* src = reinterpret_cast<const uint16_t*>(data);
            const size_t n = static_cast<size_t>(w) * h;
            uint16_t* dst = raw.ptr<uint16_t>(0);
            if (bitShift == 0) std::memcpy(dst, src, n * sizeof(uint16_t));
            else
                for (size_t i = 0; i < n; ++i) dst[i] = static_cast<uint16_t>(src[i] >> bitShift);
        }
        cv::Mat debayered;
        cv::demosaicing(raw, debayered, code);
        debayered.convertTo(debayered, CV_32FC3, 1.0 / maxCode);
        return debayered;
    }
    if (frame.format == PixelFormat::Mono8)
    {
        const cv::Mat full(h, w, CV_8UC1, const_cast<uint8_t*>(data));
        cv::Mat out;
        full.convertTo(out, CV_32FC1, 1.0 / maxCode);
        return out;
    }
    cv::Mat out(h, w, CV_32FC1);
    const auto* src = reinterpret_cast<const uint16_t*>(data);
    const float inv = 1.0f / static_cast<float>(maxCode);
    for (int y = 0; y < h; ++y)
    {
        float* dstRow = out.ptr<float>(y);
        const uint16_t* srcRow = src + static_cast<size_t>(y) * w;
        for (int x = 0; x < w; ++x)
            dstRow[x] = static_cast<float>(srcRow[x] >> bitShift) * inv;
    }
    return out;
}

// Converts a worker-side RawBurstFrame into normalized float CV_32FC1 or CV_32FC3
// (running edge-aware Bayer debayering on the worker thread instead of acquisition).
cv::Mat rawBurstFrameToMat(const RawBurstFrame& raw)
{
    const int maxCode = frameMaxCode(raw.format, raw.significantBits);
    const int bitShift = frameBitShift(raw.format, raw.alignment, raw.significantBits);

    if (raw.format == PixelFormat::RGB888)
    {
        const cv::Mat full(raw.rawRegion.height(), raw.rawRegion.width(), CV_8UC3, const_cast<uint8_t*>(raw.data.data()));
        cv::Mat out;
        full(cv::Rect(raw.innerOffsetX, raw.innerOffsetY, raw.width, raw.height))
            .convertTo(out, CV_32FC3, 1.0 / 255.0);
        return out;
    }
    if (raw.bayer != BayerPattern::None)
    {
        const int code = bayerToCvRgbCode(raw.bayer);
        cv::Mat debayered;
        if (raw.format == PixelFormat::Mono8)
        {
            const cv::Mat bayerSub(raw.rawRegion.height(), raw.rawRegion.width(), CV_8UC1, const_cast<uint8_t*>(raw.data.data()));
            cv::demosaicing(bayerSub, debayered, code);
            debayered.convertTo(debayered, CV_32FC3, 1.0 / maxCode);
        }
        else
        {
            cv::Mat bayerSub(raw.rawRegion.height(), raw.rawRegion.width(), CV_16UC1);
            const auto* src = reinterpret_cast<const uint16_t*>(raw.data.data());
            const size_t n = static_cast<size_t>(raw.rawRegion.width()) * raw.rawRegion.height();
            uint16_t* dst = bayerSub.ptr<uint16_t>(0);
            if (bitShift == 0)
            {
                std::memcpy(dst, src, n * sizeof(uint16_t));
            }
            else
            {
                for (size_t i = 0; i < n; ++i)
                    dst[i] = static_cast<uint16_t>(src[i] >> bitShift);
            }
            cv::demosaicing(bayerSub, debayered, code);
            debayered.convertTo(debayered, CV_32FC3, 1.0 / maxCode);
        }
        return debayered(cv::Rect(raw.innerOffsetX, raw.innerOffsetY, raw.width, raw.height)).clone();
    }
    if (raw.format == PixelFormat::Mono8)
    {
        const cv::Mat full(raw.rawRegion.height(), raw.rawRegion.width(), CV_8UC1, const_cast<uint8_t*>(raw.data.data()));
        cv::Mat out;
        full(cv::Rect(raw.innerOffsetX, raw.innerOffsetY, raw.width, raw.height))
            .convertTo(out, CV_32FC1, 1.0 / maxCode);
        return out;
    }
    cv::Mat out(raw.height, raw.width, CV_32FC1);
    const auto* src = reinterpret_cast<const uint16_t*>(raw.data.data());
    const float inv = 1.0f / static_cast<float>(maxCode);
    for (int y = 0; y < raw.height; ++y)
    {
        float* dstRow = out.ptr<float>(y);
        const uint16_t* srcRow = src + static_cast<size_t>(raw.innerOffsetY + y) * raw.rawRegion.width() + raw.innerOffsetX;
        for (int x = 0; x < raw.width; ++x)
            dstRow[x] = static_cast<float>(srcRow[x] >> bitShift) * inv;
    }
    return out;
}

// Finds the largest axis-aligned rectangle strictly inside a binary valid mask (CV_8UC1 > 0).
// Conservative downsampling keeps cost <0.5 ms even on 4K frames while guaranteeing zero
// invalid (black) pixels inside the returned rectangle.
QRect largestInscribedRect(const cv::Mat& mask)
{
    const int fullW = mask.cols;
    const int fullH = mask.rows;
    if (fullW <= 0 || fullH <= 0) return {};

    int ds = 1;
    cv::Mat m = mask;
    if (fullW > 512 || fullH > 512)
    {
        ds = std::max(2, std::max(fullW, fullH) / 512);
        const int dw = fullW / ds;
        const int dh = fullH / ds;
        if (dw >= 4 && dh >= 4)
        {
            cv::Mat sub(dh, dw, CV_8UC1, cv::Scalar(0));
            for (int dy = 0; dy < dh; ++dy)
            {
                uint8_t* dstRow = sub.ptr<uint8_t>(dy);
                for (int dx = 0; dx < dw; ++dx)
                {
                    bool allValid = true;
                    const int y0 = dy * ds;
                    const int x0 = dx * ds;
                    for (int yy = 0; yy < ds && allValid; ++yy)
                    {
                        const uint8_t* srcRow = mask.ptr<uint8_t>(y0 + yy);
                        for (int xx = 0; xx < ds; ++xx)
                        {
                            if (srcRow[x0 + xx] == 0) { allValid = false; break; }
                        }
                    }
                    dstRow[dx] = allValid ? 255 : 0;
                }
            }
            m = std::move(sub);
        }
        else
        {
            ds = 1;
        }
    }

    const int mw = m.cols;
    const int mh = m.rows;
    std::vector<int> heights(static_cast<size_t>(mw), 0);
    std::vector<int> st;
    st.reserve(static_cast<size_t>(mw) + 1);
    int bestArea = 0;
    QRect best;
    for (int y = 0; y < mh; ++y)
    {
        const uint8_t* row = m.ptr<uint8_t>(y);
        for (int x = 0; x < mw; ++x)
            heights[static_cast<size_t>(x)] = row[x] > 0 ? heights[static_cast<size_t>(x)] + 1 : 0;
        st.clear();
        for (int x = 0; x <= mw; ++x)
        {
            const int curH = x < mw ? heights[static_cast<size_t>(x)] : 0;
            while (!st.empty() && heights[static_cast<size_t>(st.back())] > curH)
            {
                const int hTop = heights[static_cast<size_t>(st.back())];
                st.pop_back();
                const int left = st.empty() ? 0 : st.back() + 1;
                const int width = x - left;
                const int area = hTop * width;
                if (area > bestArea)
                {
                    bestArea = area;
                    best = QRect(left, y - hTop + 1, width, hTop);
                }
            }
            st.push_back(x);
        }
    }
    if (bestArea <= 0) return {};
    return QRect(best.x() * ds, best.y() * ds, best.width() * ds, best.height() * ds)
        .intersected(QRect(0, 0, fullW, fullH));
}

QRect validShiftOverlap(int w, int h, double minDx, double maxDx, double minDy, double maxDy)
{
    const int padL = maxDx > 1e-3 ? static_cast<int>(std::ceil(maxDx)) + kLanczosRadius : 0;
    const int padT = maxDy > 1e-3 ? static_cast<int>(std::ceil(maxDy)) + kLanczosRadius : 0;
    const int padR = -minDx > 1e-3 ? static_cast<int>(std::ceil(-minDx)) + kLanczosRadius : 0;
    const int padB = -minDy > 1e-3 ? static_cast<int>(std::ceil(-minDy)) + kLanczosRadius : 0;
    const int left = std::clamp(padL, 0, std::max(0, w - 2));
    const int top = std::clamp(padT, 0, std::max(0, h - 2));
    const int right = std::clamp(w - padR, left + 1, w);
    const int bottom = std::clamp(h - padB, top + 1, h);
    return QRect(left, top, right - left, bottom - top);
}

cv::Mat matLuminance(const cv::Mat& m)
{
    if (m.channels() == 1) return m;
    cv::Mat lum;
    // OpenCV RGB order (we keep R=0, G=1, B=2).
    cv::transform(m, lum, cv::Matx13f(0.2126f, 0.7152f, 0.0722f));
    return lum;
}

// Foreground mask separating illuminated target from dark sky when dark sky is present.
cv::Mat targetForegroundMask(const cv::Mat& lum, double* outTargetMean = nullptr)
{
    double minVal = 0, maxVal = 0;
    cv::minMaxLoc(lum, &minVal, &maxVal);
    const cv::Scalar allMean = cv::mean(lum);
    // Estimate dark background via 15th percentile sample on a coarse grid.
    std::vector<float> samples;
    const int stepY = std::max(1, lum.rows / 64);
    const int stepX = std::max(1, lum.cols / 64);
    samples.reserve(4200);
    for (int y = 0; y < lum.rows; y += stepY)
    {
        const float* row = lum.ptr<float>(y);
        for (int x = 0; x < lum.cols; x += stepX) samples.push_back(row[x]);
    }
    double bg = minVal;
    if (!samples.empty())
    {
        const size_t idx = samples.size() * 15 / 100;
        std::nth_element(samples.begin(), samples.begin() + static_cast<ptrdiff_t>(idx), samples.end());
        bg = samples[idx];
    }
    const double span = maxVal - bg;
    cv::Mat mask;
    if (span > 0.02 && (allMean[0] - bg) < 0.65 * span)
    {
        const double thresh = bg + 0.08 * span;
        cv::compare(lum, thresh, mask, cv::CMP_GT);
    }
    else
    {
        mask = cv::Mat(lum.size(), CV_8UC1, cv::Scalar(255));
    }
    if (cv::countNonZero(mask) < 16)
        mask = cv::Mat(lum.size(), CV_8UC1, cv::Scalar(255));
    if (outTargetMean)
        *outTargetMean = std::max(1e-5, cv::mean(lum, mask)[0]);
    return mask;
}

// Estimates subpixel shift needed to align `moving` onto `ref` using a Hann window.
// Returns (dx, dy) such that shifting `moving` by (+dx, +dy) aligns it with `ref`.
cv::Point2d estimateShiftPhase(const cv::Mat& refLum, const cv::Mat& movLum, const cv::Mat& hann, double* outResponse = nullptr)
{
    cv::Mat r, m;
    refLum.convertTo(r, CV_32F);
    movLum.convertTo(m, CV_32F);
    // Suppress broad illumination domes / shadow gradients so phase correlation
    // locks onto crisp craters and limbs rather than the patch window center.
    if (r.cols >= 24 && r.rows >= 24)
    {
        cv::Mat rLow, mLow;
        cv::GaussianBlur(r, rLow, cv::Size(21, 21), 4.0);
        cv::GaussianBlur(m, mLow, cv::Size(21, 21), 4.0);
        cv::Mat rHp = r - rLow;
        cv::Mat mHp = m - mLow;
        cv::Scalar stdR, stdM;
        cv::meanStdDev(rHp, cv::noArray(), stdR);
        cv::meanStdDev(mHp, cv::noArray(), stdM);
        if (stdR[0] > 1e-4 && stdM[0] > 1e-4)
        {
            r = std::move(rHp);
            m = std::move(mHp);
        }
    }
    r -= cv::mean(r)[0];
    m -= cv::mean(m)[0];
    const cv::Mat win = (!hann.empty() && hann.size() == r.size()) ? hann : cv::Mat();
    double response = 0;
    // phaseCorrelate(src1, src2) returns shift of src2 relative to src1.
    // Shifting `m` by -shift aligns `m` onto `r`.
    const cv::Point2d shift = cv::phaseCorrelate(r, m, win, &response);
    if (outResponse) *outResponse = response;
    if (!std::isfinite(shift.x) || !std::isfinite(shift.y) || response < 0.015)
        return {0.0, 0.0};
    return {-shift.x, -shift.y};
}

} // namespace

void RawBurstFrame::copyPixels(const Frame& source)
{
    if (source.format != format || !QRect(0, 0, source.width, source.height).contains(rawRegion)
        || source.data.size() != frameBytes(source.width, source.height, format))
        throw std::invalid_argument("invalid burst source region");
    const size_t bpp = bytesPerPixel(format);
    const size_t stride = source.width * bpp;
    const size_t row = rawRegion.width() * bpp;
    const auto* start = source.data.data() + rawRegion.y() * stride + rawRegion.x() * bpp;
    data.resize(storageBytes());
    if (stride == row) std::memcpy(data.data(), start, data.size());
    else for (int y = 0; y < rawRegion.height(); ++y)
        std::memcpy(data.data() + y * row, start + y * stride, row);
}

RawBurstFrame scoreRawBurstFrame(const Frame& raw,
    const std::optional<QRect>& cropRoi,
    const std::optional<QRect>& qualityRoi)
{
    RawBurstFrame out;
    const size_t bpp = bytesPerPixel(raw.format);
    if (raw.width <= 0 || raw.height <= 0 || bpp == 0
        || raw.data.size() != frameBytes(raw.width, raw.height, raw.format))
    {
        return out;
    }

    const int maxCode = frameMaxCode(raw.format, raw.significantBits);
    const QRect fullRect(0, 0, raw.width, raw.height);
    const QRect crop = cropRoi ? clampRect(*cropRoi, raw.width, raw.height) : fullRect;

    int ex0 = crop.x();
    int ey0 = crop.y();
    int ew = crop.width();
    int eh = crop.height();
    if (isRawBayer(raw))
    {
        // Keep even top-left coordinates and a 4 px margin so Bayer phase and
        // edge-aware demosaicing on the worker match full-frame debayering.
        constexpr int pad = 4;
        ex0 = std::max(0, (crop.x() - pad) & ~1);
        ey0 = std::max(0, (crop.y() - pad) & ~1);
        const int ex1 = std::min(raw.width, (crop.x() + crop.width() + pad + 1) & ~1);
        const int ey1 = std::min(raw.height, (crop.y() + crop.height() + pad + 1) & ~1);
        ew = ex1 - ex0;
        eh = ey1 - ey0;
    }

    out.frameIndex = raw.frameIndex;
    out.timestamp = raw.timestamp;
    out.width = crop.width();
    out.height = crop.height();
    out.rawRegion = QRect(ex0, ey0, ew, eh);
    out.innerOffsetX = crop.x() - ex0;
    out.innerOffsetY = crop.y() - ey0;
    out.format = raw.format;
    out.significantBits = raw.significantBits;
    out.alignment = raw.alignment;
    out.bayer = raw.bayer;
    out.rawMaxAdu = maxCode;

    // Fast sharpness scoring on the quality ROI without debayering or full-frame float copy.
    QRect qRoi(0, 0, crop.width(), crop.height());
    if (qualityRoi)
    {
        const QRect shifted = qualityRoi->translated(-crop.x(), -crop.y());
        qRoi = clampRect(shifted, crop.width(), crop.height());
    }

    const bool isBayer = (isRawBayer(raw));
    const int longSide = std::max(qRoi.width(), qRoi.height());
    int step = std::max(1, longSide / 320);
    if (isBayer) step = std::max(2, (step + 1) & ~1);

    // For Bayer sensors, sample pure green pixels directly at even rows.
    const int qx0 = crop.x() + qRoi.x();
    const int qy0 = crop.y() + qRoi.y();
    int startX = qx0;
    int startY = qy0;
    if (isBayer)
    {
        const int gColParity = (raw.bayer == BayerPattern::RGGB || raw.bayer == BayerPattern::BGGR) ? 1 : 0;
        if ((startY & 1) != 0) ++startY;
        if ((startX & 1) != gColParity) ++startX;
    }
    const int endX = qx0 + qRoi.width();
    const int endY = qy0 + qRoi.height();
    const int sw = std::max(0, (endX - startX + step - 1) / step);
    const int sh = std::max(0, (endY - startY + step - 1) / step);
    if (sw < 6 || sh < 6) return out;

    cv::Mat qPatch(sh, sw, CV_32FC1);
    const float invMax = 1.0f / static_cast<float>(maxCode);
    const int bitShift = frameBitShift(raw.format, raw.alignment, raw.significantBits);
    if (raw.format == PixelFormat::RGB888)
    {
        for (int py = 0; py < sh; ++py)
        {
            float* dst = qPatch.ptr<float>(py);
            const uint8_t* srcRow = raw.data.data() + static_cast<size_t>(startY + py * step) * raw.width * 3;
            for (int px = 0; px < sw; ++px)
            {
                const uint8_t* p = srcRow + static_cast<size_t>(startX + px * step) * 3;
                dst[px] = (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) * (1.0f / 255.0f);
            }
        }
    }
    else if (raw.format == PixelFormat::Mono8)
    {
        for (int py = 0; py < sh; ++py)
        {
            float* dst = qPatch.ptr<float>(py);
            const uint8_t* srcRow = raw.data.data() + static_cast<size_t>(startY + py * step) * raw.width;
            for (int px = 0; px < sw; ++px)
                dst[px] = static_cast<float>(srcRow[startX + px * step]) * invMax;
        }
    }
    else
    {
        const auto* src16 = reinterpret_cast<const uint16_t*>(raw.data.data());
        for (int py = 0; py < sh; ++py)
        {
            float* dst = qPatch.ptr<float>(py);
            const uint16_t* srcRow = src16 + static_cast<size_t>(startY + py * step) * raw.width;
            for (int px = 0; px < sw; ++px)
                dst[px] = static_cast<float>(srcRow[startX + px * step] >> bitShift) * invMax;
        }
    }

    double targetBrightness = 0;
    const cv::Mat fgMask = targetForegroundMask(qPatch, &targetBrightness);
    cv::Mat smoothed, lap;
    cv::GaussianBlur(qPatch, smoothed, cv::Size(5, 5), 1.0);
    cv::Laplacian(smoothed, lap, CV_32F, 3);
    cv::Mat lapSq = lap.mul(lap);
    const double rawSharpness = cv::mean(lapSq, fgMask)[0];
    // Regularize the denominator against sensor/quantization noise so thick-cloud
    // frames with tiny targetBrightness cannot outscore sharp clear frames.
    constexpr double kSharpnessBrightnessFloorSq = 0.004;
    out.sharpness = rawSharpness / (targetBrightness * targetBrightness + kSharpnessBrightnessFloorSq);
    out.targetBrightness = targetBrightness;
    return out;
}

BurstStackResult stackBurst(const std::vector<RawBurstFrame>& kept,
    const std::optional<QRect>& alignRoi,
    std::atomic<bool>* cancel,
    bool alignFrames)
{
    BurstStackResult result;
    const size_t count = kept.size();
    if (count == 0)
    {
        result.error = "no frames in burst";
        return result;
    }
    const auto& first = kept.front();
    const int w = first.width, h = first.height;
    const int ch = (first.format == PixelFormat::RGB888 || first.bayer != BayerPattern::None) ? 3 : 1;
    const double rawMaxAdu = first.rawMaxAdu;
    const auto matOf = [&](size_t i) { return rawBurstFrameToMat(kept[i]); };
    if (w <= 0 || h <= 0)
    {
        result.error = "invalid burst frame size";
        return result;
    }
    if (cancel && cancel->load())
    {
        result.error = "cancelled";
        return result;
    }
    if (!alignFrames && count == 1)
    {
        cv::Mat frame = matOf(0);
        cv::min(frame, 1.0f, frame);
        result.stack = matToFits(frame);
        result.stack.meta.rawMaxAdu = rawMaxAdu;
        result.validOverlap = QRect(0, 0, w, h);
        result.ok = true;
        return result;
    }

    const auto warpFrame = [&](const cv::Mat& frame, cv::Point2d shift, int interpolation) {
        const cv::Matx23d transform(1.0, 0.0, shift.x, 0.0, 1.0, shift.y);
        cv::Mat warped;
        cv::warpAffine(frame, warped, transform, cv::Size(w, h), interpolation, cv::BORDER_REPLICATE);
        return warped;
    };

    cv::Rect cvRoi;
    cv::Mat hann, meanRefPatch;
    if (alignFrames)
    {
        // Pass 1: align a subset of the sharpest frames to build a low-noise reference.
        std::vector<size_t> order(count);
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            return kept[a].sharpness > kept[b].sharpness;
        });
        const QRect roi = alignRoi ? clampRect(*alignRoi, w, h) : QRect(0, 0, w, h);
        cvRoi = cv::Rect(roi.x(), roi.y(), roi.width(), roi.height());
        cv::createHanningWindow(hann, cvRoi.size(), CV_32F);
        const cv::Mat bestLum = matLuminance(matOf(order.front()));
        const cv::Mat bestPatch = bestLum(cvRoi);

        const size_t refCount = std::min(count, std::max<size_t>(4, count / 4));
        cv::Mat refAccum = cv::Mat::zeros(h, w, CV_32FC1);
        for (size_t i = 0; i < refCount; ++i)
        {
            if (cancel && cancel->load())
            {
                result.error = "cancelled";
                return result;
            }
            const cv::Mat lum = (i == 0) ? bestLum : matLuminance(matOf(order[i]));
            cv::Point2d delta;
            if (i > 0)
            {
                delta = estimateShiftPhase(bestPatch, lum(cvRoi), hann);
                if (std::abs(delta.x) > cvRoi.width * 0.4 || std::abs(delta.y) > cvRoi.height * 0.4)
                    delta = {0.0, 0.0};
            }
            refAccum += warpFrame(lum, delta, cv::INTER_LINEAR);
        }
        const cv::Mat meanRefLum = refAccum * (1.0 / static_cast<double>(refCount));
        meanRefPatch = meanRefLum(cvRoi);
    }

    // Pass 2a: sum the kept frames, measuring and correcting shifts when enabled.
    const int cvType = ch == 3 ? CV_32FC3 : CV_32FC1;
    cv::Mat sum = cv::Mat::zeros(h, w, cvType);
    cv::Mat sumSq = cv::Mat::zeros(h, w, cvType);
    std::vector<cv::Point2d> shifts(count);
    const auto alignedFrame = [&](const cv::Mat& frame, size_t i) {
        if (!alignFrames) return frame;
        // Replicate the border so Lanczos-4 does not pull black into the valid area.
        cv::Mat warped = warpFrame(frame, shifts[i], cv::INTER_LANCZOS4);
        cv::max(warped, 0.0f, warped);
        return warped;
    };
    double minDx = 0, maxDx = 0, minDy = 0, maxDy = 0;
    for (size_t i = 0; i < count; ++i)
    {
        if (cancel && cancel->load())
        {
            result.error = "cancelled";
            return result;
        }
        const cv::Mat frameMat = matOf(i);
        if (alignFrames)
        {
            const cv::Mat lum = matLuminance(frameMat);
            cv::Point2d delta = estimateShiftPhase(meanRefPatch, lum(cvRoi), hann);
            if (std::abs(delta.x) > cvRoi.width * 0.4 || std::abs(delta.y) > cvRoi.height * 0.4)
                delta = {0.0, 0.0};
            shifts[i] = delta;
            if (i == 0) { minDx = maxDx = delta.x; minDy = maxDy = delta.y; }
            else
            {
                minDx = std::min(minDx, delta.x); maxDx = std::max(maxDx, delta.x);
                minDy = std::min(minDy, delta.y); maxDy = std::max(maxDy, delta.y);
            }
        }
        const cv::Mat warped = alignedFrame(frameMat, i);
        sum += warped;
        sumSq += warped.mul(warped);
    }

    const double invN = 1.0 / static_cast<double>(count);
    cv::Mat mean = sum * invN;

    // Pass 2b: sigma-clipped average when >= 6 frames to suppress hot pixels / transits.
    if (count >= 6)
    {
        cv::Mat var = sumSq * invN - mean.mul(mean);
        cv::max(var, 1e-8f, var);
        cv::Mat stdDev;
        cv::sqrt(var, stdDev);
        const cv::Mat clipTol = stdDev * 2.5 + cv::Scalar::all(0.015);

        std::vector<cv::Mat> meanCh, tolCh, clipSumCh(ch), clipWeightCh(ch);
        cv::split(mean, meanCh);
        cv::split(clipTol, tolCh);
        for (int c = 0; c < ch; ++c)
        {
            clipSumCh[c] = cv::Mat::zeros(h, w, CV_32FC1);
            clipWeightCh[c] = cv::Mat::zeros(h, w, CV_32FC1);
        }
        for (size_t i = 0; i < count; ++i)
        {
            if (cancel && cancel->load())
            {
                result.error = "cancelled";
                return result;
            }
            const cv::Mat warped = alignedFrame(matOf(i), i);

            std::vector<cv::Mat> wCh;
            cv::split(warped, wCh);
            for (int c = 0; c < ch; ++c)
            {
                cv::Mat diff, inlierMask, wMask;
                cv::absdiff(wCh[c], meanCh[c], diff);
                cv::compare(diff, tolCh[c], inlierMask, cv::CMP_LE);
                inlierMask.convertTo(wMask, CV_32FC1, 1.0 / 255.0);
                clipSumCh[c] += wCh[c].mul(wMask);
                clipWeightCh[c] += wMask;
            }
        }
        for (int c = 0; c < ch; ++c)
        {
            cv::Mat hasWeight, safeWeight;
            cv::compare(clipWeightCh[c], 0.5f, hasWeight, cv::CMP_GT);
            cv::max(clipWeightCh[c], 1.0f, safeWeight);
            cv::Mat clippedMean = clipSumCh[c] / safeWeight;
            clippedMean.copyTo(meanCh[c], hasWeight);
        }
        cv::merge(meanCh, mean);
    }

    cv::min(mean, 1.0f, mean);
    cv::max(mean, 0.0f, mean);

    result.stack = matToFits(mean);
    result.stack.meta.rawMaxAdu = rawMaxAdu;
    result.validOverlap = validShiftOverlap(w, h, minDx, maxDx, minDy, maxDy);
    result.ok = true;
    return result;
}

namespace {

// Marks pixels strictly outside border-connected exact-zero warp margins as valid (255).
// Preserves interior dark shadows and leaves frames with >35% dark sky (e.g. planets or
// thin crescents) intact as all-valid.
cv::Mat buildSourceValidMask(const cv::Mat& lum)
{
    const int w = lum.cols;
    const int h = lum.rows;
    cv::Mat ones(h, w, CV_8UC1, cv::Scalar(255));
    if (w <= 2 || h <= 2) return ones;

    cv::Mat isZero;
    cv::compare(lum, 0.0f, isZero, cv::CMP_LE);
    const int zeroCount = cv::countNonZero(isZero);
    const int total = w * h;
    if (zeroCount == 0 || zeroCount > static_cast<int>(total * 0.35))
        return ones;

    cv::Mat padded(h + 2, w + 2, CV_8UC1, cv::Scalar(255));
    isZero.copyTo(padded(cv::Rect(1, 1, w, h)));
    cv::Mat labels;
    cv::connectedComponents(padded, labels, 4, CV_32S);
    const int borderLabel = labels.at<int>(0, 0);

    cv::Mat valid(h, w, CV_8UC1, cv::Scalar(255));
    for (int y = 0; y < h; ++y)
    {
        const int* lRow = labels.ptr<int>(y + 1) + 1;
        uint8_t* vRow = valid.ptr<uint8_t>(y);
        for (int x = 0; x < w; ++x)
            if (lRow[x] == borderLabel) vRow[x] = 0;
    }
    if (cv::countNonZero(valid) < 16) return ones;
    return valid;
}

// Erodes border-connected zero warp margins by kLanczosRadius so Lanczos-4
// ringing near aligned borders never biases auto-stretch or sky-floor stats.
cv::Mat buildInnerValidMask(const cv::Mat& lum)
{
    const cv::Mat valid = buildSourceValidMask(lum);
    if (cv::countNonZero(valid) == lum.rows * lum.cols)
        return valid;
    cv::Mat eroded;
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT,
        cv::Size(2 * kLanczosRadius + 1, 2 * kLanczosRadius + 1));
    cv::erode(valid, eroded, kernel, cv::Point(-1, -1), 1, cv::BORDER_CONSTANT, cv::Scalar(255));
    return cv::countNonZero(eroded) >= 64 ? eroded : valid;
}

// Applies a 2x3 affine transform (forward or inverse map) with Lanczos-4 interpolation,
// updates alignment telemetry + FITS headers, and computes the largest inscribed valid
// overlap strictly inside both pre-existing and newly warped borders.
void warpAndMeasureOverlap(const cv::Mat& srcMat, const cv::Mat& srcLum,
    const cv::Mat& M, bool inverseMap, const FitsMetadata& meta, SessionAlignResult& out)
{
    const int w = srcMat.cols;
    const int h = srcMat.rows;
    const int flags = cv::INTER_LANCZOS4 | (inverseMap ? cv::WARP_INVERSE_MAP : 0);
    cv::Mat warped;
    cv::warpAffine(srcMat, warped, M, cv::Size(w, h), flags, cv::BORDER_CONSTANT, cv::Scalar::all(0));
    cv::min(warped, 1.0f, warped);
    cv::max(warped, 0.0f, warped);

    cv::Mat M64;
    M.convertTo(M64, CV_64F);
    cv::Mat fwdM;
    if (inverseMap)
        cv::invertAffineTransform(M64, fwdM);
    else
        fwdM = M64;

    const double cx = w * 0.5;
    const double cy = h * 0.5;
    const double nx = fwdM.at<double>(0, 0) * cx + fwdM.at<double>(0, 1) * cy + fwdM.at<double>(0, 2);
    const double ny = fwdM.at<double>(1, 0) * cx + fwdM.at<double>(1, 1) * cy + fwdM.at<double>(1, 2);
    out.shiftX = nx - cx;
    out.shiftY = ny - cy;
    out.rotationDeg = std::atan2(fwdM.at<double>(1, 0), fwdM.at<double>(0, 0)) * 180.0 / 3.14159265358979323846;

    const cv::Mat srcValid = buildSourceValidMask(srcLum);
    cv::Mat validMask;
    cv::warpAffine(srcValid, validMask, M, cv::Size(w, h),
        cv::INTER_NEAREST | (inverseMap ? cv::WARP_INVERSE_MAP : 0),
        cv::BORDER_CONSTANT, cv::Scalar(0));
    cv::Mat erodedMask;
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT,
        cv::Size(2 * kLanczosRadius + 1, 2 * kLanczosRadius + 1));
    cv::erode(validMask, erodedMask, kernel, cv::Point(-1, -1), 1, cv::BORDER_CONSTANT, cv::Scalar(255));
    QRect inscribed = largestInscribedRect(erodedMask);
    if (inscribed.width() < 2 || inscribed.height() < 2)
        inscribed = largestInscribedRect(validMask);
    if (inscribed.width() >= 2 && inscribed.height() >= 2)
        out.validOverlap = inscribed;

    out.aligned = matToFits(warped, meta);
    out.aligned.meta.shiftX = out.shiftX;
    out.aligned.meta.shiftY = out.shiftY;
    out.aligned.meta.rotationDeg = out.rotationDeg;
}

double wrapAngleRad(double a)
{
    constexpr double kPi = 3.14159265358979323846;
    while (a > kPi) a -= 2.0 * kPi;
    while (a < -kPi) a += 2.0 * kPi;
    return a;
}

struct Rigid2D
{
    double theta{0.0};
    double tx{0.0};
    double ty{0.0};
};

// Closed-form exact 2D Procrustes / Kabsch rigid fit (scale strictly 1.0) mapping p_i -> q_i.
Rigid2D fitRigid2D(const std::vector<cv::Point2d>& srcPts,
    const std::vector<cv::Point2d>& refPts,
    const std::vector<size_t>& indices)
{
    Rigid2D r;
    if (indices.empty()) return r;
    cv::Point2d mp(0.0, 0.0), mq(0.0, 0.0);
    for (size_t idx : indices)
    {
        mp += srcPts[idx];
        mq += refPts[idx];
    }
    const double invN = 1.0 / static_cast<double>(indices.size());
    mp *= invN;
    mq *= invN;

    double C = 0.0;
    double S = 0.0;
    for (size_t idx : indices)
    {
        const cv::Point2d dp = srcPts[idx] - mp;
        const cv::Point2d dq = refPts[idx] - mq;
        C += dp.x * dq.x + dp.y * dq.y;
        S += dp.x * dq.y - dp.y * dq.x;
    }
    r.theta = std::atan2(S, C);
    const double c = std::cos(r.theta);
    const double s = std::sin(r.theta);
    r.tx = mq.x - (c * mp.x - s * mp.y);
    r.ty = mq.y - (s * mp.x + c * mp.y);
    return r;
}

// Zero-mean normalized cross-correlation (Pearson r in [-1, 1]) between refLum
// and warpedLum over pixels where both evalMask > 0 and warpedValid > 0.
double computeMaskedNcc(const cv::Mat& refLum, const cv::Mat& warpedLum,
    const cv::Mat& warpedValid, const cv::Mat& evalMask, int* outOverlapPixels = nullptr)
{
    const int w = refLum.cols;
    const int h = refLum.rows;
    double sumR = 0.0, sumW = 0.0;
    int count = 0;
    for (int y = 0; y < h; ++y)
    {
        const float* rRow = refLum.ptr<float>(y);
        const float* wRow = warpedLum.ptr<float>(y);
        const uint8_t* vRow = warpedValid.ptr<uint8_t>(y);
        const uint8_t* mRow = evalMask.empty() ? nullptr : evalMask.ptr<uint8_t>(y);
        for (int x = 0; x < w; ++x)
        {
            if (!vRow[x] || (mRow && !mRow[x])) continue;
            sumR += rRow[x];
            sumW += wRow[x];
            ++count;
        }
    }
    if (outOverlapPixels) *outOverlapPixels = count;
    if (count < 32) return -1.0;

    const double meanR = sumR / count;
    const double meanW = sumW / count;
    double num = 0.0, denR = 0.0, denW = 0.0;
    for (int y = 0; y < h; ++y)
    {
        const float* rRow = refLum.ptr<float>(y);
        const float* wRow = warpedLum.ptr<float>(y);
        const uint8_t* vRow = warpedValid.ptr<uint8_t>(y);
        const uint8_t* mRow = evalMask.empty() ? nullptr : evalMask.ptr<uint8_t>(y);
        for (int x = 0; x < w; ++x)
        {
            if (!vRow[x] || (mRow && !mRow[x])) continue;
            const double dr = rRow[x] - meanR;
            const double dw = wRow[x] - meanW;
            num += dr * dw;
            denR += dr * dr;
            denW += dw * dw;
        }
    }
    const double den = std::sqrt(denR * denW);
    return den > 1e-10 ? std::clamp(num / den, -1.0, 1.0) : -1.0;
}

// Evaluates a candidate 2x3 affine warp (forward or inverse) on refLum vs srcLum,
// returning anchor NCC (inside evalMask), full-overlap NCC, and valid pixel count.
struct WarpScore
{
    double anchorNcc{-1.0};
    double fullNcc{-1.0};
    int validPixels{0};
};

WarpScore scoreWarpNcc(const cv::Mat& refLum, const cv::Mat& srcLum, const cv::Mat& srcValid,
    const cv::Mat& M, bool inverseMap, const cv::Mat& evalMask)
{
    WarpScore s;
    const int flags = cv::INTER_LINEAR | (inverseMap ? cv::WARP_INVERSE_MAP : 0);
    const int maskFlags = cv::INTER_NEAREST | (inverseMap ? cv::WARP_INVERSE_MAP : 0);
    cv::Mat warpedLum, warpedValid;
    cv::warpAffine(srcLum, warpedLum, M, refLum.size(), flags, cv::BORDER_CONSTANT, cv::Scalar(0));
    cv::warpAffine(srcValid, warpedValid, M, refLum.size(), maskFlags, cv::BORDER_CONSTANT, cv::Scalar(0));
    s.fullNcc = computeMaskedNcc(refLum, warpedLum, warpedValid, {}, &s.validPixels);
    s.anchorNcc = evalMask.empty() ? s.fullNcc : computeMaskedNcc(refLum, warpedLum, warpedValid, evalMask);
    return s;
}

// Shared coarse-to-fine pyramid ECC alignment for Moon stacks and FeatureBox re-alignment.
// Uses MOTION_EUCLIDEAN (shift + rotation) when allowRotation is true, or
// MOTION_TRANSLATION (shift-only) when false, weighted strictly inside anchor if given.
// Aligns on high-pass surface detail (subtracting a wide Gaussian blur) so smooth
// daytime sky gradients, telescope vignetting, or drifting haze cannot pull a small
// anchor into a false rotation.
SessionAlignResult alignMoonEcc(const cv::Mat& srcMat, const cv::Mat& refMat,
    const cv::Mat& srcLum, const cv::Mat& refLum,
    const FitsMetadata& meta, bool allowRotation,
    const std::optional<QRect>& anchorBox,
    const std::optional<QRect>& exclusionZone = {})
{
    Q_UNUSED(refMat);
    const int w = srcMat.cols;
    const int h = srcMat.rows;
    SessionAlignResult out;
    out.validOverlap = QRect(0, 0, w, h);

    const cv::Mat srcValid = buildSourceValidMask(srcLum);
    auto makeHighPass = [](const cv::Mat& lum) {
        const double sigma = std::clamp(std::min(lum.cols, lum.rows) * 0.04, 6.0, 18.0);
        cv::Mat blur;
        cv::GaussianBlur(lum, blur, cv::Size(0, 0), sigma, sigma, cv::BORDER_REPLICATE);
        return lum - blur;
    };
    const cv::Mat refFeat = makeHighPass(refLum);
    const cv::Mat srcFeat = makeHighPass(srcLum);

    cv::Mat fullHann;
    cv::createHanningWindow(fullHann, refFeat.size(), CV_32F);
    double coarseResp = 0.0;
    const cv::Point2d coarse = estimateShiftPhase(refFeat, srcFeat, fullHann, &coarseResp);

    const bool hasAnchor = anchorBox && anchorBox->isValid();
    QRect anchor;
    std::vector<cv::Point2d> initialShifts;
    cv::Mat mask(h, w, CV_8UC1, cv::Scalar(255));
    if (hasAnchor)
    {
        anchor = clampRect(*anchorBox, w, h);
        mask.setTo(0);
        mask(cv::Rect(anchor.x(), anchor.y(), anchor.width(), anchor.height())).setTo(255);

        if (anchor.width() >= 32 && anchor.height() >= 32)
        {
            cv::Mat aHann;
            cv::createHanningWindow(aHann, cv::Size(anchor.width(), anchor.height()), CV_32F);
            const cv::Rect ar(anchor.x(), anchor.y(), anchor.width(), anchor.height());
            double anchorResp = 0.0;
            const cv::Point2d anchorShift = estimateShiftPhase(refFeat(ar), srcFeat(ar), aHann, &anchorResp);
            if (anchorResp > 0.04) initialShifts.push_back(anchorShift);
        }
    }
    // Feature-87: the exclusion zone, in reference pixels, takes no part in
    // ECC or in the scores (both masks are in reference coordinates). The
    // whole-image phase seed above still sees it.
    const bool hasZone = exclusionZone && exclusionZone->isValid() && !exclusionZone->isEmpty();
    if (hasZone)
    {
        const QRect zone = clampRect(*exclusionZone, w, h);
        if (!zone.isEmpty()) mask(cv::Rect(zone.x(), zone.y(), zone.width(), zone.height())).setTo(0);
    }
    initialShifts.push_back(coarse);
    if (std::hypot(coarse.x, coarse.y) > 1.0)
        initialShifts.emplace_back(0.0, 0.0);

    // Score translation-only seeds on high-pass crater detail so ECC must match or beat the best shift-only baseline.
    const cv::Mat evalMask = hasAnchor || hasZone ? mask : cv::Mat();
    cv::Point2d bestBaseShift = coarse;
    WarpScore bestBaseScore = scoreWarpNcc(refFeat, srcFeat, srcValid,
        cv::Mat(cv::Matx23d(1.0, 0.0, coarse.x, 0.0, 1.0, coarse.y)), /*inverseMap=*/false, evalMask);
    for (const cv::Point2d& init : initialShifts)
    {
        if (std::abs(init.x - coarse.x) < 1e-6 && std::abs(init.y - coarse.y) < 1e-6) continue;
        const WarpScore candScore = scoreWarpNcc(refFeat, srcFeat, srcValid,
            cv::Mat(cv::Matx23d(1.0, 0.0, init.x, 0.0, 1.0, init.y)), /*inverseMap=*/false, evalMask);
        if (candScore.anchorNcc > bestBaseScore.anchorNcc + 0.005
            && (!hasAnchor || candScore.fullNcc >= bestBaseScore.fullNcc - 0.05))
        {
            bestBaseShift = init;
            bestBaseScore = candScore;
        }
    }

    // Build pyramid from raw luminance first (so coarse levels preserve broad lunar structure for
    // large field rotations), then high-pass each level so smooth sky gradients cannot pull ECC.
    // Small anchors (e.g. 133x124) stay at full resolution so ECC never spins out on blurry stamps.
    std::vector<cv::Mat> pyrRawRef{refLum};
    std::vector<cv::Mat> pyrRawSrc{srcLum};
    std::vector<cv::Mat> pyrMask{mask};
    int curMaskW = hasAnchor ? anchor.width() : w;
    int curMaskH = hasAnchor ? anchor.height() : h;
    while (pyrRawRef.size() < 3 && pyrRawRef.back().cols >= 192 && pyrRawRef.back().rows >= 192)
    {
        if (curMaskW / 2 < 64 || curMaskH / 2 < 64) break;
        cv::Mat rDown, sDown, mDown;
        cv::pyrDown(pyrRawRef.back(), rDown);
        cv::pyrDown(pyrRawSrc.back(), sDown);
        cv::resize(pyrMask.back(), mDown, rDown.size(), 0, 0, cv::INTER_NEAREST);
        if (cv::countNonZero(mDown) < 4096) break;
        pyrRawRef.push_back(std::move(rDown));
        pyrRawSrc.push_back(std::move(sDown));
        pyrMask.push_back(std::move(mDown));
        curMaskW /= 2;
        curMaskH /= 2;
    }
    std::vector<cv::Mat> pyrRef{refFeat};
    std::vector<cv::Mat> pyrSrc{srcFeat};
    for (size_t lvl = 1; lvl < pyrRawRef.size(); ++lvl)
    {
        pyrRef.push_back(makeHighPass(pyrRawRef[lvl]));
        pyrSrc.push_back(makeHighPass(pyrRawSrc[lvl]));
    }

    const auto runEccPyramid = [&](int motionType, cv::Mat& outWarp) -> bool {
        const int topLvl = static_cast<int>(pyrRef.size()) - 1;
        const float scaleDown = static_cast<float>(1 << topLvl);
        cv::Mat warpMatrix;
        double bestTopCc = -2.0;
        for (const cv::Point2d& init : initialShifts)
        {
            cv::Mat cand(cv::Matx23f(
                1.0f, 0.0f, static_cast<float>(-init.x / scaleDown),
                0.0f, 1.0f, static_cast<float>(-init.y / scaleDown)));
            try
            {
                const int iters = topLvl == 0 ? 80 : 60;
                const cv::TermCriteria criteria(cv::TermCriteria::COUNT + cv::TermCriteria::EPS, iters, 1e-4);
                const double cc = cv::findTransformECC(pyrRef[static_cast<size_t>(topLvl)],
                    pyrSrc[static_cast<size_t>(topLvl)], cand, motionType, criteria,
                    pyrMask[static_cast<size_t>(topLvl)]);
                if (std::isfinite(cc) && cc > bestTopCc)
                {
                    bestTopCc = cc;
                    warpMatrix = cand.clone();
                }
                if (bestTopCc >= 0.99) break;
            }
            catch (const cv::Exception&) {}
        }
        if (warpMatrix.empty()) return false;

        bool fullResOk = (topLvl == 0);
        for (int lvl = topLvl - 1; lvl >= 0; --lvl)
        {
            cv::Mat scaled = warpMatrix.clone();
            scaled.at<float>(0, 2) *= 2.0f;
            scaled.at<float>(1, 2) *= 2.0f;
            try
            {
                const int iters = lvl == 0 ? 80 : 60;
                const cv::TermCriteria criteria(cv::TermCriteria::COUNT + cv::TermCriteria::EPS, iters, 1e-4);
                const double cc = cv::findTransformECC(pyrRef[static_cast<size_t>(lvl)],
                    pyrSrc[static_cast<size_t>(lvl)], scaled, motionType, criteria,
                    pyrMask[static_cast<size_t>(lvl)]);
                if (!std::isfinite(cc)) return false;
                warpMatrix = std::move(scaled);
                if (lvl == 0) fullResOk = true;
            }
            catch (const cv::Exception&)
            {
                // Never keep an unrefined coarse warp when full-resolution ECC fails to converge.
                if (lvl == 0) return false;
                warpMatrix = std::move(scaled);
            }
        }
        if (!fullResOk) return false;

        const double cosT = warpMatrix.at<float>(0, 0);
        const double sinT = warpMatrix.at<float>(1, 0);
        const double angleDeg = std::atan2(sinT, cosT) * 180.0 / 3.14159265358979323846;
        const double tx = warpMatrix.at<float>(0, 2);
        const double ty = warpMatrix.at<float>(1, 2);
        if (!std::isfinite(angleDeg) || std::abs(angleDeg) > 25.0
            || !std::isfinite(tx) || !std::isfinite(ty)
            || std::abs(tx) >= w * 0.5 || std::abs(ty) >= h * 0.5)
            return false;

        const WarpScore eccScore = scoreWarpNcc(refFeat, srcFeat, srcValid, warpMatrix, /*inverseMap=*/true, evalMask);
        if (eccScore.anchorNcc < 0.45 || eccScore.anchorNcc < bestBaseScore.anchorNcc - 0.005)
            return false;
        // Guard against single-patch spin-out: a large rotation inside a small anchor must not
        // destroy alignment across the rest of the Moon or discard most of the frame overlap.
        if (hasAnchor && motionType == cv::MOTION_EUCLIDEAN && std::abs(angleDeg) > 1.5
            && eccScore.fullNcc < bestBaseScore.fullNcc - 0.05)
            return false;
        const int minAcceptableOverlap = std::min(bestBaseScore.validPixels / 2, static_cast<int>(w * h * 0.40));
        if (eccScore.validPixels < minAcceptableOverlap)
            return false;

        outWarp = std::move(warpMatrix);
        return true;
    };

    cv::Mat warpMatrix;
    bool eccOk = false;
    bool usedRotation = allowRotation;
    try
    {
        eccOk = runEccPyramid(allowRotation ? cv::MOTION_EUCLIDEAN : cv::MOTION_TRANSLATION, warpMatrix);
        // If Euclidean (rotated) ECC failed or spun out, try sub-pixel translation-only ECC on the anchor
        // before falling back to coarse phase correlation.
        if (!eccOk && allowRotation)
        {
            eccOk = runEccPyramid(cv::MOTION_TRANSLATION, warpMatrix);
            usedRotation = false;
        }
    }
    catch (const cv::Exception&)
    {
        eccOk = false;
    }

    if (eccOk)
    {
        warpAndMeasureOverlap(srcMat, srcLum, warpMatrix, /*inverseMap=*/true, meta, out);
        if (!usedRotation)
        {
            out.rotationDeg = 0.0;
            out.aligned.meta.rotationDeg = 0.0;
        }
    }
    else
    {
        out.usedFallback = true;
        const cv::Mat M(cv::Matx23d(1.0, 0.0, bestBaseShift.x, 0.0, 1.0, bestBaseShift.y));
        warpAndMeasureOverlap(srcMat, srcLum, M, /*inverseMap=*/false, meta, out);
        out.rotationDeg = 0.0;
        out.aligned.meta.rotationDeg = 0.0;
    }
    return out;
}

} // namespace

SessionAlignResult alignStackToReference(const FitsImage& stack,
    const FitsImage& reference,
    TimelapsePreset preset,
    const std::optional<QRect>& lunarAnchor)
{
    SessionAlignResult out;
    out.aligned = stack;
    out.validOverlap = QRect(0, 0, stack.width, stack.height);
    if (preset == TimelapsePreset::FixedCamera) return out;
    if (!stack.valid() || !reference.valid() || stack.width != reference.width || stack.height != reference.height)
    {
        out.usedFallback = true;
        return out;
    }

    const int w = stack.width;
    const int h = stack.height;
    const cv::Mat srcMat = fitsToMat(stack);
    const cv::Mat refMat = fitsToMat(reference);
    const cv::Mat srcLum = matLuminance(srcMat);
    const cv::Mat refLum = matLuminance(refMat);

    if (preset == TimelapsePreset::Planet)
    {
        const auto centroidOf = [](const cv::Mat& lum) -> std::optional<cv::Point2d> {
            const cv::Mat mask = targetForegroundMask(lum);
            cv::Mat masked;
            lum.copyTo(masked, mask);
            const cv::Moments mom = cv::moments(masked, false);
            if (mom.m00 <= 1e-6) return std::nullopt;
            return cv::Point2d(mom.m10 / mom.m00, mom.m01 / mom.m00);
        };
        const auto cRef = centroidOf(refLum);
        const auto cSrc = centroidOf(srcLum);
        if (cRef && cSrc)
        {
            out.shiftX = cRef->x - cSrc->x;
            out.shiftY = cRef->y - cSrc->y;
        }
        else
        {
            cv::Mat hann;
            cv::createHanningWindow(hann, refLum.size(), CV_32F);
            const cv::Point2d d = estimateShiftPhase(refLum, srcLum, hann);
            out.shiftX = d.x;
            out.shiftY = d.y;
            out.usedFallback = true;
        }

        const cv::Matx23d M(1.0, 0.0, out.shiftX, 0.0, 1.0, out.shiftY);
        cv::Mat warped;
        cv::warpAffine(srcMat, warped, M, cv::Size(w, h), cv::INTER_LANCZOS4, cv::BORDER_CONSTANT, cv::Scalar::all(0));
        cv::min(warped, 1.0f, warped);
        cv::max(warped, 0.0f, warped);
        out.aligned = matToFits(warped, stack.meta);
        out.validOverlap = validShiftOverlap(w, h, out.shiftX, out.shiftX, out.shiftY, out.shiftY);
        return out;
    }

    // Moon: 2D rigid translation + rotation, anchored to lunarAnchor if selected.
    return alignMoonEcc(srcMat, refMat, srcLum, refLum, stack.meta, /*allowRotation=*/true, lunarAnchor);
}

QRect fitsValidOverlapRect(const FitsImage& image)
{
    if (!image.valid()) return {};
    const cv::Mat lum = matLuminance(fitsToMat(image));
    const cv::Mat valid = buildSourceValidMask(lum);
    if (cv::countNonZero(valid) == image.width * image.height)
        return QRect(0, 0, image.width, image.height);
    cv::Mat eroded;
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT,
        cv::Size(2 * kLanczosRadius + 1, 2 * kLanczosRadius + 1));
    cv::erode(valid, eroded, kernel, cv::Point(-1, -1), 1, cv::BORDER_CONSTANT, cv::Scalar(255));
    QRect r = largestInscribedRect(eroded);
    if (r.width() < 2 || r.height() < 2) r = largestInscribedRect(valid);
    if (r.width() < 2 || r.height() < 2) r = QRect(0, 0, image.width, image.height);
    return r;
}

SessionAlignResult realignStackToReference(const FitsImage& stack,
    const FitsImage& reference,
    StackRealignMode mode,
    bool allowRotation,
    const std::optional<QRect>& featureBox,
    const std::optional<QRect>& exclusionZone)
{
    SessionAlignResult out;
    out.aligned = stack;
    out.validOverlap = QRect(0, 0, stack.width, stack.height);
    if (mode == StackRealignMode::Off)
        return out;
    if (!stack.valid() || !reference.valid() || stack.width != reference.width || stack.height != reference.height)
    {
        out.usedFallback = true;
        return out;
    }

    const int w = stack.width;
    const int h = stack.height;
    const cv::Mat srcMat = fitsToMat(stack);
    const cv::Mat refMat = fitsToMat(reference);
    const cv::Mat srcLum = matLuminance(srcMat);
    const cv::Mat refLum = matLuminance(refMat);

    // 1. Feature box mode: shared pyramid ECC (Euclidean when allowRotation, Translation otherwise).
    if (mode == StackRealignMode::FeatureBox)
        return alignMoonEcc(srcMat, refMat, srcLum, refLum, stack.meta, allowRotation, featureBox);

    // 2. Auto multi-point (rigid) mode.
    cv::Mat fullHann;
    cv::createHanningWindow(fullHann, refLum.size(), CV_32F);
    double coarseResp = 0.0;
    const cv::Point2d coarse = estimateShiftPhase(refLum, srcLum, fullHann, &coarseResp);

    const int minDim = std::min(w, h);
    int tplSize = std::clamp(minDim / 6, 32, 64) & ~1;
    if (tplSize > minDim - 16) tplSize = std::max(20, (minDim - 16) & ~1);
    const int halfT = tplSize / 2;
    const int searchRadius = std::clamp(minDim / 10, 16, 48);

    const bool hasZone = exclusionZone && exclusionZone->isValid() && !exclusionZone->isEmpty();
    // Too few control points: whole-image ECC, or the whole-image phase shift
    // when rotation is off. With an exclusion zone the shift also goes through
    // ECC, whose mask leaves the zone out; the phase shift cannot. ECC starts
    // from the whole-image phase shift, so a zone covering most of the frame
    // with differently moving content can still mislead it.
    const auto fallbackMultiPoint = [&]() -> SessionAlignResult {
        if (allowRotation || hasZone)
        {
            SessionAlignResult fb = alignMoonEcc(srcMat, refMat, srcLum, refLum, stack.meta, allowRotation, {}, exclusionZone);
            fb.usedFallback = true;
            fb.inliers = 0;
            fb.totalPoints = out.totalPoints;
            return fb;
        }
        out.usedFallback = true;
        out.inliers = 0;
        const cv::Mat M(cv::Matx23d(1.0, 0.0, coarse.x, 0.0, 1.0, coarse.y));
        warpAndMeasureOverlap(srcMat, srcLum, M, /*inverseMap=*/false, stack.meta, out);
        out.rotationDeg = 0.0;
        out.aligned.meta.rotationDeg = 0.0;
        return out;
    };

    if (w < tplSize + 12 || h < tplSize + 12)
        return fallbackMultiPoint();

    // Select well-spaced high-contrast control points across illuminated surface of reference.
    cv::Mat refValid;
    cv::bitwise_and(buildSourceValidMask(refLum), targetForegroundMask(refLum), refValid);
    // Where a point may sit: a valid pixel whose patch stays clear of the
    // exclusion zone. Each cell then picks its strongest point outside the
    // zone instead of losing its point when the strongest one is inside.
    cv::Mat centerValid = refValid;
    if (hasZone)
    {
        centerValid = refValid.clone();
        const cv::Rect grown = cv::Rect(exclusionZone->x() - halfT, exclusionZone->y() - halfT,
                                   exclusionZone->width() + tplSize, exclusionZone->height() + tplSize)
            & cv::Rect(0, 0, w, h);
        if (!grown.empty()) centerValid(grown).setTo(0);
    }

    cv::Mat gx, gy, gradMag, smoothGrad;
    cv::Sobel(refLum, gx, CV_32F, 1, 0, 3);
    cv::Sobel(refLum, gy, CV_32F, 0, 1, 3);
    cv::magnitude(gx, gy, gradMag);
    const int boxK = std::max(5, (tplSize / 2) | 1);
    cv::boxFilter(gradMag, smoothGrad, CV_32F, cv::Size(boxK, boxK));

    const int gridCols = minDim >= 512 ? 6 : (minDim >= 200 ? 5 : 4);
    const int gridRows = minDim >= 512 ? 5 : (minDim >= 200 ? 5 : 4);
    const int usableX0 = halfT;
    const int usableY0 = halfT;
    const int usableW = w - 2 * halfT;
    const int usableH = h - 2 * halfT;

    std::vector<cv::Point> refCenters;
    refCenters.reserve(static_cast<size_t>(gridCols * gridRows));
    for (int gyi = 0; gyi < gridRows; ++gyi)
    {
        const int cy0 = usableY0 + (gyi * usableH) / gridRows;
        const int cy1 = usableY0 + ((gyi + 1) * usableH) / gridRows;
        if (cy1 <= cy0) continue;
        for (int gxi = 0; gxi < gridCols; ++gxi)
        {
            const int cx0 = usableX0 + (gxi * usableW) / gridCols;
            const int cx1 = usableX0 + ((gxi + 1) * usableW) / gridCols;
            if (cx1 <= cx0) continue;

            const cv::Rect cell(cx0, cy0, cx1 - cx0, cy1 - cy0);
            double maxVal = 0.0;
            cv::Point maxLoc;
            cv::minMaxLoc(smoothGrad(cell), nullptr, &maxVal, nullptr, &maxLoc, centerValid(cell));
            if (maxVal <= 1e-4) continue;
            const cv::Point center(cx0 + maxLoc.x, cy0 + maxLoc.y);
            const cv::Rect patchR(center.x - halfT, center.y - halfT, tplSize, tplSize);
            if (hasZone && exclusionZone->intersects(QRect(patchR.x, patchR.y, patchR.width, patchR.height)))
                continue;
            if (cv::countNonZero(refValid(patchR)) < static_cast<int>(tplSize * tplSize * 0.70))
                continue;
            cv::Scalar patchStd;
            cv::meanStdDev(refLum(patchR), cv::noArray(), patchStd);
            if (patchStd[0] < 0.005) continue;
            refCenters.push_back(center);
        }
    }

    out.totalPoints = static_cast<int>(refCenters.size());
    if (refCenters.size() < 4)
        return fallbackMultiPoint();

    // Track each reference patch in srcLum via zero-mean normalized cross-correlation
    // (TM_CCOEFF_NORMED) + 2D parabolic sub-pixel peak refinement.
    const int cix = static_cast<int>(std::lround(coarse.x));
    const int ciy = static_cast<int>(std::lround(coarse.y));

    std::vector<cv::Point2d> srcPts;
    std::vector<cv::Point2d> refPts;
    srcPts.reserve(refCenters.size());
    refPts.reserve(refCenters.size());

    for (const cv::Point& rc : refCenters)
    {
        const cv::Rect refR(rc.x - halfT, rc.y - halfT, tplSize, tplSize);
        const int sx0 = rc.x - cix;
        const int sy0 = rc.y - ciy;
        const int x0 = std::max(0, sx0 - halfT - searchRadius);
        const int y0 = std::max(0, sy0 - halfT - searchRadius);
        const int x1 = std::min(w, sx0 + halfT + searchRadius);
        const int y1 = std::min(h, sy0 + halfT + searchRadius);
        if (x1 - x0 < tplSize + 4 || y1 - y0 < tplSize + 4)
            continue;

        const cv::Rect searchR(x0, y0, x1 - x0, y1 - y0);
        cv::Mat corr;
        cv::matchTemplate(srcLum(searchR), refLum(refR), corr, cv::TM_CCOEFF_NORMED);
        double maxCorr = 0.0;
        cv::Point maxLoc;
        cv::minMaxLoc(corr, nullptr, &maxCorr, nullptr, &maxLoc);
        if (maxCorr < 0.55) continue;
        // Reject boundary peaks where the true match may lie outside the search window.
        if (maxLoc.x <= 0 || maxLoc.y <= 0 || maxLoc.x >= corr.cols - 1 || maxLoc.y >= corr.rows - 1)
            continue;

        const double cC = corr.at<float>(maxLoc.y, maxLoc.x);
        const double cL = corr.at<float>(maxLoc.y, maxLoc.x - 1);
        const double cR = corr.at<float>(maxLoc.y, maxLoc.x + 1);
        const double cU = corr.at<float>(maxLoc.y - 1, maxLoc.x);
        const double cD = corr.at<float>(maxLoc.y + 1, maxLoc.x);
        const double denX = cL - 2.0 * cC + cR;
        const double denY = cU - 2.0 * cC + cD;
        const double subX = (std::abs(denX) > 1e-6) ? std::clamp(0.5 * (cL - cR) / denX, -0.5, 0.5) : 0.0;
        const double subY = (std::abs(denY) > 1e-6) ? std::clamp(0.5 * (cU - cD) / denY, -0.5, 0.5) : 0.0;

        srcPts.emplace_back(x0 + maxLoc.x + subX + halfT, y0 + maxLoc.y + subY + halfT);
        refPts.emplace_back(static_cast<double>(rc.x), static_cast<double>(rc.y));
    }

    const size_t nMatches = srcPts.size();
    if (!allowRotation)
    {
        if (nMatches < 2) return fallbackMultiPoint();
        constexpr double kShiftTol = 1.75;
        std::vector<size_t> bestInliers;
        double bestErr = std::numeric_limits<double>::max();
        for (size_t i = 0; i < nMatches; ++i)
        {
            const cv::Point2d di = refPts[i] - srcPts[i];
            std::vector<size_t> inl;
            double errSum = 0.0;
            for (size_t k = 0; k < nMatches; ++k)
            {
                const cv::Point2d dk = refPts[k] - srcPts[k];
                const double e = std::hypot(dk.x - di.x, dk.y - di.y);
                if (e <= kShiftTol) { inl.push_back(k); errSum += e * e; }
            }
            if (inl.size() > bestInliers.size() || (inl.size() == bestInliers.size() && errSum < bestErr))
            {
                bestInliers = std::move(inl);
                bestErr = errSum;
            }
        }
        if (bestInliers.size() < 2) return fallbackMultiPoint();

        cv::Point2d meanShift(0.0, 0.0);
        for (size_t idx : bestInliers) meanShift += (refPts[idx] - srcPts[idx]);
        meanShift *= (1.0 / static_cast<double>(bestInliers.size()));

        out.inliers = static_cast<int>(bestInliers.size());
        const cv::Mat M(cv::Matx23d(1.0, 0.0, meanShift.x, 0.0, 1.0, meanShift.y));
        warpAndMeasureOverlap(srcMat, srcLum, M, /*inverseMap=*/false, stack.meta, out);
        out.rotationDeg = 0.0;
        out.aligned.meta.rotationDeg = 0.0;
        return out;
    }

    // Rigid 2D (rotation + translation) deterministic pair consensus + Kabsch refit.
    if (nMatches < 4) return fallbackMultiPoint();
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kMaxRotRad = 25.0 * kPi / 180.0;
    constexpr double kInlierTol = 1.75;
    const double minBaseline = std::max(24.0, minDim * 0.12);

    std::vector<size_t> bestInliers;
    double bestErr = std::numeric_limits<double>::max();
    for (size_t i = 0; i < nMatches; ++i)
    {
        for (size_t j = i + 1; j < nMatches; ++j)
        {
            const cv::Point2d vp = srcPts[j] - srcPts[i];
            const cv::Point2d vq = refPts[j] - refPts[i];
            const double lp = std::hypot(vp.x, vp.y);
            const double lq = std::hypot(vq.x, vq.y);
            if (lp < minBaseline || std::abs(lq - lp) > 2.5) continue;

            const double theta = wrapAngleRad(std::atan2(vq.y, vq.x) - std::atan2(vp.y, vp.x));
            if (std::abs(theta) > kMaxRotRad) continue;

            const double c = std::cos(theta);
            const double s = std::sin(theta);
            const cv::Point2d mp = 0.5 * (srcPts[i] + srcPts[j]);
            const cv::Point2d mq = 0.5 * (refPts[i] + refPts[j]);
            const double tx = mq.x - (c * mp.x - s * mp.y);
            const double ty = mq.y - (s * mp.x + c * mp.y);

            std::vector<size_t> inl;
            double errSum = 0.0;
            for (size_t k = 0; k < nMatches; ++k)
            {
                const double px = c * srcPts[k].x - s * srcPts[k].y + tx;
                const double py = s * srcPts[k].x + c * srcPts[k].y + ty;
                const double e = std::hypot(px - refPts[k].x, py - refPts[k].y);
                if (e <= kInlierTol) { inl.push_back(k); errSum += e * e; }
            }
            if (inl.size() > bestInliers.size() || (inl.size() == bestInliers.size() && errSum < bestErr))
            {
                bestInliers = std::move(inl);
                bestErr = errSum;
            }
        }
    }

    if (bestInliers.size() < 4)
        return fallbackMultiPoint();

    // Exact closed-form Kabsch fit + one tightened inlier refinement pass.
    Rigid2D fit = fitRigid2D(srcPts, refPts, bestInliers);
    {
        const double c = std::cos(fit.theta);
        const double s = std::sin(fit.theta);
        std::vector<size_t> refined;
        for (size_t k = 0; k < nMatches; ++k)
        {
            const double px = c * srcPts[k].x - s * srcPts[k].y + fit.tx;
            const double py = s * srcPts[k].x + c * srcPts[k].y + fit.ty;
            if (std::hypot(px - refPts[k].x, py - refPts[k].y) <= 1.5)
                refined.push_back(k);
        }
        if (refined.size() >= 4)
        {
            bestInliers = std::move(refined);
            fit = fitRigid2D(srcPts, refPts, bestInliers);
        }
    }

    const double angleDeg = fit.theta * 180.0 / kPi;
    const double c = std::cos(fit.theta);
    const double s = std::sin(fit.theta);
    const double centerDx = (c * (w * 0.5) - s * (h * 0.5) + fit.tx) - w * 0.5;
    const double centerDy = (s * (w * 0.5) + c * (h * 0.5) + fit.ty) - h * 0.5;
    if (!std::isfinite(angleDeg) || std::abs(angleDeg) > 25.0
        || std::abs(centerDx) >= w * 0.5 || std::abs(centerDy) >= h * 0.5)
    {
        return fallbackMultiPoint();
    }

    out.inliers = static_cast<int>(bestInliers.size());
    const cv::Mat fwdM(cv::Matx23d(c, -s, fit.tx, s, c, fit.ty));
    warpAndMeasureOverlap(srcMat, srcLum, fwdM, /*inverseMap=*/false, stack.meta, out);
    return out;
}

namespace {

inline int reflect101(int i, int n)
{
    if (n <= 1) return 0;
    while (i < 0 || i >= n)
    {
        if (i < 0) i = -i;
        if (i >= n) i = 2 * n - 2 - i;
    }
    return i;
}

// Fast O(5 ops/px) separable 1D à trous B3-spline [1, 4, 6, 4, 1]/16 convolution
// with dilation step = 2^layer on a single CV_32FC1 plane.
cv::Mat b3SplineStepPlane(const cv::Mat& plane, int step)
{
    const int rows = plane.rows;
    const int cols = plane.cols;
    cv::Mat tmp(rows, cols, CV_32FC1);
    std::vector<int> xm2(static_cast<size_t>(cols)), xm1(static_cast<size_t>(cols)),
        xp1(static_cast<size_t>(cols)), xp2(static_cast<size_t>(cols));
    for (int x = 0; x < cols; ++x)
    {
        xm2[static_cast<size_t>(x)] = reflect101(x - 2 * step, cols);
        xm1[static_cast<size_t>(x)] = reflect101(x - step, cols);
        xp1[static_cast<size_t>(x)] = reflect101(x + step, cols);
        xp2[static_cast<size_t>(x)] = reflect101(x + 2 * step, cols);
    }
    constexpr float kW0 = 6.0f / 16.0f;
    constexpr float kW1 = 4.0f / 16.0f;
    constexpr float kW2 = 1.0f / 16.0f;
    for (int y = 0; y < rows; ++y)
    {
        const float* s = plane.ptr<float>(y);
        float* d = tmp.ptr<float>(y);
        for (int x = 0; x < cols; ++x)
        {
            const size_t xi = static_cast<size_t>(x);
            d[x] = kW2 * (s[xm2[xi]] + s[xp2[xi]]) + kW1 * (s[xm1[xi]] + s[xp1[xi]]) + kW0 * s[x];
        }
    }
    cv::Mat out(rows, cols, CV_32FC1);
    for (int y = 0; y < rows; ++y)
    {
        const float* rm2 = tmp.ptr<float>(reflect101(y - 2 * step, rows));
        const float* rm1 = tmp.ptr<float>(reflect101(y - step, rows));
        const float* r0 = tmp.ptr<float>(y);
        const float* rp1 = tmp.ptr<float>(reflect101(y + step, rows));
        const float* rp2 = tmp.ptr<float>(reflect101(y + 2 * step, rows));
        float* d = out.ptr<float>(y);
        for (int x = 0; x < cols; ++x)
            d[x] = kW2 * (rm2[x] + rp2[x]) + kW1 * (rm1[x] + rp1[x]) + kW0 * r0[x];
    }
    return out;
}

float estimateAbsMedian(const cv::Mat& plane, const cv::Mat* support = nullptr)
{
    const int stepY = std::max(1, plane.rows / 96);
    const int stepX = std::max(1, plane.cols / 96);
    std::vector<float> vals;
    vals.reserve(static_cast<size_t>((plane.rows + stepY - 1) / stepY)
        * static_cast<size_t>((plane.cols + stepX - 1) / stepX));
    for (int y = 0; y < plane.rows; y += stepY)
    {
        const float* row = plane.ptr<float>(y);
        const float* sup = support ? support->ptr<float>(y) : nullptr;
        for (int x = 0; x < plane.cols; x += stepX)
        {
            // Zero-filled warp margins hold no noise; they would pull the median down.
            if (sup && sup[x] <= 0.0f) continue;
            vals.push_back(std::abs(row[x]));
        }
    }
    if (vals.empty()) return 0.0f;
    const size_t mid = vals.size() / 2;
    std::nth_element(vals.begin(), vals.begin() + static_cast<std::ptrdiff_t>(mid), vals.end());
    return vals[mid];
}

int waveletStep(WaveletScales scales, int layer)
{
    return scales == WaveletScales::Linear ? layer + 1 : 1 << layer;
}

// Index of the last layer that changes anything, or -1. Later layers stay in
// the residual, which gives the same sum.
int lastActiveWaveletLayer(const SharpeningSettings& settings)
{
    int last = -1;
    for (int i = 0; i < SharpeningSettings::kWaveletLayers; ++i)
    {
        if (settings.waveletStrength[static_cast<size_t>(i)] > 0.0 || settings.waveletDenoise[static_cast<size_t>(i)] > 0.0)
            last = i;
    }
    return last;
}

// À trous B3-spline wavelet sharpening with per-layer soft shrinkage of the
// noise on one linear float plane. Each layer's noise floor is either measured
// (the finest layer's noise, scaled by waveletNoiseRatios) or, for profiles
// saved before Feature-84, the shared Noise threshold plus the layer's own spread.
cv::Mat applyWaveletsPlane(const cv::Mat& plane, const SharpeningSettings& settings)
{
    const int layers = lastActiveWaveletLayer(settings) + 1;
    if (layers <= 0) return plane.clone();
    const bool measured = settings.waveletNoiseFloor == WaveletNoiseFloor::Measured;
    const auto ratios = waveletNoiseRatios(settings.waveletScales);
    float noiseSigma = 0.0f; // Of the input, from the finest layer.
    cv::Mat current = plane.clone();
    cv::Mat accum = cv::Mat::zeros(plane.size(), CV_32FC1);
    const float baseThresh = static_cast<float>(settings.threshold);
    for (int layer = 0; layer < layers; ++layer)
    {
        cv::Mat smooth = b3SplineStepPlane(current, waveletStep(settings.waveletScales, layer));
        cv::Mat detail = current - smooth;
        if (layer == 0 && measured)
            noiseSigma = estimateAbsMedian(detail, &plane) / 0.6745f / static_cast<float>(ratios[0]);
        const float strength = static_cast<float>(settings.waveletStrength[static_cast<size_t>(layer)]);
        const float denoise = static_cast<float>(settings.waveletDenoise[static_cast<size_t>(layer)]);
        if (strength > 0.0f || denoise > 0.0f)
        {
            float tau = 0.0f;
            if (measured)
            {
                // Up to 3 sigma of this layer's noise at full noise suppression.
                tau = 3.0f * denoise * noiseSigma * static_cast<float>(ratios[static_cast<size_t>(layer)]);
            }
            else
            {
                const float sigma = denoise > 0.0f ? (estimateAbsMedian(detail) / 0.6745f) : 0.0f;
                tau = baseThresh + 4.0f * denoise * sigma;
            }
            const float keepNoise = 1.0f - denoise;
            const float boost = 1.0f + strength;
            for (int y = 0; y < detail.rows; ++y)
            {
                float* dRow = detail.ptr<float>(y);
                float* aRow = accum.ptr<float>(y);
                for (int x = 0; x < detail.cols; ++x)
                {
                    const float d = dRow[x];
                    const float ad = std::abs(d);
                    if (ad <= tau)
                    {
                        aRow[x] += keepNoise * d;
                    }
                    else
                    {
                        const float sgn = d >= 0.0f ? 1.0f : -1.0f;
                        const float base = sgn * tau;
                        const float excess = d - base;
                        aRow[x] += keepNoise * base + boost * excess;
                    }
                }
            }
        }
        else
        {
            accum += detail;
        }
        current = std::move(smooth);
    }
    accum += current;
    return accum;
}

// Runs a single-plane step on each channel of a mono or RGB image.
template <typename PlaneStep>
cv::Mat forEachPlane(const cv::Mat& src, PlaneStep&& step)
{
    if (src.channels() == 1) return step(src);
    std::vector<cv::Mat> ch;
    cv::split(src, ch);
    for (cv::Mat& c : ch) c = step(c);
    cv::Mat merged;
    cv::merge(ch, merged);
    return merged;
}

cv::Mat applyUsmPlane(const cv::Mat& src, const SharpeningSettings& settings)
{
    cv::Mat blurred;
    cv::GaussianBlur(src, blurred, cv::Size(0, 0), settings.radius);
    cv::Mat diff = src - blurred;
    if (settings.threshold > 0.0)
    {
        const float thresh = static_cast<float>(settings.threshold);
        cv::Mat absDiff = cv::abs(diff);
        cv::Mat excess = absDiff - cv::Scalar::all(thresh);
        cv::max(excess, 0.0f, excess);
        cv::Mat denom;
        cv::max(absDiff, 1e-6f, denom);
        cv::Mat sign;
        cv::divide(diff, denom, sign);
        diff = sign.mul(excess);
    }
    return src + diff * static_cast<float>(settings.amount);
}

// --- Deconvolution (Feature-84) -------------------------------------------------
// Lucy–Richardson (Richardson 1972, Lucy 1974) with optional total-variation
// regularisation (Dey et al. 2006), and Wiener deconvolution, both with a
// Gaussian, Moffat or measured star PSF.

constexpr double kFwhmPerSigma = 2.354820045;

cv::Mat moffatKernel(double fwhm, double beta)
{
    const double alpha = fwhm / (2.0 * std::sqrt(std::pow(2.0, 1.0 / beta) - 1.0));
    // Out to where the profile falls to 1/1000 of its peak, at most 48 px.
    const double reach = alpha * std::sqrt(std::pow(1000.0, 1.0 / beta) - 1.0);
    const int radius = std::clamp(static_cast<int>(std::ceil(reach)), 2, 48);
    cv::Mat k(2 * radius + 1, 2 * radius + 1, CV_32FC1);
    for (int y = -radius; y <= radius; ++y)
    {
        float* row = k.ptr<float>(y + radius);
        for (int x = -radius; x <= radius; ++x)
            row[x + radius] = static_cast<float>(std::pow(1.0 + (x * x + y * y) / (alpha * alpha), -beta));
    }
    k /= cv::sum(k)[0];
    return k;
}

// The PSF as a normalised kernel. A Gaussian is returned empty: it is applied
// with the separable GaussianBlur instead.
bool psfKernel(const SharpeningSettings& settings, cv::Mat& kernel, QString* error = nullptr)
{
    kernel.release();
    switch (settings.psfShape)
    {
    case PsfShape::Gaussian:
        return true;
    case PsfShape::Moffat:
        kernel = moffatKernel(settings.psfSigma * kFwhmPerSigma, settings.moffatBeta);
        return true;
    case PsfShape::Image:
    {
        FitsImage psf;
        QString err;
        if (!loadPsfImage(settings.psfImagePath, psf, err))
        {
            if (error) *error = err;
            return false;
        }
        kernel = fitsToMat(psf);
        return true;
    }
    }
    return false;
}

// The kernel's own spread as a Gaussian sigma, for sizing windows.
double kernelSigma(const SharpeningSettings& settings, const cv::Mat& kernel)
{
    if (kernel.empty()) return settings.psfSigma;
    const double cx = (kernel.cols - 1) * 0.5;
    const double cy = (kernel.rows - 1) * 0.5;
    double m2 = 0.0;
    for (int y = 0; y < kernel.rows; ++y)
    {
        const float* row = kernel.ptr<float>(y);
        for (int x = 0; x < kernel.cols; ++x)
            m2 += row[x] * ((x - cx) * (x - cx) + (y - cy) * (y - cy));
    }
    // Moffat wings inflate the second moment; this only sizes windows.
    return std::clamp(std::sqrt(m2 * 0.5), 0.5, 8.0);
}

struct PsfOperator
{
    double sigma{1.5};
    cv::Mat kernel;        // Empty: Gaussian of sigma.
    cv::Mat flippedKernel; // For the adjoint of an asymmetric measured PSF.

    void blur(const cv::Mat& src, cv::Mat& dst) const
    {
        if (kernel.empty())
            cv::GaussianBlur(src, dst, cv::Size(0, 0), sigma, sigma, cv::BORDER_REFLECT);
        else
            cv::filter2D(src, dst, CV_32F, flippedKernel, cv::Point(-1, -1), 0.0, cv::BORDER_REFLECT);
    }
    void adjoint(const cv::Mat& src, cv::Mat& dst) const
    {
        if (kernel.empty())
            cv::GaussianBlur(src, dst, cv::Size(0, 0), sigma, sigma, cv::BORDER_REFLECT);
        else
            cv::filter2D(src, dst, CV_32F, kernel, cv::Point(-1, -1), 0.0, cv::BORDER_REFLECT);
    }
};

// div(grad u / |grad u|) with forward differences for the gradient and backward
// differences for the divergence (Neumann boundaries).
cv::Mat totalVariationCurvature(const cv::Mat& u)
{
    constexpr float kEps = 1e-4f;
    const int rows = u.rows;
    const int cols = u.cols;
    cv::Mat nx(rows, cols, CV_32FC1);
    cv::Mat ny(rows, cols, CV_32FC1);
    for (int y = 0; y < rows; ++y)
    {
        const float* r0 = u.ptr<float>(y);
        const float* r1 = u.ptr<float>(std::min(y + 1, rows - 1));
        float* px = nx.ptr<float>(y);
        float* py = ny.ptr<float>(y);
        for (int x = 0; x < cols; ++x)
        {
            const float gx = r0[std::min(x + 1, cols - 1)] - r0[x];
            const float gy = r1[x] - r0[x];
            const float mag = std::sqrt(gx * gx + gy * gy + kEps * kEps);
            px[x] = gx / mag;
            py[x] = gy / mag;
        }
    }
    cv::Mat div(rows, cols, CV_32FC1);
    for (int y = 0; y < rows; ++y)
    {
        const float* px = nx.ptr<float>(y);
        const float* py = ny.ptr<float>(y);
        const float* pyUp = ny.ptr<float>(std::max(y - 1, 0));
        float* d = div.ptr<float>(y);
        for (int x = 0; x < cols; ++x)
        {
            const float dx = px[x] - (x > 0 ? px[x - 1] : 0.0f);
            const float dy = py[x] - (y > 0 ? pyUp[x] : 0.0f);
            d[x] = dx + dy;
        }
    }
    return div;
}

cv::Mat lucyRichardsonPlane(const cv::Mat& observed, const PsfOperator& psf, int iterations, double regularization)
{
    // A small pedestal keeps the ratio finite on black sky; it is removed at the end.
    constexpr float kPedestal = 1e-3f;
    cv::Mat data;
    cv::max(observed, 0.0f, data);
    data += kPedestal;
    cv::Mat u = data.clone();
    cv::Mat estimate, ratio, correction;
    const float lambda = static_cast<float>(regularization);
    for (int it = 0; it < iterations; ++it)
    {
        psf.blur(u, estimate);
        cv::max(estimate, kPedestal * 0.1f, estimate);
        cv::divide(data, estimate, ratio);
        psf.adjoint(ratio, correction);
        if (lambda > 0.0f)
        {
            const cv::Mat curvature = totalVariationCurvature(u);
            for (int y = 0; y < u.rows; ++y)
            {
                float* uRow = u.ptr<float>(y);
                const float* cRow = correction.ptr<float>(y);
                const float* kRow = curvature.ptr<float>(y);
                for (int x = 0; x < u.cols; ++x)
                {
                    // Dey et al.: u * correction / (1 - lambda * curvature), kept positive.
                    const float denom = std::max(0.2f, 1.0f - lambda * kRow[x]);
                    uRow[x] = std::max(kPedestal * 0.1f, uRow[x] * cRow[x] / denom);
                }
            }
        }
        else
        {
            u = u.mul(correction);
        }
    }
    u -= kPedestal;
    return u;
}

cv::Mat wienerPlane(const cv::Mat& observed, const PsfOperator& psf, double noiseToSignal)
{
    // Reflect the borders so the circular DFT does not wrap the opposite edge in.
    const int pad = std::clamp(static_cast<int>(std::ceil(6.0 * psf.sigma)) + 8, 16, 96);
    cv::Mat padded;
    cv::copyMakeBorder(observed, padded, pad, pad, pad, pad, cv::BORDER_REFLECT);
    const int rows = cv::getOptimalDFTSize(padded.rows);
    const int cols = cv::getOptimalDFTSize(padded.cols);
    cv::copyMakeBorder(padded, padded, 0, rows - padded.rows, 0, cols - padded.cols, cv::BORDER_REFLECT);

    cv::Mat kernel = psf.kernel;
    if (kernel.empty())
    {
        const int radius = std::max(2, static_cast<int>(std::ceil(4.0 * psf.sigma)));
        const cv::Mat g = cv::getGaussianKernel(2 * radius + 1, psf.sigma, CV_32F);
        kernel = g * g.t();
    }
    // The PSF centred on the origin of a full-size array.
    cv::Mat otf = cv::Mat::zeros(rows, cols, CV_32FC1);
    const int kcx = kernel.cols / 2;
    const int kcy = kernel.rows / 2;
    for (int y = 0; y < kernel.rows; ++y)
    {
        const float* kRow = kernel.ptr<float>(y);
        for (int x = 0; x < kernel.cols; ++x)
            otf.at<float>((y - kcy + rows) % rows, (x - kcx + cols) % cols) += kRow[x];
    }
    cv::Mat imageSpec, psfSpec;
    cv::dft(padded, imageSpec, cv::DFT_COMPLEX_OUTPUT);
    cv::dft(otf, psfSpec, cv::DFT_COMPLEX_OUTPUT);
    const float k = static_cast<float>(std::max(1e-4, noiseToSignal));
    for (int y = 0; y < rows; ++y)
    {
        cv::Vec2f* f = imageSpec.ptr<cv::Vec2f>(y);
        const cv::Vec2f* h = psfSpec.ptr<cv::Vec2f>(y);
        for (int x = 0; x < cols; ++x)
        {
            // conj(H) / (|H|^2 + K) * F
            const float hr = h[x][0];
            const float hi = h[x][1];
            const float denom = hr * hr + hi * hi + k;
            const float fr = f[x][0];
            const float fi = f[x][1];
            f[x] = cv::Vec2f((hr * fr + hi * fi) / denom, (hr * fi - hi * fr) / denom);
        }
    }
    cv::Mat restored;
    cv::dft(imageSpec, restored, cv::DFT_INVERSE | cv::DFT_REAL_OUTPUT | cv::DFT_SCALE);
    return restored(cv::Rect(pad, pad, observed.cols, observed.rows)).clone();
}

// Keeps the result within the input's local range where the input has a strong
// edge, such as the limb against the sky, so the deconvolution cannot ring there.
void deringAtStrongEdges(cv::Mat& result, const cv::Mat& input, double sigma)
{
    const int radius = std::max(1, static_cast<int>(std::ceil(2.5 * sigma)));
    const cv::Mat window = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(2 * radius + 1, 2 * radius + 1));
    cv::Mat lo, hi;
    cv::erode(input, lo, window, cv::Point(-1, -1), 1, cv::BORDER_REFLECT);
    cv::dilate(input, hi, window, cv::Point(-1, -1), 1, cv::BORDER_REFLECT);
    const cv::Mat range = hi - lo;
    std::vector<float> samples = [&] {
        std::vector<float> s;
        const int step = std::max(1, std::max(input.rows, input.cols) / 128);
        for (int y = 0; y < input.rows; y += step)
        {
            const float* row = input.ptr<float>(y);
            for (int x = 0; x < input.cols; x += step) s.push_back(row[x]);
        }
        return s;
    }();
    if (samples.size() < 16) return;
    std::sort(samples.begin(), samples.end());
    const float span = samples[samples.size() * 995 / 1000] - samples[samples.size() * 5 / 1000];
    if (span <= 0.0f) return;
    // An edge that spans over a third of the image's brightness range: the limb,
    // a glare edge or the terminator's bright side, not crater detail.
    cv::Mat strong;
    cv::threshold(range, strong, 0.35 * span, 1.0, cv::THRESH_BINARY);
    cv::Mat weight;
    cv::dilate(strong, weight, window);
    cv::GaussianBlur(weight, weight, cv::Size(0, 0), std::max(1.0, radius * 0.5));
    cv::Mat clamped;
    cv::min(result, hi, clamped);
    cv::max(clamped, lo, clamped);
    for (int y = 0; y < result.rows; ++y)
    {
        float* r = result.ptr<float>(y);
        const float* c = clamped.ptr<float>(y);
        const float* w = weight.ptr<float>(y);
        for (int x = 0; x < result.cols; ++x)
            r[x] = w[x] * c[x] + (1.0f - w[x]) * r[x];
    }
}

cv::Mat deconvolvePlane(const cv::Mat& plane, const SharpeningSettings& settings, const PsfOperator& psf)
{
    cv::Mat out = settings.deconvolution == DeconvolutionMethod::Wiener
        ? wienerPlane(plane, psf, settings.deconvRegularization)
        : lucyRichardsonPlane(plane, psf, settings.deconvIterations, settings.deconvRegularization);
    if (settings.deconvDeringing)
        deringAtStrongEdges(out, plane, psf.kernel.empty() ? psf.sigma : kernelSigma(settings, psf.kernel));
    return out;
}

// Limits overshoot to (1 - guard) times the local range of the unsharpened
// image around each pixel (5 × 5 px).
void applyHaloGuard(cv::Mat& sharpened, const cv::Mat& reference, double guard)
{
    const cv::Mat window = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(5, 5));
    cv::Mat lo, hi;
    cv::erode(reference, lo, window, cv::Point(-1, -1), 1, cv::BORDER_REFLECT);
    cv::dilate(reference, hi, window, cv::Point(-1, -1), 1, cv::BORDER_REFLECT);
    const cv::Mat allowed = (hi - lo) * static_cast<float>(1.0 - guard);
    const cv::Mat upper = hi + allowed;
    const cv::Mat lower = lo - allowed;
    cv::min(sharpened, upper, sharpened);
    cv::max(sharpened, lower, sharpened);
}

// Puts a sharpened luminance back into colour: bright pixels keep their colour
// ratios (scaled by the luminance gain); near black, where a ratio is unstable,
// the luminance change is added to each channel instead.
cv::Mat recombineLuminance(const cv::Mat& colour, const cv::Mat& before, const cv::Mat& after)
{
    constexpr float kRatioFrom = 0.002f;
    cv::Mat out(colour.size(), colour.type());
    for (int y = 0; y < colour.rows; ++y)
    {
        const float* c = colour.ptr<float>(y);
        const float* l0 = before.ptr<float>(y);
        const float* l1 = after.ptr<float>(y);
        float* o = out.ptr<float>(y);
        for (int x = 0; x < colour.cols; ++x)
        {
            const float w = std::clamp(l0[x] / kRatioFrom, 0.0f, 1.0f);
            const float gain = l0[x] > 0.0f ? std::clamp(l1[x] / l0[x], 0.0f, 10.0f) : 1.0f;
            const float add = l1[x] - l0[x];
            for (int k = 0; k < 3; ++k)
            {
                const float v = c[3 * x + k];
                o[3 * x + k] = w * (v * gain) + (1.0f - w) * (v + add);
            }
        }
    }
    return out;
}

// Forward declaration: defined below alongside luminance helpers.
cv::Mat buildRegionMaskMat(const cv::Mat& linearMat, const VideoToneSettings& tone, const QRect& crop);

void blendWithMask(cv::Mat& dst, const cv::Mat& a, const cv::Mat& b, const cv::Mat& mask)
{
    dst.create(a.size(), a.type());
    const int channels = a.channels();
    for (int y = 0; y < a.rows; ++y)
    {
        const float* aRow = a.ptr<float>(y);
        const float* bRow = b.ptr<float>(y);
        const float* mRow = mask.ptr<float>(y);
        float* dRow = dst.ptr<float>(y);
        if (channels == 1)
        {
            for (int x = 0; x < a.cols; ++x)
            {
                const float w = mRow[x];
                dRow[x] = w * aRow[x] + (1.0f - w) * bRow[x];
            }
        }
        else
        {
            for (int x = 0; x < a.cols; ++x)
            {
                const float w = mRow[x];
                const float iw = 1.0f - w;
                const int idx = x * 3;
                dRow[idx] = w * aRow[idx] + iw * bRow[idx];
                dRow[idx + 1] = w * aRow[idx + 1] + iw * bRow[idx + 1];
                dRow[idx + 2] = w * aRow[idx + 2] + iw * bRow[idx + 2];
            }
        }
    }
}

} // namespace

std::array<double, SharpeningSettings::kWaveletLayers> waveletNoiseRatios(WaveletScales scales)
{
    // Each layer's 2-D impulse response is phi(j-1)xphi(j-1) - phi(j)xphi(j)
    // for the 1-D cumulative smoothing kernels phi; for white noise its
    // standard deviation is the root of the sum of its squared coefficients.
    std::array<double, SharpeningSettings::kWaveletLayers> out{};
    std::vector<double> previous{1.0};
    for (int layer = 0; layer < SharpeningSettings::kWaveletLayers; ++layer)
    {
        const int step = waveletStep(scales, layer);
        const double taps[5] = {1.0 / 16, 4.0 / 16, 6.0 / 16, 4.0 / 16, 1.0 / 16};
        std::vector<double> next(previous.size() + 4 * static_cast<size_t>(step), 0.0);
        for (size_t i = 0; i < previous.size(); ++i)
            for (int k = 0; k < 5; ++k)
                next[i + static_cast<size_t>(k * step)] += previous[i] * taps[k];
        // Align the shorter kernel on the longer one's centre.
        std::vector<double> a(next.size(), 0.0);
        const size_t offset = (next.size() - previous.size()) / 2;
        for (size_t i = 0; i < previous.size(); ++i) a[i + offset] = previous[i];
        double aa = 0.0, bb = 0.0, ab = 0.0;
        for (size_t i = 0; i < next.size(); ++i)
        {
            aa += a[i] * a[i];
            bb += next[i] * next[i];
            ab += a[i] * next[i];
        }
        out[static_cast<size_t>(layer)] = std::sqrt(std::max(0.0, aa * aa - 2.0 * ab * ab + bb * bb));
        previous = std::move(next);
    }
    return out;
}

bool loadPsfImage(const QString& path, FitsImage& psf, QString& error)
{
    if (path.trimmed().isEmpty())
    {
        error = "No PSF image chosen.";
        return false;
    }
    cv::Mat mono;
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == "fits" || suffix == "fit" || suffix == "fts")
    {
        FitsImage img;
        if (!readFitsFloat(path, img, error)) return false;
        mono = matLuminance(fitsToMat(img)).clone();
    }
    else
    {
        QImage img(path);
        if (img.isNull())
        {
            error = QString("Could not read the PSF image %1.").arg(QDir::toNativeSeparators(path));
            return false;
        }
        img = img.convertToFormat(QImage::Format_Grayscale16);
        mono = cv::Mat(img.height(), img.width(), CV_32FC1);
        for (int y = 0; y < img.height(); ++y)
        {
            const auto* src = reinterpret_cast<const quint16*>(img.constScanLine(y));
            float* dst = mono.ptr<float>(y);
            for (int x = 0; x < img.width(); ++x) dst[x] = src[x] / 65535.0f;
        }
    }
    if (mono.cols < 3 || mono.rows < 3)
    {
        error = "The PSF image is smaller than 3 × 3 pixels.";
        return false;
    }
    // Remove the background measured on the border.
    std::vector<float> border;
    for (int x = 0; x < mono.cols; ++x) { border.push_back(mono.at<float>(0, x)); border.push_back(mono.at<float>(mono.rows - 1, x)); }
    for (int y = 0; y < mono.rows; ++y) { border.push_back(mono.at<float>(y, 0)); border.push_back(mono.at<float>(y, mono.cols - 1)); }
    std::nth_element(border.begin(), border.begin() + static_cast<std::ptrdiff_t>(border.size() / 2), border.end());
    mono -= border[border.size() / 2];
    cv::max(mono, 0.0f, mono);
    // Centre on the brightest smoothed point, then on the centroid around it.
    cv::Mat smooth;
    cv::GaussianBlur(mono, smooth, cv::Size(3, 3), 0.0);
    cv::Point peak;
    cv::minMaxLoc(smooth, nullptr, nullptr, nullptr, &peak);
    constexpr int kMaxRadius = 32;
    const int radius = std::min({kMaxRadius, peak.x, peak.y, mono.cols - 1 - peak.x, mono.rows - 1 - peak.y});
    if (radius < 1)
    {
        error = "The PSF image's star touches its edge.";
        return false;
    }
    cv::Mat crop = mono(cv::Rect(peak.x - radius, peak.y - radius, 2 * radius + 1, 2 * radius + 1)).clone();
    const double total = cv::sum(crop)[0];
    if (!(total > 0.0))
    {
        error = "The PSF image holds no star above its background.";
        return false;
    }
    crop /= total;
    psf = matToFits(crop);
    return true;
}

FitsImage applyLinearSharpening(const FitsImage& unsharpened, const SharpeningSettings& settings,
    const VideoToneSettings* regionTone)
{
    if (!unsharpened.valid()) return unsharpened;
    const cv::Mat orig = fitsToMat(unsharpened);
    cv::Mat src = orig.clone();
    const bool active = settings.preset != SharpeningPreset::Off;
    if (active && settings.denoise > 0.0)
    {
        cv::Mat denoised;
        cv::bilateralFilter(src, denoised, 5, 0.04 * settings.denoise, 1.2 + 1.5 * settings.denoise);
        src = denoised;
    }

    const bool deconvolve = settings.hasDeconvolution();
    PsfOperator psf;
    psf.sigma = settings.psfSigma;
    const bool psfReady = deconvolve && psfKernel(settings, psf.kernel);
    if (psfReady && !psf.kernel.empty()) cv::flip(psf.kernel, psf.flippedKernel, -1);

    const bool steps = psfReady || settings.hasWavelets() || settings.hasUsm();
    if (steps)
    {
        // A colour stack is sharpened on its luminance when asked; otherwise each channel.
        const bool luminance = src.channels() == 3 && settings.luminanceOnly;
        const cv::Mat lumBefore = luminance ? matLuminance(src) : cv::Mat();
        cv::Mat work = luminance ? lumBefore.clone() : src;
        const auto sharpenPlane = [&](const cv::Mat& plane) {
            cv::Mat p = plane;
            if (psfReady) p = deconvolvePlane(p, settings, psf);
            if (settings.hasWavelets()) p = applyWaveletsPlane(p, settings);
            if (settings.hasUsm()) p = applyUsmPlane(p, settings);
            return p;
        };
        work = forEachPlane(work, sharpenPlane);
        if (settings.haloGuard > 0.0)
            applyHaloGuard(work, luminance ? matLuminance(orig) : orig, settings.haloGuard);
        src = luminance ? recombineLuminance(src, lumBefore, work) : work;
    }

    if (settings.sharpenRegionOnly && regionTone && regionTone->regionMaskMode != RegionMaskMode::Off)
    {
        const cv::Mat mask = buildRegionMaskMat(orig, *regionTone, {});
        if (!mask.empty())
        {
            cv::Mat blended;
            blendWithMask(blended, src, orig, mask);
            src = std::move(blended);
        }
    }
    cv::min(src, 1.0f, src);
    cv::max(src, 0.0f, src);
    FitsImage out = matToFits(src, unsharpened.meta);
    out.meta.sharpeningProfile = settings.profileName.toStdString();
    return out;
}

namespace {

cv::Mat croppedView(const cv::Mat& m, const QRect& crop)
{
    if (!crop.isValid() || crop.isEmpty()) return m;
    const QRect r = crop.intersected(QRect(0, 0, m.cols, m.rows));
    if (r.width() >= 2 && r.height() >= 2)
        return m(cv::Rect(r.x(), r.y(), r.width(), r.height()));
    return m;
}

std::vector<float> sampleLuminanceGrid(const cv::Mat& lum, int targetGrid = 96,
    const cv::Mat* validMask = nullptr)
{
    std::vector<float> samples;
    if (lum.empty()) return samples;
    const int stepY = std::max(1, lum.rows / targetGrid);
    const int stepX = std::max(1, lum.cols / targetGrid);
    const bool useMask = validMask && !validMask->empty()
        && validMask->rows == lum.rows && validMask->cols == lum.cols
        && validMask->type() == CV_8UC1;
    samples.reserve(static_cast<size_t>((lum.rows + stepY - 1) / stepY)
        * static_cast<size_t>((lum.cols + stepX - 1) / stepX));
    for (int y = 0; y < lum.rows; y += stepY)
    {
        const float* row = lum.ptr<float>(y);
        const uint8_t* mRow = useMask ? validMask->ptr<uint8_t>(y) : nullptr;
        for (int x = 0; x < lum.cols; x += stepX)
        {
            if (!mRow || mRow[x] != 0)
                samples.push_back(row[x]);
        }
    }
    if (useMask && samples.size() < 16)
        return sampleLuminanceGrid(lum, targetGrid, nullptr);
    return samples;
}

double quantileOfSorted(const std::vector<float>& sorted, double frac)
{
    if (sorted.empty()) return 0.0;
    const double pos = std::clamp(frac, 0.0, 1.0) * static_cast<double>(sorted.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(pos));
    const size_t hi = std::min(sorted.size() - 1, lo + 1);
    const double t = pos - static_cast<double>(lo);
    return static_cast<double>(sorted[lo]) * (1.0 - t) + static_cast<double>(sorted[hi]) * t;
}

BrightnessMatch foregroundAffineMatch(const std::vector<float>& cSorted, const std::vector<float>& rSorted)
{
    BrightnessMatch out;
    if (cSorted.empty() || rSorted.empty()) return out;

    const double rBg = quantileOfSorted(rSorted, 0.15);
    const double rHi995 = quantileOfSorted(rSorted, 0.995);
    const double rFgThresh = rBg + 0.06 * std::max(1e-4, rHi995 - rBg);
    const auto rFirstFg = std::upper_bound(rSorted.begin(), rSorted.end(), static_cast<float>(rFgThresh));
    const double fgFrac = static_cast<double>(rSorted.end() - rFirstFg) / static_cast<double>(rSorted.size());

    double cLo = quantileOfSorted(cSorted, 0.01);
    double cHi = quantileOfSorted(cSorted, 0.985);
    double rLo = quantileOfSorted(rSorted, 0.01);
    double rHi = quantileOfSorted(rSorted, 0.985);

    // Small target on dark sky (e.g. a planet disc): anchor background floor and foreground upper quantile.
    if (fgFrac < 0.30)
    {
        const double cBg = quantileOfSorted(cSorted, 0.15);
        const double cHi995 = quantileOfSorted(cSorted, 0.995);
        const double cFgThresh = cBg + 0.06 * std::max(1e-4, cHi995 - cBg);
        const auto cFirstFg = std::upper_bound(cSorted.begin(), cSorted.end(), static_cast<float>(cFgThresh));
        const ptrdiff_t rCount = rSorted.end() - rFirstFg;
        const ptrdiff_t cCount = cSorted.end() - cFirstFg;
        if (rCount >= 24 && cCount >= 24)
        {
            const std::vector<float> rFg(rFirstFg, rSorted.end());
            const std::vector<float> cFg(cFirstFg, cSorted.end());
            rLo = rBg;
            cLo = cBg;
            rHi = quantileOfSorted(rFg, 0.95);
            cHi = quantileOfSorted(cFg, 0.95);
        }
    }

    const double cSpan = cHi - cLo;
    const double rSpan = rHi - rLo;
    if (cSpan > 1e-4 && rSpan > 1e-4)
    {
        out.gain = std::clamp(rSpan / cSpan, 0.1, 15.0);
        out.offset = rLo - out.gain * cLo;
    }
    return out;
}

BrightnessMatch computeBrightnessMatchMats(const cv::Mat& curLum, const cv::Mat& refLum,
    bool alignedPixels, bool highlightGuard)
{
    BrightnessMatch match;
    if (curLum.empty() || refLum.empty()) return match;

    std::vector<float> cSorted = sampleLuminanceGrid(curLum, 80);
    std::vector<float> rSorted = sampleLuminanceGrid(refLum, 80);
    if (cSorted.empty() || rSorted.empty()) return match;
    std::sort(cSorted.begin(), cSorted.end());
    std::sort(rSorted.begin(), rSorted.end());

    bool fittedAligned = false;
    if (alignedPixels && curLum.size() == refLum.size())
    {
        const int stepY = std::max(1, curLum.rows / 64);
        const int stepX = std::max(1, curLum.cols / 80);
        std::vector<double> xs;
        std::vector<double> ys;
        xs.reserve(5200);
        ys.reserve(5200);
        for (int y = 0; y < curLum.rows; y += stepY)
        {
            const float* rRow = refLum.ptr<float>(y);
            const float* cRow = curLum.ptr<float>(y);
            for (int x = 0; x < curLum.cols; x += stepX)
            {
                xs.push_back(static_cast<double>(rRow[x]));
                ys.push_back(static_cast<double>(cRow[x]));
            }
        }
        const size_t n = xs.size();
        if (n >= 32)
        {
            std::vector<double> w(n, 1.0);
            std::vector<double> res(n, 0.0);
            double alpha = 1.0, beta = 0.0;
            double mx = 0.0, my = 0.0;
            double corr = 0.0;
            for (int iter = 0; iter < 4; ++iter)
            {
                double sw = 0.0, sx = 0.0, sy = 0.0;
                for (size_t i = 0; i < n; ++i)
                {
                    sw += w[i];
                    sx += w[i] * xs[i];
                    sy += w[i] * ys[i];
                }
                if (sw < 16.0) break;
                mx = sx / sw;
                my = sy / sw;
                double varX = 0.0, varY = 0.0, covXY = 0.0;
                for (size_t i = 0; i < n; ++i)
                {
                    const double dx = xs[i] - mx;
                    const double dy = ys[i] - my;
                    varX += w[i] * dx * dx;
                    varY += w[i] * dy * dy;
                    covXY += w[i] * dx * dy;
                }
                if (varX < 1e-10 || varY < 1e-10) break;
                alpha = covXY / varX;
                beta = my - alpha * mx;
                corr = covXY / std::sqrt(varX * varY);

                for (size_t i = 0; i < n; ++i)
                    res[i] = std::abs(ys[i] - (alpha * xs[i] + beta));
                std::vector<double> tmp = res;
                const size_t mid = n / 2;
                std::nth_element(tmp.begin(), tmp.begin() + static_cast<ptrdiff_t>(mid), tmp.end());
                const double mad = tmp[mid] * 1.4826 + 1e-4;
                const double delta = 1.5 * mad;
                for (size_t i = 0; i < n; ++i)
                    w[i] = (res[i] <= delta) ? 1.0 : (delta / std::max(res[i], 1e-8));
            }
            if (corr >= 0.25 && alpha > 1e-4 && std::isfinite(alpha) && std::isfinite(beta))
            {
                match.gain = std::clamp(1.0 / alpha, 0.1, 15.0);
                match.offset = mx - match.gain * my;
                fittedAligned = true;
            }
        }
    }

    if (!fittedAligned)
        match = foregroundAffineMatch(cSorted, rSorted);

    // Highlight guard for global-only levelling: prevents a patchy cloud darkening part
    // of the frame from boosting clear highlights past the reference white ceiling.
    if (highlightGuard)
    {
        const double cLo = quantileOfSorted(cSorted, 0.01);
        const double cHi = quantileOfSorted(cSorted, 0.99);
        const double rLo = quantileOfSorted(rSorted, 0.01);
        const double rHi = quantileOfSorted(rSorted, 0.99);
        const double rSpan = std::max(1e-4, rHi - rLo);
        const double cSpan = cHi - cLo;
        if (cSpan > 1e-4 && cHi * match.gain + match.offset > rHi + 0.08 * rSpan)
        {
            const double cappedGain = std::clamp((rHi + 0.05 * rSpan - rLo) / cSpan, 0.1, match.gain);
            match.gain = cappedGain;
            match.offset = rLo - cappedGain * cLo;
        }
    }
    return match;
}

// Identifies the largest connected bright target above the valid sky background.
// Shared by AutoBrightTarget dual-region masking and PlanetTarget brightness levelling.
cv::Mat detectBrightTargetBinaryMask(const cv::Mat& lum, const cv::Mat& validMask,
    double relThreshold, double* outSkyBg = nullptr, double* outPeak = nullptr)
{
    if (lum.empty() || lum.cols < 2 || lum.rows < 2) return {};
    cv::Mat blurLum;
    cv::GaussianBlur(lum, blurLum, cv::Size(3, 3), 0.8);
    std::vector<float> samples = sampleLuminanceGrid(blurLum, 96, &validMask);
    if (samples.empty()) return {};
    std::sort(samples.begin(), samples.end());
    const double bg = quantileOfSorted(samples, 0.15);
    double hi = 0.0;
    cv::minMaxLoc(blurLum, nullptr, &hi, nullptr, nullptr, validMask);
    if (outSkyBg) *outSkyBg = bg;
    if (outPeak) *outPeak = hi;
    const double span = hi - bg;
    if (span < 1e-4) return {};

    const float thresh = static_cast<float>(bg + std::clamp(relThreshold, 0.002, 0.5) * span);
    cv::Mat rawBin;
    cv::compare(blurLum, thresh, rawBin, cv::CMP_GE);
    if (!validMask.empty()) cv::bitwise_and(rawBin, validMask, rawBin);
    const cv::Mat closeKernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5));
    cv::morphologyEx(rawBin, rawBin, cv::MORPH_CLOSE, closeKernel);

    cv::Mat labels, stats, centroids;
    const int numLabels = cv::connectedComponentsWithStats(rawBin, labels, stats, centroids, 8, CV_32S);
    int bestLabel = -1;
    int bestArea = 0;
    for (int lbl = 1; lbl < numLabels; ++lbl)
    {
        const int area = stats.at<int>(lbl, cv::CC_STAT_AREA);
        if (area > bestArea)
        {
            bestArea = area;
            bestLabel = lbl;
        }
    }
    if (bestLabel < 1 || bestArea < 4) return {};
    cv::Mat targetBin;
    cv::compare(labels, bestLabel, targetBin, cv::CMP_EQ);
    return targetBin;
}

// Measures planet disc core brightness and surrounding valid sky floor using
// detectBrightTargetBinaryMask so tiny planets (<0.1% of frame area, e.g. Saturn)
// are equalized accurately without being swamped by whole-frame sky statistics.
BrightnessMatch computePlanetTargetMatchMats(const cv::Mat& curLum, const cv::Mat& refLum)
{
    BrightnessMatch out;
    if (curLum.empty() || refLum.empty()) return out;

    const auto measurePlanetAndSky = [](const cv::Mat& lum, double& outSky, double& outCore, bool& hasPlanet) {
        outSky = 0.0;
        outCore = 0.0;
        hasPlanet = false;
        const cv::Mat valid = buildInnerValidMask(lum);
        double bg = 0.0, hi = 0.0;
        const cv::Mat targetBin = detectBrightTargetBinaryMask(lum, valid, 0.05, &bg, &hi);

        // Dilate target slightly so its atmospheric halo does not bias sky median.
        cv::Mat skyMask = valid.clone();
        if (!targetBin.empty())
        {
            cv::Mat dilated;
            cv::dilate(targetBin, dilated, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(17, 17)));
            skyMask.setTo(0, dilated);
        }
        std::vector<float> skySamples = sampleLuminanceGrid(lum, 96, &skyMask);
        if (skySamples.empty()) skySamples = sampleLuminanceGrid(lum, 96, &valid);
        if (skySamples.empty()) return;
        std::sort(skySamples.begin(), skySamples.end());
        outSky = quantileOfSorted(skySamples, 0.50);

        if (targetBin.empty() || hi - outSky < 0.012) return;

        // Measure the median of the bright planet core (above 30% of peak over sky)
        // inside targetBin so faint outer ring threshold shifts do not bias the level.
        const float coreFloor = static_cast<float>(outSky + 0.30 * (hi - outSky));
        std::vector<float> coreVals;
        coreVals.reserve(512);
        for (int y = 0; y < lum.rows; ++y)
        {
            const uint8_t* tRow = targetBin.ptr<uint8_t>(y);
            const float* lRow = lum.ptr<float>(y);
            for (int x = 0; x < lum.cols; ++x)
            {
                if (tRow[x] && lRow[x] >= coreFloor)
                    coreVals.push_back(lRow[x]);
            }
        }
        if (coreVals.size() < 4) return;
        const size_t mid = coreVals.size() / 2;
        std::nth_element(coreVals.begin(), coreVals.begin() + static_cast<ptrdiff_t>(mid), coreVals.end());
        outCore = static_cast<double>(coreVals[mid]);
        hasPlanet = (outCore - outSky) >= 0.012;
    };

    double refSky = 0.0, refCore = 0.0, curSky = 0.0, curCore = 0.0;
    bool refHas = false, curHas = false;
    measurePlanetAndSky(refLum, refSky, refCore, refHas);
    measurePlanetAndSky(curLum, curSky, curCore, curHas);

    if (refHas && curHas)
    {
        const double refSpan = refCore - refSky;
        const double curSpan = curCore - curSky;
        if (refSpan >= 0.012 && curSpan >= 0.012)
        {
            out.gain = std::clamp(refSpan / curSpan, 0.2, 8.0);
            out.offset = refSky - out.gain * curSky;
            return out;
        }
    }
    // Thick cloud obscured the planet: match sky floor only without amplifying noise.
    out.gain = 1.0;
    out.offset = refSky - curSky;
    return out;
}

} // namespace

StackBrightnessStats measureStackBrightnessStats(const FitsImage& image, const QRect& crop)
{
    StackBrightnessStats stats;
    if (!image.valid()) return stats;
    const cv::Mat lum = matLuminance(croppedView(fitsToMat(image), crop));
    std::vector<float> samples = sampleLuminanceGrid(lum, 96);
    if (samples.empty()) return stats;
    std::sort(samples.begin(), samples.end());
    stats.p05 = quantileOfSorted(samples, 0.05);
    stats.p98 = quantileOfSorted(samples, 0.98);
    return stats;
}

int selectClearReferenceStack(const std::vector<double>& qualityScores, const std::vector<double>& contrastSpans)
{
    const size_t n = qualityScores.size();
    if (n == 0) return -1;
    if (contrastSpans.size() != n)
    {
        size_t best = 0;
        for (size_t i = 1; i < n; ++i)
            if (qualityScores[i] > qualityScores[best]) best = i;
        return static_cast<int>(best);
    }

    std::vector<double> sortedSpans = contrastSpans;
    std::sort(sortedSpans.begin(), sortedSpans.end());
    const size_t p90Idx = std::min(n - 1, (n - 1) * 90 / 100);
    const double minClearSpan = 0.70 * sortedSpans[p90Idx];

    int best = -1;
    for (size_t i = 0; i < n; ++i)
    {
        if (contrastSpans[i] < minClearSpan) continue;
        if (best < 0 || qualityScores[i] > qualityScores[static_cast<size_t>(best)]
            || (qualityScores[i] == qualityScores[static_cast<size_t>(best)]
                && contrastSpans[i] > contrastSpans[static_cast<size_t>(best)]))
        {
            best = static_cast<int>(i);
        }
    }
    if (best < 0)
    {
        best = 0;
        for (size_t i = 1; i < n; ++i)
            if (qualityScores[i] > qualityScores[static_cast<size_t>(best)]) best = static_cast<int>(i);
    }
    return best;
}

BrightnessMatch computeBrightnessMatch(const FitsImage& image, const FitsImage& reference,
    const QRect& crop, bool alignedPixels, BrightnessLevellingMode mode)
{
    if (!image.valid() || !reference.valid()) return {};
    const cv::Mat curLum = matLuminance(croppedView(fitsToMat(image), crop));
    const cv::Mat refLum = matLuminance(croppedView(fitsToMat(reference), crop));
    if (mode == BrightnessLevellingMode::PlanetTarget)
        return computePlanetTargetMatchMats(curLum, refLum);
    return computeBrightnessMatchMats(curLum, refLum, alignedPixels, /*highlightGuard=*/true);
}

void computeAutoStretchLevels(const FitsImage& image, double& outBlack, double& outWhite,
    const QRect& crop, std::array<double, 3>* outChannelBlack)
{
    outBlack = 0.0;
    outWhite = 1.0;
    if (outChannelBlack) *outChannelBlack = {0.0, 0.0, 0.0};
    if (!image.valid()) return;

    const cv::Mat cropped = croppedView(fitsToMat(image), crop);
    const cv::Mat lum = matLuminance(cropped);
    const cv::Mat valid = buildInnerValidMask(lum);

    // 3x3 median peak rejects single hot pixels while accurately capturing
    // small bright planets (e.g. Saturn occupying <0.1% of the frame) that
    // the 99.9th percentile would miss.
    auto robustWhite = [&](const cv::Mat& plane, double qHi, double loFloor) {
        double peak = qHi;
        if (plane.rows >= 3 && plane.cols >= 3)
        {
            cv::Mat med3;
            cv::medianBlur(plane, med3, 3);
            double medMax = 0.0;
            cv::minMaxLoc(med3, nullptr, &medMax, nullptr, nullptr, valid);
            peak = std::max(peak, medMax);
        }
        return std::clamp(peak, loFloor + 0.01, 1.0);
    };

    if (image.channels == 3)
    {
        std::vector<cv::Mat> ch;
        cv::split(cropped, ch);
        std::array<double, 3> b{0.0, 0.0, 0.0};
        std::array<double, 3> w{1.0, 1.0, 1.0};
        double maxSpan = 0.01;
        for (int c = 0; c < 3; ++c)
        {
            std::vector<float> grid = sampleLuminanceGrid(ch[static_cast<size_t>(c)], 96, &valid);
            if (grid.empty()) continue;
            std::sort(grid.begin(), grid.end());
            b[static_cast<size_t>(c)] = std::clamp(quantileOfSorted(grid, 0.001), 0.0, 0.99);
            const double qHi = quantileOfSorted(grid, 0.999);
            w[static_cast<size_t>(c)] = robustWhite(ch[static_cast<size_t>(c)], qHi, b[static_cast<size_t>(c)]);
            maxSpan = std::max(maxSpan, w[static_cast<size_t>(c)] - b[static_cast<size_t>(c)]);
        }
        outBlack = std::min({b[0], b[1], b[2]});
        outWhite = std::clamp(outBlack + maxSpan, outBlack + 0.01, 1.0);
        if (outChannelBlack) *outChannelBlack = b;
        return;
    }

    std::vector<float> grid = sampleLuminanceGrid(lum, 96, &valid);
    if (grid.empty()) return;
    std::sort(grid.begin(), grid.end());
    outBlack = std::clamp(quantileOfSorted(grid, 0.001), 0.0, 0.99);
    outWhite = robustWhite(lum, quantileOfSorted(grid, 0.999), outBlack);
    if (outChannelBlack) *outChannelBlack = {outBlack, outBlack, outBlack};
}

bool resolveStretchLevels(const FitsImage& refImage, const VideoToneSettings& tone,
    const QRect& crop, double& outBlack, double& outWhite, std::array<double, 3>& outChannelBlack)
{
    double autoBlack = 0.0;
    double autoWhite = 1.0;
    std::array<double, 3> autoChBlack{0.0, 0.0, 0.0};
    if (tone.autoStretch || (refImage.channels == 3 && tone.neutralizeBackground))
        computeAutoStretchLevels(refImage, autoBlack, autoWhite, crop, &autoChBlack);

    if (tone.autoStretch)
    {
        outBlack = autoBlack;
        outWhite = autoWhite;
        if (refImage.channels == 3 && tone.neutralizeBackground)
        {
            outChannelBlack = autoChBlack;
            return true;
        }
        outChannelBlack = {outBlack, outBlack, outBlack};
        return false;
    }

    outBlack = tone.blackLevel;
    outWhite = tone.whiteLevel;
    if (refImage.channels == 3 && tone.neutralizeBackground)
    {
        const double bMin = std::min({autoChBlack[0], autoChBlack[1], autoChBlack[2]});
        for (size_t c = 0; c < 3; ++c)
            outChannelBlack[c] = outBlack + (autoChBlack[c] - bMin);
        return true;
    }
    outChannelBlack = {outBlack, outBlack, outBlack};
    return false;
}

namespace {

cv::Mat prepareLevelledFitsMat(const FitsImage& image,
    double black, double white, double brightnessScale,
    const QRect& crop,
    const FitsImage* reference,
    BrightnessLevellingMode levelling,
    bool alignedPixels)
{
    cv::Mat m = croppedView(fitsToMat(image), crop).clone();

    if (reference && reference->valid() && levelling != BrightnessLevellingMode::Off)
    {
        if (reference != &image)
        {
            const cv::Mat refMat = croppedView(fitsToMat(*reference), crop);
            const cv::Mat curLum = matLuminance(m);
            const cv::Mat refLum = matLuminance(refMat);
            const cv::Mat rawValid = buildSourceValidMask(curLum);
            const bool hasInvalidBorder = cv::countNonZero(rawValid) < rawValid.rows * rawValid.cols;
            const bool doPatchy = (levelling == BrightnessLevellingMode::GlobalAndPatchy)
                && alignedPixels && m.size() == refMat.size();
            const BrightnessMatch bm = (levelling == BrightnessLevellingMode::PlanetTarget)
                ? computePlanetTargetMatchMats(curLum, refLum)
                : computeBrightnessMatchMats(curLum, refLum, alignedPixels, /*highlightGuard=*/true);
            m = m * static_cast<float>(bm.gain) + cv::Scalar::all(bm.offset);
            if (hasInvalidBorder)
            {
                cv::Mat invMask;
                cv::bitwise_not(rawValid, invMask);
                m.setTo(cv::Scalar::all(0.0), invMask);
            }

            if (doPatchy && m.cols >= 16 && m.rows >= 16)
            {
                const cv::Mat mLum = matLuminance(m);
                const int gw = std::clamp(m.cols / 24, 4, 12);
                const int gh = std::clamp(m.rows / 24, 4, 9);
                cv::Mat mSmall, rSmall;
                cv::resize(mLum, mSmall, cv::Size(gw, gh), 0, 0, cv::INTER_AREA);
                cv::resize(refLum, rSmall, cv::Size(gw, gh), 0, 0, cv::INTER_AREA);
                const float blackF = static_cast<float>(black);
                const float eps = static_cast<float>(0.04 * std::max(0.05, white - black));
                cv::Mat ratioSmall(gh, gw, CV_32FC1);
                for (int gy = 0; gy < gh; ++gy)
                {
                    const float* mRow = mSmall.ptr<float>(gy);
                    const float* rRow = rSmall.ptr<float>(gy);
                    float* outRow = ratioSmall.ptr<float>(gy);
                    for (int gx = 0; gx < gw; ++gx)
                    {
                        const float rAbove = std::max(0.0f, rRow[gx] - blackF) + eps;
                        const float mAbove = std::max(0.0f, mRow[gx] - blackF) + eps;
                        outRow[gx] = std::clamp(rAbove / mAbove, 0.5f, 3.0f);
                    }
                }
                cv::Mat ratio;
                cv::resize(ratioSmall, ratio, m.size(), 0, 0, cv::INTER_LINEAR);
                const float spanF = static_cast<float>(std::max(1e-5, white - black));
                const float kneeF = 0.85f * spanF;
                const float shoulderF = 0.15f * spanF;
                auto applyHighlightSafeRatio = [&](cv::Mat& plane) {
                    for (int y = 0; y < plane.rows; ++y)
                    {
                        float* pRow = plane.ptr<float>(y);
                        const float* rRow = ratio.ptr<float>(y);
                        for (int x = 0; x < plane.cols; ++x)
                        {
                            const float above = std::max(0.0f, pRow[x] - blackF);
                            const float r = rRow[x];
                            float boosted = above * r;
                            // C1 soft shoulder above 85% of span when boosting locally,
                            // so a bright clear rim next to a sharp cloud edge never burns flat white.
                            if (r > 1.02f && boosted > kneeF)
                            {
                                const float excess = boosted - kneeF;
                                boosted = kneeF + shoulderF * (excess / (excess + shoulderF));
                            }
                            pRow[x] = blackF + boosted;
                        }
                    }
                };
                if (m.channels() == 1)
                {
                    applyHighlightSafeRatio(m);
                }
                else
                {
                    std::vector<cv::Mat> ch;
                    cv::split(m, ch);
                    for (cv::Mat& c : ch) applyHighlightSafeRatio(c);
                    cv::merge(ch, m);
                }
            }
        }
    }
    else if (std::abs(brightnessScale - 1.0) > 1e-6)
    {
        m = m * static_cast<float>(std::clamp(brightnessScale, 0.25, 4.0));
    }
    return m;
}

// Builds a smooth [0, 1] Euclidean distance-feathered mask (1.0 inside target +
// margin, cosine-ramping outward across maskFeatherPx to 0.0 outside) so bright
// planet edges and rings never bleed into the stronger outer moon stretch.
cv::Mat buildRegionMaskMat(const cv::Mat& linearMat, const VideoToneSettings& tone, const QRect& crop)
{
    if (linearMat.empty() || tone.regionMaskMode == RegionMaskMode::Off)
        return {};
    const int w = linearMat.cols;
    const int h = linearMat.rows;
    if (w < 2 || h < 2) return {};

    cv::Mat targetBin = cv::Mat::zeros(h, w, CV_8UC1);
    bool hasAnyTarget = false;

    if (tone.regionMaskMode == RegionMaskMode::AutoBrightTarget)
    {
        const cv::Mat lum = matLuminance(linearMat);
        const cv::Mat valid = buildInnerValidMask(lum);
        targetBin = detectBrightTargetBinaryMask(lum, valid, tone.autoMaskThreshold);
        if (targetBin.empty()) return {};
        hasAnyTarget = true;
    }
    else
    {
        if (!tone.manualRegion || tone.manualRegion->width() < 2 || tone.manualRegion->height() < 2)
            return {};
        QRect r = *tone.manualRegion;
        if (crop.isValid() && !crop.isEmpty())
            r = r.translated(-crop.x(), -crop.y());
        if (tone.regionMaskMode == RegionMaskMode::ManualBox)
        {
            const QRect clipped = r.intersected(QRect(0, 0, w, h));
            if (clipped.width() < 1 || clipped.height() < 1) return {};
            cv::rectangle(targetBin, cv::Rect(clipped.x(), clipped.y(), clipped.width(), clipped.height()),
                cv::Scalar(255), cv::FILLED);
            hasAnyTarget = true;
        }
        else // ManualEllipse
        {
            const double cx = r.x() + r.width() * 0.5;
            const double cy = r.y() + r.height() * 0.5;
            const int rx = std::max(1, static_cast<int>(std::lround(r.width() * 0.5)));
            const int ry = std::max(1, static_cast<int>(std::lround(r.height() * 0.5)));
            cv::ellipse(targetBin, cv::Point(static_cast<int>(std::lround(cx)), static_cast<int>(std::lround(cy))),
                cv::Size(rx, ry), 0.0, 0.0, 360.0, cv::Scalar(255), cv::FILLED);
            hasAnyTarget = cv::countNonZero(targetBin) > 0;
        }
    }

    if (!hasAnyTarget) return {};

    // distanceTransform measures Euclidean distance to the nearest zero pixel;
    // pass inverted mask (0 inside target, 255 outside) so distance grows outward.
    cv::Mat outside = 255 - targetBin;
    cv::Mat dist;
    cv::distanceTransform(outside, dist, cv::DIST_L2, 5);

    const float margin = static_cast<float>(std::clamp(tone.maskMarginPx, 0, 120));
    const float feather = static_cast<float>(std::clamp(tone.maskFeatherPx, 0, 120));
    constexpr float kPi = 3.14159265358979323846f;
    cv::Mat mask(h, w, CV_32FC1);
    for (int y = 0; y < h; ++y)
    {
        const float* dRow = dist.ptr<float>(y);
        float* mRow = mask.ptr<float>(y);
        for (int x = 0; x < w; ++x)
        {
            const float d = dRow[x];
            if (d <= margin)
                mRow[x] = 1.0f;
            else if (feather <= 0.5f || d >= margin + feather)
                mRow[x] = 0.0f;
            else
                mRow[x] = 0.5f * (1.0f + std::cos(kPi * (d - margin) / feather));
        }
    }
    return mask;
}

cv::Mat applyStretchCurve(const cv::Mat& m, double black, double white, StretchCurve curve,
    double gamma, double asinhBeta, const std::array<double, 3>* channelBlack = nullptr,
    double preGain = 1.0)
{
    const double safeSpan = std::max(1e-5, white - black);
    const cv::Scalar blackScalar = (m.channels() == 3 && channelBlack)
        ? cv::Scalar((*channelBlack)[0], (*channelBlack)[1], (*channelBlack)[2])
        : cv::Scalar::all(black);
    const float gainF = static_cast<float>(std::clamp(preGain, 0.5, 50.0));
    cv::Mat scaled = (m - blackScalar) * static_cast<float>(gainF / safeSpan);
    cv::max(scaled, 0.0f, scaled);

    if (curve == StretchCurve::Asinh)
    {
        const float beta = static_cast<float>(std::clamp(asinhBeta, 0.0, 1000.0));
        if (beta <= 1e-4f)
        {
            cv::min(scaled, 1.0f, scaled);
            return scaled;
        }
        const float invDenom = 1.0f / std::asinh(beta);
        if (scaled.channels() == 1)
        {
            for (int y = 0; y < scaled.rows; ++y)
            {
                float* row = scaled.ptr<float>(y);
                for (int x = 0; x < scaled.cols; ++x)
                    row[x] = std::min(1.0f, std::asinh(beta * row[x]) * invDenom);
            }
        }
        else
        {
            // Lupton colour-preserving luminance asinh stretch: scales RGB by
            // stretched-luminance / luminance and preserves hue on highlights.
            for (int y = 0; y < scaled.rows; ++y)
            {
                float* row = scaled.ptr<float>(y);
                for (int x = 0; x < scaled.cols; ++x)
                {
                    const int idx = x * 3;
                    const float r = row[idx];
                    const float g = row[idx + 1];
                    const float b = row[idx + 2];
                    const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                    if (lum > 1e-7f)
                    {
                        const float stretchedLum = std::min(1.0f, std::asinh(beta * lum) * invDenom);
                        const float factor = stretchedLum / lum;
                        float nr = r * factor;
                        float ng = g * factor;
                        float nb = b * factor;
                        const float maxC = std::max({nr, ng, nb});
                        if (maxC > 1.0f)
                        {
                            const float invMax = 1.0f / maxC;
                            nr *= invMax;
                            ng *= invMax;
                            nb *= invMax;
                        }
                        row[idx] = nr;
                        row[idx + 1] = ng;
                        row[idx + 2] = nb;
                    }
                    else
                    {
                        row[idx] = 0.0f;
                        row[idx + 1] = 0.0f;
                        row[idx + 2] = 0.0f;
                    }
                }
            }
        }
        return scaled;
    }

    cv::min(scaled, 1.0f, scaled);
    const double invGamma = 1.0 / std::clamp(gamma, 0.2, 4.0);
    if (std::abs(invGamma - 1.0) > 1e-3)
        cv::pow(scaled, invGamma, scaled);
    return scaled;
}

struct OuterSkyStats {
    std::array<double, 3> median{0.0, 0.0, 0.0};
    std::array<double, 3> sigma{0.0, 0.0, 0.0};
    double lumSigma = 0.0;
    bool valid = false;
};

// Measures per-channel outer sky median and robust MAD-sigma (1.4826 * MAD)
// strictly outside the target mask and inside the valid (non-warp-border) area.
OuterSkyStats measureOuterSkyStats(const cv::Mat& src, const cv::Mat& mask, const cv::Mat& validMask)
{
    OuterSkyStats out;
    if (src.empty()) return out;
    const int ch = src.channels();
    const int stepY = std::max(1, src.rows / 96);
    const int stepX = std::max(1, src.cols / 96);

    auto collect = [&](bool requireOutsideMask) {
        std::array<std::vector<float>, 3> vals;
        const size_t est = static_cast<size_t>((src.rows + stepY - 1) / stepY)
            * static_cast<size_t>((src.cols + stepX - 1) / stepX);
        for (int c = 0; c < ch; ++c) vals[static_cast<size_t>(c)].reserve(est);
        for (int y = 0; y < src.rows; y += stepY)
        {
            const float* sRow = src.ptr<float>(y);
            const float* mRow = (!mask.empty() && requireOutsideMask) ? mask.ptr<float>(y) : nullptr;
            const uint8_t* vRow = !validMask.empty() ? validMask.ptr<uint8_t>(y) : nullptr;
            for (int x = 0; x < src.cols; x += stepX)
            {
                if (vRow && vRow[x] == 0) continue;
                if (mRow && mRow[x] >= 0.05f) continue;
                for (int c = 0; c < ch; ++c)
                    vals[static_cast<size_t>(c)].push_back(sRow[x * ch + c]);
            }
        }
        return vals;
    };

    auto vals = collect(/*requireOutsideMask=*/true);
    if (vals[0].size() < 16)
        vals = collect(/*requireOutsideMask=*/false);
    if (vals[0].size() < 8)
        return out;

    auto medianOf = [](std::vector<float>& v) -> double {
        const size_t mid = v.size() / 2;
        std::nth_element(v.begin(), v.begin() + static_cast<ptrdiff_t>(mid), v.end());
        return static_cast<double>(v[mid]);
    };

    std::vector<float> devs;
    devs.reserve(vals[0].size());
    for (int c = 0; c < ch; ++c)
    {
        auto& vc = vals[static_cast<size_t>(c)];
        const double med = medianOf(vc);
        devs.clear();
        for (float v : vc) devs.push_back(static_cast<float>(std::abs(static_cast<double>(v) - med)));
        const double mad = medianOf(devs);
        out.median[static_cast<size_t>(c)] = med;
        out.sigma[static_cast<size_t>(c)] = 1.4826 * mad;
    }
    if (ch == 1)
    {
        out.median[1] = out.median[2] = out.median[0];
        out.sigma[1] = out.sigma[2] = out.sigma[0];
        out.lumSigma = out.sigma[0];
    }
    else
    {
        out.lumSigma = 0.2126 * out.sigma[0] + 0.7152 * out.sigma[1] + 0.0722 * out.sigma[2];
    }
    out.valid = true;
    return out;
}

cv::Mat applyToneMapping(const cv::Mat& linearMat, double black, double white, double gamma,
    const QRect& crop, const std::array<double, 3>* channelBlack, const VideoToneSettings* toneOpts)
{
    const StretchCurve curve = toneOpts ? toneOpts->stretchCurve : StretchCurve::Gamma;
    const double asinhBeta = toneOpts ? toneOpts->asinhStretch : 0.0;
    cv::Mat inner = applyStretchCurve(linearMat, black, white, curve, gamma, asinhBeta, channelBlack);
    if (!toneOpts || toneOpts->regionMaskMode == RegionMaskMode::Off)
        return inner;

    const cv::Mat mask = buildRegionMaskMat(linearMat, *toneOpts, crop);
    if (mask.empty()) return inner;

    const cv::Mat lumMat = matLuminance(linearMat);
    const cv::Mat rawValidMask = buildSourceValidMask(lumMat);
    const cv::Mat validMask = buildInnerValidMask(lumMat);
    OuterSkyStats sky = measureOuterSkyStats(linearMat, mask, validMask);

    cv::Mat outerSrc = linearMat;
    if (toneOpts->outerDenoise > 0.0)
    {
        cv::Mat denoised;
        // Scale bilateral range sigma to measured sky noise so read grain smooths
        // cleanly without softening faint point-like moons.
        const double baseSigma = sky.valid ? std::max(1e-4, 4.5 * sky.lumSigma) : 0.004;
        const double sigmaColor = std::clamp(baseSigma * toneOpts->outerDenoise, 1e-4, 0.05);
        cv::bilateralFilter(linearMat, denoised, 5, sigmaColor, 1.5);
        outerSrc = std::move(denoised);
        const OuterSkyStats denoisedSky = measureOuterSkyStats(outerSrc, mask, validMask);
        if (denoisedSky.valid) sky = denoisedSky;
    }

    // Match the outer stretch floor to the actual outer sky median + 3*sigma so
    // sky noise never lifts into a bright patch around the target mask, and anchor
    // its zero output to the exact brightness the inner curve assigns to the sky.
    const double span = std::max(1e-5, white - black);
    const double blackShift = std::clamp(toneOpts->outerBlackOffset, 0.0, 0.5) * span;
    double outerBlack = std::min(white - 1e-4, black + blackShift);
    std::array<double, 3> outerChBlack{};
    const std::array<double, 3>* outerChPtr = nullptr;

    if (linearMat.channels() == 3)
    {
        for (int c = 0; c < 3; ++c)
        {
            const size_t cs = static_cast<size_t>(c);
            const double chBase = channelBlack ? (*channelBlack)[cs] : black;
            const double skyFloor = sky.valid ? (sky.median[cs] + 3.0 * sky.sigma[cs]) : chBase;
            outerChBlack[cs] = std::min(white - 1e-4, std::max(chBase, skyFloor) + blackShift);
        }
        outerBlack = std::min({outerChBlack[0], outerChBlack[1], outerChBlack[2]});
        outerChPtr = &outerChBlack;
    }
    else if (sky.valid)
    {
        const double skyFloor = sky.median[0] + 3.0 * sky.sigma[0];
        outerBlack = std::min(white - 1e-4, std::max(black, skyFloor) + blackShift);
    }

    cv::Mat outer = applyStretchCurve(outerSrc, outerBlack, white, StretchCurve::Asinh,
        1.0, toneOpts->outerAsinhStretch, outerChPtr, toneOpts->outerGain);

    // Evaluate what brightness the inner stretch assigns to sky.median so both
    // zones share the exact same background floor across the feather transition.
    if (sky.valid)
    {
        const int ch = linearMat.channels();
        cv::Mat skyPixel(1, 1, ch == 3 ? CV_32FC3 : CV_32FC1);
        if (ch == 3)
            skyPixel.at<cv::Vec3f>(0, 0) = cv::Vec3f(
                static_cast<float>(sky.median[0]),
                static_cast<float>(sky.median[1]),
                static_cast<float>(sky.median[2]));
        else
            skyPixel.at<float>(0, 0) = static_cast<float>(sky.median[0]);
        const cv::Mat innerSkyMat = applyStretchCurve(skyPixel, black, white, curve, gamma, asinhBeta, channelBlack);
        const bool hasInvalidBorder = cv::countNonZero(rawValidMask) < rawValidMask.rows * rawValidMask.cols;
        if (ch == 1)
        {
            const float skyOut = std::clamp(innerSkyMat.at<float>(0, 0), 0.0f, 0.99f);
            if (skyOut > 1e-5f)
            {
                const float scale = 1.0f - skyOut;
                for (int y = 0; y < outer.rows; ++y)
                {
                    float* row = outer.ptr<float>(y);
                    const uint8_t* vRow = hasInvalidBorder ? rawValidMask.ptr<uint8_t>(y) : nullptr;
                    for (int x = 0; x < outer.cols; ++x)
                        row[x] = (vRow && vRow[x] == 0) ? 0.0f : (skyOut + scale * row[x]);
                }
            }
        }
        else
        {
            const cv::Vec3f skyOut = innerSkyMat.at<cv::Vec3f>(0, 0);
            const float s0 = std::clamp(skyOut[0], 0.0f, 0.99f);
            const float s1 = std::clamp(skyOut[1], 0.0f, 0.99f);
            const float s2 = std::clamp(skyOut[2], 0.0f, 0.99f);
            if (s0 > 1e-5f || s1 > 1e-5f || s2 > 1e-5f)
            {
                const float k0 = 1.0f - s0, k1 = 1.0f - s1, k2 = 1.0f - s2;
                for (int y = 0; y < outer.rows; ++y)
                {
                    float* row = outer.ptr<float>(y);
                    const uint8_t* vRow = hasInvalidBorder ? rawValidMask.ptr<uint8_t>(y) : nullptr;
                    for (int x = 0; x < outer.cols; ++x)
                    {
                        const int idx = x * 3;
                        if (vRow && vRow[x] == 0)
                        {
                            row[idx] = row[idx + 1] = row[idx + 2] = 0.0f;
                        }
                        else
                        {
                            row[idx] = s0 + k0 * row[idx];
                            row[idx + 1] = s1 + k1 * row[idx + 1];
                            row[idx + 2] = s2 + k2 * row[idx + 2];
                        }
                    }
                }
            }
        }
    }

    cv::Mat blended;
    blendWithMask(blended, inner, outer, mask);
    return blended;
}

} // namespace

QImage buildRegionMaskOverlayImage(const FitsImage& image, const VideoToneSettings& tone, const QRect& crop)
{
    if (!image.valid() || tone.regionMaskMode == RegionMaskMode::Off) return {};
    const cv::Mat full = fitsToMat(image);
    const cv::Mat view = croppedView(full, crop);
    const cv::Mat mask = buildRegionMaskMat(view, tone, crop);
    if (mask.empty()) return {};

    const int w = mask.cols;
    const int h = mask.rows;
    QImage out(w, h, QImage::Format_ARGB32);
    out.fill(Qt::transparent);

    const auto at = [&](int y, int x) -> float {
        return mask.ptr<float>(std::clamp(y, 0, h - 1))[std::clamp(x, 0, w - 1)];
    };
    for (int y = 0; y < h; ++y)
    {
        QRgb* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        const float* row = mask.ptr<float>(y);
        for (int x = 0; x < w; ++x)
        {
            const float m = row[x];
            if (m >= 0.96f)
            {
                const bool innerEdge = at(y - 1, x) < 0.96f || at(y + 1, x) < 0.96f
                    || at(y, x - 1) < 0.96f || at(y, x + 1) < 0.96f;
                if (innerEdge)
                    dst[x] = qRgba(90, 225, 255, 235);
            }
            else if (m > 0.04f)
            {
                const bool outerEdge = at(y - 1, x) <= 0.04f || at(y + 1, x) <= 0.04f
                    || at(y, x - 1) <= 0.04f || at(y, x + 1) <= 0.04f;
                dst[x] = outerEdge ? qRgba(255, 195, 90, 210) : qRgba(90, 225, 255, 34);
            }
        }
    }
    return out;
}

QImage toneMapFitsToImage(const FitsImage& image,
    double black, double white, double gamma, double brightnessScale,
    const QRect& crop, int maxLongSide,
    const FitsImage* reference,
    BrightnessLevellingMode levelling,
    bool alignedPixels,
    const std::array<double, 3>* channelBlack,
    const VideoToneSettings* toneOpts,
    const VideoExportFraming* framing)
{
    if (!image.valid()) return {};
    const cv::Mat m = prepareLevelledFitsMat(image, black, white, brightnessScale, crop, reference, levelling, alignedPixels);
    cv::Mat scaled = applyToneMapping(m, black, white, gamma, crop, channelBlack, toneOpts);

    if (framing)
    {
        const QRect local = framing->crop.translated(-crop.topLeft());
        if (!QRect(0, 0, scaled.cols, scaled.rows).contains(local)) return {};
        scaled = scaled(cv::Rect(local.x(), local.y(), local.width(), local.height()));
        if (framing->scaledSize != local.size())
        {
            cv::Mat resized;
            cv::resize(scaled, resized, cv::Size(framing->scaledSize.width(), framing->scaledSize.height()), 0, 0,
                framing->nearest ? cv::INTER_NEAREST : cv::INTER_LANCZOS4);
            scaled = std::move(resized);
        }
        if (framing->size != framing->scaledSize)
            scaled = scaled(cv::Rect(0, 0, framing->size.width(), framing->size.height()));
    }
    else if (maxLongSide > 0 && std::max(scaled.cols, scaled.rows) > maxLongSide)
    {
        const double scale = static_cast<double>(maxLongSide) / std::max(scaled.cols, scaled.rows);
        const int nw = std::max(2, static_cast<int>(std::lround(scaled.cols * scale)));
        const int nh = std::max(2, static_cast<int>(std::lround(scaled.rows * scale)));
        cv::Mat resized;
        cv::resize(scaled, resized, cv::Size(nw, nh), 0, 0, cv::INTER_AREA);
        scaled = std::move(resized);
    }

    cv::Mat u8;
    scaled.convertTo(u8, image.channels == 3 ? CV_8UC3 : CV_8UC1, 255.0);
    const QImage::Format fmt = image.channels == 3 ? QImage::Format_RGB888 : QImage::Format_Grayscale8;
    QImage out(u8.cols, u8.rows, fmt);
    const int rowBytes = u8.cols * u8.channels();
    for (int y = 0; y < u8.rows; ++y)
        std::memcpy(out.scanLine(y), u8.ptr<uint8_t>(y), static_cast<size_t>(rowBytes));
    return out;
}

void resolveFrameAutoStretchLevels(const Frame& frame, double& black, double& white)
{
    black = 0.0;
    white = 1.0;
    if (!frameIsWhole(frame) || frame.significantBits < 1 || frame.significantBits > 16
        || static_cast<int>(frame.bayer) < 0 || static_cast<int>(frame.bayer) > 4)
        return;
    const int maxCode = frameMaxCode(frame);
    if (maxCode <= 0) return;
    const AutoStretchCurve curve = computeAutoStretchCurve(frame);
    if (!(curve.white > curve.black)) return;
    black = std::clamp(curve.black / maxCode, 0.0, 0.98);
    white = std::clamp(curve.white / maxCode, black + 0.01, 1.0);
}

QImage toneMapFrameToImage(const Frame& frame, const VideoToneSettings& tone,
    const QRect& crop, QSize outputSize)
{
    cv::Mat linear = frameToLinearMat(frame);
    if (linear.empty()) return {};
    QRect view(0, 0, linear.cols, linear.rows);
    if (crop.isValid() && !crop.isEmpty())
    {
        view = crop.intersected(view);
        if (view.width() < 1 || view.height() < 1) return {};
        linear = linear(cv::Rect(view.x(), view.y(), view.width(), view.height())).clone();
    }
    cv::Mat scaled = applyStretchCurve(linear, tone.blackLevel, tone.whiteLevel,
        tone.stretchCurve, tone.gamma, tone.asinhStretch, nullptr);
    if (outputSize.isValid() && !outputSize.isEmpty()
        && (outputSize.width() != scaled.cols || outputSize.height() != scaled.rows))
    {
        cv::Mat resized;
        cv::resize(scaled, resized, cv::Size(outputSize.width(), outputSize.height()), 0, 0, cv::INTER_LANCZOS4);
        scaled = std::move(resized);
    }
    cv::Mat u8;
    scaled.convertTo(u8, scaled.channels() == 3 ? CV_8UC3 : CV_8UC1, 255.0);
    QImage out(u8.cols, u8.rows, u8.channels() == 3 ? QImage::Format_RGB888 : QImage::Format_Grayscale8);
    if (out.isNull()) return {};
    const int rowBytes = u8.cols * u8.channels();
    for (int y = 0; y < u8.rows; ++y)
        std::memcpy(out.scanLine(y), u8.ptr<uint8_t>(y), static_cast<size_t>(rowBytes));
    return out;
}

Frame fitsToSerFrame(const FitsImage& image,
    bool stretch, double black, double white, double gamma,
    const QRect& crop,
    const FitsImage* reference,
    BrightnessLevellingMode levelling,
    bool alignedPixels,
    const std::array<double, 3>* channelBlack,
    const VideoToneSettings* toneOpts)
{
    Frame out;
    if (!image.valid()) return out;

    cv::Mat m = prepareLevelledFitsMat(image, black, white, 1.0, crop, reference, levelling, alignedPixels);
    cv::Mat norm;
    if (stretch)
    {
        norm = applyToneMapping(m, black, white, gamma, crop, channelBlack, toneOpts);
    }
    else
    {
        norm = m;
        cv::min(norm, 1.0f, norm);
        cv::max(norm, 0.0f, norm);
    }

    out.width = norm.cols;
    out.height = norm.rows;
    out.bayer = BayerPattern::None;
    const auto epoch = std::chrono::system_clock::time_point{};
    out.timestampKnown = image.meta.dateObs != epoch;
    if (out.timestampKnown) out.timestamp = image.meta.dateObs;

    if (image.channels == 3)
    {
        out.format = PixelFormat::RGB888;
        out.significantBits = 8;
        out.alignment = BitAlignment::Low;
        cv::Mat u8;
        norm.convertTo(u8, CV_8UC3, 255.0);
        const size_t rowBytes = static_cast<size_t>(u8.cols) * 3;
        out.data.resize(rowBytes * static_cast<size_t>(u8.rows));
        for (int y = 0; y < u8.rows; ++y)
            std::memcpy(out.data.data() + static_cast<size_t>(y) * rowBytes, u8.ptr<uint8_t>(y), rowBytes);
    }
    else
    {
        out.format = PixelFormat::Mono16;
        out.significantBits = 16;
        out.alignment = BitAlignment::Low;
        cv::Mat u16;
        norm.convertTo(u16, CV_16UC1, 65535.0);
        const size_t rowBytes = static_cast<size_t>(u16.cols) * sizeof(uint16_t);
        out.data.resize(rowBytes * static_cast<size_t>(u16.rows));
        for (int y = 0; y < u16.rows; ++y)
            std::memcpy(out.data.data() + static_cast<size_t>(y) * rowBytes, u16.ptr<uint16_t>(y), rowBytes);
    }
    return out;
}

namespace {

// --- Limb PSF measurement (Feature-84) ------------------------------------------

float bilinearAt(const cv::Mat& m, double x, double y)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    if (x0 < 0 || y0 < 0 || x0 + 1 >= m.cols || y0 + 1 >= m.rows) return std::numeric_limits<float>::quiet_NaN();
    const float fx = static_cast<float>(x - x0);
    const float fy = static_cast<float>(y - y0);
    const float* r0 = m.ptr<float>(y0);
    const float* r1 = m.ptr<float>(y0 + 1);
    return (1 - fy) * ((1 - fx) * r0[x0] + fx * r0[x0 + 1]) + fy * ((1 - fx) * r1[x0] + fx * r1[x0 + 1]);
}

// Fits a + b * Phi((t - t0) / sigma) to an edge profile by Levenberg–Marquardt.
// Returns sigma, or a negative value when the fit fails.
double fitBlurredStep(const std::vector<double>& t, const std::vector<double>& v, double& stepHeight)
{
    const size_t n = t.size();
    const size_t tail = std::max<size_t>(3, n / 6);
    double a = 0.0, top = 0.0;
    for (size_t i = 0; i < tail; ++i) { a += v[i]; top += v[n - 1 - i]; }
    a /= tail;
    top /= tail;
    double p[4] = {a, top - a, 0.0, 1.5};
    double mu = 1e-3;
    const auto residualSum = [&](const double* q) {
        double s = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double z = (t[i] - q[2]) / q[3];
            const double f = q[0] + q[1] * 0.5 * std::erfc(-z / std::sqrt(2.0));
            s += (v[i] - f) * (v[i] - f);
        }
        return s;
    };
    double cost = residualSum(p);
    for (int it = 0; it < 40; ++it)
    {
        double jtj[4][4] = {};
        double jtr[4] = {};
        for (size_t i = 0; i < n; ++i)
        {
            const double z = (t[i] - p[2]) / p[3];
            const double phi = 0.5 * std::erfc(-z / std::sqrt(2.0));
            const double pdf = std::exp(-0.5 * z * z) / std::sqrt(2.0 * 3.14159265358979323846);
            const double r = v[i] - (p[0] + p[1] * phi);
            const double j[4] = {1.0, phi, -p[1] * pdf / p[3], -p[1] * pdf * z / p[3]};
            for (int r1 = 0; r1 < 4; ++r1)
            {
                jtr[r1] += j[r1] * r;
                for (int c1 = 0; c1 < 4; ++c1) jtj[r1][c1] += j[r1] * j[c1];
            }
        }
        // Solve (JtJ + mu diag) delta = Jtr by Gaussian elimination.
        double m[4][5];
        for (int r1 = 0; r1 < 4; ++r1)
        {
            for (int c1 = 0; c1 < 4; ++c1) m[r1][c1] = jtj[r1][c1] + (r1 == c1 ? mu * (jtj[r1][r1] + 1e-12) : 0.0);
            m[r1][4] = jtr[r1];
        }
        bool singular = false;
        for (int c1 = 0; c1 < 4 && !singular; ++c1)
        {
            int pivot = c1;
            for (int r1 = c1 + 1; r1 < 4; ++r1)
                if (std::abs(m[r1][c1]) > std::abs(m[pivot][c1])) pivot = r1;
            if (std::abs(m[pivot][c1]) < 1e-15) { singular = true; break; }
            for (int c2 = 0; c2 < 5; ++c2) std::swap(m[c1][c2], m[pivot][c2]);
            for (int r1 = 0; r1 < 4; ++r1)
            {
                if (r1 == c1) continue;
                const double f = m[r1][c1] / m[c1][c1];
                for (int c2 = c1; c2 < 5; ++c2) m[r1][c2] -= f * m[c1][c2];
            }
        }
        if (singular) return -1.0;
        double trial[4];
        for (int r1 = 0; r1 < 4; ++r1) trial[r1] = p[r1] + m[r1][4] / m[r1][r1];
        trial[3] = std::clamp(trial[3], 0.05, 20.0);
        const double trialCost = residualSum(trial);
        if (trialCost < cost)
        {
            const double gain = cost - trialCost;
            std::copy(trial, trial + 4, p);
            cost = trialCost;
            mu = std::max(1e-7, mu * 0.3);
            if (gain < 1e-12 * std::max(1e-12, cost)) break;
        }
        else
        {
            mu *= 10.0;
            if (mu > 1e6) break;
        }
    }
    stepHeight = p[1];
    if (std::abs(p[2]) > 3.0) return -1.0;
    return p[3];
}

} // namespace

LimbPsfMeasurement measureLimbPsf(const FitsImage& unsharpened, const QRect& area)
{
    LimbPsfMeasurement out;
    if (!unsharpened.valid())
    {
        out.error = "No stack to measure.";
        return out;
    }
    const QRect bounds(0, 0, unsharpened.width, unsharpened.height);
    const QRect region = area.isEmpty() ? bounds : area.intersected(bounds);
    const cv::Mat full = fitsToMat(unsharpened);
    const cv::Mat lum = matLuminance(full(cv::Rect(region.x(), region.y(), region.width(), region.height()))).clone();

    std::vector<float> grid = sampleLuminanceGrid(lum, 128);
    if (grid.size() < 64)
    {
        out.error = "The area is too small to measure.";
        return out;
    }
    std::sort(grid.begin(), grid.end());
    const double sky = quantileOfSorted(grid, 0.05);
    const double disc = quantileOfSorted(grid, 0.99);
    const double jump = disc - sky;
    if (!(jump > 0.02))
    {
        out.error = "No bright limb against dark sky was found.";
        return out;
    }

    cv::Mat smooth, gx, gy;
    cv::GaussianBlur(lum, smooth, cv::Size(0, 0), 1.0);
    cv::Sobel(smooth, gx, CV_32F, 1, 0, 3);
    cv::Sobel(smooth, gy, CV_32F, 0, 1, 3);

    // Candidate edge pixels: on the half-brightness contour, with sky on the dark
    // side and lit surface on the bright side 6 px away.
    struct Candidate { int x; int y; float strength; double nx; double ny; };
    std::vector<Candidate> candidates;
    const float half = static_cast<float>(sky + 0.5 * jump);
    for (int y = 10; y < lum.rows - 10; ++y)
    {
        const float* s0 = smooth.ptr<float>(y);
        const float* s1 = smooth.ptr<float>(y + 1);
        const float* gxr = gx.ptr<float>(y);
        const float* gyr = gy.ptr<float>(y);
        for (int x = 10; x < lum.cols - 10; ++x)
        {
            const bool crossesX = (s0[x] - half) * (s0[x + 1] - half) <= 0.0f;
            const bool crossesY = (s0[x] - half) * (s1[x] - half) <= 0.0f;
            if (!crossesX && !crossesY) continue;
            const double mag = std::hypot(gxr[x], gyr[x]);
            if (mag <= 1e-9) continue;
            const double nx = gxr[x] / mag;
            const double ny = gyr[x] / mag;
            const float dark = bilinearAt(smooth, x - 6.0 * nx, y - 6.0 * ny);
            const float bright = bilinearAt(smooth, x + 6.0 * nx, y + 6.0 * ny);
            if (!std::isfinite(dark) || !std::isfinite(bright)) continue;
            if (dark > sky + 0.15 * jump || bright < sky + 0.6 * jump) continue;
            candidates.push_back({x, y, static_cast<float>(mag), nx, ny});
        }
    }
    if (candidates.size() < 20)
    {
        out.error = "No bright limb against dark sky was found.";
        return out;
    }
    // The sharpest edges are the limb; the terminator and glare are softer.
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.strength > b.strength; });
    candidates.resize(std::max<size_t>(20, candidates.size() / 4));
    // Spread the profiles along the limb: at most one per 3 × 3 px cell.
    std::vector<Candidate> spread;
    std::vector<std::pair<int, int>> used;
    for (const Candidate& c : candidates)
    {
        const std::pair<int, int> cell{c.x / 3, c.y / 3};
        if (std::find(used.begin(), used.end(), cell) != used.end()) continue;
        used.push_back(cell);
        spread.push_back(c);
        if (spread.size() >= 600) break;
    }

    std::vector<double> sigmas;
    std::vector<double> t, v;
    for (const Candidate& c : spread)
    {
        t.clear();
        v.clear();
        for (double s = -8.0; s <= 8.0001; s += 0.25)
        {
            const float value = bilinearAt(lum, c.x + s * c.nx, c.y + s * c.ny);
            if (!std::isfinite(value)) break;
            t.push_back(s);
            v.push_back(value);
        }
        if (t.size() < 60) continue;
        double height = 0.0;
        const double sigma = fitBlurredStep(t, v, height);
        if (sigma >= 0.3 && sigma <= 6.0 && height > 0.3 * jump) sigmas.push_back(sigma);
    }
    if (sigmas.size() < 20)
    {
        out.error = QString("Only %1 profiles across the limb could be fitted; at least 20 are needed.").arg(sigmas.size());
        return out;
    }
    std::sort(sigmas.begin(), sigmas.end());
    const auto at = [&](double q) { return sigmas[static_cast<size_t>(std::lround(q * (sigmas.size() - 1)))]; };
    out.ok = true;
    out.sigma = at(0.5);
    out.lowerQuartile = at(0.25);
    out.upperQuartile = at(0.75);
    out.profiles = static_cast<int>(sigmas.size());
    return out;
}

namespace {

// Feature-87: copies a rectangle of a mono or colour FITS image.
FitsImage cropFitsImage(const FitsImage& image, const QRect& area)
{
    FitsImage out;
    out.width = area.width();
    out.height = area.height();
    out.channels = image.channels;
    out.meta = image.meta;
    const size_t plane = static_cast<size_t>(image.width) * image.height;
    const size_t outPlane = static_cast<size_t>(out.width) * out.height;
    out.pixels.resize(outPlane * image.channels);
    for (int c = 0; c < image.channels; ++c)
    {
        const float* src = image.pixels.data() + static_cast<size_t>(c) * plane;
        float* dst = out.pixels.data() + static_cast<size_t>(c) * outPlane;
        for (int y = 0; y < out.height; ++y)
        {
            const float* row = src + static_cast<size_t>(area.y() + y) * image.width + area.x();
            std::memcpy(dst + static_cast<size_t>(y) * out.width, row, static_cast<size_t>(out.width) * sizeof(float));
        }
    }
    return out;
}

// Feature-87: brightness-normalized detail score in the same form as the
// capture-time burst quality score.
double detailScore(const cv::Mat& lum, const QRect& area)
{
    const QRect r = area.intersected(QRect(0, 0, lum.cols, lum.rows));
    if (r.width() < 8 || r.height() < 8) return 0.0;
    const cv::Mat roi = lum(cv::Rect(r.x(), r.y(), r.width(), r.height())).clone();
    double brightness = 0.0;
    const cv::Mat fg = targetForegroundMask(roi, &brightness);
    if (cv::countNonZero(fg) < 16) return 0.0;
    cv::Mat smoothed, lap;
    cv::GaussianBlur(roi, smoothed, cv::Size(5, 5), 1.0);
    cv::Laplacian(smoothed, lap, CV_32F, 3);
    cv::Mat lapSq = lap.mul(lap);
    const double raw = cv::mean(lapSq, fg)[0];
    constexpr double kDetailBrightnessFloorSq = 0.004;
    const double value = raw / (brightness * brightness + kDetailBrightnessFloorSq);
    return std::isfinite(value) ? value : 0.0;
}

double imageDetail(const FitsImage& image, const QRect& area)
{
    if (!image.valid()) return 0.0;
    const cv::Mat lum = matLuminance(fitsToMat(image));
    return detailScore(lum, area);
}

} // namespace

AutoBlurTarget prepareAutoBlurTarget(const FitsImage& reference, const SharpeningSettings& settings)
{
    AutoBlurTarget out;
    if (!reference.valid())
    {
        out.note = "No reference stack.";
        return out;
    }
    if (!settings.hasDeconvolution())
    {
        out.note = "Deconvolution is off.";
        return out;
    }
    if (settings.psfShape == PsfShape::Image)
    {
        out.note = "Blur matching needs a Gaussian or Moffat blur.";
        return out;
    }
    const int w = reference.width;
    const int h = reference.height;
    constexpr int kPad = 24;
    constexpr int kInnerSide = 192;
    const int innerSide = std::min({kInnerSide, w - 2 * kPad, h - 2 * kPad});
    if (innerSide < 24)
    {
        out.outer = QRect(0, 0, w, h);
        out.inner = out.outer;
    }
    else
    {
        // Centre the padded square where the reference has the most gradient
        // detail, keeping the whole padded area inside the frame.
        const cv::Mat lum = matLuminance(fitsToMat(reference));
        cv::Mat gx, gy, mag, smooth;
        cv::Sobel(lum, gx, CV_32F, 1, 0, 3);
        cv::Sobel(lum, gy, CV_32F, 0, 1, 3);
        cv::magnitude(gx, gy, mag);
        const int box = std::max(5, (innerSide / 2) | 1);
        cv::boxFilter(mag, smooth, CV_32F, cv::Size(box, box));
        const int minCx = kPad + innerSide / 2;
        const int maxCx = w - 1 - kPad - innerSide / 2;
        const int minCy = kPad + innerSide / 2;
        const int maxCy = h - 1 - kPad - innerSide / 2;
        int cx = w / 2;
        int cy = h / 2;
        if (maxCx >= minCx && maxCy >= minCy)
        {
            const cv::Rect centres(minCx, minCy, maxCx - minCx + 1, maxCy - minCy + 1);
            double best = 0.0;
            cv::Point loc;
            cv::minMaxLoc(smooth(centres), nullptr, &best, nullptr, &loc);
            if (best > 1e-9)
            {
                cx = minCx + loc.x;
                cy = minCy + loc.y;
            }
            cx = std::clamp(cx, minCx, maxCx);
            cy = std::clamp(cy, minCy, maxCy);
        }
        out.outer = QRect(cx - innerSide / 2 - kPad, cy - innerSide / 2 - kPad,
            innerSide + 2 * kPad, innerSide + 2 * kPad);
        out.outer = out.outer.intersected(QRect(0, 0, w, h));
        out.inner = out.outer.adjusted(kPad, kPad, -kPad, -kPad);
    }
    if (out.inner.width() < 8 || out.inner.height() < 8 || out.outer.width() < 8 || out.outer.height() < 8)
    {
        out.note = "The comparison area is too small.";
        return out;
    }
    const FitsImage cropped = cropFitsImage(reference, out.outer);
    const FitsImage sharp = applyLinearSharpening(cropped, settings, nullptr);
    out.detail = imageDetail(sharp, out.inner.translated(-out.outer.topLeft()));
    out.ok = out.detail > 0.0 && std::isfinite(out.detail);
    if (!out.ok) out.note = "No detail could be measured on the reference.";
    return out;
}

AutoBlurMatch matchDeconvolutionBlurSize(const FitsImage& stack, const SharpeningSettings& settings,
    const AutoBlurTarget& target)
{
    AutoBlurMatch out;
    out.targetDetail = target.detail;
    if (!stack.valid() || !target.ok)
    {
        out.note = target.note.isEmpty() ? "No comparison area." : target.note;
        return out;
    }
    if (!settings.hasDeconvolution() || settings.psfShape == PsfShape::Image)
    {
        out.note = "Blur matching needs Gaussian or Moffat deconvolution.";
        return out;
    }
    if (!QRect(0, 0, stack.width, stack.height).contains(target.outer))
    {
        out.note = "This stack differs in size from the reference.";
        return out;
    }
    const FitsImage crop = cropFitsImage(stack, target.outer);
    const QRect inner = target.inner.translated(-target.outer.topLeft());
    const auto detailAt = [&](double sigma) {
        SharpeningSettings trial = settings;
        trial.matchBestBlurSize = false;
        trial.psfSigma = sigma;
        const FitsImage sharp = applyLinearSharpening(crop, trial, nullptr);
        return imageDetail(sharp, inner);
    };
    constexpr double kLowestSigma = 0.3;
    constexpr double kHighestSigma = 8.0;
    constexpr double kTolerance = 0.02; // Relative detail difference.
    constexpr int kGridSteps = 10;
    constexpr int kRefineSteps = 5;
    const double targetDetail = target.detail;
    struct Sample { double sigma; double detail; };
    const auto relativeError = [&](double detail) {
        return std::abs(detail - targetDetail) / std::max(targetDetail, 1e-12);
    };
    const double baseSigma = std::clamp(settings.psfSigma, kLowestSigma, kHighestSigma);
    const double baseDetail = detailAt(baseSigma);
    out.baseDetail = baseDetail;
    Sample best{baseSigma, baseDetail};
    double bestError = relativeError(baseDetail);

    // The detail is not monotonic in blur size (too large a value smooths and
    // rings), so sample a geometric grid that includes the user's blur size,
    // then refine around the closest sample.
    std::vector<double> sigmas;
    sigmas.reserve(kGridSteps + 2);
    for (int step = 0; step <= kGridSteps; ++step)
    {
        const double fraction = static_cast<double>(step) / kGridSteps;
        sigmas.push_back(kLowestSigma * std::pow(kHighestSigma / kLowestSigma, fraction));
    }
    sigmas.push_back(baseSigma);
    std::sort(sigmas.begin(), sigmas.end());
    sigmas.erase(std::unique(sigmas.begin(), sigmas.end(), [](double a, double b) {
        return std::abs(a - b) < 0.01;
    }), sigmas.end());
    std::vector<Sample> samples;
    samples.reserve(sigmas.size());
    for (double sigma : sigmas)
    {
        const bool isBase = std::abs(sigma - baseSigma) < 0.005;
        samples.push_back(isBase ? Sample{sigma, baseDetail} : Sample{sigma, detailAt(sigma)});
    }
    int bestIndex = 0;
    for (int i = 0; i < static_cast<int>(samples.size()); ++i)
    {
        const double error = relativeError(samples[static_cast<size_t>(i)].detail);
        if (i == 0 || error < bestError)
        {
            bestError = error;
            bestIndex = i;
        }
    }
    best = samples[static_cast<size_t>(bestIndex)];
    if (bestError > kTolerance)
    {
        double left = bestIndex > 0 ? samples[static_cast<size_t>(bestIndex - 1)].sigma : samples.front().sigma;
        double right = bestIndex + 1 < static_cast<int>(samples.size())
            ? samples[static_cast<size_t>(bestIndex + 1)].sigma : samples.back().sigma;
        for (int iteration = 0; iteration < kRefineSteps && bestError > kTolerance
            && right - left > 0.01; ++iteration)
        {
            const double mid = 0.5 * (left + right);
            const Sample sample{mid, detailAt(mid)};
            const double error = relativeError(sample.detail);
            if (error < bestError)
            {
                bestError = error;
                best = sample;
            }
            if (mid < best.sigma) left = mid;
            else right = mid;
        }
    }
    if (!(best.detail > 0.0) || !std::isfinite(best.detail))
    {
        out.note = "No detail could be measured on this stack.";
        return out;
    }
    out.ok = true;
    out.sigma = std::clamp(best.sigma, kLowestSigma, kHighestSigma);
    out.resultDetail = best.detail;
    out.reachedTarget = bestError <= kTolerance;
    return out;
}
