#include "event_metadata.h"
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QTextStream>

namespace EventMetadata {
using Clock = std::chrono::system_clock;

QString field(const QString& line, const QString& key)
{
    const QString token = " " + key + "=";
    const auto pos = line.indexOf(token);
    if (pos < 0) return {};
    const auto start = pos + token.size();
    if (line.mid(start, 1) == "\"") return line.mid(start + 1).section('"', 0, 0);
    // The site values are written without quotes, also when there is none.
    if (line.mid(start).startsWith("not entered")) return "not entered";
    return line.mid(start).section(' ', 0, 0);
}

std::optional<Clock::time_point> timePoint(const QString& iso)
{
    const QDateTime date = QDateTime::fromString(iso, Qt::ISODateWithMs);
    if (!date.isValid()) return std::nullopt;
    return Clock::time_point(std::chrono::milliseconds(date.toMSecsSinceEpoch()));
}

// Event metadata can contain a long per-frame ledger. Keep only named fields,
// trigger rows and the last frame's time; generating a report never opens a
// raw image or SER.
Clip inspect(const QDir& root, const QString& path, const QString& metadata, bool readLedger)
{
    Clip clip;
    clip.name = QFileInfo(path).fileName();
    clip.path = path;
    QFile file(root.filePath(path + "/" + metadata));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return clip;
    QTextStream in(&file);
    while (!in.atEnd())
    {
        const QString line = in.readLine();
        if (!line.isEmpty() && line[0].isDigit())
        {
            if (readLedger)
            {
                bool ok = false;
                const auto index = line.section(' ', 1, 1).toULongLong(&ok);
                if (!ok || line.section(' ', 0, 0).toULongLong() != clip.frameIndices.size())
                    clip.info.insert("invalid_ledger", "yes");
                clip.frameIndices.push_back(index);
            }
            ++clip.frameCount;
            if (clip.firstFrameTime.isEmpty()) clip.firstFrameTime = line.section(' ', 2, 2);
            clip.lastFrameTime = line.section(' ', 2, 2);
            continue;
        }
        const auto colon = line.indexOf(": ");
        if (colon < 1 || colon > 48 || !line[0].isLetter()) continue;
        const QString key = line.left(colon), value = line.mid(colon + 2);
        if (key == "trigger") clip.triggers << value;
        else if (key == "patch") clip.patches << value;
        else clip.info.insert(key, value);
    }
    return clip;
}

QList<int> numbers(const QString& text)
{
    QList<int> values;
    for (const QString& part : QString(text).remove('(').remove(')').split(',', Qt::SkipEmptyParts)) values << part.toInt();
    return values;
}

// A trigger line of event.txt, as the clip's group sees it: the fields that
// event_writer's triggerFields writes.
TriggerPoint pointOf(const QString& trigger)
{
    const QString line = " " + trigger;
    TriggerPoint point;
    if (const auto utc = timePoint(field(line, "trigger_time"))) point.time = *utc;
    else point.time = Clock::time_point{} + std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(field(line, "relative_s").toDouble()));
    point.frameIndex = field(line, "trigger_frame_index").toULongLong();
    const QString kind = field(line, "kind");
    if (kind == "manual") point.change = TriggerPoint::Change::Manual;
    else if (kind == "faint")
    {
        point.change = TriggerPoint::Change::Faint;
        point.faintId = field(line, "faint_id").toInt();
    }
    else if (kind == "darkening") point.change = TriggerPoint::Change::Fall;
    else if (kind == "brightening") point.change = TriggerPoint::Change::WideRise;
    else if (kind == "large_darkening") point.change = TriggerPoint::Change::WideFall;
    if (const QList<int> peak = numbers(field(line, "peak")); peak.size() == 2) point.peak = QPoint(peak[0], peak[1]);
    if (const QList<int> box = numbers(field(line, "box")); box.size() == 4 && box[2] > 0 && box[3] > 0)
        point.box = QRect(box[0], box[1], box[2], box[3]);
    point.pixels = field(line, "bright_pixel_count").toInt();
    point.sigma = field(line, "peak_sigma").toDouble();
    point.share = field(line, "share").toDouble();
    point.track = field(line, "patch_track").toUInt();
    point.continuation = line.contains(" continues_previous_clip");
    if (const auto offset = numbers(field(line, "sensor_offset")); offset.size() == 2)
        point.sensorOffset = QPoint(offset[0], offset[1]);
    else if (const auto state = field(line, "stabilization_state"); state == "locked" || state == "grace_hold")
    {
        // Older clips have only the local, fractional shift.
        const auto shift = QString(field(line, "shift")).remove('(').remove(')').split(',');
        if (shift.size() == 2) point.sensorOffset = QPointF(shift[0].toDouble(), shift[1].toDouble()).toPoint();
    }
    return point;
}

std::optional<double> arcsecPerPixelOf(const Clip& clip)
{
    bool ok = false;
    const double value = clip.info.value("image_scale_arcsec_per_pixel").toDouble(&ok);
    return ok && value > 0 ? std::optional<double>(value) : std::nullopt;
}

std::optional<std::vector<PatchPoint>> patchesOf(const Clip& clip, const ClipSpan& span)
{
    if (!clip.info.contains("patch_records") || span.triggers.empty()) return std::nullopt;
    const Clock::time_point origin = span.triggers.front().time;
    std::vector<PatchPoint> points;
    for (const QString& text : clip.patches)
    {
        const QString line = " " + text;
        PatchPoint point;
        point.frameIndex = field(line, "frame_index").toULongLong();
        point.time = origin + std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(field(line, "after_s").toDouble()));
        point.track = field(line, "track").toUInt();
        if (const QList<int> peak = numbers(field(line, "peak")); peak.size() == 2) point.peak = QPoint(peak[0], peak[1]);
        const QStringList centre = QString(field(line, "centre")).remove('(').remove(')').split(',');
        if (centre.size() == 2) point.centre = QPointF(centre[0].toDouble(), centre[1].toDouble());
        if (const QList<int> box = numbers(field(line, "box")); box.size() == 4) point.box = QRect(box[0], box[1], box[2], box[3]);
        point.pixels = field(line, "pixels").toInt();
        point.sigma = field(line, "peak_sigma").toDouble();
        point.length = field(line, "length_px").toDouble();
        point.elongation = field(line, "elongation").toDouble();
        point.triggered = field(line, "triggered") == "yes";
        points.push_back(point);
    }
    return points;
}

ClipSpan spanOf(const Clip& clip)
{
    ClipSpan span;
    for (const QString& trigger : clip.triggers) span.triggers.push_back(pointOf(trigger));
    const QString end = clip.info.value("collection_end");
    span.cut = end == "maximum post-event interval" || end == "clip memory allowance";
    span.end = timePoint(clip.lastFrameTime);
    // Feature-79's stricter tracks are for the Moon; the sky keeps Feature-46's.
    span.rules = clip.info.value("mode") == "moon" ? TrackRules::Moon : TrackRules::Sky;
    return span;
}

} // namespace EventMetadata
