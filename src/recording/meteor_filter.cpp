#include "meteor_filter.h"
#include "recording/event_metadata.h"
#include "recording/nightly_report_style.h"
#include "recording/report_cards.h"
#include "recording/ser_reader.h"
#include "core/frame_intensity.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTextStream>
#include <QtCore/QUrl>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>

namespace {
using Decision = MeteorReview::Decision;

MeteorReview uncertain(const QString& why) { return {Decision::Review, why}; }

// Separate the two speed bands on the December sky replay. The gap between
// them is deliberately inconclusive. Require both measures to agree before
// rejecting a slow track when a calibrated scale is available.
struct SpeedLimits
{
    double slow, fast; // pixels per second
    SpeedLimits(int width, std::optional<double> scale)
        : slow(width * 0.02), fast(width * 0.05)
    {
        if (scale)
        {
            slow = std::min(slow, 3600.0 / *scale);
            fast = std::min(fast, 10800.0 / *scale);
        }
    }
};

double distance(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

// A straight path alone could also be a blinking aircraft. Require a real
// advance between consecutive source frames, not consecutive detections.
bool fastPair(const PatchPoint& a, const PatchPoint& b, const SpeedLimits& limits)
{
    const double dt = std::chrono::duration<double>(b.time - a.time).count();
    const double step = distance(a.centre, b.centre);
    return b.frameIndex == a.frameIndex + 1 && dt > 0 && step >= 2.0 && step / dt >= limits.fast;
}

bool fastTrack(const std::vector<PatchPoint>& points, const SpeedLimits& limits)
{
    if (points.size() == 2)
    {
        const auto& a = points.front();
        const auto& b = points.back();
        return fastPair(a, b, limits) && a.track && a.track == b.track
            && std::max(a.elongation, b.elongation) >= 1.5
            && distance(a.centre, b.centre) <= 4 * std::max(a.length, b.length) + 4;
    }
    const auto fit = skyMotion(points);
    if (!fit || fit->pixelsPerSecond < limits.fast) return false;
    for (size_t i = 1; i < points.size(); ++i)
        if (fit->inliers[i - 1] && fit->inliers[i] && fastPair(points[i - 1], points[i], limits)) return true;
    return false;
}

// Only discard a slow crossing if every patch agrees with the same motion.
// Separate triggers and a faster object sharing the clip must survive.
bool slowCrossing(const std::vector<TriggerPoint>& triggers, const std::vector<PatchPoint>& points,
    const SpeedLimits& limits)
{
    auto fit = skyMotion(triggers);
    if (!fit) fit = skyMotion(points);
    if (!fit || fit->seconds < 1 || fit->pixelsPerSecond > limits.slow
        || std::find(fit->inliers.begin(), fit->inliers.end(), false) != fit->inliers.end()) return false;
    const auto& first = points.front();
    const auto& last = points.back();
    const double seconds = std::chrono::duration<double>(last.time - first.time).count();
    if (seconds < 1 || distance(first.centre, last.centre) > seconds * limits.slow) return false;
    for (size_t i = 0; i < points.size(); ++i)
    {
        const auto& p = points[i];
        const double t = std::chrono::duration<double>(p.time - first.time).count() / seconds;
        if (distance(p.centre, first.centre + t * (last.centre - first.centre)) > 6
            || (i && fastPair(points[i - 1], p, limits))) return false;
    }
    return true;
}

// Small native-ADU crop around a single detection. Only one full SER frame
// is held at a time. Background is estimated on both sides of the event.
constexpr int radius = 64;
constexpr int side = 2 * radius + 1;
struct Tile
{
    std::vector<float> data = std::vector<float>(side * side);
    float& at(int x, int y) { return data[(y + radius) * side + x + radius]; }
    float at(int x, int y) const { return data[(y + radius) * side + x + radius]; }
};

double median(std::vector<float>& values)
{
    auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

// Normalize against local residual noise, robust to stars and the streak.
void normalize(Tile& tile, const Tile& background)
{
    for (size_t i = 0; i < tile.data.size(); ++i) tile.data[i] -= background.data[i];
    auto residual = tile.data;
    const double centre = median(residual);
    for (float& value : residual) value = static_cast<float>(std::abs(value - centre));
    const double noise = std::max(1.0, 1.4826 * median(residual));
    for (float& value : tile.data) value = static_cast<float>((value - centre) / noise);
}

// Estimate the undirected streak axis from the positive difference image.
// event.txt records elongation and length but not the sign of the slope.
QPointF streakAxis(const Tile& peak, const QRect& box)
{
    double xx = 0, yy = 0, xy = 0, sx = 0, sy = 0, weight = 0;
    for (int y = box.top(); y <= box.bottom(); ++y)
        for (int x = box.left(); x <= box.right(); ++x)
        {
            const double w = std::clamp(peak.at(x, y) - 3.0, 0.0, 12.0);
            sx += w * x;
            sy += w * y;
            xx += w * x * x;
            yy += w * y * y;
            xy += w * x * y;
            weight += w;
        }
    if (!weight) return {};
    const double angle = 0.5 * std::atan2(2 * (xy - sx * sy / weight),
        xx - yy - (sx * sx - sy * sy) / weight);
    return {std::cos(angle), std::sin(angle)};
}

// Integrate short line segments along both possible directions of travel.
// Clip individual samples and require several positive pixels so one hot
// pixel cannot confirm a track. A weaker match only prevents rejection.
double lineScore(const Tile& tile, QPointF axis, int start, int end)
{
    double best = 0;
    const QPointF across(-axis.y(), axis.x());
    for (int sign : {-1, 1})
        for (int offset = -3; offset <= 3; ++offset)
        {
            double sum = 0;
            int samples = 0, above = 0;
            QPoint last(side, side);
            for (int d = start; d <= end; ++d)
            {
                const QPoint p = (axis * (sign * d) + across * offset).toPoint();
                if (p == last) continue;
                last = p;
                const double z = tile.at(p.x(), p.y());
                sum += std::clamp(z, -3.0, 5.0);
                ++samples;
                if (z >= 2) ++above;
                if (above >= 3) best = std::max(best, sum / std::sqrt(samples));
                if (sum < 0 || samples >= 12) { sum = 0; samples = 0; above = 0; }
            }
        }
    return best;
}

MeteorReview checkNeighbours(const QDir& dir, const EventMetadata::Clip& clip, const PatchPoint& patch,
    const SpeedLimits& limits, int width, int height, MemoryBudget budget)
{
    const auto& ledger = clip.frameIndices;
    const auto index = static_cast<int>(patch.frameIndex - ledger.front());
    const QPoint centre = patch.box.center();
    const QRect area(centre.x() - radius, centre.y() - radius, side, side);
    if (index < 3 || index + 3 >= static_cast<int>(ledger.size()) || !QRect(0, 0, width, height).contains(area)
        || !area.contains(patch.box) || patch.length > 32) return uncertain("Insufficient surrounding sky or frames");
    SerReader reader;
    std::string error;
    if (!reader.open(std::filesystem::path(dir.filePath("event.ser").toStdWString()), 30, error)
        || reader.frameCount() != static_cast<int>(ledger.size()) || reader.headerFrameCount() != reader.frameCount()
        || !reader.hasFrameTimes() || reader.frameBytes() > 64 * 1024 * 1024)
        return uncertain("Incomplete video or missing timing");
    const double before = std::chrono::duration<double>(reader.frameTime(index) - reader.frameTime(index - 1)).count();
    const double after = std::chrono::duration<double>(reader.frameTime(index + 1) - reader.frameTime(index)).count();
    const double dt = std::max(before, after);
    if (std::min(before, after) <= 0 || dt > 1.5 * std::min(before, after) || dt > 0.2 || limits.fast * dt > 30)
        return uncertain("Uncertain frame cadence");
    Frame frame(budget);
    frame.data.resize(reader.frameBytes());
    Tile background;
    std::array<Tile, 3> samples;
    for (int offset : {-3, 3, -1, 0, 1})
    {
        if (!reader.readFrame(index + offset, frame, error) || frame.width != width || frame.height != height)
            return uncertain("Could not read surrounding frames");
        const bool base = std::abs(offset) == 3;
        Tile& tile = base ? background : samples[offset + 1];
        for (int y = -radius; y <= radius; ++y)
            for (int x = -radius; x <= radius; ++x)
                tile.at(x, y) += frameIntensity(frame, centre.x() + x, centre.y() + y) * (base ? 0.5f : 1.0f);
        if (!base) normalize(tile, background);
    }
    const QRect box = patch.box.translated(-centre);
    const auto axis = streakAxis(samples[1], box);
    if (axis.isNull()) return uncertain("Trigger not found in video");
    const int start = std::max({3, static_cast<int>(std::ceil(limits.fast * dt)), static_cast<int>(patch.length / 2) + 1});
    const int end = std::clamp(static_cast<int>(3 * patch.length + 8), 36, 58);
    bool weak = false;
    for (const int which : {0, 2})
    {
        const auto& neighbour = samples[which];
        if (patch.elongation >= 1.6 && patch.length >= 4)
        {
            const double score = lineScore(neighbour, axis, start, end);
            if (score >= 7) return {Decision::Likely, "Streak continues in an adjacent frame", true};
            weak |= score >= 5;
        }
        // A compact hit has no reliable slope. Look for a coherent nearby
        // change, but never promote a chance neighbour to a meteor.
        for (int y = -end; y <= end && !weak; ++y)
            for (int x = -end; x <= end; ++x)
            {
                if (neighbour.at(x, y) < 2) continue;
                double sum = 0;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i)
                        sum += std::min(5.0f, neighbour.at(x + i, y + j));
                if (sum >= 16) { weak = true; break; }
            }
    }
    if (weak) return {Decision::Review, "Possible adjacent signal", true};
    return {Decision::Reject, "Isolated single-frame hit", true};
}

MeteorReview classify(const QDir& dir, MemoryBudget budget)
{
    using namespace EventMetadata;
    const auto clip = inspect(dir, ".", "event.txt", true);
    const auto& info = clip.info;
    const auto& ledger = clip.frameIndices;
    if (info.value("mode") != "sky" || info.value("complete") != "yes"
        || info.value("contains_test_signal") != "no" || !QFileInfo(dir.filePath("event.ser")).isFile())
        return uncertain("Not a complete, unmarked sky recording");
    if (info.contains("gap") || info.contains("invalid_ledger") || ledger.empty()
        || ledger.size() != info.value("frames_before").toULongLong() + 1 + info.value("frames_after").toULongLong()
        || std::adjacent_find(ledger.begin(), ledger.end(), [](auto a, auto b) { return b <= a || b - a != 1; }) != ledger.end())
        return uncertain("Gap in recorded frames");
    const auto span = spanOf(clip);
    const QString record = " " + info.value("patch_records").section(';', 0, 0);
    const auto patches = patchesOf(clip, span);
    if (!patches || patches->empty() || patches->size() > 1024 || span.triggers.empty()
        || span.triggers.size() > 256 || clip.triggers.size() != info.value("triggers").toInt()
        || field(record, "omitted") != "0" || field(record, "patches").toULongLong() != patches->size())
        return uncertain("Incomplete or complex patch record");
    const int width = info.value("frame_size").section('x', 0, 0).toInt();
    const int height = info.value("frame_size").section('x', 1, 1).toInt();
    if (width <= 0 || height <= 0) return uncertain("Missing frame size");
    const SpeedLimits limits(width, arcsecPerPixelOf(clip));
    for (const auto& p : *patches)
        if (!p.box.isValid() || !QRect(0, 0, width, height).contains(p.box) || !p.box.contains(p.peak)
            || p.frameIndex < ledger.front() || p.frameIndex > ledger.back() || p.pixels <= 0
            || !(p.length > 0) || !(p.elongation > 0) || !p.track)
            return uncertain("Invalid patch measurement");
    for (const auto& trigger : span.triggers)
    {
        if (trigger.change != TriggerPoint::Change::Rise || !trigger.track)
            return uncertain("Manual, wide or untracked event");
        if (std::none_of(patches->begin(), patches->end(), [&](const PatchPoint& p) {
            return p.frameIndex == trigger.frameIndex && p.track == trigger.track && p.peak == trigger.peak;
        })) return uncertain("Unmatched trigger");
    }

    // Test the whole record as well as individual tracks. A meteor can
    // separate into several track IDs or share a clip with another object.
    if (fastTrack(*patches, limits)) return {Decision::Likely, "Fast motion on successive frames"};
    for (const auto& trigger : span.triggers)
    {
        const auto track = followedTrack(*patches, trigger.frameIndex, trigger.peak, trigger.track);
        if (fastTrack(track, limits)) return {Decision::Likely, "Fast track within a mixed clip"};
    }
    const auto end = info.value("collection_end");
    if (end != "post-event interval complete" && end != "maximum post-event interval")
        return uncertain("Capture ended early");
    if (slowCrossing(span.triggers, *patches, limits)) return {Decision::Reject, "Slow continuous path"};
    if (patches->size() == 1 && span.triggers.size() == 1 && !span.cut)
    {
        const auto result = checkNeighbours(dir, clip, patches->front(), limits, width, height, budget);
        if (result.decision == Decision::Reject
            && field(" " + info.value("overview"), "run_frames").toInt() != 1)
            return {Decision::Review, "Overview does not confirm isolation", true};
        return result;
    }
    return uncertain("Mixed or ambiguous motion");
}
} // namespace

QString MeteorReview::label() const
{
    if (decision == Decision::Likely) return "Likely meteor";
    if (decision == Decision::Reject) return "Reject";
    return "Review";
}

MeteorReview reviewMeteorClip(const QString& folder, MemoryBudget budget)
{
    try { return classify(QDir(folder), budget); }
    catch (const MemoryLimitError&) { return uncertain("Memory limit during review"); }
    catch (const std::exception&) { return uncertain("Analysis failed"); }
}

bool writeMeteorReview(const QString& session, const QString& report, QString& error)
{
    const QDir root(session);
    const QDir clips(root.filePath("clips"));
    const QStringList names = clips.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
    const QFileInfo dest(report);
    const QString parent = dest.dir().canonicalPath();
    if (names.isEmpty() || parent.isEmpty() || dest.suffix().compare("html", Qt::CaseInsensitive) != 0
        || (parent + "/").startsWith(root.canonicalPath() + "/", Qt::CaseInsensitive))
    {
        error = "Choose a watch with clips and a new .html file outside the watch folder.";
        return false;
    }
    QFile file(report);
    if (!file.open(QIODevice::NewOnly | QIODevice::WriteOnly)) { error = file.errorString(); return false; }
    // Feature-86: the same card layout as the nightly report. Display
    // thumbnails are written beside this page (<stem>_thumbs/), outside the
    // watch folder, so the replay stays read-only.
    const QString stem = dest.completeBaseName().isEmpty() ? QStringLiteral("meteor-review") : dest.completeBaseName();
    const QString thumbsDirName = stem + "_thumbs";
    ReportCards::Assets assets;
    assets.watchRoot = root.absolutePath();
    assets.thumbsDir = dest.dir().filePath(thumbsDirName);
    assets.thumbsHref = thumbsDirName + "/";
    assets.absoluteUrls = true;

    QString html;
    QTextStream out(&html);
    out << "<!doctype html><html lang='en'><head><meta charset='utf-8'>"
           "<meta name='viewport' content='width=device-width,initial-scale=1'><title>Meteor review</title><style>"
        << QString::fromUtf8(reportBaseCss) << QString::fromUtf8(reportNightlyCss) << "</style></head><body><main>"
           "<header><div class='brand'>SELENEWATCH &nbsp; / &nbsp; METEOR REVIEW</div><h1>Meteor review</h1>"
           "<p>Read-only replay. No recordings changed. Fast motion does not confirm a meteor.</p></header>";
    QMap<QString, QStringList> groups;
    for (const auto& name : names)
    {
        const QDir dir(clips.filePath(name));
        const auto result = reviewMeteorClip(dir.absolutePath());
        const auto clip = EventMetadata::inspect(root, "clips/" + name, "event.txt");
        ReportCards::ensureClipThumbnails(assets, clip);
        QString cardHtml;
        QTextStream cardOut(&cardHtml);
        cardOut << "<article>" << ReportCards::pictureHtml(assets, clip)
                << "<div class='body'><div class='row'><h3>";
        if (assets.exists(clip.path + "/event.txt"))
            cardOut << ReportCards::fileLink(assets, clip.path + "/event.txt", name);
        else
            cardOut << ReportCards::h(name);
        cardOut << "</h3></div><p class='facts'><span class='badge "
                << (result.decision == Decision::Likely ? "likely" : result.decision == Decision::Reject ? "reject" : "review")
                << "'>" << ReportCards::h(result.label()) << "</span>" << ReportCards::h(result.reason)
                << "</p><span class='tag'>" << (result.examinedFrames ? "video examined" : "metadata only") << "</span> ";
        ReportCards::writeClipDetails(cardOut, assets, clip, false);
        cardOut << "</div></article>";
        groups[result.label()] << cardHtml;
    }
    out << "<nav>";
    for (auto it = groups.cbegin(); it != groups.cend(); ++it)
        out << "<a href='#" << it.key().section(' ', 0, 0) << "'>" << ReportCards::h(it.key()) << " ("
            << it.value().size() << ")</a>";
    out << "</nav>";
    for (auto it = groups.cbegin(); it != groups.cend(); ++it)
        out << "<section id='" << it.key().section(' ', 0, 0) << "'><h2>" << ReportCards::h(it.key()) << " ("
            << it.value().size() << ")</h2><div class='grid'>" << it.value().join("\n") << "</div></section>";
    out << "</main><script>" << reportOpenLinksJs << "</script></body></html>";
    out.flush();
    const QByteArray bytes = html.toUtf8();
    if (file.write(bytes) == bytes.size() && file.flush()) return true;
    error = file.errorString();
    return false;
}
