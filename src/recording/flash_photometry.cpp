#include "recording/flash_photometry.h"

#include "display/preview_image.h"
#include "recording/metadata_text.h"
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
#include <algorithm>
#include <cmath>
#include <exception>

namespace
{
// Sum and local noise for a centre-inclusion circular aperture and disjoint annulus.
struct Aperture
{
    double sum{}, sky{}, skySquares{};
    int pixels{}, skyPixels{};
    bool ceiling{};
};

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
                a.ceiling |= sample >= ceiling;
                if (r2 <= radius * radius)
                {
                    a.sum += sample;
                    ++a.pixels;
                }
                else
                {
                    a.sky += sample;
                    a.skySquares += double(sample) * sample;
                    ++a.skyPixels;
                }
            }
        }
    }
    QJsonArray result;
    for (int c = 0; c < (rgb || mosaic ? 3 : 1); ++c)
    {
        const auto& a = bands[c];
        QJsonObject row{{"pixels", a.pixels}, {"sky_pixels", a.skyPixels}, {"at_ceiling", a.ceiling}};
        if (a.pixels && a.skyPixels > 1)
        {
            const double mean = a.sky / a.skyPixels;
            const double variance = std::max(0., (a.skySquares - mean * a.sky) / (a.skyPixels - 1));
            row["background_adu_per_pixel"] = mean;
            row["net_adu"] = a.sum - a.pixels * mean;
            row["background_sigma_adu"] = std::sqrt(variance * a.pixels * (1. + double(a.pixels) / a.skyPixels));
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
} // namespace

QString writeFlashPhotometry(const QDir& folder, const EventClip& clip)
try
{
    if (clip.captureSettings.target != Target::Moon || clip.frames.empty())
        return {};
    const auto& first = *clip.frames.front();
    int written = 0;
    for (size_t i = 0; i < clip.triggers.size(); ++i)
    {
        const auto& t = clip.triggers[i];
        if (t.kind != TriggerKind::Automatic || t.change != ChangeKind::Rise || t.settings.darkening)
            continue;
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
                         {"telescope", string(clip.site.telescope)},
                         {"exposure", string(clip.stream.exposure)},
                         {"camera_gain_setting", string(clip.stream.gain)},
                         {"binning", string(clip.stream.binning)},
                         {"clock_check", string(clip.clockRecord)},
                         {"frame_time", string(clip.stream.frameTime)},
                         {"frame_index_basis", string(clip.stream.frameIndex)},
                         {"width_px", first.width},
                         {"height_px", first.height},
                         {"continuation", t.continuesPreviousClip},
                         {"pixel_format", pixelFormatName(first.format)},
                         {"bayer", bayerPatternName(first.bayer)},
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
        data["baseline_before_frame"] = QString::number(clip.triggers.front().onsetFrameIndex);
        data["test_data"] = std::any_of(clip.frames.begin(), clip.frames.end(), [](const FramePtr& f) {
            return f->testSource || f->syntheticFlash || f->blip.has_value();
        });
        const auto triggerFrame = std::find_if(clip.frames.begin(), clip.frames.end(), [&](const FramePtr& f) {
            return f->frameIndex == t.triggerFrameIndex;
        });
        auto html = page.readAll();
        html.replace("@@IMAGE@@", triggerFrame == clip.frames.end()
                                      ? QByteArray{}
                                      : markedFrame(**triggerFrame, t.peakX, t.peakY, radius, inner, outer));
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
