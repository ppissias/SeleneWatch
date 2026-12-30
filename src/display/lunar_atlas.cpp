#include "core/frame_intensity.h"
#include "display/lunar_atlas.h"
#include "display/lunar_atlas_painter.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <limits>
#include <set>

namespace
{
constexpr double kMoonRadiusKm = 1737.4;
constexpr double kMeanKmPerArcsec = 1.864; // 384,400 km * pi / (180 * 3600)
constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

cv::Mat frameToFloatGray(const Frame& f)
{
    cv::Mat out(f.height, f.width, CV_32FC1);
    const int shift = frameBitShift(f);
    for (int y = 0; y < f.height; ++y)
    {
        float* dst = out.ptr<float>(y);
        const uint8_t* row = f.data.data() + size_t(y) * f.width * bytesPerPixel(f.format);
        if (f.format == PixelFormat::Mono8)
        {
            for (int x = 0; x < f.width; ++x)
                dst[x] = static_cast<float>(row[x]);
        }
        else if (f.format == PixelFormat::Mono16)
        {
            for (int x = 0; x < f.width; ++x)
            {
                dst[x] = static_cast<float>(mono16Sample(row + 2 * x, shift));
            }
        }
        else // RGB888
        {
            for (int x = 0; x < f.width; ++x)
                dst[x] = 0.299f * row[3 * x] + 0.587f * row[3 * x + 1] + 0.114f * row[3 * x + 2];
        }
    }
    return out;
}

float matPercentile(const cv::Mat& gray32, const cv::Mat& mask8, double p)
{
    std::vector<float> vals;
    const int step = std::max(1, static_cast<int>(std::sqrt(double(gray32.rows) * gray32.cols / 65536.0)));
    vals.reserve(size_t((gray32.rows / step + 1) * (gray32.cols / step + 1)));
    for (int y = 0; y < gray32.rows; y += step)
    {
        const float* row = gray32.ptr<float>(y);
        const uint8_t* mrow = mask8.empty() ? nullptr : mask8.ptr<uint8_t>(y);
        for (int x = 0; x < gray32.cols; x += step)
            if (!mrow || mrow[x] != 0)
                vals.push_back(row[x]);
    }
    if (vals.empty())
        return 0.0f;
    const size_t idx = std::clamp(size_t(std::llround((p / 100.0) * (vals.size() - 1))), size_t(0), vals.size() - 1);
    std::nth_element(vals.begin(), vals.begin() + static_cast<ptrdiff_t>(idx), vals.end());
    return vals[idx];
}

QByteArray encodeJpegB64(const cv::Mat& img8)
{
    std::vector<uchar> buf;
    if (!cv::imencode(".jpg", img8, buf, {cv::IMWRITE_JPEG_QUALITY, 88}))
        return {};
    return QByteArray(reinterpret_cast<const char*>(buf.data()), static_cast<qsizetype>(buf.size())).toBase64();
}

// Downsamples a frame to a small float greyscale matrix for fast phase correlation.
cv::Mat toTrackMat(const Frame& f, double& scaleOut)
{
    cv::Mat gray = frameToFloatGray(f);
    if (f.bayer != BayerPattern::None && f.format != PixelFormat::RGB888)
        cv::blur(gray, gray, cv::Size(2, 2));
    const int maxDim = std::max(f.width, f.height);
    scaleOut = maxDim > 384 ? (384.0 / maxDim) : 1.0;
    if (scaleOut < 1.0)
    {
        cv::Mat small;
        cv::resize(gray, small, cv::Size(), scaleOut, scaleOut, cv::INTER_AREA);
        return small;
    }
    return gray;
}

// Wraps cv::phaseCorrelate on cloned inputs because OpenCV multiplies src1 and
// src2 by the Hann window in place whenever their dimensions already match
// getOptimalDFTSize (e.g. 384x288, 512x384, 192x160), which would otherwise
// progressively attenuate and corrupt reused reference images.
cv::Point2d safePhaseCorrelate(const cv::Mat& src1, const cv::Mat& src2,
    const cv::Mat& window, double* response)
{
    cv::Mat a = src1.clone();
    cv::Mat b = src2.clone();
    return cv::phaseCorrelate(a, b, window, response);
}
} // namespace

std::optional<SelenographicCoord> LunarView::unproject(double px, double py, double shiftDx, double shiftDy) const
{
    if (!valid || radiusPx <= 0.0)
        return std::nullopt;
    const double rho = rhoDeg * kDegToRad;
    const double lon0 = lon0Deg * kDegToRad;
    const double lat0 = lat0Deg * kDegToRad;

    const double dx = (px - (cx + shiftDx)) / radiusPx;
    const double dy = -(py - (cy + shiftDy)) / radiusPx;
    const double xs = parity * (dx * std::cos(rho) + dy * std::sin(rho));
    const double ys = -dx * std::sin(rho) + dy * std::cos(rho);
    const double r2 = xs * xs + ys * ys;
    if (r2 > 1.0)
        return std::nullopt;

    const double zs = std::sqrt(std::max(0.0, 1.0 - r2));
    const double lat = std::asin(std::clamp(zs * std::sin(lat0) + ys * std::cos(lat0), -1.0, 1.0));
    double lon = lon0 + std::atan2(xs, zs * std::cos(lat0) - ys * std::sin(lat0));
    lon = std::fmod(lon * kRadToDeg + 540.0, 360.0) - 180.0;
    return SelenographicCoord{lat * kRadToDeg, lon};
}

std::optional<double> LunarView::solarElevationDeg(double lonDeg, double latDeg) const
{
    if (!valid || !hasSun)
        return std::nullopt;
    const double lat = latDeg * kDegToRad;
    const double lon = lonDeg * kDegToRad;
    const double slat = sunLatDeg * kDegToRad;
    const double slon = sunLonDeg * kDegToRad;
    const double sinAlt = std::sin(lat) * std::sin(slat) + std::cos(lat) * std::cos(slat) * std::cos(lon - slon);
    return std::asin(std::clamp(sinAlt, -1.0, 1.0)) * kRadToDeg;
}

double LunarView::foreshortening(double lonDeg, double latDeg) const
{
    if (!valid)
        return 1.0;
    const double lat = latDeg * kDegToRad;
    const double lon = lonDeg * kDegToRad;
    const double lat0 = lat0Deg * kDegToRad;
    const double lon0 = lon0Deg * kDegToRad;
    const double zs = std::sin(lat0) * std::sin(lat) + std::cos(lat0) * std::cos(lat) * std::cos(lon - lon0);
    return std::clamp(zs, 0.08, 1.0);
}

bool LunarView::scaleConsistentWith(std::optional<double> arcsecPerPixel, QString* noteOut) const
{
    if (!valid || scaleKmPerPx <= 0.0 || !arcsecPerPixel || *arcsecPerPixel <= 0.0)
    {
        if (noteOut)
            *noteOut = "optics pixel scale unrecorded";
        return true;
    }
    const double expected = *arcsecPerPixel * kMeanKmPerArcsec;
    const double ratio = scaleKmPerPx / expected;
    if (ratio >= 0.65 && ratio <= 1.45)
    {
        if (noteOut)
            *noteOut = QString("consistent with %1″/px (~%2 km/px)")
                           .arg(*arcsecPerPixel, 0, 'f', 3)
                           .arg(expected, 0, 'f', 2);
        return true;
    }
    if (noteOut)
        *noteOut = QString("MISMATCH vs %1″/px (expected ~%2 km/px)")
                       .arg(*arcsecPerPixel, 0, 'f', 3)
                       .arg(expected, 0, 'f', 2);
    return false;
}

LunarView parseSkySolverMoonResponse(const QByteArray& jsonBytes,
    int solveWidth, int solveHeight, int nativeWidth, int nativeHeight, const QString& variant)
{
    LunarView v;
    v.variant = variant;
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject())
    {
        v.error = "Invalid JSON response from SkySolver";
        return v;
    }
    const QJsonObject root = doc.object();
    v.solved = root.value("solved").toBool(false);
    v.verdict = root.value("verdict").toString("unsure");
    v.path = root.value("path").toString("none");
    v.error = root.value("error").toString();
    v.confidence = root.value("confidence").toDouble(0.0);
    v.runnerUp = root.value("runner_up").toDouble(0.0);

    const QJsonValue viewVal = root.value("view");
    if (!viewVal.isObject())
        return v;
    const QJsonObject viewObj = viewVal.toObject();
    const double sx = (solveWidth > 0 && nativeWidth > 0) ? (double(nativeWidth) / solveWidth) : 1.0;
    const double sy = (solveHeight > 0 && nativeHeight > 0) ? (double(nativeHeight) / solveHeight) : 1.0;
    const double sAvg = 0.5 * (sx + sy);

    v.cx = viewObj.value("cx").toDouble() * sx;
    v.cy = viewObj.value("cy").toDouble() * sy;
    v.radiusPx = viewObj.value("R").toDouble() * sAvg;
    v.rhoDeg = viewObj.value("rho").toDouble();
    v.parity = viewObj.value("par").toInt(1) < 0 ? -1 : 1;
    v.lon0Deg = viewObj.value("lon0").toDouble();
    v.lat0Deg = viewObj.value("lat0").toDouble();
    const double solveScale = root.value("scale_km_px").toDouble(0.0);
    v.scaleKmPerPx = solveScale > 0.0 ? (solveScale / sAvg) : (v.radiusPx > 0.0 ? kMoonRadiusKm / v.radiusPx : 0.0);
    v.valid = v.radiusPx > 1.0 && std::isfinite(v.cx) && std::isfinite(v.cy);

    if (root.value("sun").isObject())
    {
        const QJsonObject sun = root.value("sun").toObject();
        v.hasSun = sun.contains("lon") && sun.contains("lat");
        v.sunLonDeg = sun.value("lon").toDouble();
        v.sunLatDeg = sun.value("lat").toDouble();
    }
    if (root.value("phase").isObject())
    {
        const QJsonObject ph = root.value("phase").toObject();
        v.phaseName = ph.value("name").toString();
        v.phaseFraction = ph.value("fraction").toDouble();
        v.waxing = ph.value("waxing").toBool();
    }
    if (root.value("frame").isObject())
    {
        const QJsonObject fr = root.value("frame").toObject();
        if (fr.value("center").isObject())
        {
            const QJsonObject c = fr.value("center").toObject();
            v.frameCenter = SelenographicCoord{c.value("lat").toDouble(), c.value("lon").toDouble()};
        }
    }
    return v;
}

bool isAcceptableLunarSolution(const LunarView& view)
{
    if (!view.valid || view.radiusPx <= 1.0 || !std::isfinite(view.cx) || !std::isfinite(view.cy))
        return false;
    const bool isLocal = view.path.startsWith(QStringLiteral("local"));
    if (isLocal)
    {
        if (view.confidence < 0.35)
            return false;
        const bool unambiguous = (view.runnerUp <= 0.0)
            || (view.confidence >= 1.25 * view.runnerUp && (view.confidence - view.runnerUp) >= 0.08);
        if (!unambiguous)
            return false;
        if (view.solved)
            return true;
        return view.confidence >= 0.45 && view.confidence >= 1.5 * std::max(view.runnerUp, 0.001);
    }
    if (view.solved)
        return view.runnerUp <= 0.0 || view.confidence >= 1.35 * view.runnerUp;
    return view.confidence >= 0.15 && view.confidence >= 2.2 * std::max(view.runnerUp, 0.001);
}

namespace
{
// The weakest match of two single frames that counts.
constexpr double kMinFrameResponse = 0.06;

bool measureShift(const cv::Mat& refGray, const cv::Mat& movGray, double minResponse, double& dxOut, double& dyOut, double& corrOut)
{
    const double alignScale = std::min(1.0, 512.0 / std::max(refGray.cols, refGray.rows));
    cv::Mat refSmall, movSmall;
    if (alignScale < 1.0)
    {
        cv::resize(refGray, refSmall, cv::Size(), alignScale, alignScale, cv::INTER_AREA);
        cv::resize(movGray, movSmall, refSmall.size(), 0, 0, cv::INTER_AREA);
    }
    else
    {
        refSmall = refGray;
        movSmall = movGray;
    }
    cv::Mat hann;
    cv::createHanningWindow(hann, refSmall.size(), CV_32F);
    double response = 0.0;
    const cv::Point2d shift = safePhaseCorrelate(refSmall, movSmall, hann, &response);
    const double dx = shift.x / alignScale;
    const double dy = shift.y / alignScale;
    const double maxShift = 0.30 * std::min(refGray.cols, refGray.rows);
    if (response < minResponse || !std::isfinite(dx) || !std::isfinite(dy)
        || std::abs(dx) > maxShift || std::abs(dy) > maxShift)
    {
        corrOut = response;
        return false;
    }
    dxOut = dx;
    dyOut = dy;
    corrOut = response;
    return true;
}

// The mean of the frames up to radius before and after this one.
cv::Mat averageAround(const std::vector<FramePtr>& frames, ptrdiff_t at, ptrdiff_t radius)
{
    const Frame& middle = *frames[at];
    cv::Mat sum = cv::Mat::zeros(middle.height, middle.width, CV_32FC1);
    int count = 0;
    for (ptrdiff_t i = std::max<ptrdiff_t>(0, at - radius); i <= std::min(at + radius, std::ssize(frames) - 1); ++i)
    {
        if (frames[i]->width != middle.width || frames[i]->height != middle.height) continue;
        sum += frameToFloatGray(*frames[i]);
        ++count;
    }
    return sum / count;
}

// Fills these places with the brightness around them, so that nothing in them can match.
void leaveOut(cv::Mat& gray, const std::vector<QRect>& places)
{
    const cv::Rect all(0, 0, gray.cols, gray.rows);
    for (const QRect& place : places)
    {
        // The light of a flash reaches farther than the pixels that passed the threshold.
        const int margin = std::max({6, place.width() / 2, place.height() / 2});
        const cv::Rect inner = cv::Rect(place.x() - margin, place.y() - margin, place.width() + 2 * margin, place.height() + 2 * margin) & all;
        const cv::Rect outer = cv::Rect(inner.x - 4, inner.y - 4, inner.width + 8, inner.height + 8) & all;
        const int around = outer.area() - inner.area();
        if (inner.empty() || around <= 0) continue;
        gray(inner).setTo((cv::sum(gray(outer))[0] - cv::sum(gray(inner))[0]) / around);
    }
}
} // namespace

bool measureFrameShiftToReference(const Frame& refFrame, const Frame& frame,
    double& dxOut, double& dyOut, double& corrOut)
{
    dxOut = 0.0;
    dyOut = 0.0;
    corrOut = 0.0;
    if (refFrame.width < 32 || refFrame.height < 32
        || frame.width != refFrame.width || frame.height != refFrame.height)
    {
        return false;
    }
    if (&frame == &refFrame)
    {
        corrOut = 1.0;
        return true;
    }
    return measureShift(frameToFloatGray(refFrame), frameToFloatGray(frame), kMinFrameResponse, dxOut, dyOut, corrOut);
}

