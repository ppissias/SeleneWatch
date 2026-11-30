#include "recording/flash_photometry.h"

#include "display/preview_image.h"
#include "recording/metadata_text.h"
#include "recording/nightly_report_style.h"
#include "recording/ser_writer.h"
#include "selenewatch_version.h"

#include <QtCore/QBuffer>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtCore/QUuid>
#include <QtGui/QPainter>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <exception>
#include <vector>

namespace
{
// Aperture sum, ceiling flags, and annulus samples for one native channel.
struct Aperture
{
    double sum{};
    int pixels{};
    bool apertureCeiling{};
    bool annulusCeiling{};
    std::vector<int> skySamples;
};

// Sigma-clipped annulus mean and sample variance so hot pixels or a bright
// crater rim do not bias the background or inflate its noise estimate.
struct BackgroundEstimate
{
    double mean{};
    double variance{};
    int usedPixels{};
};

double sortedMedian(const std::vector<int>& sorted)
{
    const size_t n = sorted.size();
    return (n % 2 == 1) ? double(sorted[n / 2]) : 0.5 * (sorted[n / 2 - 1] + sorted[n / 2]);
}

BackgroundEstimate robustBackground(std::vector<int>& samples, int ceiling)
{
    const size_t n = samples.size();
    const size_t minKeep = std::max<size_t>(2, (n + 1) / 2);
    std::sort(samples.begin(), samples.end());
    const double med = sortedMedian(samples);

    std::vector<int> absDev;
    absDev.reserve(n);
    for (int v : samples)
        absDev.push_back(static_cast<int>(std::llround(std::abs(v - med))));
    std::sort(absDev.begin(), absDev.end());
    const double mad = sortedMedian(absDev);

    std::vector<int> kept;
    kept.reserve(n);
    if (mad > 0.0)
    {
        const double cutoff = 3.5 * 1.4826 * mad;
        for (int v : samples)
            if (std::abs(v - med) <= cutoff)
                kept.push_back(v);
        if (kept.size() < minKeep)
            kept = samples;
    }
    else
    {
        for (int v : samples)
            if (v < ceiling)
                kept.push_back(v);
        if (kept.size() < minKeep)
            kept = samples;
        for (int iter = 0; iter < 3; ++iter)
        {
            double sum = 0.0;
            for (int v : kept) sum += v;
            const double mean = sum / kept.size();
            double sq = 0.0;
            for (int v : kept) { const double d = v - mean; sq += d * d; }
            const double sigma = std::sqrt(sq / (kept.size() - 1));
            if (sigma <= 0.0) break;
            std::vector<int> next;
            next.reserve(kept.size());
            for (int v : kept)
                if (std::abs(v - mean) <= 3.0 * sigma)
                    next.push_back(v);
            if (next.size() == kept.size() || next.size() < minKeep) break;
            kept = std::move(next);
        }
    }

    double sum = 0.0;
    for (int v : kept) sum += v;
    const double mean = sum / kept.size();
    double sq = 0.0;
    for (int v : kept) { const double d = v - mean; sq += d * d; }
    return {mean, sq / (kept.size() - 1), static_cast<int>(kept.size())};
}

QJsonArray measure(const Frame& f, int cx, int cy, int radius, int inner, int outer)
{
    Aperture bands[3];
    const bool rgb = f.format == PixelFormat::RGB888;
    const bool mosaic = f.bayer != BayerPattern::None && !rgb;
    const char* cell = bayerPatternName(f.bayer);
    const int ceiling = (1 << f.significantBits) - 1;
    for (int y = std::max(0, cy - outer); y <= std::min(f.height - 1, cy + outer); ++y)
    {
        for (int x = std::max(0, cx - outer); x <= std::min(f.width - 1, cx + outer); ++x)
        {
            const int r2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (r2 > outer * outer || (r2 > radius * radius && r2 < inner * inner))
                continue;
            const size_t pos = (size_t(y) * f.width + x) * bytesPerPixel(f.format);
            for (int c = 0; c < (rgb ? 3 : 1); ++c)
            {
                const char filter = mosaic ? cell[(y % 2) * 2 + x % 2] : 'R';
                auto& a = bands[mosaic ? (filter == 'R' ? 0 : filter == 'G' ? 1 : 2) : c];
                int sample = f.data[pos + c];
                if (f.format == PixelFormat::Mono16)
                {
                    sample |= int(f.data[pos + 1]) << 8;
                    if (f.alignment == BitAlignment::High)
                        sample >>= 16 - f.significantBits;
                }
                if (r2 <= radius * radius)
                {
                    a.apertureCeiling |= sample >= ceiling;
                    a.sum += sample;
                    ++a.pixels;
                }
                else
                {
                    a.annulusCeiling |= sample >= ceiling;
                    a.skySamples.push_back(sample);
                }
            }
        }
    }
    QJsonArray result;
    for (int c = 0; c < (rgb || mosaic ? 3 : 1); ++c)
    {
        auto& a = bands[c];
        const int skyPixels = static_cast<int>(a.skySamples.size());
        QJsonObject row{{"pixels", a.pixels},
                        {"sky_pixels", skyPixels},
                        {"aperture_at_ceiling", a.apertureCeiling},
                        {"annulus_at_ceiling", a.annulusCeiling}};
        if (a.pixels && skyPixels > 1)
        {
            const BackgroundEstimate bg = robustBackground(a.skySamples, ceiling);
            row["sky_used_pixels"] = bg.usedPixels;
            row["background_adu_per_pixel"] = bg.mean;
            row["net_adu"] = a.sum - a.pixels * bg.mean;
            row["background_sigma_adu"] = std::sqrt(bg.variance * a.pixels * (1. + double(a.pixels) / bg.usedPixels));
        }
        result.append(row);
    }
    return result;
}

QByteArray markedFrame(const Frame& frame, int x, int y, int radius, int inner, int outer)
{
    auto image = frameToPreviewImage(frame).scaled(720, 540, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                     .convertToFormat(QImage::Format_RGB32);
    QPainter painter(&image);
    painter.setPen(QPen(Qt::yellow, 2));
    const QPointF centre((x + 0.5) * image.width() / frame.width, (y + 0.5) * image.height() / frame.height);
    const double scale = double(image.width()) / frame.width;
    painter.drawEllipse(centre, radius * scale, radius * scale);
    painter.setPen(QPen(Qt::cyan, 1, Qt::DashLine));
    painter.drawEllipse(centre, inner * scale, inner * scale);
    painter.drawEllipse(centre, outer * scale, outer * scale);
    painter.end();
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes.toBase64();
}

// Aligned, stretched clip-stack JPEGs prepared once per lunar flash clip for
// optional client-side lunar plate solving (e.g. SkySolver).
struct SolveStack
{
    QByteArray claheJpegB64;
    QByteArray flatJpegB64;
    int width{};
    int height{};
    int stackedFrames{};
};

cv::Mat frameToFloatGray(const Frame& f)
{
    cv::Mat out(f.height, f.width, CV_32FC1);
    const int shift = (f.format == PixelFormat::Mono16 && f.alignment == BitAlignment::High)
                          ? (16 - f.significantBits)
                          : 0;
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
                const int raw = int(row[2 * x]) | (int(row[2 * x + 1]) << 8);
                dst[x] = static_cast<float>(raw >> shift);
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

SolveStack buildSolveStack(const EventClip& clip, const Frame& refFrame)
{
    SolveStack result;
    if (clip.frames.empty() || refFrame.width < 8 || refFrame.height < 8)
        return result;

    // Sample up to 120 evenly-spaced frames so long clips stay fast on the writer thread.
    const size_t total = clip.frames.size();
    const size_t step = std::max<size_t>(1, total / 120);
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
            refSmall = refGray;
        cv::createHanningWindow(hann, refSmall.size(), CV_32F);
    }

    int count = 0;
    for (size_t idx = 0; idx < total; idx += step)
    {
        const Frame& f = *clip.frames[idx];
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
            const cv::Point2d shift = cv::phaseCorrelate(refSmall, small, hann, &response);
            const double dx = shift.x / alignScale;
            const double dy = shift.y / alignScale;
            if (std::isfinite(dx) && std::isfinite(dy) && std::abs(dx) < 64.0 && std::abs(dy) < 64.0)
            {
                cv::Mat warped;
                const cv::Matx23f M(1.0f, 0.0f, float(-dx), 0.0f, 1.0f, float(-dy));
                cv::warpAffine(gray, warped, M, gray.size(), cv::INTER_LINEAR, cv::BORDER_REPLICATE);
                acc += warped;
            }
            else
            {
                acc += gray;
            }
        }
        else
        {
            acc += gray;
        }
        ++count;
    }
    if (count == 0)
        return result;

    cv::Mat stack = acc / static_cast<float>(count);
    // Smooth 2x2 Bayer checkerboard on raw mosaic cameras before local contrast enhancement.
    if (refFrame.bayer != BayerPattern::None && refFrame.format != PixelFormat::RGB888)
        cv::blur(stack, stack, cv::Size(2, 2));

    // Cap solve image at 1280 px on the longest side to keep the embedded report compact.
    const int maxDim = std::max(stack.cols, stack.rows);
    if (maxDim > 1280)
    {
        const double s = 1280.0 / maxDim;
        cv::resize(stack, stack, cv::Size(), s, s, cv::INTER_AREA);
    }

    result.width = stack.cols;
    result.height = stack.rows;
    result.stackedFrames = count;

    // Variant A: asinh stretch + CLAHE (preserves natural dark limb and boosts earthshine contrast).
    const float lo = matPercentile(stack, {}, 0.5);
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

    // Variant B: smooth scattered-light glow division + CLAHE (fallback for glare-heavy earthshine).
    const float sky = matPercentile(stack, {}, 2.0);
    const float hi995 = std::max(sky + 1.0f, matPercentile(stack, {}, 99.5));
    const float thr = sky + std::max(1.5f, 0.012f * (hi995 - sky));
    cv::Mat diskMask(stack.rows, stack.cols, CV_8UC1);
    int diskPixels = 0;
    for (int y = 0; y < stack.rows; ++y)
    {
        const float* src = stack.ptr<float>(y);
        uint8_t* dst = diskMask.ptr<uint8_t>(y);
        for (int x = 0; x < stack.cols; ++x)
        {
            const bool inDisk = src[x] > thr;
            dst[x] = inDisk ? 255 : 0;
            if (inDisk) ++diskPixels;
        }
    }
    if (diskPixels >= 64)
    {
        cv::Mat df;
        diskMask.convertTo(df, CV_32FC1, 1.0 / 255.0);
        const double sigma = std::max(3.0, 0.10 * std::max(stack.rows, stack.cols));
        cv::Mat num, den;
        cv::GaussianBlur(stack.mul(df), num, cv::Size(0, 0), sigma);
        cv::GaussianBlur(df, den, cv::Size(0, 0), sigma);
        cv::Mat ratio(stack.rows, stack.cols, CV_32FC1, cv::Scalar(0.0f));
        for (int y = 0; y < stack.rows; ++y)
        {
            const float* srow = stack.ptr<float>(y);
            const float* nrow = num.ptr<float>(y);
            const float* drow = den.ptr<float>(y);
            const uint8_t* mrow = diskMask.ptr<uint8_t>(y);
            float* rrow = ratio.ptr<float>(y);
            for (int x = 0; x < stack.cols; ++x)
            {
                if (mrow[x])
                {
                    const float glow = nrow[x] / (drow[x] + 1e-4f);
                    rrow[x] = srow[x] / std::max(glow, 1.0f);
                }
            }
        }
        const float rlo = matPercentile(ratio, diskMask, 1.0);
        const float rhi = std::max(rlo + 1e-4f, matPercentile(ratio, diskMask, 99.5));
        const float edgeLo = sky + 0.8f;
        const float edgeSpan = std::max(2.5f, thr - sky);
        cv::Mat flatImg(stack.rows, stack.cols, CV_8UC1);
        for (int y = 0; y < stack.rows; ++y)
        {
            const float* srow = stack.ptr<float>(y);
            const float* rrow = ratio.ptr<float>(y);
            uint8_t* dst = flatImg.ptr<uint8_t>(y);
            for (int x = 0; x < stack.cols; ++x)
            {
                if (srow[x] <= edgeLo)
                {
                    dst[x] = 0;
                    continue;
                }
                const double rnorm = std::clamp(double(rrow[x] - rlo) / double(rhi - rlo), 0.0, 1.0);
                const double edge = std::clamp(double(srow[x] - edgeLo) / double(edgeSpan), 0.0, 1.0);
                dst[x] = static_cast<uint8_t>(std::clamp(std::llround((0.18 + 0.82 * rnorm) * edge * 255.0), 0LL, 255LL));
            }
        }
        if (stack.cols >= 16 && stack.rows >= 16)
        {
            auto clahe = cv::createCLAHE(2.5, cv::Size(8, 8));
            clahe->apply(flatImg, flatImg);
            for (int y = 0; y < stack.rows; ++y)
            {
                const float* srow = stack.ptr<float>(y);
                uint8_t* dst = flatImg.ptr<uint8_t>(y);
                for (int x = 0; x < stack.cols; ++x)
                    if (srow[x] <= edgeLo) dst[x] = 0;
            }
        }
        result.flatJpegB64 = encodeJpegB64(flatImg);
    }
    return result;
}
} // namespace

