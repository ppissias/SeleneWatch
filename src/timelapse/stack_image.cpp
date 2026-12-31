#include "timelapse/stack_image.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/imgproc.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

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

FitsImage matToFits(const cv::Mat& m, const FitsMetadata& meta)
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

cv::Mat matLuminance(const cv::Mat& m)
{
    if (m.channels() == 1) return m;
    cv::Mat lum;
    // OpenCV RGB order (we keep R=0, G=1, B=2).
    cv::transform(m, lum, cv::Matx13f(0.2126f, 0.7152f, 0.0722f));
    return lum;
}

// Foreground mask separating illuminated target from dark sky when dark sky is present.
cv::Mat targetForegroundMask(const cv::Mat& lum, double* outTargetMean)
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

cv::Mat largestConnectedArea(const cv::Mat& mask, int minPixels)
{
    cv::Mat labels, stats, centroids;
    const int count = cv::connectedComponentsWithStats(mask, labels, stats, centroids, 8, CV_32S);
    int best = -1, bestArea = std::max(1, minPixels) - 1;
    for (int label = 1; label < count; ++label)
    {
        const int area = stats.at<int>(label, cv::CC_STAT_AREA);
        if (area > bestArea)
        {
            bestArea = area;
            best = label;
        }
    }
    if (best < 0) return {};
    cv::Mat out;
    cv::compare(labels, best, out, cv::CMP_EQ);
    return out;
}

// Estimates subpixel shift needed to align `moving` onto `ref` using a Hann window.
// Returns (dx, dy) such that shifting `moving` by (+dx, +dy) aligns it with `ref`.
cv::Point2d estimateShiftPhase(const cv::Mat& refLum, const cv::Mat& movLum, const cv::Mat& hann, double* outResponse)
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

cv::Mat stackValidMask(const cv::Mat& lum, const FitsMetadata& meta)
{
    const cv::Rect frame(0, 0, lum.cols, lum.rows);
    if (meta.validArea)
    {
        cv::Mat mask = cv::Mat::zeros(lum.size(), CV_8UC1);
        const cv::Rect area = cv::Rect(meta.validArea->x(), meta.validArea->y(),
            meta.validArea->width(), meta.validArea->height()) & frame;
        if (!area.empty()) mask(area).setTo(255);
        return mask;
    }
    cv::Mat mask = buildSourceValidMask(lum);
    const bool moved = meta.shiftX != 0 || meta.shiftY != 0 || meta.rotationDeg != 0;
    if (!moved || cv::countNonZero(mask) < frame.area()) return mask;
    cv::Mat black;
    cv::compare(lum, 0.0f, black, cv::CMP_LE);
    if (cv::countNonZero(black) <= frame.area() * 35 / 100) return mask;
    const double angle = meta.rotationDeg * CV_PI / 180, c = std::cos(angle), s = std::sin(angle);
    const double cx = lum.cols * 0.5, cy = lum.rows * 0.5;
    const cv::Matx23d move(c, -s, cx + meta.shiftX - (c * cx - s * cy), s, c, cy + meta.shiftY - (s * cx + c * cy));
    cv::Mat geometric;
    cv::warpAffine(mask, geometric, move, lum.size(), cv::INTER_NEAREST, cv::BORDER_CONSTANT, cv::Scalar(0));
    return geometric;
}