bool measureClipShiftToReference(const std::vector<FramePtr>& frames, const Frame& refFrame, const Frame& frame,
    const std::vector<QRect>& flashes, double& dxOut, double& dyOut, double& corrOut)
{
    dxOut = dyOut = corrOut = 0.0;
    if (refFrame.width < 32 || refFrame.height < 32 || frame.width != refFrame.width || frame.height != refFrame.height) return false;
    if (&frame == &refFrame)
    {
        corrOut = 1.0;
        return true;
    }
    const auto shiftBetween = [&](cv::Mat reference, cv::Mat moved, double minResponse) {
        leaveOut(reference, flashes);
        leaveOut(moved, flashes);
        return measureShift(reference, moved, minResponse, dxOut, dyOut, corrOut);
    };
    const auto indexOf = [&](const Frame& wanted) {
        return std::find_if(frames.begin(), frames.end(), [&](const FramePtr& f) { return f.get() == &wanted; }) - frames.begin();
    };
    const ptrdiff_t ref = indexOf(refFrame), at = indexOf(frame);
    const ptrdiff_t apart = std::abs(at - ref);
    // Frames this close have no others that belong to only one of them.
    if (ref == std::ssize(frames) || at == std::ssize(frames) || apart < 3)
        return shiftBetween(frameToFloatGray(refFrame), frameToFloatGray(frame), kMinFrameResponse);
    // A frame in both averages would match itself, at no shift.
    const ptrdiff_t radius = std::min<ptrdiff_t>(7, (apart - 1) / 2);
    // Two pictures of pure noise reach 0.13. Real clips of the earthlit Moon
    // reach 0.5 and more when the frames are at least half a second apart.
    constexpr double kMinResponse = 0.2;
    return shiftBetween(averageAround(frames, ref, radius), averageAround(frames, at, radius), kMinResponse);
}

namespace
{

// Raw colour has a pattern of 2 x 2 pixels, which is no detail of the Moon.
void smoothRawColour(cv::Mat& gray, const Frame& frame)
{
    if (frame.bayer != BayerPattern::None && frame.format != PixelFormat::RGB888)
        cv::blur(gray, gray, cv::Size(2, 2));
}

constexpr int kMaxSolveImageSide = 1280;

bool limitSolveImageSize(cv::Mat& image)
{
    const int maxDim = std::max(image.cols, image.rows);
    if (maxDim <= kMaxSolveImageSide)
        return true;
    const double scale = double(kMaxSolveImageSide) / maxDim;
    if (cvRound(std::min(image.cols, image.rows) * scale) == 0)
        return false;
    cv::resize(image, image, cv::Size(), scale, scale, cv::INTER_AREA);
    return true;
}

MoonSolveStack encodeMoonSolveStack(const cv::Mat& stack, int nativeWidth, int nativeHeight,
    int count, bool includeGlareFlat);

} // namespace

MoonSolveStack buildMoonSolveStack(const std::vector<FramePtr>& frames,
    const Frame& refFrame, bool includeGlareFlat, int maxSampledFrames,
    const std::atomic<uint64_t>* activeGeneration, uint64_t expectedGeneration)
{
    const auto isCancelled = [&]() {
        return activeGeneration
            && activeGeneration->load(std::memory_order_acquire) != expectedGeneration;
    };
    if (frames.empty() || refFrame.width < 8 || refFrame.height < 8 || isCancelled())
        return {};

    const size_t total = frames.size();
    const size_t step = std::max<size_t>(1, total / static_cast<size_t>(std::max(1, maxSampledFrames)));
    cv::Mat refGray = frameToFloatGray(refFrame);
    cv::Mat acc = cv::Mat::zeros(refFrame.height, refFrame.width, CV_32FC1);

    const bool doAlign = refFrame.width >= 32 && refFrame.height >= 32 && total > 1;
    const double alignScale = doAlign ? std::min(1.0, 512.0 / std::max(refFrame.width, refFrame.height)) : 1.0;
    cv::Mat refSmall, hann;
    if (doAlign)
    {
        if (alignScale < 1.0)
            cv::resize(refGray, refSmall, cv::Size(), alignScale, alignScale, cv::INTER_AREA);
        else
            refSmall = refGray.clone();
        cv::createHanningWindow(hann, refSmall.size(), CV_32F);
    }

    int count = 0;
    for (size_t idx = 0; idx < total; idx += step)
    {
        if (isCancelled())
            return {};
        const Frame& f = *frames[idx];
        if (f.width != refFrame.width || f.height != refFrame.height)
            continue;
        cv::Mat gray = (&f == &refFrame) ? refGray : frameToFloatGray(f);
        if (doAlign && &f != &refFrame)
        {
            cv::Mat small;
            if (alignScale < 1.0)
                cv::resize(gray, small, refSmall.size(), 0, 0, cv::INTER_AREA);
            else
                small = gray;
            double response = 0.0;
            const cv::Point2d shift = safePhaseCorrelate(refSmall, small, hann, &response);
            const double dx = shift.x / alignScale;
            const double dy = shift.y / alignScale;
            if (response >= 0.05 && std::isfinite(dx) && std::isfinite(dy)
                && std::abs(dx) < 64.0 && std::abs(dy) < 64.0)
            {
                cv::Mat warped;
                const cv::Matx23f M(1.0f, 0.0f, float(-dx), 0.0f, 1.0f, float(-dy));
                cv::warpAffine(gray, warped, M, gray.size(), cv::INTER_LINEAR, cv::BORDER_REPLICATE);
                acc += warped;
                ++count;
            }
        }
        else
        {
            acc += gray;
            ++count;
        }
    }
    if (isCancelled())
        return {};
    if (count == 0)
    {
        acc = refGray.clone();
        count = 1;
    }

    cv::Mat stack = acc / static_cast<float>(count);
    smoothRawColour(stack, refFrame);
    if (!limitSolveImageSize(stack))
        return {};
    return encodeMoonSolveStack(stack, refFrame.width, refFrame.height, count, includeGlareFlat);
}

namespace
{

MoonSolveStack encodeMoonSolveStack(const cv::Mat& stack, int nativeWidth, int nativeHeight,
    int count, bool includeGlareFlat)
{
    MoonSolveStack result;
    result.width = stack.cols;
    result.height = stack.rows;
    result.nativeWidth = nativeWidth;
    result.nativeHeight = nativeHeight;
    result.stackedFrames = count;

    // Natural linear stretch (0.5-99.8%): solves sunlit close-ups, full disk, and bright earthshine cleanly.
    const float natLo = matPercentile(stack, {}, 0.5);
    const float natHi = std::max(natLo + 1.0f, matPercentile(stack, {}, 99.8));
    cv::Mat natImg(stack.rows, stack.cols, CV_8UC1);
    for (int y = 0; y < stack.rows; ++y)
    {
        const float* src = stack.ptr<float>(y);
        uint8_t* dst = natImg.ptr<uint8_t>(y);
        for (int x = 0; x < stack.cols; ++x)
        {
            const double norm = std::clamp(double(src[x] - natLo) / double(natHi - natLo), 0.0, 1.0);
            dst[x] = static_cast<uint8_t>(std::clamp(std::llround(norm * 255.0), 0LL, 255LL));
        }
    }
    result.naturalJpegB64 = encodeJpegB64(natImg);

    // Asinh + CLAHE stretch: preserves natural dark limb and pulls out faint earthshine features.
    const float lo = natLo;
    const float hi = std::max(lo + 1.0f, matPercentile(stack, {}, 99.9));
    cv::Mat claheImg(stack.rows, stack.cols, CV_8UC1);
    const double beta = 15.0;
    const double invDenom = 1.0 / std::asinh(beta);
    for (int y = 0; y < stack.rows; ++y)
    {
        const float* src = stack.ptr<float>(y);
        uint8_t* dst = claheImg.ptr<uint8_t>(y);
        for (int x = 0; x < stack.cols; ++x)
        {
            const double norm = std::clamp(double(src[x] - lo) / double(hi - lo), 0.0, 1.0);
            dst[x] = static_cast<uint8_t>(std::clamp(std::llround(std::asinh(beta * norm) * invDenom * 255.0), 0LL, 255LL));
        }
    }
    if (stack.cols >= 16 && stack.rows >= 16)
    {
        auto clahe = cv::createCLAHE(3.0, cv::Size(8, 8));
        clahe->apply(claheImg, claheImg);
    }
    result.claheJpegB64 = encodeJpegB64(claheImg);

    // Optional solver-only 1D column destripe + dark-side-only glow division + CLAHE
    // for glare-heavy and ultra-faint earthshine views (never touches raw evidence).
    if (includeGlareFlat)
    {
        double minV = 0.0, maxV = 0.0;
        cv::minMaxLoc(stack, &minV, &maxV);
        const float p50 = matPercentile(stack, {}, 50.0);
        const float p995 = matPercentile(stack, {}, 99.5);
        const bool hasSatCrescent = (maxV >= 220.0) && (p995 >= 0.85f * static_cast<float>(maxV))
            && (p995 > p50 * 2.8f);

        cv::Mat satRaw(stack.rows, stack.cols, CV_8UC1, cv::Scalar(0));
        cv::Mat satMask(stack.rows, stack.cols, CV_8UC1, cv::Scalar(0));
        if (hasSatCrescent)
        {
            const float satThr = 0.82f * static_cast<float>(maxV);
            for (int y = 0; y < stack.rows; ++y)
            {
                const float* src = stack.ptr<float>(y);
                uint8_t* dst = satRaw.ptr<uint8_t>(y);
                for (int x = 0; x < stack.cols; ++x)
                    if (src[x] >= satThr) dst[x] = 255;
            }
            const int dilR = std::clamp(std::min(stack.rows, stack.cols) / 100, 4, 12);
            cv::Mat k = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(2 * dilR + 1, 2 * dilR + 1));
            cv::dilate(satRaw, satMask, k);
        }

        // Solver-only 1D vertical column destriping removes narrow CMOS fixed-pattern
        // column bias that can rival faint earthshine contrast (<15 ADU).
        cv::Mat work = stack.clone();
        if (stack.cols >= 64 && stack.rows >= 32)
        {
            std::vector<float> colMed(static_cast<size_t>(stack.cols), 0.0f);
            std::vector<uint8_t> colValid(static_cast<size_t>(stack.cols), 0);
            std::vector<float> colSamples;
            const int yStep = std::max(1, stack.rows / 160);
            colSamples.reserve(static_cast<size_t>(stack.rows / yStep + 2));
            for (int x = 0; x < stack.cols; ++x)
            {
                colSamples.clear();
                for (int y = 0; y < stack.rows; y += yStep)
                {
                    if (satMask.at<uint8_t>(y, x) == 0)
                        colSamples.push_back(work.at<float>(y, x));
                }
                if (colSamples.size() >= 12)
                {
                    const size_t mid = colSamples.size() / 2;
                    std::nth_element(colSamples.begin(), colSamples.begin() + mid, colSamples.end());
                    colMed[static_cast<size_t>(x)] = colSamples[mid];
                    colValid[static_cast<size_t>(x)] = 1;
                }
            }
            std::vector<float> residual(static_cast<size_t>(stack.cols), 0.0f);
            std::vector<float> absRes;
            absRes.reserve(static_cast<size_t>(stack.cols));
            constexpr int kWin = 15;
            std::vector<float> nbr;
            nbr.reserve(2 * kWin + 1);
            for (int x = 0; x < stack.cols; ++x)
            {
                if (!colValid[static_cast<size_t>(x)]) continue;
                nbr.clear();
                for (int nx = std::max(0, x - kWin); nx <= std::min(stack.cols - 1, x + kWin); ++nx)
                    if (colValid[static_cast<size_t>(nx)]) nbr.push_back(colMed[static_cast<size_t>(nx)]);
                if (nbr.size() < 7) continue;
                const size_t mid = nbr.size() / 2;
                std::nth_element(nbr.begin(), nbr.begin() + mid, nbr.end());
                const float r = colMed[static_cast<size_t>(x)] - nbr[mid];
                residual[static_cast<size_t>(x)] = r;
                absRes.push_back(std::abs(r));
            }
            if (absRes.size() >= 16)
            {
                const size_t mid = absRes.size() / 2;
                std::nth_element(absRes.begin(), absRes.begin() + mid, absRes.end());
                const float mad = absRes[mid] * 1.4826f;
                const float clampLim = std::max(1.5f, 4.0f * mad);
                if (mad > 1e-4f)
                {
                    for (int y = 0; y < work.rows; ++y)
                    {
                        float* row = work.ptr<float>(y);
                        const uint8_t* sm = satMask.ptr<uint8_t>(y);
                        for (int x = 0; x < work.cols; ++x)
                        {
                            if (sm[x] == 0)
                                row[x] -= std::clamp(residual[static_cast<size_t>(x)], -clampLim, clampLim);
                        }
                    }
                }
            }
        }

        cv::Mat unsatMask(stack.rows, stack.cols, CV_8UC1);
        cv::bitwise_not(satMask, unsatMask);

        const float sky = matPercentile(work, unsatMask, 2.0);
        const float unsatHi = std::max(sky + 1.0f, matPercentile(work, unsatMask, 98.5));
        const float thr = sky + std::max(0.4f, 0.08f * (unsatHi - sky));
        cv::Mat diskMask(stack.rows, stack.cols, CV_8UC1, cv::Scalar(0));
        int diskPixels = 0;
        for (int y = 0; y < stack.rows; ++y)
        {
            const float* src = work.ptr<float>(y);
            const uint8_t* um = unsatMask.ptr<uint8_t>(y);
            uint8_t* dst = diskMask.ptr<uint8_t>(y);
            for (int x = 0; x < stack.cols; ++x)
            {
                const bool inDisk = (um[x] != 0) && (src[x] > thr);
                dst[x] = inDisk ? 255 : 0;
                if (inDisk) ++diskPixels;
            }
        }
        if (diskPixels >= 64)
        {
            cv::Mat df;
            diskMask.convertTo(df, CV_32FC1, 1.0 / 255.0);
            cv::Mat excess(stack.rows, stack.cols, CV_32FC1);
            for (int y = 0; y < stack.rows; ++y)
            {
                const float* srow = work.ptr<float>(y);
                float* erow = excess.ptr<float>(y);
                for (int x = 0; x < stack.cols; ++x)
                    erow[x] = std::max(0.0f, srow[x] - sky);
            }
            const double sigma = std::max(4.0, 0.09 * std::max(stack.rows, stack.cols));
            cv::Mat num, den;
            cv::GaussianBlur(excess.mul(df), num, cv::Size(0, 0), sigma);
            cv::GaussianBlur(df, den, cv::Size(0, 0), sigma);
            cv::Mat ratio(stack.rows, stack.cols, CV_32FC1, cv::Scalar(0.0f));
            for (int y = 0; y < stack.rows; ++y)
            {
                const float* erow = excess.ptr<float>(y);
                const float* nrow = num.ptr<float>(y);
                const float* drow = den.ptr<float>(y);
                const uint8_t* mrow = diskMask.ptr<uint8_t>(y);
                float* rrow = ratio.ptr<float>(y);
                for (int x = 0; x < stack.cols; ++x)
                {
                    if (mrow[x])
                    {
                        const float glow = nrow[x] / (drow[x] + 1e-4f);
                        rrow[x] = erow[x] / std::max(glow, 0.5f);
                    }
                }
            }
            const float rlo = matPercentile(ratio, diskMask, 2.0);
            const float rhi = std::max(rlo + 1e-4f, matPercentile(ratio, diskMask, 98.5));
            const float edgeLo = sky + 0.3f;
            const float edgeSpan = std::max(1.2f, thr - sky);
            cv::Mat flatImg(stack.rows, stack.cols, CV_8UC1);
            for (int y = 0; y < stack.rows; ++y)
            {
                const float* srow = work.ptr<float>(y);
                const float* rrow = ratio.ptr<float>(y);
                const uint8_t* sr = satRaw.ptr<uint8_t>(y);
                const uint8_t* sm = satMask.ptr<uint8_t>(y);
                uint8_t* dst = flatImg.ptr<uint8_t>(y);
                for (int x = 0; x < stack.cols; ++x)
                {
                    if (sr[x] != 0)
                    {
                        dst[x] = 255;
                        continue;
                    }
                    if (sm[x] != 0)
                    {
                        dst[x] = 240;
                        continue;
                    }
                    if (srow[x] <= edgeLo)
                    {
                        dst[x] = 0;
                        continue;
                    }
                    const double rnorm = std::clamp(double(rrow[x] - rlo) / double(rhi - rlo), 0.0, 1.0);
                    const double edge = std::clamp(double(srow[x] - edgeLo) / double(edgeSpan), 0.0, 1.0);
                    dst[x] = static_cast<uint8_t>(std::clamp(std::llround((0.14 + 0.80 * rnorm) * edge * 255.0), 0LL, 240LL));
                }
            }
            if (stack.cols >= 16 && stack.rows >= 16)
            {
                auto clahe = cv::createCLAHE(2.5, cv::Size(8, 8));
                clahe->apply(flatImg, flatImg);
                for (int y = 0; y < stack.rows; ++y)
                {
                    const float* srow = work.ptr<float>(y);
                    const uint8_t* sr = satRaw.ptr<uint8_t>(y);
                    uint8_t* dst = flatImg.ptr<uint8_t>(y);
                    for (int x = 0; x < stack.cols; ++x)
                    {
                        if (sr[x] != 0) dst[x] = 255;
                        else if (srow[x] <= edgeLo) dst[x] = 0;
                    }
                }
            }
            result.flatJpegB64 = encodeJpegB64(flatImg);
        }
    }
    return result;
}

} // namespace