QString writeFlashPhotometry(const QDir& folder, const EventClip& clip)
try
{
    if (clip.captureSettings.target != Target::Moon || clip.frames.empty())
        return {};
    const auto& first = *clip.frames.front();
    bool stackBuilt = false;
    SolveStack solveStack;
    QByteArray solveImagesJson;
    int written = 0;
    for (size_t i = 0; i < clip.triggers.size(); ++i)
    {
        const auto& t = clip.triggers[i];
        if (t.kind != TriggerKind::Automatic || t.change != ChangeKind::Rise || t.settings.darkening)
            continue;
        const auto triggerFrame = std::find_if(clip.frames.begin(), clip.frames.end(), [&](const FramePtr& f) {
            return f->frameIndex == t.triggerFrameIndex;
        });
        if (!stackBuilt)
        {
            const Frame& ref = triggerFrame != clip.frames.end() ? **triggerFrame : first;
            solveStack = buildSolveStack(clip, ref);
            QJsonObject imgs{{"width", solveStack.width},
                             {"height", solveStack.height},
                             {"stacked_frames", solveStack.stackedFrames},
                             {"clahe", QString::fromLatin1(solveStack.claheJpegB64)},
                             {"flat", QString::fromLatin1(solveStack.flatJpegB64)}};
            solveImagesJson = QJsonDocument(imgs).toJson(QJsonDocument::Compact).replace("<", "\\u003c");
            stackBuilt = true;
        }
        QFile page(":/src/recording/flash_review.html");
        if (!page.open(QIODevice::ReadOnly))
            return "flash review template unavailable";
        const auto string = [](const std::string& value) { return QString::fromStdString(value); };
        // Leave a margin beyond the farthest corner of the native trigger box.
        const int dx = std::max(t.peakX - t.boxX, t.boxX + t.boxWidth - 1 - t.peakX);
        const int dy = std::max(t.peakY - t.boxY, t.boxY + t.boxHeight - 1 - t.peakY);
        const int radius = t.boxWidth > 0 && t.boxHeight > 0
                               ? std::max(3, static_cast<int>(std::ceil(std::hypot(dx, dy))) + 2)
                               : 3;
        const int inner = radius + std::max(2, radius / 2);
        const int outer = inner + std::max(3, radius / 2);
        QJsonObject data{{"candidate_id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                         {"software", "SeleneWatch " SELENEWATCH_VERSION},
                         {"clip", folder.dirName()},
                         {"onset_frame", QString::number(t.onsetFrameIndex)},
                         {"trigger_frame", QString::number(t.triggerFrameIndex)},
                         {"trigger_utc", utcText(t.triggerTime)},
                         {"x", t.peakX},
                         {"y", t.peakY},
                         {"roi", string(clip.stream.roi)},
                         {"site", string(clip.site.site)},
                         {"observer", string(clip.site.observer)},
                         {"camera", string(clip.stream.camera)},
                         {"camera_serial", string(clip.stream.serial)},
                         {"telescope", string(clip.site.telescope)},
                         {"exposure", string(clip.stream.exposure)},
                         {"camera_gain_setting", string(clip.stream.gain)},
                         {"camera_offset", string(clip.stream.offset)},
                         {"binning", string(clip.stream.binning)},
                         {"clock_check", string(clip.clockRecord)},
                         {"frame_time", string(clip.stream.frameTime)},
                         {"frame_index_basis", string(clip.stream.frameIndex)},
                         {"width_px", first.width},
                         {"height_px", first.height},
                         {"continuation", t.continuesPreviousClip},
                         {"pixel_format", pixelFormatName(first.format)},
                         {"bayer", bayerPatternName(first.bayer)},
                         {"significant_bits", first.significantBits},
                         {"bit_alignment", first.alignment == BitAlignment::High ? "high" : "low"},
                         {"code_ceiling", (1 << first.significantBits) - 1},
                         {"sensor_adc_bits", string(clip.stream.sensorBits)},
                         {"sample_layout_policy", string(clip.stream.sampleLayout)},
                         {"stabilization", stabilizationStateName(t.stabilizationState)},
                         {"aperture_radius_px", radius},
                         {"annulus_inner_px", inner},
                         {"annulus_outer_px", outer},
                         {"edge", t.peakX < outer || t.peakY < outer || t.peakX + outer >= first.width ||
                                      t.peakY + outer >= first.height}};
        if (clip.site.latitudeDeg)
            data["site_latitude_deg"] = *clip.site.latitudeDeg;
        if (clip.site.longitudeDeg)
            data["site_longitude_deg"] = *clip.site.longitudeDeg;
        if (clip.site.heightM)
            data["site_height_m"] = *clip.site.heightM;
        if (const auto scale = clip.site.arcsecPerPixel())
            data["arcsec_per_pixel"] = *scale;
        data["baseline_before_frame"] = QString::number(std::min(clip.triggers.front().onsetFrameIndex, t.onsetFrameIndex));
        data["test_data"] = std::any_of(clip.frames.begin(), clip.frames.end(), [](const FramePtr& f) {
            return f->testSource || f->syntheticFlash || f->blip.has_value();
        });
        const bool hasSer = QFileInfo(folder.filePath("event.ser")).isFile();
        const QString showTarget = hasSer ? QStringLiteral("event.ser")
                                          : (QFileInfo(folder.filePath("event.txt")).isFile() ? QStringLiteral("event.txt")
                                                                                              : QStringLiteral("event.ser"));
        const QString openSerLink = reportOpenLinkHtml("event.ser", "open", "Open SER");
        const QString showFolderLink = reportOpenLinkHtml(showTarget, "show", "Show in folder");
        const QString metadataLink = reportFileLinkHtml("event.txt", "Clip metadata");
        QString fileLinks = openSerLink + showFolderLink + metadataLink;
        if (QFileInfo(folder.filePath("00_overview.png")).isFile())
            fileLinks += reportFileLinkHtml("00_overview.png", "Overview");
        if (QFileInfo(folder.filePath("03_diff_annotated.png")).isFile())
            fileLinks += reportFileLinkHtml("03_diff_annotated.png", "Difference image");
        QString navLinks = openSerLink + showFolderLink + metadataLink;
        navLinks += "<a href=\"../../report.html\">← Nightly report</a>";

        auto html = page.readAll();
        html.replace("@@BASE_STYLE@@", QByteArray(reportBaseCss));
        html.replace("@@NAV_LINKS@@", navLinks.toUtf8());
        html.replace("@@FILE_LINKS@@", fileLinks.toUtf8());
        html.replace("@@OPEN_LINKS_HINT@@", QByteArray(reportOpenLinksHint));
        html.replace("@@OPEN_LINKS_JS@@", QByteArray(reportOpenLinksJs));
        html.replace("@@IMAGE@@", triggerFrame == clip.frames.end()
                                      ? QByteArray{}
                                      : markedFrame(**triggerFrame, t.peakX, t.peakY, radius, inner, outer));
        html.replace("@@SOLVE_IMAGES@@", solveImagesJson);
        const auto slot = html.indexOf("@@DATA@@");
        if (slot < 0)
            return "invalid flash review template";
        auto header = QJsonDocument(data).toJson(QJsonDocument::Compact).replace("<", "\\u003c");
        header.chop(1);
        header += ",\"frames\":[";
        QSaveFile output(folder.filePath(QString("flash-%1.html").arg(i + 1)));
        if (!output.open(QIODevice::WriteOnly))
            return "could not write flash review: " + output.errorString();
        output.write(html.constData(), slot);
        output.write(header);
        // Stream each row so long clips do not require another frame-count-sized buffer.
        bool firstRow = true;
        for (const auto& frame : clip.frames)
        {
            const bool marked = frame->testSource || frame->syntheticFlash || frame->blip.has_value();
            QJsonObject row{{"frame", QString::number(frame->frameIndex)},
                            {"utc", utcText(frame->timestamp)},
                            {"ser_utc_ticks", QString::number(timeToSerTicks(frame->timestamp))},
                            {"test", marked},
                            {"bands", measure(*frame, t.peakX, t.peakY, radius, inner, outer)}};
            if (frame->sourceDroppedFrames)
                row["source_drops"] = QString::number(*frame->sourceDroppedFrames);
            if (!firstRow)
                output.write(",");
            output.write(QJsonDocument(row).toJson(QJsonDocument::Compact));
            firstRow = false;
        }
        output.write("]}");
        output.write(html.mid(slot + 8));
        if (!output.commit())
            return "could not write flash review: " + output.errorString();
        ++written;
    }
    return written ? QString("%1 candidate worksheets").arg(written) : QString{};
}
catch (const std::exception& error)
{
    return "could not produce flash photometry: " + QString::fromUtf8(error.what());
}
