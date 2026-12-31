#include "recording/metadata_text.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QStorageInfo>
#include <QtCore/QTimeZone>
#include <vector>
#include <format>
#include <cstdlib>
#include <cmath>

QDateTime utcDateTime(std::chrono::system_clock::time_point time)
{
    const qint64 epochMs = std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
    return QDateTime::fromMSecsSinceEpoch(epochMs, QTimeZone::UTC);
}

QString utcStamp(std::chrono::system_clock::time_point time)
{
    return utcDateTime(time).toString("yyyyMMdd-HHmmss-zzz");
}

QString utcText(std::chrono::system_clock::time_point time)
{
    return utcDateTime(time).toString(Qt::ISODateWithMs);
}

QString captureUtcText(std::chrono::system_clock::time_point time, bool known)
{
    return known ? utcText(time) : QStringLiteral("unknown");
}

QString sourceOffsetText(std::chrono::system_clock::time_point time)
{
    return QString::number(std::chrono::duration<double>(time.time_since_epoch()).count(), 'f', 6);
}

QString orUnknown(const std::string& text)
{
    return text.empty() ? QString("unknown") : QString::fromStdString(text);
}

void writeStreamLines(QTextStream& out, const StreamInfo& stream, const Frame* layout)
{
    out << "source: " << orUnknown(stream.source) << "\n";
    out << "camera: " << orUnknown(stream.camera) << "\n";
    out << "exposure: " << orUnknown(stream.exposure) << "\n";
    out << "gain: " << orUnknown(stream.gain) << "\n";
    out << "camera_serial: " << orUnknown(stream.serial) << "\n";
    out << "camera_sdk_version: " << orUnknown(stream.sdkVersion) << "\n";
    out << "camera_device_id: " << orUnknown(stream.deviceId) << "\n";
    out << "transfer_speed: " << orUnknown(stream.transferSpeed) << "\n";
    out << "offset: " << orUnknown(stream.offset) << "\n";
    out << "binning: " << orUnknown(stream.binning) << "\n";
    out << "roi: " << orUnknown(stream.roi) << "\n";
    out << "sensor_adc_bits: " << orUnknown(stream.sensorBits) << "\n";
    out << "sample_layout_policy: " << orUnknown(stream.sampleLayout) << "\n";
    out << "usb_bandwidth: " << orUnknown(stream.usbBandwidth) << "\n";
    out << "high_speed: " << orUnknown(stream.highSpeed) << "\n";
    out << "frame_rate: " << orUnknown(stream.frameRate) << "\n";
    out << "frame_time: " << orUnknown(stream.frameTime) << "\n";
    out << "frame_index: " << orUnknown(stream.frameIndex) << "\n";
    out << "conversion: " << orUnknown(stream.conversion) << "\n";
    if (!stream.playback.empty())
    {
        out << "playback: " << QString::fromStdString(stream.playback) << "\n";
    }
    if (!layout)
    {
        return;
    }
    out << "frame_size: " << layout->width << "x" << layout->height << "\n";
    out << "pixel_format: " << pixelFormatName(layout->format) << "\n";
    out << "significant_bits: " << layout->significantBits << "\n";
    out << "bit_alignment: " << (layout->alignment == BitAlignment::High ? "high" : "low") << "\n";
    out << "bayer_pattern: " << bayerPatternName(layout->bayer) << "\n";
}

namespace {

QString textOr(const std::string& text)
{
    return text.empty() ? QString("not entered") : QString::fromStdString(text);
}

QString numberOr(const std::optional<double>& value, int decimals)
{
    return value ? QString::number(*value, 'f', decimals) : QString("not entered");
}

QString positiveOr(double value, int decimals)
{
    return value > 0 ? QString::number(value, 'f', decimals) : QString("not entered");
}

} // namespace

void writeSiteLines(QTextStream& out, const ObservingSite& site)
{
    out << "observer: " << textOr(site.observer) << "\n";
    out << "site: " << textOr(site.site) << "\n";
    out << "site_latitude_deg: " << numberOr(site.latitudeDeg, 5) << "\n";
    out << "site_longitude_deg: " << numberOr(site.longitudeDeg, 5) << "\n";
    out << "site_height_m: " << numberOr(site.heightM, 0) << "\n";
    out << "telescope: " << textOr(site.telescope) << "\n";
    out << "aperture_mm: " << positiveOr(site.apertureMm, 0) << "\n";
    out << "focal_length_mm: " << positiveOr(site.focalLengthMm, 0) << "\n";
    out << "pixel_size_um: " << positiveOr(site.pixelSizeUm, 2) << "\n";
    const auto scale = site.arcsecPerPixel();
    out << "image_scale_arcsec_per_pixel: " << (scale ? QString::number(*scale, 'f', 3) : QString("unknown")) << "\n";
}