LunarFloatStacker::LunarFloatStacker(int maxFrames)
{
    reset(maxFrames);
}

void LunarFloatStacker::reset(int maxFrames)
{
    maxFrames_ = std::clamp(maxFrames, 4, 300);
    count_ = 0;
    width_ = 0;
    height_ = 0;
    nativeWidth_ = 0;
    nativeHeight_ = 0;
    baseDx_ = 0.0;
    baseDy_ = 0.0;
    refUtc_ = {};
    refTimeKnown_ = false;
    sum_.clear();
    weights_.clear();
}

bool LunarFloatStacker::addFrame(const Frame& frame, double shiftDx, double shiftDy)
{
    if (count_ >= maxFrames_ || frame.width < 32 || frame.height < 32 || frame.data.empty())
        return false;
    if (count_ > 0 && (frame.width != nativeWidth_ || frame.height != nativeHeight_))
        return false;
    cv::Mat gray = frameToFloatGray(frame);
    smoothRawColour(gray, frame);
    if (!limitSolveImageSize(gray))
        return false;

    if (count_ == 0)
    {
        nativeWidth_ = frame.width;
        nativeHeight_ = frame.height;
        width_ = gray.cols;
        height_ = gray.rows;
        baseDx_ = shiftDx;
        baseDy_ = shiftDy;
        refUtc_ = frame.timestamp;
        refTimeKnown_ = frame.timestampKnown;
        sum_.assign(static_cast<size_t>(width_) * height_, 0.0f);
        weights_.assign(static_cast<size_t>(width_) * height_, 0);
    }

    // The shifts are measured in pixels of the camera.
    const double dx = (shiftDx - baseDx_) * width_ / nativeWidth_;
    const double dy = (shiftDy - baseDy_) * height_ / nativeHeight_;
    cv::Mat aligned;
    if (std::abs(dx) < 0.05 && std::abs(dy) < 0.05)
    {
        aligned = gray;
    }
    else
    {
        // Shift current frame back by (-dx, -dy) onto the reference frame coordinates.
        cv::Mat M = cv::Mat::zeros(2, 3, CV_64F);
        M.at<double>(0, 0) = 1.0;
        M.at<double>(0, 2) = -dx;
        M.at<double>(1, 1) = 1.0;
        M.at<double>(1, 2) = -dy;
        cv::warpAffine(gray, aligned, M, gray.size(), cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(-1.0f));
    }

    for (int y = 0; y < height_; ++y)
    {
        const float* src = aligned.ptr<float>(y);
        float* acc = sum_.data() + static_cast<size_t>(y) * width_;
        uint16_t* wgt = weights_.data() + static_cast<size_t>(y) * width_;
        for (int x = 0; x < width_; ++x)
        {
            if (src[x] >= 0.0f)
            {
                acc[x] += src[x];
                ++wgt[x];
            }
        }
    }
    ++count_;
    return true;
}

MoonSolveStack LunarFloatStacker::finalize(bool includeGlareFlat) const
{
    if (count_ <= 0 || width_ < 32 || height_ < 32 || sum_.empty())
        return {};
    cv::Mat mean(height_, width_, CV_32FC1, cv::Scalar(0.0f));
    for (int y = 0; y < height_; ++y)
    {
        const float* acc = sum_.data() + static_cast<size_t>(y) * width_;
        const uint16_t* wgt = weights_.data() + static_cast<size_t>(y) * width_;
        float* dst = mean.ptr<float>(y);
        for (int x = 0; x < width_; ++x)
            dst[x] = (wgt[x] > 0) ? (acc[x] / static_cast<float>(wgt[x])) : 0.0f;
    }
    return encodeMoonSolveStack(mean, nativeWidth_, nativeHeight_, count_, includeGlareFlat);
}

MoonSolveStack buildMoonSolveImage(const QImage& image)
{
    if (image.width() < 8 || image.height() < 8)
        return {};

    QImage pixels = image;
    int type = CV_8UC1;
    if (image.format() == QImage::Format_Grayscale16)
        type = CV_16UC1;
    else if (image.format() != QImage::Format_Grayscale8)
    {
        const bool highDepth = image.depth() > 32;
        pixels = image.convertToFormat(highDepth
            ? QImage::Format_RGBA64_Premultiplied : QImage::Format_RGBA8888_Premultiplied);
        type = highDepth ? CV_16UC4 : CV_8UC4;
    }
    if (pixels.isNull())
        return {};

    // This view borrows the decoded data. Resizing and colour conversion write
    // into separately allocated matrices before any stretch is applied.
    cv::Mat samples(pixels.height(), pixels.width(), type,
        const_cast<uchar*>(pixels.constBits()), static_cast<size_t>(pixels.bytesPerLine()));
    if (!limitSolveImageSize(samples) || samples.cols < 8 || samples.rows < 8)
        return {};
    if (samples.channels() == 4)
        cv::cvtColor(samples, samples, cv::COLOR_RGBA2GRAY);
    cv::Mat gray;
    samples.convertTo(gray, CV_32FC1);
    return encodeMoonSolveStack(gray, image.width(), image.height(), 1, false);
}

QImage readLunarAtlasTiff(const QString& path, QString& error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = file.errorString();
        return {};
    }

    const QByteArray header = file.peek(4);
    if (header != QByteArrayLiteral("II*\0") && header != QByteArrayLiteral("MM\0*")
        && header != QByteArrayLiteral("II+\0") && header != QByteArrayLiteral("MM\0+"))
    {
        error = QStringLiteral("The file is missing a TIFF header.");
        return {};
    }
    if (file.size() > std::numeric_limits<int>::max())
    {
        error = QStringLiteral("TIFF file is too large to load.");
        return {};
    }
    const QByteArray bytes = file.readAll();
    const cv::Mat buffer(1, static_cast<int>(bytes.size()), CV_8UC1, const_cast<char*>(bytes.constData()));
    std::vector<cv::Mat> pages;
    if (!cv::imdecodemulti(buffer, cv::IMREAD_UNCHANGED, pages, cv::Range(0, 2)) || pages.empty())
    {
        error = QStringLiteral("The TIFF could not be decoded.");
        return {};
    }
    if (pages.size() != 1)
    {
        error = QStringLiteral("Choose a single-page TIFF image.");
        return {};
    }

    const cv::Mat& samples = pages.front();
    const int channels = samples.channels();
    const bool highDepth = samples.depth() == CV_16U;
    if ((!highDepth && samples.depth() != CV_8U) || (channels != 1 && channels != 3 && channels != 4))
    {
        error = QStringLiteral("Choose an 8- or 16-bit grayscale or color TIFF.");
        return {};
    }
    const QImage::Format format = channels == 1
        ? (highDepth ? QImage::Format_Grayscale16 : QImage::Format_Grayscale8)
        : (highDepth ? QImage::Format_RGBA64 : QImage::Format_RGBA8888);
    QImage image(samples.cols, samples.rows, format);
    if (image.isNull())
    {
        error = QStringLiteral("Could not allocate the TIFF image.");
        return {};
    }
    cv::Mat pixels(image.height(), image.width(), CV_MAKETYPE(samples.depth(), channels == 1 ? 1 : 4),
        image.bits(), static_cast<size_t>(image.bytesPerLine()));
    if (channels == 1)
        samples.copyTo(pixels);
    else
        cv::cvtColor(samples, pixels, channels == 3 ? cv::COLOR_BGR2RGBA : cv::COLOR_BGRA2RGBA);
    return image;
}

QImage prepareLunarAtlasFloatImage(std::span<const float> samples, QSize size,
    int channels, MoonSolveStack& solve)
{
    if (size.width() < 8 || size.height() < 8 || (channels != 1 && channels != 3))
        return {};
    const size_t plane = static_cast<size_t>(size.width()) * size.height();
    if (samples.size() != plane * channels)
        return {};

    float blackSample = std::numeric_limits<float>::infinity();
    for (const float sample : samples)
    {
        if (std::isfinite(sample))
            blackSample = std::min(blackSample, sample);
    }
    if (!std::isfinite(blackSample))
        return {};

    const auto sampleAt = [&](size_t index) {
        return std::isfinite(samples[index]) ? samples[index] : blackSample;
    };
    cv::Mat gray(size.height(), size.width(), CV_32FC1);
    for (int y = 0; y < size.height(); ++y)
    {
        float* row = gray.ptr<float>(y);
        for (int x = 0; x < size.width(); ++x)
        {
            const size_t i = static_cast<size_t>(y) * size.width() + x;
            row[x] = channels == 1 ? sampleAt(i) : static_cast<float>(
                0.299 * sampleAt(i) + 0.587 * sampleAt(plane + i) + 0.114 * sampleAt(2 * plane + i));
        }
    }
    if (!limitSolveImageSize(gray) || gray.cols < 8 || gray.rows < 8)
        return {};

    double lo = matPercentile(gray, {}, 0.5);
    double hi = matPercentile(gray, {}, 99.9);
    if (hi <= lo)
        cv::minMaxLoc(gray, &lo, &hi);
    const double scale = hi > lo ? 65535.0 / (hi - lo) : 1.0;
    const auto stretch = [lo, scale](float value) {
        return std::clamp((double(value) - lo) * scale, 0.0, 65535.0);
    };
    for (int y = 0; y < gray.rows; ++y)
    {
        float* row = gray.ptr<float>(y);
        for (int x = 0; x < gray.cols; ++x)
            row[x] = static_cast<float>(stretch(row[x]));
    }
    solve = encodeMoonSolveStack(gray, size.width(), size.height(), 1, false);

    QImage display(size, channels == 1 ? QImage::Format_Grayscale16 : QImage::Format_RGBX64);
    if (display.isNull())
        return {};
    const auto pixel = [&](size_t index) { return static_cast<quint16>(std::lround(stretch(sampleAt(index)))); };
    for (int y = 0; y < size.height(); ++y)
    {
        uchar* row = display.scanLine(y);
        for (int x = 0; x < size.width(); ++x)
        {
            const size_t i = static_cast<size_t>(y) * size.width() + x;
            if (channels == 1)
                reinterpret_cast<quint16*>(row)[x] = pixel(i);
            else
                reinterpret_cast<QRgba64*>(row)[x] = qRgba64(pixel(i), pixel(plane + i), pixel(2 * plane + i), 65535);
        }
    }
    return display;
}

