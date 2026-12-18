#include "recording/report_cards.h"

#include "recording/clip_overview.h"
#include "recording/nightly_report_style.h"

#include <QtCore/QBuffer>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QTextStream>
#include <QtCore/QTimeZone>
#include <QtCore/QUrl>
#include <QtGui/QImage>
#include <QtGui/QImageReader>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <tuple>

namespace ReportCards {
using EventMetadata::arcsecPerPixelOf;
using EventMetadata::field;
using EventMetadata::inspect;
using EventMetadata::patchesOf;
using EventMetadata::spanOf;

namespace {

constexpr int kThumbMaxSide = 320;
constexpr int kThumbMaxBytes = 59000; // under 60 KB each
constexpr int kInlineComparisons = 6;

QString overviewField(const Clip& clip, const QString& key)
{
    return field(" " + clip.info.value("overview").section(';', 0, 0), key);
}

// Clips saved before Feature-46 give the run around the peak only in the
// words of Feature-15's suggested kind. Nothing when those words say nothing.
std::optional<ActivityRun> legacyRunOf(const Clip& clip)
{
    const QString reason = clip.info.value("suggested_kind").section(';', 0, 0);
    static const QRegularExpression inPlace(R"((\d+) frames? over ([\d.]+) s)");
    static const QRegularExpression still(R"(in place for ([\d.]+) s)");
    static const QRegularExpression moving(R"(([\d.]+) (frame widths|°)/s for ([\d.]+) s)");
    if (const auto m = inPlace.match(reason); m.hasMatch()) return ActivityRun{m.captured(1).toInt(), m.captured(2).toDouble(), 0};
    if (const auto m = still.match(reason); m.hasMatch()) return ActivityRun{0, m.captured(1).toDouble(), 0};
    if (const auto m = moving.match(reason); m.hasMatch())
    {
        const double rate = m.captured(1).toDouble(), seconds = m.captured(3).toDouble();
        const int width = clip.info.value("frame_size").section('x', 0, 0).toInt();
        const std::optional<double> scale = arcsecPerPixelOf(clip);
        const double pixelsPerSecond = m.captured(2) == "frame widths" ? rate * width : scale ? rate * 3600 / *scale : 0;
        if (pixelsPerSecond > 0) return ActivityRun{0, seconds, std::max(3.0, pixelsPerSecond * seconds)};
    }
    return std::nullopt;
}

std::optional<ActivityRun> runOf(const Clip& clip)
{
    const QString frames = overviewField(clip, "run_frames");
    if (frames.isEmpty()) return legacyRunOf(clip);
    return ActivityRun{frames.toInt(), overviewField(clip, "run_seconds").toDouble(), overviewField(clip, "run_moved_px").toDouble()};
}

// Combine two measurements only for the same trigger, after the whole
// event's track fit. Older clips have just the original spot verdict.
QString flashTag(const Clip& clip, qsizetype i)
{
    const auto& spot = clip.spotLabels[i];
    if (spot.isEmpty() || spot == "moving_track") return {};
    const QString support = clip.info.value(QString("flash_support_%1").arg(i + 1));
    if (support.isEmpty()) return {};
    if (support == "unregistered" || support == "unavailable") return "limited flash evidence";
    if (!field(" " + clip.triggers[i], "spot_glare_px").isEmpty()) return "near glare";
    if (support == "bright" && spot == "strong" && clip.info.value("complete") == "yes"
        && clip.info.value("contains_test_signal") == "no")
        return "high-confidence candidate";
    if (support == "weak" || support == "bright") return "review neighbouring light";
    if (support == "low") return "no clear neighbouring light";
    return {};
}

QStringList tagsOf(const Clip& clip)
{
    QStringList tags;
    if (clip.info.value("contains_test_signal") == "yes") tags << "test signal";
    if (clip.info.value("complete") != "yes") tags << "partial";
    if (clip.info.contains("gap")) tags << "frame gap";
    for (const auto& t : clip.triggers)
    {
        tags.append(artifactLabels(" " + t));
        if (field(" " + t, "kind") == "manual") tags << "manual save";
        if (t.contains(" during_mount_correction=yes")) tags << "guide pulse";
    }
    for (qsizetype i = 0; i < clip.spotLabels.size(); ++i)
    {
        if (const auto label = spotTitle(clip.spotLabels[i]); !label.isEmpty()) tags << label;
        if (const auto tag = flashTag(clip, i); !tag.isEmpty()) tags << tag;
    }
    return tags;
}

// Feature-83. A moving event and a trigger on a fitted track are different
// measurements of a crossing. Independent flashes can share that event.
QStringList flashViewsOf(const Event& event)
{
    QStringList views;
    if (event.tags.contains("high-confidence candidate")) views << "high";
    if (event.tags.contains("review neighbouring light")) views << "review";
    if (event.description.group == ClipGroup::Moving || event.tags.contains("moving track")) views << "moving";
    if (views.isEmpty()) views << "other";
    return views;
}

// Feature-79: an event whose every labelled flash trigger looks like a sensor
// hit is folded away; one with a strong candidate is shown first.
enum class SpotRank { Strong, Plain, SensorHit };
SpotRank rankOf(const QList<Clip>& clips, const std::vector<size_t>& members)
{
    bool any = false, allHits = true;
    for (size_t c : members)
        for (const QString& label : clips[static_cast<qsizetype>(c)].spotLabels)
        {
            if (label.isEmpty()) continue;
            if (label == "strong") return SpotRank::Strong;
            any = true;
            allHits = allHits && label == "sensor_hit";
        }
    return any && allHits ? SpotRank::SensorHit : SpotRank::Plain;
}

bool stripOverview(const Clip& clip)
{
    const QStringList size = clip.info.value("frame_size").split('x');
    if (size.size() != 2) return false;
    const int width = size[0].toInt(), height = size[1].toInt();
    if (width <= 0 || height <= 0 || overviewField(clip, "active_frames").toInt() <= 0) return false;
    return overviewLayout(width, height).crops.height() > 0;
}

bool freshThumbnail(const QFileInfo& source, const QFileInfo& thumb)
{
    return thumb.isFile() && thumb.size() > 0 && thumb.size() < kThumbMaxBytes
        && thumb.lastModified() >= source.lastModified();
}

bool writeJpegThumbnail(QImage image, const QString& thumbPath)
{
    if (image.isNull()) return false;
    if (std::max(image.width(), image.height()) > kThumbMaxSide)
        image = image.scaled(kThumbMaxSide, kThumbMaxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (image.format() != QImage::Format_RGB32) image = image.convertToFormat(QImage::Format_RGB32);
    QByteArray bytes;
    for (const int quality : {80, 65, 50, 35})
    {
        bytes.clear();
        QBuffer buffer(&bytes);
        if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "JPG", quality)) return false;
        if (bytes.size() <= kThumbMaxBytes) break;
    }
    if (bytes.isEmpty()) return false;
    const QFileInfo target(thumbPath);
    if (!QDir().mkpath(target.absolutePath())) return false;
    QSaveFile file(thumbPath);
    if (!file.open(QIODevice::WriteOnly)) return false;
    if (file.write(bytes) != bytes.size()) { file.cancelWriting(); return false; }
    return file.commit();
}

void ensureImageThumbnail(const Assets& assets, const QString& clipName, const QString& sourceRel,
    const QString& stem, const QSize& frameSize, bool cropStrip)
{
    const QFileInfo source(QDir(assets.watchRoot).filePath(sourceRel));
    if (!source.isFile()) return;
    const QString thumbPath = QDir(assets.thumbsDir).filePath(thumbFileName(clipName, stem));
    if (freshThumbnail(source, QFileInfo(thumbPath))) return;
    QImageReader reader(source.absoluteFilePath());
    reader.setDecideFormatFromContent(true);
    QImage image = reader.read();
    if (image.isNull()) return;
    if (cropStrip && frameSize.width() > 0 && frameSize.height() > 0)
    {
        const OverviewLayout layout = overviewLayout(frameSize.width(), frameSize.height());
        if (layout.crops.height() > 0 && layout.view.width() > 0)
        {
            const double scale = static_cast<double>(image.width()) / static_cast<double>(layout.view.width());
            const QRect crop(0, qRound(layout.crops.top() * scale), image.width(), qRound(layout.crops.height() * scale));
            const QRect valid = crop.intersected(image.rect());
            if (valid.width() > 0 && valid.height() > 0) image = image.copy(valid);
        }
    }
    writeJpegThumbnail(image, thumbPath);
}

QByteArray worksheetImage(const QString& sheetPath)
{
    QFile file(sheetPath);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray html = file.readAll();
    const int idPos = html.indexOf("id=\"image\"");
    if (idPos < 0) return {};
    const int marker = html.indexOf("base64,", idPos);
    if (marker < 0) return {};
    const int end = html.indexOf('"', marker);
    if (end < 0) return {};
    return QByteArray::fromBase64(html.mid(marker + 7, end - marker - 7));
}

void ensureSheetThumbnail(const Assets& assets, const QString& clipName, const QString& sheetRel, const QString& stem)
{
    const QFileInfo source(QDir(assets.watchRoot).filePath(sheetRel));
    if (!source.isFile()) return;
    const QString thumbPath = QDir(assets.thumbsDir).filePath(thumbFileName(clipName, stem));
    if (freshThumbnail(source, QFileInfo(thumbPath))) return;
    const QByteArray bytes = worksheetImage(source.absoluteFilePath());
    if (bytes.isEmpty()) return;
    QImage image = QImage::fromData(bytes, "PNG");
    if (image.isNull()) image = QImage::fromData(bytes);
    writeJpegThumbnail(image, thumbPath);
}

QString trigContext(const QString& line)
{
    QStringList parts;
    QString threshold = field(line, "sigma");
    if (threshold.isEmpty()) threshold = field(line, "detection_sigma");
    if (!threshold.isEmpty()) parts << "threshold " + threshold + " σ";
    const QString shadow = field(line, "shadow_method");
    if (shadow == "motion")
    {
        QString pass = "Enhanced shadows motion pass";
        const QString motionK = field(line, "motion_k");
        const QString motionPx = field(line, "motion_min_pixels");
        if (!motionK.isEmpty() || !motionPx.isEmpty())
            pass += QString(" (K %1, %2 px)").arg(motionK, motionPx);
        parts << pass;
    }
    else if (shadow == "standard" || field(line, "enhanced_shadows") != "yes")
        parts << "standard pass";
    else
        parts << "Enhanced shadows pass";
    const QString shift = field(line, "shift");
    if (!shift.isEmpty())
    {
        QString text = "stabilizer shift " + shift + " px";
        const QString state = field(line, "stabilization_state");
        if (!state.isEmpty()) text += " (" + state + ")";
        parts << text;
    }
    parts << (field(line, "during_mount_correction") == "yes" ? "mount correction: yes" : "mount correction: no");
    return parts.join(" · ");
}

QString thumbItem(const Assets& assets, const Clip& clip, const QString& stem, const QString& fileRel,
    const QString& caption, const QString& alt, const QString& title)
{
    if (!assets.exists(fileRel)) return {};
    const bool hasThumb = QFileInfo(QDir(assets.thumbsDir).filePath(thumbFileName(clip.name, stem))).isFile();
    const QString src = hasThumb ? assets.thumbHref(clip.name, stem) : assets.fileHref(fileRel);
    return "<a href=\"" + h(assets.fileHref(fileRel)) + "\" target=\"_blank\" rel=\"noopener\" title=\"" + h(title)
        + "\"><img loading=\"lazy\" src=\"" + h(src) + "\" alt=\"" + h(alt) + "\"><b>" + h(caption) + "</b></a>";
}

QStringList clipSheetNames(const QDir& clipDir)
{
    QStringList sheets = clipDir.entryList({"flash-*.html"}, QDir::Files, QDir::Name);
    std::sort(sheets.begin(), sheets.end(), [](const QString& a, const QString& b) {
        return a.section('-', 1).section('.', 0, 0).toInt() < b.section('-', 1).section('.', 0, 0).toInt();
    });
    return sheets;
}

QString comparisonFrame(const QString& file)
{
    return file.mid(11, file.size() - 15);
}

int comparisonNumber(const QString& file)
{
    bool ok = false;
    const int value = comparisonFrame(file).toInt(&ok);
    return ok ? value : 0;
}

void writeClipAnimation(QTextStream& out, const Assets& assets, const Clip& clip)
{
    const QString gifRel = clip.path + "/04_event_preview.gif";
    if (!assets.exists(gifRel)) return;
    out << "<details class='animation'><summary>Play preview</summary><img alt='Animated event preview' data-src='"
        << h(assets.fileHref(gifRel)) << "'></details>";
}

} // namespace