QString siteFields(const ObservingSite& site)
{
    const auto scale = site.arcsecPerPixel();
    return QString(" observer=\"%1\" site=\"%2\" latitude_deg=%3 longitude_deg=%4 height_m=%5 telescope=\"%6\" "
                   "aperture_mm=%7 focal_length_mm=%8 pixel_size_um=%9 image_scale_arcsec_per_pixel=%10")
        .arg(textOr(site.observer), textOr(site.site), numberOr(site.latitudeDeg, 5), numberOr(site.longitudeDeg, 5),
            numberOr(site.heightM, 0), textOr(site.telescope), positiveOr(site.apertureMm, 0),
            positiveOr(site.focalLengthMm, 0), positiveOr(site.pixelSizeUm, 2))
        .arg(scale ? QString::number(*scale, 'f', 3) : QString("unknown"));
}

std::optional<uint64_t> freeBytesAt(const QString& folder)
{
    QString at = QDir::cleanPath(QDir(folder).absolutePath());
    while (!QFileInfo::exists(at))
    {
        const QString parent = QFileInfo(at).path();
        if (parent == at) return std::nullopt;
        at = parent;
    }
    QStorageInfo storage(at);
    if (!storage.isValid() || !storage.isReady()) return std::nullopt;
    return static_cast<uint64_t>(storage.bytesAvailable());
}

namespace {

std::optional<std::string> clockField(const std::string& record, const std::string& key)
{
    const auto at = record.find(" " + key + "=");
    const auto start = at == std::string::npos ? record.rfind(key + "=", 0) : at + 1;
    if (start == std::string::npos) return std::nullopt;
    const auto from = start + key.size() + 1;
    if (from >= record.size()) return std::string{};
    const char quote = record[from];
    if (quote != '"' && quote != '\'') return record.substr(from, record.find(' ', from) - from);
    const auto end = record.find(quote, from + 1);
    return record.substr(from + 1, end == std::string::npos ? std::string::npos : end - from - 1);
}

// What the error of queryNtp() says about the server, in the words of a report.
const char* serverProblem(const std::string& error)
{
    return error.find("not synchronized") != std::string::npos ? "is not synchronized itself" : "did not answer";
}

} // namespace

std::string clockWarning(const std::string& record)
{
    if (record.empty()) return {};
    std::vector<std::string> problems;
    if (!clockField(record, "windows_time").value_or("").starts_with("status:"))
        problems.push_back("The Windows Time service is not running, so Windows is not keeping the PC clock to time. "
            "If no other time program does, start it from an administrator command prompt (net start w32time).");
    const auto ntp = clockField(record, "ntp");
    if (ntp && *ntp == "off")
        problems.push_back("The PC clock is not compared with a time server. Turn on the comparison in "
            "Settings → Site and instrument…");
    else if (ntp)
        problems.push_back(std::format("The time server {}, so the PC clock is unchecked.", serverProblem(*ntp)));
    else if (const auto offset = clockField(record, "server_minus_pc_ms"))
    {
        const double ms = std::strtod(offset->c_str(), nullptr);
        if (std::abs(ms) > kClockWarningMs)
            problems.push_back(std::format("The PC clock is {:.0f} ms {} the time server.", std::abs(ms),
                ms > 0 ? "behind" : "ahead of"));
    }
    if (problems.empty()) return {};
    std::string text = "Clock: ";
    for (size_t i = 0; i < problems.size(); ++i) text += (i ? " " : "") + problems[i];
    return text + " A flash is confirmed only by another observer at the same moment, so its time matters.";
}

std::string clockCheckSummary(const std::string& record)
{
    if (record.empty()) return {};
    if (record == "not made") return "Not made";
    const auto at = clockField(record, "at");
    const auto windowsTime = clockField(record, "windows_time");
    const auto ntp = clockField(record, "ntp");
    const auto offset = clockField(record, "server_minus_pc_ms");
    const auto roundTrip = clockField(record, "round_trip_ms");
    if (!at && !windowsTime && !ntp && !offset) return record;

    std::string summary;
    if (at)
    {
        const QDateTime dt = QDateTime::fromString(QString::fromStdString(*at), Qt::ISODateWithMs);
        summary = dt.isValid()
            ? std::format("Checked at {} UTC", dt.toUTC().toString("HH:mm:ss").toStdString())
            : "Clock checked";
    }
    else
    {
        summary = "Clock checked";
    }

    if (offset)
    {
        const double ms = std::strtod(offset->c_str(), nullptr);
        summary += std::format(" · server minus PC {:+.1f} ms", ms);
        if (roundTrip)
        {
            const double rt = std::strtod(roundTrip->c_str(), nullptr);
            summary += std::format(" · round trip {:.1f} ms", rt);
        }
    }
    else if (ntp && *ntp == "off")
    {
        summary += " · time-server check off";
    }
    else if (ntp)
    {
        summary += std::format(" · time server {}", serverProblem(*ntp));
    }

    if (windowsTime && !windowsTime->starts_with("status:"))
        summary += " · Windows Time service unavailable";
    return summary;
}