const std::vector<LunarFeature>& lunarCatalog()
{
    using K = LunarFeatureKind;
    // Public-domain IAU/USGS Gazetteer of Planetary Nomenclature coordinates & diameters,
    // plus historic lunar landing sites.
    static const std::vector<LunarFeature> kCatalog = {
        // --- Historic Landing Sites ---
        {"Apollo 11", K::LandingSite, 23.47, 0.67, 0, 0, "First crewed lunar landing (20 Jul 1969, Mare Tranquillitatis)"},
        {"Apollo 12", K::LandingSite, -23.42, -3.01, 0, 0, "Pinpoint landing near Surveyor 3 (19 Nov 1969, Oceanus Procellarum)"},
        {"Apollo 14", K::LandingSite, -17.47, -3.65, 0, 0, "Fra Mauro highlands landing (5 Feb 1971)"},
        {"Apollo 15", K::LandingSite, 3.63, 26.13, 0, 0, "Hadley-Apennine site; first Lunar Rover (30 Jul 1971)"},
        {"Apollo 16", K::LandingSite, 15.50, -8.97, 0, 0, "Descartes highlands landing (21 Apr 1972)"},
        {"Apollo 17", K::LandingSite, 30.77, 20.19, 0, 0, "Taurus-Littrow valley; last Apollo mission (11 Dec 1972)"},
        {"Luna 2", K::LandingSite, 0.0, 29.1, 0, 0, "First spacecraft to reach the lunar surface (13 Sep 1959)"},
        {"Luna 9", K::LandingSite, -64.37, 7.08, 0, 0, "First soft landing & lunar surface panorama (3 Feb 1966)"},
        {"Luna 16", K::LandingSite, 56.30, -0.68, 0, 0, "First robotic lunar sample return (20 Sep 1970, Mare Fecunditatis)"},
        {"Luna 17 / Lunokhod 1", K::LandingSite, -35.00, 38.28, 0, 0, "First planetary rover (17 Nov 1970, Mare Imbrium)"},
        {"Luna 21 / Lunokhod 2", K::LandingSite, 30.45, 25.85, 0, 0, "Le Monnier crater rover (15 Jan 1973)"},
        {"Luna 24", K::LandingSite, 62.20, 12.75, 0, 0, "Mare Crisium sample return (18 Aug 1976)"},
        {"Surveyor 1", K::LandingSite, -43.22, -2.47, 0, 0, "First US soft landing (2 Jun 1966, Flamsteed)"},
        {"Surveyor 7", K::LandingSite, -11.47, -40.86, 0, 0, "North rim of Tycho ejecta blanket (10 Jan 1968)"},
        {"Chang'e 3", K::LandingSite, -19.51, 44.12, 0, 0, "Yutu rover in Mare Imbrium (14 Dec 2013)"},
        {"Chang'e 5", K::LandingSite, -51.92, 43.06, 0, 0, "Young basalt sample return near Mons Rumker (1 Dec 2020)"},
        {"Chandrayaan-3", K::LandingSite, 32.32, -69.37, 0, 0, "South polar region soft landing (23 Aug 2023)"},

        // --- Major Maria, Bays & Basins ---
        {"Oceanus Procellarum", K::Mare, -57.4, 18.4, 2568, 0, "Largest dark basalt plain on the Moon"},
        {"Mare Imbrium", K::Mare, -15.6, 32.8, 1145, 0, "Vast impact basin ringed by the Apennines, Alps and Jura mountains"},
        {"Mare Tranquillitatis", K::Mare, 31.4, 8.5, 876, 0, "Sea of Tranquility; site of Apollo 11"},
        {"Mare Serenitatis", K::Mare, 17.5, 28.0, 674, 0, "Sea of Serenity; crossed by the serpentine ridge Dorsum Smirnov"},
        {"Mare Fecunditatis", K::Mare, 51.3, -7.8, 840, 0, "Sea of Fertility"},
        {"Mare Nubium", K::Mare, -16.6, -21.3, 715, 0, "Sea of Clouds; home to Rupes Recta"},
        {"Mare Frigoris", K::Mare, 1.4, 56.0, 1446, 0, "Sea of Cold across the far northern nearside"},
        {"Mare Crisium", K::Mare, 59.1, 17.0, 556, 0, "Isolated oval basin near the northeast limb"},
        {"Mare Humorum", K::Mare, -38.6, -24.4, 420, 0, "Sea of Moisture; bordered by Gassendi on the north"},
        {"Mare Nectaris", K::Mare, 35.5, -15.2, 339, 0, "Sea of Nectar; bordered by Theophilus and Fracastorius"},
        {"Mare Vaporum", K::Mare, 3.6, 13.3, 242, 0, "Sea of Vapors south of the Apennines"},
        {"Mare Insularum", K::Mare, -30.9, 7.5, 512, 0, "Sea of Islands around Copernicus and Kepler"},
        {"Mare Cognitum", K::Mare, -23.1, -10.5, 350, 0, "Sea That Has Become Known (Ranger 7 target)"},
        {"Mare Australe", K::Mare, 93.0, -38.9, 603, 0, "Patchy southeastern limb basin"},
        {"Mare Humboldtianum", K::Mare, 81.5, 56.9, 230, 0, "Northeastern limb basin visible under favorable libration"},
        {"Mare Smythii", K::Mare, 87.0, -1.7, 374, 0, "Eastern equatorial limb basin"},
        {"Sinus Iridum", K::Mare, -31.7, 44.1, 249, 0, "Bay of Rainbows; dramatic sunlit arc at ~10 days lunar age"},
        {"Sinus Medii", K::Mare, 1.7, 2.4, 287, 0, "Central bay near the lunar prime meridian and equator"},
        {"Sinus Roris", K::Mare, -56.6, 54.0, 195, 0, "Bay of Dew in the northwest"},
        {"Sinus Aestuum", K::Mare, -8.8, 10.9, 317, 0, "Seething Bay southeast of Eratosthenes"},
        {"Lacus Somniorum", K::Mare, 29.2, 38.0, 425, 0, "Lake of Dreams northeast of Mare Serenitatis"},
        {"Lacus Mortis", K::Mare, 27.2, 45.0, 159, 0, "Lake of Death; crossed by Rimae Burg"},
        {"Palus Putredinis", K::Mare, 0.4, 27.4, 180, 0, "Marsh of Decay between Archimedes and the Apennines"},
        {"Palus Epidemiarum", K::Mare, -28.2, -32.0, 300, 0, "Marsh of Epidemics; laced with rilles"},

        // --- Mountains, Valleys, Rilles & Scarps ---
        {"Vallis Alpes", K::MountainOrValley, 3.2, 48.5, 166, 0, "Alpine Valley; 166 km tectonic trough slicing through Montes Alpes with a fine central rille"},
        {"Montes Apenninus", K::MountainOrValley, -3.7, 18.9, 600, 0, "Towering 5 km-high rim of the Imbrium basin"},
        {"Montes Caucasus", K::MountainOrValley, 10.0, 38.4, 445, 0, "Rugged mountain chain between Mare Imbrium and Mare Serenitatis"},
        {"Montes Alpes", K::MountainOrValley, -0.8, 46.4, 281, 0, "Northern rim mountains of Mare Imbrium"},
        {"Montes Jura", K::MountainOrValley, -34.0, 47.1, 422, 0, "Curved mountain arc framing Sinus Iridum"},
        {"Montes Carpatus", K::MountainOrValley, -23.6, 14.6, 361, 0, "Southern border of Mare Imbrium north of Copernicus"},
        {"Montes Pyrenaeus", K::MountainOrValley, 41.2, -15.6, 164, 0, "Mountain range east of Mare Nectaris"},
        {"Montes Haemus", K::MountainOrValley, 12.0, 17.1, 400, 0, "Southwestern border of Mare Serenitatis"},
        {"Montes Taurus", K::MountainOrValley, 40.3, 27.3, 172, 0, "Highlands east of Mare Serenitatis"},
        {"Montes Riphaeus", K::MountainOrValley, -27.6, -7.5, 189, 0, "Isolated mountain arc in Mare Cognitum"},
        {"Mons Pico", K::MountainOrValley, -8.9, 45.7, 25, 0, "Isolated 2.4 km-tall bright peak south of Plato"},
        {"Mons Piton", K::MountainOrValley, -0.9, 40.9, 25, 0, "Isolated 2.3 km peak in eastern Mare Imbrium"},
        {"Mons Hadley", K::MountainOrValley, 4.7, 26.7, 25, 0, "4.5 km peak overlooking the Apollo 15 landing site"},
        {"Mons Rumker", K::MountainOrValley, -58.1, 40.8, 70, 0, "Broad volcanic dome complex in northern Oceanus Procellarum"},
        {"Promontorium Heraclides", K::MountainOrValley, -34.0, 40.4, 50, 0, "Western cape of Sinus Iridum"},
        {"Promontorium Laplace", K::MountainOrValley, -25.8, 46.8, 50, 0, "Eastern cape of Sinus Iridum casting a dramatic spire shadow"},
        {"Rupes Recta", K::MountainOrValley, -7.7, -21.8, 116, 0, "Straight Wall; 116 km normal fault scarp in Mare Nubium"},
        {"Rupes Altai", K::MountainOrValley, 22.6, -24.3, 545, 0, "545 km outer scarp of the Nectaris basin"},
        {"Vallis Schroteri", K::MountainOrValley, -50.8, 26.2, 168, 0, "Schroter's Valley; largest sinuous volcanic rille on the Moon"},
        {"Vallis Rheita", K::MountainOrValley, 51.6, -42.5, 509, 0, "509 km chain of coalesced secondary craters from Nectaris"},
        {"Vallis Snellius", K::MountainOrValley, 57.9, -31.0, 592, 0, "Long radial valley near Petavius and Stevinus"},
        {"Rima Ariadaeus", K::MountainOrValley, 13.4, 6.4, 250, 0, "250 km linear graben trough between Mare Tranquillitatis and Mare Vaporum"},
        {"Rima Hyginus", K::MountainOrValley, 7.8, 7.4, 220, 0, "Bent tectonic rille dotted with volcanic collapse pits"},
        {"Rimae Triesnecker", K::MountainOrValley, 4.6, 4.3, 215, 0, "Branching network of rilles east of Triesnecker"},
        {"Rimae Sirsalis", K::MountainOrValley, -61.7, -15.7, 426, 0, "One of the longest linear rille systems on the Moon"},
        {"Dorsum Smirnov", K::MountainOrValley, 25.3, 27.3, 156, 0, "Serpentine wrinkle ridge running along eastern Mare Serenitatis"},
        {"Catena Davy", K::MountainOrValley, -6.2, -11.1, 50, 0, "50 km chain of 23 tiny craters aligned across Davy Y"},

        // --- Major Craters (well-distributed across all quadrants & sizes) ---
        {"Tycho", K::Crater, -11.22, -43.30, 85, 4.8, "Young bright ray crater with prominent central peak and 1,500 km ray system"},
        {"Copernicus", K::Crater, -20.08, 9.62, 96, 3.8, "Monarch of the Moon; terraced walls, central peaks and sweeping bright rays"},
        {"Kepler", K::Crater, -38.01, 8.12, 29, 2.6, "Bright ray crater in Oceanus Procellarum"},
        {"Aristarchus", K::Crater, -47.49, 23.73, 40, 3.7, "Brightest large formation on the Moon, visible even in earthshine"},
        {"Herodotus", K::Crater, -49.84, 23.25, 35, 1.2, "Dark-floored neighbor of Aristarchus beside Vallis Schroteri"},
        {"Plato", K::Crater, -9.38, 51.62, 101, 2.0, "Smooth dark lava-flooded floor with tiny craterlets for testing seeing"},
        {"Archimedes", K::Crater, -3.99, 29.72, 81, 2.1, "Large lava-flooded crater on eastern Mare Imbrium"},
        {"Aristillus", K::Crater, 1.21, 33.88, 54, 3.6, "Sharp ray crater with terraced walls and three central peaks"},
        {"Autolycus", K::Crater, 1.49, 30.68, 39, 3.4, "Deep bowl crater immediately south of Aristillus"},
        {"Cassini", K::Crater, 4.64, 40.25, 57, 1.2, "Lava-flooded crater containing two crisp interior craters (Cassini A & B)"},
        {"Theaetetus", K::Crater, 6.06, 37.01, 25, 2.8, "Sharp polygonal crater at the edge of Montes Caucasus"},
        {"Eratosthenes", K::Crater, -11.32, 14.47, 59, 3.6, "Deep, finely terraced crater at the western end of Montes Apenninus"},
        {"Timocharis", K::Crater, -13.10, 26.72, 34, 3.1, "Prominent isolated crater in eastern Mare Imbrium"},
        {"Lambert", K::Crater, -20.99, 25.77, 30, 2.6, "Crisp crater in southern Mare Imbrium"},
        {"Euler", K::Crater, -29.18, 23.26, 26, 2.5, "Bright ray crater in southwestern Mare Imbrium"},
        {"Pytheas", K::Crater, -20.59, 20.57, 19, 2.5, "Bright isolated crater between Copernicus and Mare Imbrium"},
        {"Carlini", K::Crater, -24.12, 33.75, 11, 2.0, "Small sharp crater on central Mare Imbrium"},
        {"Helicon", K::Crater, -23.11, 40.43, 24, 1.9, "Paired with Le Verrier on northern Mare Imbrium"},
        {"Le Verrier", K::Crater, -20.61, 40.33, 21, 2.1, "Sharp twin crater east of Helicon"},
        {"Bianchini", K::Crater, -34.37, 48.78, 38, 3.1, "Crisp crater perched atop the Montes Jura rim"},
        {"Sharp", K::Crater, -40.22, 45.75, 38, 3.2, "Deep crater west of Sinus Iridum"},
        {"Mairan", K::Crater, -43.50, 41.60, 39, 3.2, "Crater near the volcanic Gruithuisen domes"},
        {"Harpalus", K::Crater, -43.49, 52.73, 40, 2.9, "Bright young ray crater in Mare Frigoris"},
        {"Pythagoras", K::Crater, -62.98, 63.68, 145, 5.0, "Magnificent terraced crater with towering double central peaks near the NW limb"},
        {"Anaxagoras", K::Crater, -10.17, 73.48, 52, 3.0, "Fresh bright ray crater near the north pole"},
        {"Philolaus", K::Crater, -32.88, 72.22, 71, 3.7, "Deep northern crater with double central peaks"},
        {"Goldschmidt", K::Crater, -3.37, 73.04, 115, 2.5, "Ancient worn northern walled plain beside Anaxagoras"},
        {"W. Bond", K::Crater, 3.52, 65.41, 171, 2.0, "Large ruined walled plain north of Mare Frigoris"},
        {"Archytas", K::Crater, 4.99, 58.87, 32, 2.4, "Sharp crater on the northern shore of Mare Frigoris"},
        {"Timaeus", K::Crater, -0.55, 62.91, 33, 3.0, "Polygonal crater north of Mare Frigoris"},
        {"Eudoxus", K::Crater, 16.23, 44.27, 70, 3.4, "Prominent terraced crater east of Montes Caucasus"},
        {"Aristoteles", K::Crater, 17.32, 50.24, 88, 3.3, "Large terraced northern crater with crisp companion Mitchell"},
        {"Egede", K::Crater, 10.64, 48.72, 34, 0.4, "Flooded diamond-shaped crater near Vallis Alpes"},
        {"Burg", K::Crater, 28.21, 45.07, 41, 1.8, "Sharp crater in Lacus Mortis with central peak"},
        {"Hercules", K::Crater, 39.13, 46.82, 68, 3.2, "Terraced companion of Atlas with bright floor crater Hercules G"},
        {"Atlas", K::Crater, 44.38, 46.74, 88, 3.0, "Fractured-floor crater with dark volcanic pyroclastic halos"},
        {"Endymion", K::Crater, 56.48, 53.61, 122, 4.5, "Dark-floored oval walled plain near the northeastern limb"},
        {"Posidonius", K::Crater, 29.99, 31.88, 95, 2.3, "Floor-fractured crater with inner concentric rim and fine rilles"},
        {"Chacornac", K::Crater, 31.67, 29.88, 51, 1.5, "Pentagonal floor-fractured crater adjoining Posidonius"},
        {"Le Monnier", K::Crater, 30.50, 26.66, 68, 2.4, "Bay-like breached crater on eastern Mare Serenitatis (Lunokhod 2)"},
        {"Romer", K::Crater, 36.41, 25.43, 44, 3.3, "Deep rayed crater in Montes Taurus"},
        {"Macrobius", K::Crater, 45.97, 21.26, 63, 3.7, "Deep terraced crater west of Mare Crisium"},
        {"Cleomedes", K::Crater, 55.50, 27.60, 131, 2.7, "Large walled plain immediately north of Mare Crisium"},
        {"Geminus", K::Crater, 56.66, 34.42, 82, 5.4, "Deep, heavily terraced northeastern crater"},
        {"Messala", K::Crater, 60.06, 39.31, 122, 2.5, "Large ancient walled plain north of Geminus"},
        {"Proclus", K::Crater, 46.89, 16.09, 27, 2.4, "Extremely bright asymmetric ray crater on the western edge of Mare Crisium"},
        {"Picard", K::Crater, 54.72, 14.57, 22, 2.4, "Largest crater inside Mare Crisium"},
        {"Peirce", K::Crater, 53.35, 18.26, 19, 2.1, "Crisp crater in northwestern Mare Crisium"},
        {"Taruntius", K::Crater, 46.54, 5.51, 57, 1.1, "Shallow concentric floor-fractured crater north of Mare Fecunditatis"},
        {"Cauchy", K::Crater, 38.63, 9.56, 12, 2.7, "Crisp crater flanked by Rupes Cauchy and Rima Cauchy"},
        {"Jansen", K::Crater, 28.64, 13.55, 24, 0.4, "Lava-flooded ghost crater in northern Mare Tranquillitatis"},
        {"Plinius", K::Crater, 23.61, 15.36, 41, 3.1, "Bright crater guarding the strait between Serenitatis and Tranquillitatis"},
        {"Dawes", K::Crater, 26.34, 17.21, 18, 2.3, "Crisp bowl crater between Plinius and Mons Argaeus"},
        {"Bessel", K::Crater, 17.97, 21.73, 16, 1.8, "Largest crater on Mare Serenitatis, bisected by a bright ray"},
        {"Linne", K::Crater, 11.80, 27.75, 2.2, 0.6, "Tiny fresh crater surrounded by a bright ejecta halo"},
        {"Menelaus", K::Crater, 15.93, 16.26, 27, 2.6, "Bright ray crater on the southern rim of Mare Serenitatis"},
        {"Manilius", K::Crater, 9.07, 14.45, 39, 3.1, "Bright high-albedo crater on Mare Vaporum"},
        {"Julius Caesar", K::Crater, 15.21, 9.17, 85, 1.2, "Half-dark-floored ruined crater west of Mare Tranquillitatis"},
        {"Agrippa", K::Crater, 10.47, 4.10, 44, 3.1, "Deep crater paired with Godin near Rima Ariadaeus"},
        {"Godin", K::Crater, 10.16, 1.82, 34, 3.2, "Bright pear-shaped crater south of Agrippa"},
        {"Triesnecker", K::Crater, 3.60, 4.18, 25, 2.7, "Crisp central crater adjacent to Rimae Triesnecker"},
        {"Ukert", K::Crater, 1.37, 7.71, 22, 2.6, "Polygonal crater north of Sinus Medii"},
        {"Ritter", K::Crater, 19.17, 1.96, 30, 1.3, "Twin crater paired with Sabine near Apollo 11"},
        {"Sabine", K::Crater, 20.07, 1.38, 30, 1.3, "Twin crater paired with Ritter near Tranquillity Base"},
        {"Maskelyne", K::Crater, 30.04, 2.16, 22, 2.4, "Isolated bright crater east of the Apollo 11 site"},
        {"Messier", K::Crater, 47.65, -1.90, 11, 1.2, "Oblique-impact twin with Messier A and twin comet-like bright rays"},
        {"Langrenus", K::Crater, 61.04, -8.86, 132, 2.7, "Grand terraced crater on eastern Mare Fecunditatis with twin central peaks"},
        {"Vendelinus", K::Crater, 61.55, -16.46, 141, 2.0, "Ancient dark-floored walled plain south of Langrenus"},
        {"Petavius", K::Crater, 60.78, -25.39, 184, 3.3, "Spectacular floor-fractured crater with a bold central rille (Rimae Petavius)"},
        {"Furnerius", K::Crater, 60.54, -36.00, 135, 3.5, "Large southern member of the eastern limb crater chain"},
        {"Stevinus", K::Crater, 54.14, -32.49, 72, 3.7, "Bright young ray crater west of Furnerius"},
        {"Snellius", K::Crater, 55.70, -29.33, 86, 3.5, "Crater bisected by the long Vallis Snellius"},
        {"Goclenius", K::Crater, 45.03, -10.05, 73, 2.6, "Floor-fractured crater on western Mare Fecunditatis"},
        {"Gutenberg", K::Crater, 41.25, -8.61, 71, 2.3, "Breached crater bordering Montes Pyrenaeus"},
        {"Colombo", K::Crater, 46.02, -15.26, 79, 2.4, "Terraced crater between Mare Fecunditatis and Mare Nectaris"},
        {"Theophilus", K::Crater, 26.28, -11.45, 99, 4.4, "Sharp, deeply terraced crater with massive central peak cluster"},
        {"Cyrillus", K::Crater, 24.07, -13.29, 98, 3.6, "Older hexagonal crater overlapped by Theophilus"},
        {"Catharina", K::Crater, 23.55, -17.98, 99, 3.1, "Oldest, shallowest member of the Theophilus-Cyrillus-Catharina trio"},
        {"Fracastorius", K::Crater, 33.07, -21.36, 121, 1.5, "Half-submerged bay crater on the southern shore of Mare Nectaris"},
        {"Piccolomini", K::Crater, 32.20, -29.70, 88, 4.5, "Deep terraced crater at the southern end of Rupes Altai"},
        {"Janssen", K::Crater, 40.82, -44.96, 201, 2.5, "Huge ancient ruined walled plain with its own rille system"},
        {"Fabricius", K::Crater, 41.84, -42.75, 79, 2.5, "Sharp crater nested inside the northeastern floor of Janssen"},
        {"Vlacq", K::Crater, 38.69, -53.39, 89, 3.0, "Prominent southern highlands crater"},
        {"Maurolycus", K::Crater, 13.92, -41.77, 115, 4.7, "Deep terraced southern highlands crater"},
        {"Stofler", K::Crater, 5.93, -41.24, 130, 2.8, "Smooth-floored ancient plain overlapped by Faraday"},
        {"Walter", K::Crater, 0.62, -33.25, 135, 4.1, "Polygon-rimmed walled plain with an off-center mountain peak"},
        {"Regiomontanus", K::Crater, -1.09, -28.28, 127, 2.5, "Oblong crater with a prominent crater-topped central peak"},
        {"Purbach", K::Crater, -2.03, -25.51, 118, 3.0, "Large member of the central meridian crater chain"},
        {"Arzachel", K::Crater, -1.93, -18.26, 97, 3.6, "Crisp terraced crater with central peak and curved interior rille"},
        {"Alphonsus", K::Crater, -2.85, -13.39, 111, 2.7, "Floor-fractured crater with dark-halo volcanic vents (Ranger 9 target)"},
        {"Ptolemaeus", K::Crater, -1.84, -9.16, 154, 2.4, "Vast flat lava-flooded walled plain near the center of the lunar disk"},
        {"Albategnius", K::Crater, 4.01, -11.24, 131, 4.0, "Ancient walled plain with central peak and crisp crater Klein on its rim"},
        {"Hipparchus", K::Crater, 4.91, -5.36, 144, 1.2, "Heavily eroded ancient walled plain east of Ptolemaeus"},
        {"Abulfeda", K::Crater, 13.91, -13.87, 62, 3.1, "Crisp crater starting the 210 km Catena Abulfeda crater chain"},
        {"Descartes", K::Crater, 15.67, -11.74, 48, 1.2, "Ruined highlands crater south of the Apollo 16 site"},
        {"Delambre", K::Crater, 17.39, -1.94, 51, 3.5, "Deep terraced highlands crater southwest of Mare Tranquillitatis"},
        {"Thebit", K::Crater, -4.02, -22.01, 55, 3.3, "Double-notched crater just east of Rupes Recta"},
        {"Birt", K::Crater, -8.59, -22.36, 16, 3.5, "Bright bowl crater just west of Rupes Recta"},
        {"Pitatus", K::Crater, -13.53, -29.88, 101, 1.3, "Floor-fractured concentric-rille crater on southern Mare Nubium"},
        {"Bullialdus", K::Crater, -22.26, -20.75, 61, 3.5, "Superb terraced crater with central peaks on Mare Nubium"},
        {"Gassendi", K::Crater, -39.96, -17.55, 111, 1.9, "Famous diamond-ring floor-fractured crater on northern Mare Humorum"},
        {"Mersenius", K::Crater, -49.34, -21.49, 85, 2.3, "Unusual dome-floored crater west of Mare Humorum"},
        {"Billy", K::Crater, -50.10, -13.83, 46, 1.2, "Dark lava-flooded crater paired with bright Hansteen"},
        {"Hansteen", K::Crater, -52.06, -11.53, 45, 1.3, "Bright crater beside the triangular volcanic plateau Mons Hansteen"},
        {"Grimaldi", K::Crater, -68.36, -5.38, 174, 2.7, "Darkest large mare-filled basin near the western limb"},
        {"Riccioli", K::Crater, -74.42, -3.18, 156, 2.5, "Large dark-patched basin west of Grimaldi"},
        {"Hevelius", K::Crater, -67.46, 2.20, 114, 2.0, "Floor-fractured western limb crater with delicate rilles"},
        {"Reiner", K::Crater, -54.98, 6.92, 30, 2.6, "Crater immediately east of the bright magnetic swirl Reiner Gamma"},
        {"Marius", K::Crater, -50.84, 11.90, 40, 1.7, "Crater bordering the Marius Hills volcanic dome field"},
        {"Flamsteed", K::Crater, -44.34, -4.49, 21, 2.3, "Crisp crater sitting on the rim of a 100 km buried ghost ring"},
        {"Letronne", K::Crater, -42.49, -10.50, 118, 1.0, "Half-submerged bay crater on southern Oceanus Procellarum"},
        {"Lansberg", K::Crater, -26.63, -0.31, 39, 3.1, "Prominent terraced crater near the equator"},
        {"Reinhold", K::Crater, -22.86, 3.28, 43, 2.7, "Crisp terraced crater southwest of Copernicus"},
        {"Encke", K::Crater, -36.68, 4.57, 28, 0.8, "Shallow crater south of Kepler"},
        {"Milichius", K::Crater, -30.23, 10.01, 12, 2.5, "Bright bowl crater flanked by prominent volcanic domes"},
        {"Hortensius", K::Crater, -28.00, 6.47, 14, 2.8, "Small bright crater famous for the 6 nearby Hortensius volcanic domes"},
        {"Fra Mauro", K::Crater, -16.97, -6.06, 97, 0.8, "Ruined walled plain just south of the Apollo 14 landing site"},
        {"Bonpland", K::Crater, -17.33, -8.38, 59, 1.0, "Ruined crater adjoining Fra Mauro and Parry"},
        {"Guericke", K::Crater, -14.19, -11.57, 61, 0.9, "Lava-flooded ghost crater in northern Mare Nubium"},
        {"Davy", K::Crater, -8.15, -11.85, 34, 2.5, "Crater beside the Catena Davy crater chain"},
        {"Campanus", K::Crater, -27.90, -28.04, 46, 2.0, "Dark-floored twin crater paired with Mercator"},
        {"Mercator", K::Crater, -26.11, -29.32, 46, 1.2, "Twin crater paired with Campanus at Palus Epidemiarum"},
        {"Capuanus", K::Crater, -26.73, -34.09, 60, 1.6, "Lava-flooded crater with lunar domes on its floor"},
        {"Ramsden", K::Crater, -31.87, -32.96, 25, 1.9, "Crater centered in the intricate Rimae Ramsden web"},
        {"Schickard", K::Crater, -55.11, -44.38, 212, 1.5, "Enormous two-tone walled plain near the southwestern limb"},
        {"Schiller", K::Crater, -39.78, -51.72, 179, 3.9, "Elongated footprint-shaped basin from a low-angle impact"},
        {"Phocylides", K::Crater, -57.31, -52.79, 115, 2.9, "Large smooth-floored crater south of Schickard"},
        {"Wargentin", K::Crater, -60.44, -49.53, 85, 0.3, "Unique lava-filled plateau crater raised above the surrounding terrain"},
        {"Bailly", K::Crater, -68.90, -66.82, 301, 4.3, "Largest crater on the lunar nearside (301 km), near the SW limb"},
        {"Longomontanus", K::Crater, -21.88, -49.55, 145, 4.5, "Huge ancient walled plain southwest of Tycho"},
        {"Maginus", K::Crater, -5.98, -50.03, 156, 4.3, "Ancient crater southeast of Tycho that vanishes near Full Moon"},
        {"Clavius", K::Crater, -14.73, -58.62, 231, 3.5, "Iconic 231 km southern walled plain with a graceful arc of shrinking interior craters"},
        {"Moretus", K::Crater, -5.95, -70.63, 114, 5.0, "Spectacular deep southern crater with a 2.1 km central peak"},
        {"Newton", K::Crater, -16.94, -76.52, 84, 6.0, "One of the deepest craters on the lunar nearside"},
        {"Curtius", K::Crater, 4.40, -67.08, 99, 6.5, "Very deep southern polar highlands crater"},
        {"Manzinus", K::Crater, 26.37, -67.51, 96, 4.0, "Large southern polar crater near Chandrayaan-3"},
        {"Boussingault", K::Crater, 53.73, -70.21, 128, 3.5, "Concentric triple-walled crater near the south pole"},
        {"Metius", K::Crater, 43.37, -40.42, 84, 3.8, "Crater adjoining Fabricius and Janssen"},
        {"Rheita", K::Crater, 47.17, -37.10, 71, 3.8, "Crater bordering the great Vallis Rheita"},
        {"Beaumont", K::Crater, 28.82, -18.08, 51, 1.5, "Lava-flooded crater on western Mare Nectaris"},
        {"Isidorus", K::Crater, 33.50, -7.96, 41, 2.3, "Twin crater paired with Capella north of Mare Nectaris"},
        {"Capella", K::Crater, 34.92, -7.65, 48, 2.4, "Crater bisected by Vallis Capella"},
        {"Censorinus", K::Crater, 32.69, -0.42, 4.1, 0.8, "Tiny ultra-bright fresh impact crater southeast of Mare Tranquillitatis"},
        {"Vitruvius", K::Crater, 31.29, 17.66, 30, 1.9, "Crater just south of the Apollo 17 Taurus-Littrow valley"},
        {"Littrow", K::Crater, 31.39, 21.50, 29, 1.7, "Dark-floored crater near the Apollo 17 site"},
        {"Sulpicius Gallus", K::Crater, 11.68, 19.63, 12, 2.2, "Bright crater beside dark volcanic mantling deposits"},
        {"Conon", K::Crater, 1.95, 21.66, 21, 2.0, "Sharp crater nestled inside Montes Apenninus"},
        {"Wallace", K::Crater, -8.75, 20.26, 26, 0.4, "Submerged circular ghost ring in southeastern Mare Imbrium"},
        {"Tobias Mayer", K::Crater, -29.14, 15.54, 33, 2.1, "Crisp crater at the western end of Montes Carpatus"},
        {"Seleucus", K::Crater, -66.66, 21.09, 45, 3.0, "Terraced crater on western Oceanus Procellarum"},
        {"Schiaparelli", K::Crater, -58.82, 23.38, 24, 2.5, "Isolated crater west of Aristarchus"},
        {"Briggs", K::Crater, -69.19, 26.45, 37, 1.3, "Floor-fractured crater near the western limb"},
        {"Harding", K::Crater, -71.66, 43.53, 23, 2.0, "Bright crisp crater near the northwestern limb"},
        {"J. Herschel", K::Crater, -41.86, 62.31, 154, 2.0, "Huge shallow walled plain on northern Mare Frigoris"},
        {"Fontenelle", K::Crater, -18.96, 63.42, 38, 2.4, "Sharp crater on the northern shore of Mare Frigoris"},
        {"Barrow", K::Crater, 7.59, 71.28, 94, 2.2, "Northern walled plain east of Goldschmidt"},
        {"Scoresby", K::Crater, 14.13, 77.73, 55, 3.8, "Crisp crater near the north lunar pole"},
        {"Thales", K::Crater, 50.27, 61.74, 31, 3.0, "Bright ray crater in the far northeast"},
        {"Strabo", K::Crater, 54.42, 61.94, 55, 3.0, "Crater adjoining Thales north of Endymion"},
        {"Franklin", K::Crater, 47.64, 38.73, 56, 2.9, "Deep crater east of Lacus Somniorum"},
        {"Cepheus", K::Crater, 45.78, 40.68, 39, 3.1, "Crisp crater northwest of Franklin"},
        {"Hahn", K::Crater, 73.55, 31.22, 87, 3.5, "Prominent crater near the northeastern limb"},
        {"Gauss", K::Crater, 79.08, 36.01, 171, 3.5, "Large walled plain near the northeastern limb"},
        {"Neper", K::Crater, 84.58, 8.76, 144, 4.0, "Large terraced eastern limb crater north of Mare Smythii"},
        {"Humboldt", K::Crater, 80.96, -27.02, 199, 5.0, "Magnificent floor-fractured crater near the southeastern limb"},
    };
    return kCatalog;
}