QString h(const QString& text) { return text.toHtmlEscaped(); }
QString url(const QString& path) { return reportUrlEncode(path); }

QString humanSize(qint64 bytes)
{
    if (bytes >= 1000000000LL) return QString::number(bytes / 1000000000.0, 'f', 2) + " GB";
    if (bytes >= 1000000LL) return QString::number(bytes / 1000000.0, 'f', 1) + " MB";
    return QString::number(std::max<qint64>(1, qRound64(bytes / 1000.0))) + " KB";
}

QString readableTime(const QString& iso)
{
    const QDateTime date = QDateTime::fromString(iso, Qt::ISODateWithMs);
    return date.isValid() ? date.toUTC().toString("dd MMM yyyy, HH:mm:ss.zzz") : iso;
}

QString shortTime(const QString& iso, const QString& format)
{
    const QDateTime date = QDateTime::fromString(iso, Qt::ISODateWithMs);
    return date.isValid() ? date.toUTC().toString(format) : iso;
}

QString timeOf(const Clip& clip)
{
    if (!clip.triggers.isEmpty()) return field(" " + clip.triggers.front(), "trigger_time");
    return {};
}

QStringList artifactLabels(const QString& trigger)
{
    QStringList tags;
    if (field(trigger, "shadow_method") == "motion") tags << "Enhanced shadow (motion)";
    if (field(trigger, "shadow_motion_skipped") == "yes") tags << "Shadow motion skipped";
    const auto method = field(trigger, "flash_method");
    if (method == "enhanced") tags << "Enhanced";
    if (method == "standard+enhanced") tags << "Standard + enhanced";
    if (method == "standard") tags << "Standard";
    if (field(trigger, "flash_fit_limited") == "yes") tags << "Limited flash fits";
    if (field(trigger, "flash_fit_unsupported") == "yes") tags << "Raw Bayer";
    if (field(trigger, "fresh_reference") == "yes") tags << "Newly exposed strip";
    if (field(trigger, "limb_motion") == "yes") tags << "Limb motion";
    if (field(trigger, "limb_unchecked") == "yes") tags << "Limb unchecked";
    if (field(trigger, "patch_search_limited") == "yes") tags << "Limited patch search";
    return tags;
}