double lunarPositionErrorKm(const LunarView& view)
{
    return std::max(4.0, 4.0 * view.scaleKmPerPx);
}

double lunarSurfaceDistanceKm(double lon1Deg, double lat1Deg, double lon2Deg, double lat2Deg)
{
    const double lat1 = lat1Deg * kDegToRad, lon1 = lon1Deg * kDegToRad;
    const double lat2 = lat2Deg * kDegToRad, lon2 = lon2Deg * kDegToRad;
    const double dlat = lat2 - lat1;
    const double dlon = lon2 - lon1;
    const double a = std::sin(dlat * 0.5) * std::sin(dlat * 0.5)
                     + std::cos(lat1) * std::cos(lat2) * std::sin(dlon * 0.5) * std::sin(dlon * 0.5);
    const double ang = 2.0 * std::asin(std::min(1.0, std::sqrt(a)));
    return ang * kMoonRadiusKm;
}

namespace
{
double sphericalBearingDeg(double lon1Deg, double lat1Deg, double lon2Deg, double lat2Deg)
{
    const double lat1 = lat1Deg * kDegToRad;
    const double lat2 = lat2Deg * kDegToRad;
    const double dlon = (lon2Deg - lon1Deg) * kDegToRad;
    const double y = std::sin(dlon) * std::cos(lat2);
    const double x = std::cos(lat1) * std::sin(lat2) - std::sin(lat1) * std::cos(lat2) * std::cos(dlon);
    double deg = std::atan2(y, x) * kRadToDeg;
    if (deg < 0.0)
        deg += 360.0;
    return deg;
}

QString compass8(double bearingDeg)
{
    static const char* kDirs[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    double b = std::fmod(bearingDeg, 360.0);
    if (b < 0.0)
        b += 360.0;
    const int idx = static_cast<int>(std::floor((b + 22.5) / 45.0)) & 7;
    return QString::fromLatin1(kDirs[idx]);
}
} // namespace

std::vector<NearbyLunarFeature> nearestLunarFeatures(
    double lonDeg, double latDeg, const LunarFeature* exclude, int maxCount)
{
    std::vector<NearbyLunarFeature> all;
    if (maxCount <= 0)
        return all;
    const auto& cat = lunarCatalog();
    all.reserve(cat.size());
    for (const LunarFeature& f : cat)
    {
        if (&f == exclude)
            continue;
        if (exclude && exclude->name && f.name && std::strcmp(exclude->name, f.name) == 0)
            continue;
        const double dist = lunarSurfaceDistanceKm(lonDeg, latDeg, f.lonDeg, f.latDeg);
        const double bearing = sphericalBearingDeg(lonDeg, latDeg, f.lonDeg, f.latDeg);
        all.push_back(NearbyLunarFeature{&f, dist, bearing, compass8(bearing)});
    }
    const size_t keep = std::min(all.size(), static_cast<size_t>(maxCount));
    std::partial_sort(all.begin(), all.begin() + static_cast<ptrdiff_t>(keep), all.end(),
        [](const NearbyLunarFeature& a, const NearbyLunarFeature& b) {
            return a.distanceKm < b.distanceKm;
        });
    all.resize(keep);
    return all;
}

LunarFeatureSolarInfo computeLunarFeatureSolarInfo(
    const LunarView& view, double lonDeg, double latDeg, double reliefOrDepthKm)
{
    constexpr double kSynodicMonthDays = 29.530588853;
    LunarFeatureSolarInfo info;
    // Morning terminator crosses lonDeg when sub-solar longitude is lonDeg + 90 deg.
    // Sub-solar longitude decreases from +180 (New Moon, day 0) through +90 (First Quarter),
    // 0 (Full Moon), -90 (Last Quarter) to -180 over one synodic month.
    const double sunriseSunLon = lonDeg + 90.0;
    info.sunriseAgeDays = std::fmod(
        ((180.0 - sunriseSunLon) / 360.0) * kSynodicMonthDays + 2.0 * kSynodicMonthDays,
        kSynodicMonthDays);
    info.sunsetAgeDays = std::fmod(info.sunriseAgeDays + 0.5 * kSynodicMonthDays, kSynodicMonthDays);

    if (view.valid && view.hasSun)
    {
        if (const auto alt = view.solarElevationDeg(lonDeg, latDeg))
        {
            info.hasSun = true;
            info.sunAltitudeDeg = *alt;
            info.sunAzimuthDeg = sphericalBearingDeg(lonDeg, latDeg, view.sunLonDeg, view.sunLatDeg);
            info.sunCompass = compass8(info.sunAzimuthDeg);
            info.shadowCompass = compass8(info.sunAzimuthDeg + 180.0);
            if (reliefOrDepthKm > 0.05 && info.sunAltitudeDeg > 0.5 && info.sunAltitudeDeg < 75.0)
            {
                const double len = reliefOrDepthKm / std::tan(info.sunAltitudeDeg * kDegToRad);
                if (std::isfinite(len) && len > 0.0 && len <= 250.0)
                    info.shadowLengthKm = len;
            }
        }
    }
    return info;
}

QString formatSelenographicCoord(const SelenographicCoord& coord)
{
    const QString lat = QString("%1° %2").arg(std::abs(coord.latDeg), 0, 'f', 2).arg(coord.latDeg >= 0.0 ? "N" : "S");
    const QString lon = QString("%1° %2").arg(std::abs(coord.lonDeg), 0, 'f', 2).arg(coord.lonDeg >= 0.0 ? "E" : "W");
    return lat + ", " + lon;
}

QString lunarPlaceText(const SelenographicCoord& coord)
{
    const LunarFeature* nearest = nullptr;
    double km = 0;
    for (const LunarFeature& f : lunarCatalog())
    {
        if (f.kind != LunarFeatureKind::Crater) continue;
        const double distance = lunarSurfaceDistanceKm(coord.lonDeg, coord.latDeg, f.lonDeg, f.latDeg);
        if (!nearest || distance < km) nearest = &f, km = distance;
    }
    return formatSelenographicCoord(coord) + (nearest ? QString(", %1 km from %2").arg(km, 0, 'f', 0).arg(nearest->name) : QString());
}

QString lunarFeatureKindName(LunarFeatureKind kind)
{
    switch (kind)
    {
    case LunarFeatureKind::Crater: return "Crater";
    case LunarFeatureKind::Mare: return "Mare / Basin";
    case LunarFeatureKind::MountainOrValley: return "Mountain / Valley / Rille";
    case LunarFeatureKind::LandingSite: return "Landing site";
    }
    return "Feature";
}

std::vector<ProjectedLunarFeature> projectVisibleLunarFeatures(
    const LunarView& view, int frameWidth, int frameHeight,
    const LunarAtlasFilter& filter, double shiftDx, double shiftDy, int maxLabels)
{
    std::vector<ProjectedLunarFeature> out;
    if (!view.valid || frameWidth <= 0 || frameHeight <= 0)
        return out;

    const double kmPerPx = view.scaleKmPerPx > 0.0 ? view.scaleKmPerPx : (kMoonRadiusKm / std::max(1.0, view.radiusPx));
    const double minCraterRadiusPx = 4.5; // Hide tiny craters when zoomed far out

    for (const LunarFeature& f : lunarCatalog())
    {
        if (f.kind == LunarFeatureKind::Crater && !filter.showCraters) continue;
        if (f.kind == LunarFeatureKind::Mare && !filter.showMaria) continue;
        if (f.kind == LunarFeatureKind::MountainOrValley && !filter.showMountainsAndValleys) continue;
        if (f.kind == LunarFeatureKind::LandingSite && !filter.showLandingSites) continue;

        const auto pos = view.project(f.lonDeg, f.latDeg, shiftDx, shiftDy);
        if (!pos) continue;
        if (pos->x() < -20.0 || pos->y() < -20.0 || pos->x() > frameWidth + 20.0 || pos->y() > frameHeight + 20.0)
            continue;

        const double radiusPx = (f.diameterKm > 0.0 && kmPerPx > 0.0) ? (0.5 * f.diameterKm / kmPerPx) : 0.0;
        if (f.kind == LunarFeatureKind::Crater && radiusPx < minCraterRadiusPx && f.diameterKm < 55.0)
            continue;

        ProjectedLunarFeature p;
        p.feature = &f;
        p.position = *pos;
        p.radiusPx = radiusPx;
        p.minorRatio = view.foreshortening(f.lonDeg, f.latDeg);
        // Tangent to limb (major axis) is perpendicular to the radial vector from disk center.
        const double rx = pos->x() - (view.cx + shiftDx);
        const double ry = pos->y() - (view.cy + shiftDy);
        p.ellipseAngleDeg = std::atan2(ry, rx) * kRadToDeg + 90.0;
        p.angularDiameterArcsec = f.diameterKm > 0.0 ? (f.diameterKm / kMeanKmPerArcsec) : 0.0;
        p.solarElevationDeg = view.solarElevationDeg(f.lonDeg, f.latDeg);
        p.labelVisible = false;
        out.push_back(p);
    }

    // Sort by visual importance: landing sites & prominent maria/large craters first.
    const auto priority = [](const ProjectedLunarFeature& p) {
        const LunarFeature& f = *p.feature;
        switch (f.kind)
        {
        case LunarFeatureKind::LandingSite: return 10000.0 + (f.name[0] == 'A' ? 500.0 : 0.0);
        case LunarFeatureKind::Mare: return 5000.0 + f.diameterKm;
        case LunarFeatureKind::MountainOrValley: return 2500.0 + f.diameterKm;
        case LunarFeatureKind::Crater: return f.diameterKm * 10.0 + (f.note[0] != '\0' ? 350.0 : 0.0);
        }
        return 0.0;
    };
    std::sort(out.begin(), out.end(), [&](const ProjectedLunarFeature& a, const ProjectedLunarFeature& b) {
        return priority(a) > priority(b);
    });

    // Screen-space label decluttering so names never pile on top of each other.
    std::vector<QRectF> occupied;
    occupied.reserve(static_cast<size_t>(std::max(0, maxLabels)));
    const double padScale = std::max(0.75, double(frameWidth) / 1000.0);
    int visibleCount = 0;
    for (auto& p : out)
    {
        if (visibleCount >= maxLabels)
            break;
        if (p.position.x() < 8.0 || p.position.y() < 12.0
            || p.position.x() > frameWidth - 20.0 || p.position.y() > frameHeight - 8.0)
            continue;
        const int chars = static_cast<int>(std::char_traits<char>::length(p.feature->name));
        const double boxW = std::max(54.0, chars * 7.6) * padScale;
        const double boxH = 20.0 * padScale;
        const QRectF labelBox(p.position.x() + 6.0 * padScale, p.position.y() - 0.5 * boxH, boxW, boxH);
        bool collides = false;
        for (const QRectF& r : occupied)
        {
            if (r.intersects(labelBox))
            {
                collides = true;
                break;
            }
        }
        if (!collides)
        {
            p.labelVisible = true;
            occupied.push_back(labelBox);
            ++visibleCount;
        }
    }
    return out;
}

// Private state for LunarAtlasTracker so OpenCV matrices stay out of the public header.
struct LunarAtlasTracker::Impl
{
    struct TrackSample
    {
        cv::Mat small;
        std::chrono::steady_clock::time_point time{};
    };

    std::deque<FramePtr> buffer;
    std::deque<TrackSample> history; // Recent ~0.8 s samples for seeing-tolerant windowed speed
    cv::Mat prevSmall;
    cv::Mat hann;
    int frameW{0}, frameH{0};
    std::chrono::steady_clock::time_point prevTime{};
    std::chrono::steady_clock::time_point steadySince{};
    bool hasPrev{false};
    bool hasSteadyStart{false};
    int consecutiveMovingSamples{0};

    // Anchored solved reference frame for direct zero-drift tracking (kept immutable).
    cv::Mat anchorSmall;
    double anchorScale{1.0};
    bool hasAnchor{false};
    bool autoSolveAttempted{false};
    int badAnchorSamples{0};
    int goodAnchorSamples{0};
    double lastDriftDx{0.0};
    double lastDriftDy{0.0};
};

LunarAtlasTracker::LunarAtlasTracker()
    : impl_(std::make_unique<Impl>())
{
}

LunarAtlasTracker::~LunarAtlasTracker() = default;

void LunarAtlasTracker::reset()
{
    impl_->buffer.clear();
    impl_->history.clear();
    impl_->prevSmall.release();
    impl_->hann.release();
    impl_->anchorSmall.release();
    impl_->frameW = impl_->frameH = 0;
    impl_->hasPrev = false;
    impl_->hasSteadyStart = false;
    impl_->consecutiveMovingSamples = 0;
    impl_->hasAnchor = false;
    impl_->autoSolveAttempted = false;
    impl_->badAnchorSamples = 0;
    impl_->goodAnchorSamples = 0;
    impl_->lastDriftDx = impl_->lastDriftDy = 0.0;
    state_ = AtlasTrackState::Idle;
    canIdentify_ = false;
}

void LunarAtlasTracker::markAutoSolveAttempted()
{
    impl_->autoSolveAttempted = true;
}

AtlasAnchorMatch LunarAtlasTracker::anchorToSolvedFrame(const FramePtr& solvedRefFrame,
    const FramePtr& currentLiveFrame)
{
    AtlasAnchorMatch result;
    if (!solvedRefFrame || solvedRefFrame->width < 32 || solvedRefFrame->height < 32)
        return result;

    impl_->anchorSmall = toTrackMat(*solvedRefFrame, impl_->anchorScale);
    if (impl_->hann.empty() || impl_->hann.size() != impl_->anchorSmall.size())
        cv::createHanningWindow(impl_->hann, impl_->anchorSmall.size(), CV_32F);
    impl_->frameW = solvedRefFrame->width;
    impl_->frameH = solvedRefFrame->height;
    impl_->hasAnchor = true;
    impl_->autoSolveAttempted = false;
    impl_->badAnchorSamples = 0;
    impl_->goodAnchorSamples = 0;
    impl_->consecutiveMovingSamples = 0;

    if (currentLiveFrame && currentLiveFrame.get() != solvedRefFrame.get())
    {
        if (currentLiveFrame->width == solvedRefFrame->width
            && currentLiveFrame->height == solvedRefFrame->height)
        {
            double liveScale = 1.0;
            const cv::Mat liveSmall = toTrackMat(*currentLiveFrame, liveScale);
            if (liveSmall.size() == impl_->anchorSmall.size())
            {
                double corr = 0.0;
                const cv::Point2d d = safePhaseCorrelate(impl_->anchorSmall, liveSmall, impl_->hann, &corr);
                const double dx = d.x / impl_->anchorScale;
                const double dy = d.y / impl_->anchorScale;
                const bool withinLimits = std::isfinite(dx) && std::isfinite(dy)
                    && std::abs(dx) <= kMaxAxisDriftFraction * solvedRefFrame->width
                    && std::abs(dy) <= kMaxAxisDriftFraction * solvedRefFrame->height;
                if (corr >= 0.08 && withinLimits)
                {
                    impl_->lastDriftDx = dx;
                    impl_->lastDriftDy = dy;
                    state_ = AtlasTrackState::Locked;
                    canIdentify_ = true;
                    result.matched = true;
                    result.driftDx = dx;
                    result.driftDy = dy;
                    result.correlation = corr;
                    return result;
                }
                result.correlation = corr;
            }
        }
        // The telescope moved off the solved terrain or frame geometry changed while solving.
        // Refuse to draw stale labels and require a fresh steady settle on the new view.
        impl_->hasAnchor = false;
        impl_->anchorSmall.release();
        impl_->lastDriftDx = 0.0;
        impl_->lastDriftDy = 0.0;
        impl_->hasSteadyStart = false;
        impl_->buffer.clear();
        state_ = AtlasTrackState::Settling;
        canIdentify_ = false;
        result.matched = false;
        return result;
    }

    impl_->lastDriftDx = 0.0;
    impl_->lastDriftDy = 0.0;
    state_ = AtlasTrackState::Locked;
    canIdentify_ = true;
    result.matched = true;
    result.correlation = 1.0;
    return result;
}

std::vector<FramePtr> LunarAtlasTracker::bufferedFrames() const
{
    return {impl_->buffer.begin(), impl_->buffer.end()};
}

AtlasTrackUpdate LunarAtlasTracker::onFrame(const FramePtr& frame, std::chrono::steady_clock::time_point now)
{
    AtlasTrackUpdate upd;
    if (!frame || frame->width < 16 || frame->height < 16)
        return upd;

    // Reset if frame dimensions changed (ROI/binning/recording switch).
    if (impl_->frameW != frame->width || impl_->frameH != frame->height)
    {
        reset();
        impl_->frameW = frame->width;
        impl_->frameH = frame->height;
    }

    double scale = 1.0;
    const cv::Mat curSmall = toTrackMat(*frame, scale);
    if (impl_->hann.empty() || impl_->hann.size() != curSmall.size())
        cv::createHanningWindow(impl_->hann, curSmall.size(), CV_32F);

    double stepSpeed = 0.0;
    double stepCorr = 1.0;
    if (impl_->hasPrev && impl_->prevSmall.size() == curSmall.size())
    {
        const double dt = std::max(0.02, std::chrono::duration<double>(now - impl_->prevTime).count());
        const cv::Point2d shift = safePhaseCorrelate(impl_->prevSmall, curSmall, impl_->hann, &stepCorr);
        const double dx = shift.x / scale;
        const double dy = shift.y / scale;
        stepSpeed = std::hypot(dx, dy) / dt;
    }

    // Windowed net speed over ~0.4-0.8 s distinguishes sustained slewing from zero-mean seeing jitter.
    while (impl_->history.size() > 1
        && std::chrono::duration<double>(now - impl_->history.front().time).count() > 0.85)
    {
        impl_->history.pop_front();
    }
    double effectiveSpeed = stepSpeed;
    double windowCorr = stepCorr;
    if (!impl_->history.empty() && impl_->history.front().small.size() == curSmall.size())
    {
        const double winDt = std::chrono::duration<double>(now - impl_->history.front().time).count();
        if (winDt >= 0.35)
        {
            const cv::Point2d winShift = safePhaseCorrelate(impl_->history.front().small, curSmall, impl_->hann, &windowCorr);
            const double wdx = winShift.x / scale;
            const double wdy = winShift.y / scale;
            if (windowCorr >= 0.06 && std::isfinite(wdx) && std::isfinite(wdy))
                effectiveSpeed = std::hypot(wdx, wdy) / winDt;
        }
    }

    impl_->prevSmall = curSmall;
    impl_->prevTime = now;
    impl_->hasPrev = true;
    impl_->history.push_back({curSmall, now});
    while (impl_->history.size() > 8)
        impl_->history.pop_front();

    const double maxDim = static_cast<double>(std::max(frame->width, frame->height));
    const double steadySpeedLimit = std::max(kSteadySpeedPxPerSec, 0.015 * maxDim);
    const double slewSpeedLimit = std::max(kMoveSpeedPxPerSec, 0.025 * maxDim);
    const double seeingJumpLimit = std::max(kMaxSeeingJumpPxPerSec, 0.04 * maxDim);
    const double maxDxLimit = kMaxAxisDriftFraction * frame->width;
    const double maxDyLimit = kMaxAxisDriftFraction * frame->height;
    const double reacquireDxLimit = kReacquireAxisDriftFraction * frame->width;
    const double reacquireDyLimit = kReacquireAxisDriftFraction * frame->height;

    const auto pushSteadyFrame = [&](const FramePtr& f) {
        impl_->buffer.push_back(f);
        while (impl_->buffer.size() > kMaxBufferedFrames)
            impl_->buffer.pop_front();
    };

    bool sampleSteadyForIdentify = false;

    if (state_ == AtlasTrackState::Locked && impl_->hasAnchor && impl_->anchorSmall.size() == curSmall.size())
    {
        // Anchor-first tracking: stay locked through seeing jumps as long as the
        // terrain still matches the immutable solve reference within 30% per axis.
        double anchorCorr = 0.0;
        const cv::Point2d d = safePhaseCorrelate(impl_->anchorSmall, curSmall, impl_->hann, &anchorCorr);
        const double driftDx = d.x / impl_->anchorScale;
        const double driftDy = d.y / impl_->anchorScale;
        const bool anchorOk = (anchorCorr >= 0.08)
            && std::isfinite(driftDx) && std::isfinite(driftDy)
            && std::abs(driftDx) <= maxDxLimit
            && std::abs(driftDy) <= maxDyLimit;

        if (anchorOk)
        {
            impl_->badAnchorSamples = 0;
            impl_->goodAnchorSamples = 0;
            impl_->lastDriftDx = driftDx;
            impl_->lastDriftDy = driftDy;
            upd.correlation = anchorCorr;
            if (stepSpeed <= seeingJumpLimit && stepCorr >= 0.06)
                pushSteadyFrame(frame);
        }
        else if (++impl_->badAnchorSamples < kConfirmSlewSamples)
        {
            // Brief 1-2 sample disturbance: hold the last valid lock without flickering.
            upd.correlation = anchorCorr;
        }
        else
        {
            // Confirmed slew or sustained loss of match: hide the stale overlay and
            // require a fresh steady settle for auto-identify on the new view. Keep
            // anchorSmall in the background so a passing cloud returning to the same
            // terrain can restore lock cleanly once it matches strongly again.
            impl_->badAnchorSamples = 0;
            impl_->goodAnchorSamples = 0;
            impl_->consecutiveMovingSamples = 0;
            impl_->autoSolveAttempted = false;
            impl_->hasSteadyStart = false;
            impl_->buffer.clear();
            impl_->history.clear();
            impl_->history.push_back({curSmall, now});
            state_ = (effectiveSpeed > steadySpeedLimit || stepCorr < 0.06)
                ? AtlasTrackState::Moving
                : AtlasTrackState::Settling;
            if (state_ == AtlasTrackState::Settling)
            {
                impl_->hasSteadyStart = true;
                impl_->steadySince = now;
                if (stepSpeed <= seeingJumpLimit && stepCorr >= 0.06)
                    pushSteadyFrame(frame);
            }
            upd.correlation = anchorCorr;
        }
    }
    else
    {
        // Not currently locked: first check if the original solved terrain has
        // reliably returned (e.g. after a passing cloud or brief disturbance).
        bool reacquired = false;
        if (impl_->hasAnchor && impl_->anchorSmall.size() == curSmall.size())
        {
            double anchorCorr = 0.0;
            const cv::Point2d d = safePhaseCorrelate(impl_->anchorSmall, curSmall, impl_->hann, &anchorCorr);
            const double driftDx = d.x / impl_->anchorScale;
            const double driftDy = d.y / impl_->anchorScale;
            const bool strongMatch = (anchorCorr >= 0.14)
                && std::isfinite(driftDx) && std::isfinite(driftDy)
                && std::abs(driftDx) <= reacquireDxLimit
                && std::abs(driftDy) <= reacquireDyLimit;
            if (strongMatch)
            {
                if (++impl_->goodAnchorSamples >= kReacquireSamples)
                {
                    impl_->lastDriftDx = driftDx;
                    impl_->lastDriftDy = driftDy;
                    impl_->badAnchorSamples = 0;
                    impl_->goodAnchorSamples = 0;
                    impl_->consecutiveMovingSamples = 0;
                    upd.correlation = anchorCorr;
                    state_ = AtlasTrackState::Locked;
                    if (stepSpeed <= seeingJumpLimit && stepCorr >= 0.06)
                        pushSteadyFrame(frame);
                    reacquired = true;
                }
            }
            else
            {
                impl_->goodAnchorSamples = 0;
            }
        }

        if (!reacquired)
        {
            // Hysteresis: entering Settling requires speed <= steadySpeedLimit, while
            // resetting an active settle requires sustained speed > slewSpeedLimit
            // (a real pan/slew, not lunar drift or seeing gusts).
            const double motionLimit = impl_->hasSteadyStart ? slewSpeedLimit : steadySpeedLimit;
            const bool sampleMoving = (effectiveSpeed > motionLimit) || (stepCorr < 0.06);
            if (sampleMoving)
                ++impl_->consecutiveMovingSamples;
            else
                impl_->consecutiveMovingSamples = 0;

            if (impl_->consecutiveMovingSamples >= kConfirmMotionSamples)
            {
                // Confirmed ongoing motion: reset the settle countdown and clear non-steady frames.
                impl_->buffer.clear();
                impl_->hasSteadyStart = false;
                impl_->autoSolveAttempted = false;
                impl_->history.clear();
                impl_->history.push_back({curSmall, now});
                state_ = AtlasTrackState::Moving;
            }
            else
            {
                // Steady (or a brief seeing/wind wobble that must not reset the timer).
                // Require an actual steady sample before buffering or entering ReadyToSolve
                // so a solve never starts on the first frame of a pan.
                const bool sampleSteady = !sampleMoving && effectiveSpeed <= steadySpeedLimit
                    && stepSpeed <= seeingJumpLimit && stepCorr >= 0.06;
                sampleSteadyForIdentify = sampleSteady;
                if (sampleSteady)
                {
                    pushSteadyFrame(frame);
                    if (!impl_->hasSteadyStart)
                    {
                        impl_->hasSteadyStart = true;
                        impl_->steadySince = now;
                    }
                }

                if (impl_->hasSteadyStart)
                {
                    const double steadySec = std::max(0.0, std::chrono::duration<double>(now - impl_->steadySince).count());
                    upd.steadySeconds = std::min(steadySec, kSettleDurationSec);
                    if (sampleSteady && steadySec >= kSettleDurationSec && impl_->buffer.size() >= kMinManualIdentifyFrames)
                    {
                        state_ = AtlasTrackState::ReadyToSolve;
                        upd.shouldAutoSolve = !impl_->autoSolveAttempted;
                    }
                    else
                    {
                        state_ = AtlasTrackState::Settling;
                    }
                }
                else
                {
                    state_ = AtlasTrackState::Moving;
                }
            }
        }
    }

    upd.state = state_;
    upd.driftDx = impl_->lastDriftDx;
    upd.driftDy = impl_->lastDriftDy;
    upd.speedPxPerSec = effectiveSpeed;
    if (upd.correlation == 0.0)
        upd.correlation = stepCorr;
    upd.bufferedFrames = static_cast<int>(impl_->buffer.size());
    upd.overlayVisible = (state_ == AtlasTrackState::Locked);
    upd.canIdentify = (state_ == AtlasTrackState::ReadyToSolve || state_ == AtlasTrackState::Locked)
        || (state_ == AtlasTrackState::Settling && sampleSteadyForIdentify
            && impl_->consecutiveMovingSamples == 0 && impl_->buffer.size() >= kMinManualIdentifyFrames);
    canIdentify_ = upd.canIdentify;
    return upd;
}

namespace
{

QString lightingCategory(std::optional<double> solarElevationDeg)
{
    if (!solarElevationDeg)
        return QStringLiteral("unknown");
    const double el = *solarElevationDeg;
    if (el < -1.0)
        return QStringLiteral("shadow/earthshine");
    if (el < 12.0)
        return QStringLiteral("near terminator");
    return QStringLiteral("sunlit");
}

struct AtlasExportFeatures
{
    std::vector<ProjectedLunarFeature> allFeatures;
    std::set<const LunarFeature*> labeledOnPng;
    std::optional<SelenographicCoord> center;
    int frameWidth{0};
    int frameHeight{0};
};

AtlasExportFeatures collectExportFeatures(const LunarAtlasRecordingSnapshot& snapshot)
{
    AtlasExportFeatures out;
    out.frameWidth = snapshot.baseImage.width();
    out.frameHeight = snapshot.baseImage.height();
    for (const auto& pf : snapshot.overlay.features)
    {
        if (pf.feature && pf.labelVisible)
            out.labeledOnPng.insert(pf.feature);
    }
    if (snapshot.overlay.view.valid && out.frameWidth > 0 && out.frameHeight > 0)
    {
        LunarAtlasFilter allCategories = snapshot.overlay.filter;
        allCategories.showCraters = true;
        allCategories.showMaria = true;
        allCategories.showMountainsAndValleys = true;
        allCategories.showLandingSites = true;
        out.allFeatures = projectVisibleLunarFeatures(
            snapshot.overlay.view, out.frameWidth, out.frameHeight,
            allCategories, snapshot.overlay.shiftDx, snapshot.overlay.shiftDy, 0);
        out.center = snapshot.overlay.view.unproject(
            out.frameWidth * 0.5, out.frameHeight * 0.5,
            snapshot.overlay.shiftDx, snapshot.overlay.shiftDy);
    }
    if (!out.center)
        out.center = snapshot.overlay.view.frameCenter;
    return out;
}

} // namespace

QImage renderLunarAtlasOverlayImage(const QImage& baseImage,
    const LunarAtlasOverlay& overlay, const QString& caption)
{
    if (baseImage.isNull() || !overlay.view.valid)
        return {};

    const int w = baseImage.width();
    const int h = baseImage.height();
    const int fontPx = std::clamp(static_cast<int>(std::lround(std::min(w, h) / 58.0)), 11, 22);
    const int footerH = caption.isEmpty() ? 0 : std::max(28, fontPx + 16);

    QImage canvas(w, h + footerH, QImage::Format_RGB32);
    canvas.fill(QColor("#0a0f14"));

    QPainter painter(&canvas);
    painter.drawImage(0, 0, baseImage);

    // Draw a crisp copy of the live overlay without transient hover/selection highlights.
    LunarAtlasOverlay clean = overlay;
    clean.hoveredIndex = -1;
    clean.selectedIndex = -1;
    paintLunarAtlasOverlay(painter, QRectF(0.0, 0.0, static_cast<double>(w), static_cast<double>(h)),
        QRect(0, 0, w, h), QSize(w, h), clean, fontPx);

    if (footerH > 0)
    {
        const QRect footerRect(0, h, w, footerH);
        painter.fillRect(footerRect, QColor("#0d151d"));
        painter.setPen(QColor("#263847"));
        painter.drawLine(0, h, w, h);
        QFont capFont = painter.font();
        capFont.setPixelSize(std::clamp(fontPx - 1, 10, 18));
        capFont.setBold(false);
        painter.setFont(capFont);
        painter.setPen(QColor("#cfe0eb"));
        const QFontMetrics fm(capFont);
        const QString elided = fm.elidedText(caption, Qt::ElideRight, std::max(40, w - 20));
        painter.drawText(footerRect.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, elided);
    }

    return canvas;
}

QString LunarView::solverShortName() const
{
    return isLocalSolve() ? QStringLiteral("Local offline") : QStringLiteral("SkySolver");
}

QString LunarView::solverAttribution() const
{
    return isLocalSolve()
        ? QStringLiteral("SeleneWatch Local Offline Solver (NASA LROC WAC / LOLA, public domain)")
        : QStringLiteral("SkySolver (https://skysolver.app)");
}

QString formatLunarAtlasText(const LunarAtlasRecordingSnapshot& snapshot,
    const QString& softwareVersion, const QString& recordingFolderName, const QString& capturedUtc)
{
    const LunarView& view = snapshot.overlay.view;
    const AtlasExportFeatures exp = collectExportFeatures(snapshot);
    QString scaleNote;
    const bool scaleOk = view.scaleConsistentWith(snapshot.arcsecPerPixel, &scaleNote);

    QString text;
    QTextStream out(&text);
    out << "software: SeleneWatch " << softwareVersion << "\n";
    out << "kind: lunar atlas recording annotation\n";
    if (!capturedUtc.isEmpty())
        out << "captured_utc: " << capturedUtc << "\n";
    if (!snapshot.relativeSeconds.isEmpty()) out << "source_relative_s: " << snapshot.relativeSeconds << "\n";
    if (!recordingFolderName.isEmpty())
        out << "recording_folder: " << recordingFolderName << "\n";
    out << "frame_size: " << exp.frameWidth << "x" << exp.frameHeight << "\n";
    out << "solver: " << view.solverAttribution() << "\n";
    out << "catalog: IAU / USGS Gazetteer of Planetary Nomenclature (public domain)\n";
    out << "verdict: " << view.verdict << "\n";
    out << "solve_path: " << view.path << "\n";
    if (view.undatedEstimate && view.librationFitted)
        out << "libration_fitted: yes (capture UTC unknown; fitted from the image; coordinates estimated)\n";
    else if (view.undatedEstimate)
        out << "libration_assumed: yes (capture UTC unknown; assumed 0 deg, 0 deg; coordinates estimated)\n";
    if (!view.variant.isEmpty())
        out << "stretch_variant: " << view.variant << "\n";
    out << "confidence: " << QString::number(view.confidence, 'f', 4) << "\n";
    out << "runner_up: " << QString::number(view.runnerUp, 'f', 4) << "\n";
    if (exp.center)
    {
        out << "center_formatted: " << formatSelenographicCoord(*exp.center) << "\n";
        out << "center_lat_deg: " << QString::number(exp.center->latDeg, 'f', 4) << "\n";
        out << "center_lon_deg: " << QString::number(exp.center->lonDeg, 'f', 4) << "\n";
    }
    out << "disk_center_px: " << QString::number(view.cx + snapshot.overlay.shiftDx, 'f', 2)
        << ", " << QString::number(view.cy + snapshot.overlay.shiftDy, 'f', 2) << "\n";
    out << "disk_radius_px: " << QString::number(view.radiusPx, 'f', 2) << "\n";
    out << "rotation_rho_deg: " << QString::number(view.rhoDeg, 'f', 3) << "\n";
    out << "parity: " << view.parity << "\n";
    out << "sub_earth_lat_deg: " << QString::number(view.lat0Deg, 'f', 4) << "\n";
    out << "sub_earth_lon_deg: " << QString::number(view.lon0Deg, 'f', 4) << "\n";
    out << "scale_km_per_px: " << QString::number(view.scaleKmPerPx, 'f', 4) << "\n";
    out << "live_drift_dx_px: " << QString::number(snapshot.overlay.shiftDx, 'f', 2) << "\n";
    out << "live_drift_dy_px: " << QString::number(snapshot.overlay.shiftDy, 'f', 2) << "\n";
    if (snapshot.arcsecPerPixel)
    {
        out << "configured_arcsec_per_px: " << QString::number(*snapshot.arcsecPerPixel, 'f', 4) << "\n";
        out << "scale_consistent: " << (scaleOk ? "yes" : "no") << " (" << scaleNote << ")\n";
    }
    if (!view.phaseName.isEmpty())
    {
        out << "phase_name: " << view.phaseName << "\n";
        out << "phase_fraction: " << QString::number(view.phaseFraction, 'f', 3) << "\n";
    }
    if (view.hasSun)
    {
        out << "sub_solar_lat_deg: " << QString::number(view.sunLatDeg, 'f', 4) << "\n";
        out << "sub_solar_lon_deg: " << QString::number(view.sunLonDeg, 'f', 4) << "\n";
    }
    out << "visible_feature_count: " << exp.allFeatures.size() << "\n";
    out << "labeled_on_png_count: " << exp.labeledOnPng.size() << "\n";
    out << "\nfeatures_in_frame:\n";
    out << "# Name                       | Type                      | Lat (deg) | Lon (deg) | Diam (km) | Ang (\") | Depth (km) | Sun Alt (deg) | Lighting          | Frame X | Frame Y | Labeled | Note\n";

    for (const auto& pf : exp.allFeatures)
    {
        if (!pf.feature) continue;
        const LunarFeature& f = *pf.feature;
        const QString name = QString::fromUtf8(f.name).leftJustified(28, ' ');
        const QString type = lunarFeatureKindName(f.kind).leftJustified(25, ' ');
        const QString lat = QString::number(f.latDeg, 'f', 2).rightJustified(9, ' ');
        const QString lon = QString::number(f.lonDeg, 'f', 2).rightJustified(9, ' ');
        const QString diam = (f.diameterKm > 0.0
            ? QString::number(f.diameterKm, 'f', f.diameterKm < 10.0 ? 1 : 0)
            : QStringLiteral("-")).rightJustified(9, ' ');
        const QString ang = (pf.angularDiameterArcsec > 0.0
            ? QString::number(pf.angularDiameterArcsec, 'f', 1)
            : QStringLiteral("-")).rightJustified(7, ' ');
        const QString depth = (f.depthKm > 0.0
            ? QString::number(f.depthKm, 'f', 1)
            : QStringLiteral("-")).rightJustified(10, ' ');
        const QString sunAlt = (pf.solarElevationDeg
            ? QString::number(*pf.solarElevationDeg, 'f', 1)
            : QStringLiteral("-")).rightJustified(13, ' ');
        const QString light = lightingCategory(pf.solarElevationDeg).leftJustified(17, ' ');
        const QString fx = QString::number(pf.position.x(), 'f', 1).rightJustified(7, ' ');
        const QString fy = QString::number(pf.position.y(), 'f', 1).rightJustified(7, ' ');
        const QString labeled = (exp.labeledOnPng.count(&f) ? QStringLiteral("yes") : QStringLiteral("no")).leftJustified(7, ' ');
        const QString note = (f.note && f.note[0] != '\0') ? QString::fromUtf8(f.note) : QString();
        out << name << " | " << type << " | " << lat << " | " << lon << " | " << diam
            << " | " << ang << " | " << depth << " | " << sunAlt << " | " << light
            << " | " << fx << " | " << fy << " | " << labeled << " | " << note << "\n";
    }
    return text;
}

QByteArray formatLunarAtlasJson(const LunarAtlasRecordingSnapshot& snapshot,
    const QString& softwareVersion, const QString& recordingFolderName, const QString& capturedUtc)
{
    const LunarView& view = snapshot.overlay.view;
    const AtlasExportFeatures exp = collectExportFeatures(snapshot);
    QString scaleNote;
    const bool scaleOk = view.scaleConsistentWith(snapshot.arcsecPerPixel, &scaleNote);

    QJsonObject root;
    root.insert(QStringLiteral("software"), QStringLiteral("SeleneWatch ") + softwareVersion);
    root.insert(QStringLiteral("kind"), QStringLiteral("lunar atlas recording annotation"));
    if (!capturedUtc.isEmpty())
        root.insert(QStringLiteral("captured_utc"), capturedUtc);
    if (!snapshot.relativeSeconds.isEmpty()) root.insert(QStringLiteral("source_relative_s"), snapshot.relativeSeconds);
    if (!recordingFolderName.isEmpty())
        root.insert(QStringLiteral("recording_folder"), recordingFolderName);
    root.insert(QStringLiteral("frame_size"), QJsonObject{
        {QStringLiteral("width"), exp.frameWidth},
        {QStringLiteral("height"), exp.frameHeight}
    });
    root.insert(QStringLiteral("attribution"), QJsonObject{
        {QStringLiteral("solver"), view.solverAttribution()},
        {QStringLiteral("catalog"), QStringLiteral("IAU / USGS Gazetteer of Planetary Nomenclature (public domain)")}
    });

    QJsonObject sol;
    sol.insert(QStringLiteral("verdict"), view.verdict);
    sol.insert(QStringLiteral("solve_path"), view.path);
    sol.insert(QStringLiteral("undated_estimate"), view.undatedEstimate);
    sol.insert(QStringLiteral("libration_fitted"), view.librationFitted);
    sol.insert(QStringLiteral("stretch_variant"), view.variant);
    sol.insert(QStringLiteral("confidence"), view.confidence);
    sol.insert(QStringLiteral("runner_up"), view.runnerUp);
    if (exp.center)
    {
        sol.insert(QStringLiteral("center_lat_deg"), exp.center->latDeg);
        sol.insert(QStringLiteral("center_lon_deg"), exp.center->lonDeg);
        sol.insert(QStringLiteral("center_formatted"), formatSelenographicCoord(*exp.center));
    }
    sol.insert(QStringLiteral("disk_center_px"), QJsonObject{
        {QStringLiteral("x"), view.cx + snapshot.overlay.shiftDx},
        {QStringLiteral("y"), view.cy + snapshot.overlay.shiftDy}
    });
    sol.insert(QStringLiteral("disk_radius_px"), view.radiusPx);
    sol.insert(QStringLiteral("rotation_rho_deg"), view.rhoDeg);
    sol.insert(QStringLiteral("parity"), view.parity);
    sol.insert(QStringLiteral("sub_earth_lat_deg"), view.lat0Deg);
    sol.insert(QStringLiteral("sub_earth_lon_deg"), view.lon0Deg);
    sol.insert(QStringLiteral("scale_km_per_px"), view.scaleKmPerPx);
    sol.insert(QStringLiteral("live_drift_dx_px"), snapshot.overlay.shiftDx);
    sol.insert(QStringLiteral("live_drift_dy_px"), snapshot.overlay.shiftDy);
    if (snapshot.arcsecPerPixel)
    {
        sol.insert(QStringLiteral("configured_arcsec_per_px"), *snapshot.arcsecPerPixel);
        sol.insert(QStringLiteral("scale_consistent"), scaleOk);
        sol.insert(QStringLiteral("scale_note"), scaleNote);
    }
    if (!view.phaseName.isEmpty())
    {
        sol.insert(QStringLiteral("phase_name"), view.phaseName);
        sol.insert(QStringLiteral("phase_fraction"), view.phaseFraction);
        sol.insert(QStringLiteral("waxing"), view.waxing);
    }
    if (view.hasSun)
    {
        sol.insert(QStringLiteral("sub_solar_lat_deg"), view.sunLatDeg);
        sol.insert(QStringLiteral("sub_solar_lon_deg"), view.sunLonDeg);
    }
    root.insert(QStringLiteral("solution"), sol);

    const LunarAtlasFilter& flt = snapshot.overlay.filter;
    root.insert(QStringLiteral("overlay_filter"), QJsonObject{
        {QStringLiteral("show_craters"), flt.showCraters},
        {QStringLiteral("show_maria"), flt.showMaria},
        {QStringLiteral("show_mountains_and_valleys"), flt.showMountainsAndValleys},
        {QStringLiteral("show_landing_sites"), flt.showLandingSites},
        {QStringLiteral("show_grid"), flt.showGrid},
        {QStringLiteral("show_crater_rings"), flt.showCraterRings},
        {QStringLiteral("show_limb"), flt.showLimb}
    });

    QJsonArray featuresArr;
    for (const auto& pf : exp.allFeatures)
    {
        if (!pf.feature) continue;
        const LunarFeature& f = *pf.feature;
        QJsonObject obj;
        obj.insert(QStringLiteral("name"), QString::fromUtf8(f.name));
        obj.insert(QStringLiteral("kind"), lunarFeatureKindName(f.kind));
        obj.insert(QStringLiteral("lat_deg"), f.latDeg);
        obj.insert(QStringLiteral("lon_deg"), f.lonDeg);
        obj.insert(QStringLiteral("coord_formatted"), formatSelenographicCoord({f.latDeg, f.lonDeg}));
        obj.insert(QStringLiteral("diameter_km"), f.diameterKm);
        obj.insert(QStringLiteral("angular_diameter_arcsec"), pf.angularDiameterArcsec);
        if (f.depthKm > 0.0)
            obj.insert(QStringLiteral("depth_km"), f.depthKm);
        if (pf.solarElevationDeg)
            obj.insert(QStringLiteral("solar_elevation_deg"), *pf.solarElevationDeg);
        obj.insert(QStringLiteral("lighting"), lightingCategory(pf.solarElevationDeg));
        obj.insert(QStringLiteral("frame_x"), pf.position.x());
        obj.insert(QStringLiteral("frame_y"), pf.position.y());
        obj.insert(QStringLiteral("radius_px"), pf.radiusPx);
        obj.insert(QStringLiteral("minor_ratio"), pf.minorRatio);
        obj.insert(QStringLiteral("ellipse_angle_deg"), pf.ellipseAngleDeg);
        obj.insert(QStringLiteral("labeled_on_png"), exp.labeledOnPng.count(&f) > 0);
        if (f.note && f.note[0] != '\0')
            obj.insert(QStringLiteral("note"), QString::fromUtf8(f.note));
        featuresArr.append(obj);
    }
    root.insert(QStringLiteral("features"), featuresArr);

    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}