QString spotTitle(const QString& label)
{
    if (label == "moving_track") return "moving track";
    if (label == "strong") return "strong candidate";
    if (label == "sensor_hit") return "looks like a sensor hit";
    if (label == "none") return "unclassified";
    return {};
}

QString badge(ClipGroup group)
{
    return "<span class='badge " + groupName(group) + "'>" + groupTitle(group) + "</span>";
}

QString groupMeaning(ClipGroup group)
{
    switch (group)
    {
    case ClipGroup::Brief:
        return "Everything happened in one place within 0.2 s: a meteor, a glint, a cosmic-ray hit, a flash, or one blink of a strobe.";
    case ClipGroup::Moving:
        return "The triggers advanced steadily along a straight line: usually an aircraft or a satellite; on the Moon or Sun, anything crossing it.";
    case ClipGroup::Wide:
        return "A large share of the frame brightened or darkened at once: lightning, headlights or a torch, a cloud, a fireball's flare.";
    case ClipGroup::Other:
        break;
    }
    return "Anything else, as measured: triggers in one place for longer, or spread out and not along a line, such as seeing or cloud.";
}

QString Assets::fileHref(const QString& watchRelative) const
{
    if (absoluteUrls)
        return QUrl::fromLocalFile(QDir(watchRoot).filePath(watchRelative)).toString(QUrl::FullyEncoded);
    return reportUrlEncode(watchHref + watchRelative);
}

QString Assets::thumbHref(const QString& clipName, const QString& stem) const
{
    return reportUrlEncode(thumbsHref + thumbFileName(clipName, stem));
}

bool Assets::exists(const QString& watchRelative) const
{
    return QFileInfo(QDir(watchRoot).filePath(watchRelative)).isFile();
}

QString thumbFileName(const QString& clipName, const QString& stem)
{
    return clipName + "__" + stem + ".jpg";
}

void ensureClipThumbnails(const Assets& assets, const Clip& clip)
{
    const QDir clipDir(QDir(assets.watchRoot).filePath(clip.path));
    if (!clipDir.exists()) return;
    const QStringList size = clip.info.value("frame_size").split('x');
    const QSize frameSize(size.size() == 2 ? size[0].toInt() : 0, size.size() == 2 ? size[1].toInt() : 0);
    const bool strip = stripOverview(clip);
    const QString base = clip.path + "/";
    ensureImageThumbnail(assets, clip.name, base + "00_overview.png", "00_overview", frameSize, strip);
    ensureImageThumbnail(assets, clip.name, base + "01_baseline.png", "01_baseline", frameSize, false);
    ensureImageThumbnail(assets, clip.name, base + "02_event_peak.png", "02_event_peak", frameSize, false);
    ensureImageThumbnail(assets, clip.name, base + "03_diff_annotated.png", "03_diff_annotated", frameSize, false);
    for (const QString& file : clipDir.entryList({"comparison-*.png"}, QDir::Files, QDir::Name))
        ensureImageThumbnail(assets, clip.name, base + file, QFileInfo(file).completeBaseName(), frameSize, false);
    ensureImageThumbnail(assets, clip.name, base + "04_event_preview.gif", "04_event_preview", frameSize, false);
    for (const QString& sheet : clipSheetNames(clipDir))
        ensureSheetThumbnail(assets, clip.name, base + sheet, QFileInfo(sheet).completeBaseName());
}

QString fileLink(const Assets& assets, const QString& watchRelative, const QString& title)
{
    if (!assets.exists(watchRelative)) return {};
    return "<a href=\"" + h(assets.fileHref(watchRelative)) + "\" target=\"_blank\" rel=\"noopener\">" + h(title) + "</a> ";
}

QString openLink(const Assets& assets, const QString& watchRelative, const QString& action, const QString& title)
{
    if (!assets.exists(watchRelative)) return {};
    const QString tip = action == "show" ? "Shows the file in Explorer, through SeleneWatch. The browser asks first."
                                         : "Opens the file with its program, through SeleneWatch. The browser asks first.";
    return "<a data-open='" + action + "' target=\"_blank\" rel=\"noopener\" title='" + tip + "' href=\""
        + h(assets.fileHref(watchRelative)) + "\">" + h(title) + "</a> ";
}

Gallery buildGallery(const QDir& root)
{
    Gallery gallery;
    for (const QString& name : QDir(root.filePath("clips")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
    {
        Clip clip = inspect(root, "clips/" + name, "event.txt");
        if (clip.info.value("meteor_only") == "yes")
        {
            const auto note = inspect(root, clip.path, "meteor.txt").info;
            const QString decision = note.value("decision");
            const QString reason = note.value("reason");
            if (decision == "Reject" && !QFileInfo::exists(root.filePath(clip.path + "/event.ser")))
            {
                gallery.filtered.append({name, clip.path, reason});
                continue;
            }
            if (decision == "Likely meteor") ++gallery.likely;
            else ++gallery.review;
            clip.info["meteor_result"] = decision.isEmpty() ? "Kept without automatic filtering"
                : decision == "Reject" ? "Kept because the recording could not be removed"
                : decision + " · " + reason;
        }
        gallery.clips << std::move(clip);
    }

    // Feature-46: each clip's group from its triggers, then consecutive clips
    // of one event together.
    for (const Clip& clip : gallery.clips)
    {
        gallery.spans.push_back(spanOf(clip));
        gallery.described.push_back(describeClip(gallery.spans.back().triggers, runOf(clip), arcsecPerPixelOf(clip),
            gallery.spans.back().rules, patchesOf(clip, gallery.spans.back())));
    }
    for (const std::vector<size_t>& members : clipsIntoEvents(gallery.spans))
    {
        Event event;
        event.clips = members;
        std::vector<ClipSpan> memberSpans;
        std::vector<ClipDescription> memberDescriptions;
        double strongest = -1;
        for (size_t c : members)
        {
            memberSpans.push_back(gallery.spans[c]);
            memberDescriptions.push_back(gallery.described[c]);
            for (const TriggerPoint& t : gallery.spans[c].triggers)
                if (t.sigma > strongest) { strongest = t.sigma; event.shown = c; }
        }
        if (strongest < 0) event.shown = members.front();
        event.description = describeEvent(memberSpans, memberDescriptions,
            arcsecPerPixelOf(gallery.clips[static_cast<qsizetype>(members.front())]));
        // A crossing can span clips. Use the same trigger order as
        // describeEvent and retain any match established within one clip.
        size_t eventIndex = 0;
        for (size_t c : members)
        {
            Clip& clip = gallery.clips[static_cast<qsizetype>(c)];
            for (size_t i = 0; i < gallery.spans[c].triggers.size(); ++i, ++eventIndex)
            {
                const TriggerPoint& point = gallery.spans[c].triggers[i];
                QString label = field(" " + clip.triggers[static_cast<qsizetype>(i)], "spot_label");
                if (gallery.spans[c].rules == TrackRules::Moon && point.change == TriggerPoint::Change::Rise
                    && !point.continuation && (gallery.described[c].onMovingTrack(i) || event.description.onMovingTrack(eventIndex)))
                    label = "moving_track";
                clip.spotLabels << label;
            }
        }
        event.tags << groupName(event.description.group);
        for (size_t c : members) event.tags << tagsOf(gallery.clips[static_cast<qsizetype>(c)]);
        event.tags.removeDuplicates();
        gallery.events.push_back(std::move(event));
    }
    for (const Event& event : gallery.events) ++gallery.counts[event.description.group];

    bool hasShadowsWatch = false, hasFlashWatch = false;
    QFile manifest(root.filePath("session.txt"));
    if (manifest.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QTextStream in(&manifest);
        while (!in.atEnd())
        {
            const QString line = in.readLine();
            if (!line.contains(" monitoring_start ")) continue;
            const QString watch = field(line, "watch");
            if (watch == "moon_shadows") hasShadowsWatch = true;
            else if (watch == "moon_flashes") hasFlashWatch = true;
        }
    }
    bool allDarkeningClips = !gallery.spans.empty();
    for (const ClipSpan& span : gallery.spans)
    {
        bool clipHasDarkening = false;
        for (const TriggerPoint& t : span.triggers)
        {
            if (t.change == TriggerPoint::Change::Fall || t.change == TriggerPoint::Change::WideFall) clipHasDarkening = true;
            else if (t.change == TriggerPoint::Change::Rise || t.change == TriggerPoint::Change::WideRise) allDarkeningClips = false;
        }
        if (!clipHasDarkening) allDarkeningClips = false;
    }
    const bool betweenBursts = root.dirName() == "transits";
    gallery.shadowsOnly = !hasFlashWatch && (betweenBursts || hasShadowsWatch || allDarkeningClips);
    QDir parent = root;
    parent.cdUp();
    const QString targetName = parent.dirName();
    gallery.flashReport = !gallery.shadowsOnly && (hasFlashWatch || targetName.compare("moon", Qt::CaseInsensitive) == 0
        || std::any_of(gallery.clips.begin(), gallery.clips.end(), [](const Clip& clip) { return clip.info.value("mode") == "moon"; }));
    if (gallery.flashReport)
        for (Event& event : gallery.events) event.flashViews = flashViewsOf(event);
    return gallery;
}

QString pictureHtml(const Assets& assets, const Clip& clip)
{
    const QString imageRel = clip.path + "/00_overview.png";
    if (!assets.exists(imageRel)) return {};
    const QString fullHref = assets.fileHref(imageRel);
    const bool hasThumb = QFileInfo(QDir(assets.thumbsDir).filePath(thumbFileName(clip.name, "00_overview"))).isFile();
    const QString imgSrc = hasThumb ? assets.thumbHref(clip.name, "00_overview") : fullHref;
    if (stripOverview(clip))
    {
        const QStringList size = clip.info.value("frame_size").split('x');
        const OverviewLayout layout = overviewLayout(size[0].toInt(), size[1].toInt());
        if (layout.crops.height() > 0)
        {
            const QString margin = hasThumb ? QString() : QString(" style='margin-top:-%1%'")
                .arg(100.0 * layout.crops.top() / layout.crops.width(), 0, 'f', 3);
            return QString("<a class='strip' href='%1' target='_blank' rel='noopener' title='Open the whole overview' "
                           "style='aspect-ratio:%2/%3'><img loading='lazy' alt='Crops around the peak: before, during, after, "
                           "and the change' src='%4'%5></a>")
                .arg(h(fullHref)).arg(layout.crops.width()).arg(layout.crops.height()).arg(h(imgSrc), margin);
        }
    }
    return "<a class='picture' href='" + h(fullHref) + "' target='_blank' rel='noopener'><img loading='lazy' "
        "alt='Annotated clip overview' src='" + h(imgSrc) + "'></a>";
}

void writeClipEvidenceSummary(QTextStream& out, const Assets& assets, const Clip& clip)
{
    const QDir clipDir(QDir(assets.watchRoot).filePath(clip.path));
    const QString serRel = clip.path + "/event.ser";
    const QString frames = clip.frameCount > 0 ? QString::number(clip.frameCount) + (clip.frameCount == 1 ? " frame" : " frames")
        : QStringLiteral("frames unknown");
    QString span = "duration unknown";
    if (!clip.firstFrameTime.isEmpty() && !clip.lastFrameTime.isEmpty())
    {
        const QDateTime first = QDateTime::fromString(clip.firstFrameTime, Qt::ISODateWithMs);
        const QDateTime last = QDateTime::fromString(clip.lastFrameTime, Qt::ISODateWithMs);
        if (first.isValid() && last.isValid() && last >= first)
            span = QString::number(last.toMSecsSinceEpoch() - first.toMSecsSinceEpoch() > 0
                ? (last.toMSecsSinceEpoch() - first.toMSecsSinceEpoch()) / 1000.0 : 0.0, 'f', 1) + " s";
    }
    const QString before = clip.info.value("frames_before");
    const QString after = clip.info.value("frames_after");
    if (!before.isEmpty() && !after.isEmpty()) span += QString(" (%1 before, %2 after)").arg(before, after);
    QStringList details{frames, span, clip.info.value("complete") == "yes" ? "complete" : "partial"};
    if (QFileInfo(clipDir.filePath("event.ser")).isFile())
        details << "SER " + humanSize(QFileInfo(clipDir.filePath("event.ser")).size());
    out << "<p class='evsum'><b>Saved:</b> clip <code>" << h(clip.name) << "</code> · " << h(details.join(" · ")) << "</p>";
}

void writeClipThumbnails(QTextStream& out, const Assets& assets, const Clip& clip)
{
    const QDir clipDir(QDir(assets.watchRoot).filePath(clip.path));
    const QString base = clip.path + "/";
    QStringList main, more;
    main << thumbItem(assets, clip, "00_overview", base + "00_overview.png", "Overview", "Overview preview",
        "Open the full overview");
    main << thumbItem(assets, clip, "01_baseline", base + "01_baseline.png", "Baseline", "Baseline preview",
        "Open the baseline frame");
    main << thumbItem(assets, clip, "02_event_peak", base + "02_event_peak.png", "Event peak", "Event peak preview",
        "Open the event peak frame");
    main << thumbItem(assets, clip, "03_diff_annotated", base + "03_diff_annotated.png", "Difference",
        "Difference preview", "Open the annotated difference image");
    QStringList comparisons = clipDir.entryList({"comparison-*.png"}, QDir::Files, QDir::Name);
    std::sort(comparisons.begin(), comparisons.end(), [](const QString& a, const QString& b) {
        return comparisonNumber(a) < comparisonNumber(b);
    });
    for (qsizetype i = 0; i < comparisons.size(); ++i)
    {
        const QString file = comparisons[i];
        const QString frame = comparisonFrame(file);
        const QString item = thumbItem(assets, clip, QFileInfo(file).completeBaseName(), base + file,
            "Frame " + frame, "Frame " + frame + " preview", "Open the comparison image for frame " + frame);
        if (i < kInlineComparisons) main << item; else more << item;
    }
    main << thumbItem(assets, clip, "04_event_preview", base + "04_event_preview.gif", "Preview",
        "Event preview thumbnail", "Open the animated preview GIF");
    for (const QString& sheet : clipSheetNames(clipDir))
    {
        const QString number = sheet.section('-', 1).section('.', 0, 0);
        main << thumbItem(assets, clip, QFileInfo(sheet).completeBaseName(), base + sheet, "Flash " + number,
            "Flash " + number + " preview", "Open the flash candidate worksheet for trigger " + number);
    }
    if (main.join("").isEmpty() && more.isEmpty()) return;
    out << "<div class='thumbs'>" << main.join("") << "</div>";
    if (!more.isEmpty())
        out << "<details class='moreThumbs'><summary>More frame comparisons (" << more.size()
            << ")</summary><div class='thumbs'>" << more.join("") << "</div></details>";
}

void writeClipLinks(QTextStream& out, const Assets& assets, const Clip& clip)
{
    const QDir clipDir(QDir(assets.watchRoot).filePath(clip.path));
    const QString base = clip.path + "/";
    const QString ser = assets.exists(base + "event.ser") ? base + "event.ser" : base + "event.txt";
    const QString footer = fileLink(assets, base + "00_overview.png", "Overview")
        + openLink(assets, base + "event.ser", "open", "Open SER")
        + openLink(assets, ser, "show", "Show in folder")
        + fileLink(assets, base + "event.txt", "Clip metadata")
        + fileLink(assets, base + "03_diff_annotated.png", "Difference image");
    QString sheets;
    for (const QString& sheet : clipSheetNames(clipDir))
    {
        const QString number = sheet.section('-', 1).section('.', 0, 0);
        const QString href = assets.fileHref(base + sheet);
        sheets += "<span class='sheet'><a class='chip' href=\"" + h(href) + "\" target=\"_blank\" rel=\"noopener\" "
            "title=\"Flash candidate and light curve · trigger " + h(number) + "\">" + h(number) + "</a>";
        for (const auto& [anchor, label, tip] : std::initializer_list<std::tuple<const char*, const char*, const char*>>{
                 {"#trigger", "trigger", "Trigger frame"}, {"#evidence", "evidence", "Flash evidence"},
                 {"#lightcurve", "curve", "Light curve"}, {"#location", "position", "Lunar position"},
                 {"#summarySection", "summary", "Measured summary"}})
            sheets += "<a class='mini' href=\"" + h(href) + QLatin1String(anchor) + "\" target=\"_blank\" rel=\"noopener\" title=\"Trigger "
                + h(number) + " · " + QLatin1String(tip) + "\">" + QLatin1String(label) + "</a>";
        sheets += "</span>";
    }
    out << "<div class='links'>";
    if (!footer.isEmpty()) out << "<footer>" << footer << "</footer>";
    if (!sheets.isEmpty()) out << "<div class='sheets'><span class='lbl'>Flash sheets:</span>" << sheets << "</div>";
    out << "</div>";
}

void writeClipTriggers(QTextStream& out, const Assets& assets, const Clip& clip)
{
    const QDir clipDir(QDir(assets.watchRoot).filePath(clip.path));
    out << "<details><summary>" << clip.triggers.size() << (clip.triggers.size() == 1 ? " trigger" : " triggers")
        << " &amp; measurements</summary><ul>";
    for (qsizetype i = 0; i < clip.triggers.size(); ++i)
    {
        const QString line = " " + clip.triggers[i];
        out << "<li>";
        if (const auto label = spotTitle(clip.spotLabels.value(i)); !label.isEmpty())
            out << "<b class='tag'>" << h(label) << "</b> ";
        out << h(field(line, "trigger_time"));
        if (const auto offset = field(line, "relative_s"); !offset.isEmpty()) out << h(" (+" + offset + " s)");
        if (field(line, "timing_estimated") == "yes") out << " (estimated)";
        out << " · " << h(field(line, "kind"));
        if (!field(line, "peak_sigma").isEmpty()) out << " · " << field(line, "peak_sigma").toDouble() << " σ · "
            << h(field(line, "bright_pixel_count")) << " px at " << h(field(line, "peak"));
        if (!field(line, "flash_score").isEmpty())
            out << " · score " << QString::number(field(line, "flash_score").toDouble(), 'f', 2)
                << " · FWHM " << h(field(line, "flash_fwhm_px")) << " px";
        for (const QString& tag : artifactLabels(line)) out << " · " << h(tag);
        if (i < clip.spotLabels.size() && clip.spotLabels[i] == "moving_track")
            out << "<br>Its position and time fit the moving track.";
        if (const QString facts = field(line, "spot_facts"); !facts.isEmpty()) out << "<br>" << h(facts);
        if (i < clip.spotLabels.size())
            if (const auto tag = flashTag(clip, i); !tag.isEmpty()) out << "<br><b>" << h(tag) << "</b>";
        if (const QString ctx = trigContext(line); !ctx.isEmpty())
            out << "<br><span class='ctx'>" << h(ctx) << "</span>";
        QStringList links;
        const QString frame = field(line, "trigger_frame_index");
        const QString comparison = "comparison-" + frame + ".png";
        if (!frame.isEmpty() && assets.exists(clip.path + "/" + comparison))
            links << "<a href=\"" + h(assets.fileHref(clip.path + "/" + comparison)) + "\" target=\"_blank\" rel=\"noopener\" "
                "title=\"Open the comparison image for frame " + h(frame) + "\">Frame " + h(frame) + " picture</a>";
        const QString sheet = QString("flash-%1.html").arg(i + 1);
        if (assets.exists(clip.path + "/" + sheet))
            links << "<a href=\"" + h(assets.fileHref(clip.path + "/" + sheet)) + "#trigger\" target=\"_blank\" rel=\"noopener\" "
                "title=\"Flash candidate worksheet, trigger frame\">Flash sheet " + QString::number(i + 1) + "</a>";
        if (!links.isEmpty()) out << " <span class='ilinks'>· " << links.join(" · ") << "</span>";
        out << "</li>";
    }
    out << "</ul></details>";
}

void writeClipFiles(QTextStream& out, const Assets& assets, const Clip& clip)
{
    const QDir clipDir(QDir(assets.watchRoot).filePath(clip.path));
    if (!clipDir.exists()) return;
    const QStringList files = clipDir.entryList(QDir::Files, QDir::Name);
    if (files.isEmpty()) return;
    qint64 total = 0;
    QStringList items;
    for (const QString& file : files)
    {
        const qint64 size = QFileInfo(clipDir.filePath(file)).size();
        total += size;
        items << "<li><code>" + h(file) + "</code> — " + humanSize(size) + "</li>";
    }
    out << "<details class='files'><summary>All files (" << files.size() << " · " << humanSize(total)
        << ")</summary><ul class='filelist'>" << items.join("") << "</ul></details>";
}

void writeClipDetails(QTextStream& out, const Assets& assets, const Clip& clip, bool includeInlineGif)
{
    if (clip.info.contains("meteor_result"))
        out << "<p>" << h(clip.info.value("meteor_result")) << "</p>";
    writeClipEvidenceSummary(out, assets, clip);
    writeClipThumbnails(out, assets, clip);
    writeClipLinks(out, assets, clip);
    writeClipTriggers(out, assets, clip);
    if (includeInlineGif) writeClipAnimation(out, assets, clip);
    writeClipFiles(out, assets, clip);
}

void writeFindingsIndex(QTextStream& out, const Assets& assets, const Gallery& gallery, const QString& idPrefix)
{
    Q_UNUSED(assets);
    if (gallery.events.empty()) return;
    out << "<h3 class='indexTitle'>Findings index</h3>"
        "<p class='hint'>Every event in time order. Click a time to jump to its card below.</p>"
        "<div class='indexWrap'><table class='indexTable'><thead><tr>"
        "<th>Event</th><th>Time (UTC)</th><th>Group</th><th class='num'>Strongest σ</th><th class='num'>Pixels</th>"
        "<th class='num'>Triggers</th><th class='num'>Clips</th><th>Tags</th>"
        "</tr></thead><tbody>";
    for (size_t e = 0; e < gallery.events.size(); ++e)
    {
        const Event& event = gallery.events[e];
        const Clip& first = gallery.clips[static_cast<qsizetype>(event.clips.front())];
        double strongest = 0;
        int pixels = 0;
        qsizetype triggers = 0;
        for (size_t c : event.clips)
        {
            const Clip& clip = gallery.clips[static_cast<qsizetype>(c)];
            for (const QString& trigger : clip.triggers)
            {
                ++triggers;
                const QString line = " " + trigger;
                strongest = std::max(strongest, field(line, "peak_sigma").toDouble());
                pixels = std::max(pixels, field(line, "bright_pixel_count").toInt());
            }
        }
        const QString id = idPrefix + QString::number(e);
        const QString time = shortTime(timeOf(first), "HH:mm:ss.zzz");
        const QString tags = event.tags.mid(1).join(" · ");
        out << "<tr><td><a class='indexJump' href='#" << id << "'>" << (e + 1) << "</a></td>"
            << "<td><a class='indexJump' href='#" << id << "' title='" << h(readableTime(timeOf(first))) << "'>"
            << h(time) << "</a></td>"
            << "<td>" << badge(event.description.group) << "</td>"
            << "<td class='num'>" << (strongest > 0 ? QString::number(strongest, 'f', 1) : QStringLiteral("—")) << "</td>"
            << "<td class='num'>" << (pixels > 0 ? QString::number(pixels) : QStringLiteral("—")) << "</td>"
            << "<td class='num'>" << triggers << "</td><td class='num'>" << event.clips.size() << "</td>"
            << "<td class='tagcell'>" << h(tags) << "</td></tr>";
    }
    out << "</tbody></table></div>";
}

void writeEventCard(QTextStream& out, const Assets& assets, const Gallery& gallery, const Event& event,
    int index, const QString& idPrefix)
{
    const Clip& first = gallery.clips[static_cast<qsizetype>(event.clips.front())];
    const Clip& shown = gallery.clips[static_cast<qsizetype>(event.shown)];
    ensureClipThumbnails(assets, shown);
    const QString gifRel = shown.path + "/04_event_preview.gif";
    const bool hasGif = assets.exists(gifRel);
    out << "<article id='" << idPrefix << index << "' data-tags=\"" << h(event.tags.join('|')) << "\"";
    if (!event.flashViews.isEmpty()) out << " data-views='" << event.flashViews.join(' ') << "'";
    out << ">" << pictureHtml(assets, shown);
    if (hasGif)
        out << "<div class='cardGif' hidden><img alt='Animated event preview' data-src='" << h(assets.fileHref(gifRel)) << "'></div>";
    out << "<div class='body'><div class='row'><h3>" << h(timeOf(first).isEmpty() ? first.name : readableTime(timeOf(first)))
        << "</h3>";
    if (hasGif)
        out << "<div class='actions'><button class='gifToggle' type='button' aria-pressed='false' title='Play or hide animated event preview'>▶ Play GIF</button></div>";
    out << "</div><p class='facts'>";
    if (event.flashViews.isEmpty()) out << badge(event.description.group);
    else if (event.flashViews.contains("moving")) out << "<span class='badge moving'>Moving object</span>";
    out << h(event.description.facts) << "</p>";
    for (const auto& tag : event.tags.mid(1))
    {
        if (!event.flashViews.isEmpty() && tag == "moving track") continue;
        out << "<span class='tag'>" << h(tag) << "</span> ";
    }
    if (event.clips.size() == 1)
    {
        writeClipDetails(out, assets, first, false);
        out << "</div></article>";
        return;
    }
    const Clip& last = gallery.clips[static_cast<qsizetype>(event.clips.back())];
    const QString end = last.triggers.isEmpty() ? QString() : field(" " + last.triggers.back(), "trigger_time");
    out << "<details class='clipsFold' open><summary>" << event.clips.size() << " clips, "
        << h(shortTime(timeOf(first))) << " – " << h(shortTime(end)) << " UTC</summary><ol class='clips'>";
    for (size_t c : event.clips)
    {
        const Clip& clip = gallery.clips[static_cast<qsizetype>(c)];
        ensureClipThumbnails(assets, clip);
        out << "<li><b>" << h(shortTime(timeOf(clip), "HH:mm:ss.zzz")) << "</b> " << badge(gallery.described[c].group)
            << h(gallery.described[c].facts);
        writeClipDetails(out, assets, clip);
        out << "</li>";
    }
    out << "</ol></details></div></article>";
}

void writeGallery(QTextStream& out, const Assets& assets, const Gallery& gallery,
    const QString& idPrefix, const QString& groupIdPrefix)
{
    const std::vector<ClipGroup> kGroupOrder = {ClipGroup::Brief, ClipGroup::Wide, ClipGroup::Other, ClipGroup::Moving};
    // The flash watch has one gallery, so a crossing found in a trigger
    // never appears under a contradictory "Other" group heading.
    const auto galleryBlock = [&](std::optional<ClipGroup> group) {
        if (group)
            out << "<div class='groupBlock' id='" << groupIdPrefix << groupName(*group) << "'><h3 class='groupTitle'>"
                << badge(*group) << " " << gallery.counts.value(*group) << (gallery.counts.value(*group) == 1 ? " event" : " events")
                << "</h3><p class='hint'>" << h(groupMeaning(*group)) << "</p>";
        out << "<div class='grid'>";
        std::vector<size_t> folded;
        for (const SpotRank rank : {SpotRank::Strong, SpotRank::Plain, SpotRank::SensorHit})
        {
            for (size_t e = 0; e < gallery.events.size(); ++e)
            {
                const Event& ev = gallery.events[e];
                if ((group && ev.description.group != *group) || rankOf(gallery.clips, ev.clips) != rank) continue;
                if (rank == SpotRank::SensorHit && (group || ev.flashViews.contains("other")))
                    folded.push_back(e);
                else
                    writeEventCard(out, assets, gallery, ev, static_cast<int>(e), idPrefix);
            }
        }
        out << "</div>";
        if (!folded.empty())
        {
            out << "<details class='folded'><summary>" << folded.size()
                << (folded.size() == 1 ? " event looks" : " events look") << " like a sensor hit</summary>"
                << "<p class='hint'>The trigger measurements explain each sensor warning. All recordings are kept.</p><div class='grid'>";
            for (size_t e : folded) writeEventCard(out, assets, gallery, gallery.events[e], static_cast<int>(e), idPrefix);
            out << "</div></details>";
        }
        if (group) out << "</div>";
    };
    if (gallery.flashReport) galleryBlock(std::nullopt);
    else
        for (ClipGroup group : kGroupOrder)
            if (gallery.counts.value(group)) galleryBlock(group);
}
} // namespace ReportCards
