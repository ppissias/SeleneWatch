#include "recording/report_cards.h"

#include "display/lunar_atlas.h"
#include "recording/flash_light_curve.h"
#include "recording/nightly_report_style.h"

#include <QtCore/QBuffer>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSet>
#include <QtCore/QTextStream>
#include <QtCore/QTimeZone>
#include <QtCore/QUrl>
#include <QtGui/QImage>
#include <QtGui/QImageReader>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <tuple>

namespace ReportCards {
using EventMetadata::arcsecPerPixelOf;
using EventMetadata::field;
using EventMetadata::inspect;
using EventMetadata::patchesOf;
using EventMetadata::tracesOf;
using EventMetadata::spanOf;

namespace {

constexpr int kThumbMaxSide = 320;
constexpr int kThumbMaxBytes = 59000; // under 60 KB each
constexpr int kCardMaxSide = 640;   // the card's overview, a display copy
constexpr int kSheetMaxSide = 720;  // the Flash Analysis trigger picture on the event page
constexpr int kPageMaxBytes = 200000;
constexpr size_t kSparkPoints = 240;
constexpr int kDigestVersion = 3; // 3: Flash Analysis wording and trigger_frame
const QString kCardStem = QStringLiteral("00_overview_card");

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

// Feature-92: the same sensor pixel fired earlier in the session.
bool repeatsAtOnePlace(const Clip& clip, qsizetype i)
{
    return field(" " + clip.triggers.value(i), "pixel_fired_before").toInt() > 0;
}

// Structured classification for a flash trigger, independent of displayed
// wording so filter membership cannot shift when report phrasing changes.
enum class ReviewKind { None, HighConfidence, Review, BelowTwoSigma, LimitedEvidence, NearGlare };

ReviewKind classifyFlashTrigger(const Clip& clip, qsizetype i)
{
    const auto& spot = clip.spotLabels[i];
    if (spot.isEmpty() || spot == "moving_track") return ReviewKind::None;
    const QString support = clip.info.value(QString("flash_support_%1").arg(i + 1));
    if (support.isEmpty()) return ReviewKind::None;
    if (support == "unregistered" || support == "unavailable") return ReviewKind::LimitedEvidence;
    if (!field(" " + clip.triggers[i], "spot_glare_px").isEmpty()) return ReviewKind::NearGlare;
    // Feature-92: where the same sensor pixel fired before, a strong flash is
    // reviewed rather than called high confidence.
    if (support == "bright" && spot == "strong" && !repeatsAtOnePlace(clip, i) && clip.info.value("complete") == "yes"
        && clip.info.value("contains_test_signal") == "no")
        return ReviewKind::HighConfidence;
    if (support == "weak" || support == "bright") return ReviewKind::Review;
    if (support == "low") return ReviewKind::BelowTwoSigma;
    return ReviewKind::None;
}

QString neighbourLightText(const QString& support)
{
    if (support == "bright") return QStringLiteral("strong");
    if (support == "weak") return QStringLiteral("weak");
    if (support == "low") return QStringLiteral("below 2 σ");
    if (support == "unregistered") return QStringLiteral("alignment failed");
    if (support == "unavailable") return QStringLiteral("unavailable");
    return support.isEmpty() ? QStringLiteral("not recorded") : support;
}

QString flashReviewText(const Clip& clip, qsizetype i)
{
    const QString support = clip.info.value(QString("flash_support_%1").arg(i + 1));
    switch (classifyFlashTrigger(clip, i))
    {
    case ReviewKind::None:
        return {};
    case ReviewKind::HighConfidence:
        return QStringLiteral("high-confidence candidate · strong neighbouring light");
    case ReviewKind::Review:
    {
        QStringList parts{neighbourLightText(support) + QStringLiteral(" neighbouring light")};
        if (clip.info.value("contains_test_signal") == "yes") parts << QStringLiteral("test signal");
        if (clip.info.value("complete") != "yes") parts << QStringLiteral("partial clip");
        if (repeatsAtOnePlace(clip, i)) parts << QStringLiteral("repeats at one place");
        return parts.join(QStringLiteral(" · "));
    }
    case ReviewKind::BelowTwoSigma:
        return QStringLiteral("neighbouring light below 2 σ");
    case ReviewKind::LimitedEvidence:
        return QStringLiteral("limited flash evidence (") + neighbourLightText(support) + QStringLiteral(")");
    case ReviewKind::NearGlare:
    {
        QString text = QStringLiteral("near glare");
        if (support == "bright" || support == "weak")
            text += QStringLiteral(" · ") + neighbourLightText(support) + QStringLiteral(" neighbouring light");
        else if (support == "low")
            text += QStringLiteral(" · neighbouring light below 2 σ");
        return text;
    }
    }
    return {};
}

// Feature-92: what the clip shows as a whole. Each flash trigger's own
// verdicts are counted instead (verdictLines), so a clip of unrelated
// flashes no longer lists contradicting labels side by side, and the
// detection method stays with each trigger.
QStringList tagsOf(const Clip& clip)
{
    static const QStringList methods{"Standard", "Enhanced", "Standard + enhanced"};
    QStringList tags;
    if (clip.info.value("contains_test_signal") == "yes") tags << "test signal";
    if (clip.info.value("complete") != "yes") tags << "partial";
    if (clip.info.contains("gap")) tags << "frame gap";
    for (const auto& t : clip.triggers)
    {
        for (const QString& label : artifactLabels(" " + t))
            if (!methods.contains(label)) tags << label;
        if (field(" " + t, "kind") == "manual") tags << "manual save";
        if (t.contains(" during_mount_correction=yes")) tags << "guide pulse";
    }
    return tags;
}

// Feature-83, counted per trigger by Feature-92: the view of one flash
// trigger, or nothing for a trigger without a spot label. A trigger with no
// view of its own in a moving event belongs to that crossing.
QString viewOf(const Clip& clip, qsizetype i, bool movingEvent)
{
    const QString label = clip.spotLabels.value(i);
    if (label.isEmpty()) return {};
    if (label == "moving_track") return "moving";
    switch (classifyFlashTrigger(clip, i))
    {
    case ReviewKind::HighConfidence: return "high";
    case ReviewKind::Review: return "review";
    case ReviewKind::None:
    case ReviewKind::BelowTwoSigma:
    case ReviewKind::LimitedEvidence:
    case ReviewKind::NearGlare:
        break;
    }
    return movingEvent ? "moving" : "other";
}

// A find of the faint search for flashes, or of the search for faint meteors (Feature-148).
bool isStreak(const QString& trigger) { return field(" " + trigger, "kind") == "streak"; }
bool isFaint(const QString& trigger) { return field(" " + trigger, "kind") == "faint" || isStreak(trigger); }
QString findId(const QString& trigger) { return field(" " + trigger, isStreak(trigger) ? "streak_id" : "faint_id"); }

// An event is in every view one of its flash triggers is in, and in the faint
// search's when it holds one of its finds (Feature-104).
void setFlashViews(Event& event, const QList<Clip>& clips)
{
    const bool moving = event.description.group == ClipGroup::Moving;
    for (size_t c : event.clips)
    {
        const Clip& clip = clips[static_cast<qsizetype>(c)];
        for (qsizetype i = 0; i < clip.spotLabels.size(); ++i)
            if (const QString view = viewOf(clip, i, moving); !view.isEmpty()) ++event.viewTriggers[view];
        if (const auto finds = std::count_if(clip.triggers.begin(), clip.triggers.end(), isFaint))
            event.viewTriggers["faint"] += static_cast<int>(finds);
    }
    for (const char* view : {"high", "review", "moving", "other", "faint"})
        if (event.viewTriggers.value(view)) event.flashViews << view;
    if (event.flashViews.isEmpty()) event.flashViews << (moving ? "moving" : "other");
}

QString counted(int n, const QString& one, const QString& many) { return QString::number(n) + " " + (n == 1 ? one : many); }

// Feature-92: the event's flash triggers counted by their own verdicts: the
// spot check's label, then the Flash Analysis reading of neighbouring light.
QStringList verdictLines(const QList<Clip>& clips, const Event& event)
{
    QMap<QString, int> labels, reviews;
    int flashes = 0, repeats = 0;
    for (size_t c : event.clips)
    {
        const Clip& clip = clips[static_cast<qsizetype>(c)];
        for (qsizetype i = 0; i < clip.spotLabels.size(); ++i)
        {
            if (clip.spotLabels[i].isEmpty()) continue;
            ++flashes;
            ++labels[clip.spotLabels[i]];
            if (repeatsAtOnePlace(clip, i)) ++repeats;
            const QString support = clip.info.value(QString("flash_support_%1").arg(i + 1));
            switch (classifyFlashTrigger(clip, i))
            {
            case ReviewKind::None: break;
            case ReviewKind::HighConfidence: ++reviews["high-confidence candidate"]; break;
            case ReviewKind::Review: ++reviews[neighbourLightText(support) + " neighbouring light"]; break;
            case ReviewKind::BelowTwoSigma: ++reviews["neighbouring light below 2 σ"]; break;
            case ReviewKind::LimitedEvidence: ++reviews["limited flash evidence"]; break;
            case ReviewKind::NearGlare: ++reviews["near glare"]; break;
            }
        }
    }
    if (!flashes) return {};
    QStringList parts;
    if (const int n = labels.value("strong")) parts << counted(n, "strong candidate", "strong candidates");
    if (const int n = labels.value("moving_track")) parts << QString::number(n) + " on a moving track";
    if (const int n = labels.value("sensor_hit")) parts << counted(n, "looks like a sensor hit", "look like sensor hits");
    if (const int n = labels.value("none")) parts << QString::number(n) + " unclassified";
    QString first = counted(flashes, "flash trigger", "flash triggers") + ": " + parts.join(" · ");
    if (repeats) first += "; " + counted(repeats, "repeats at one place", "repeat at one place");
    QStringList lines{first};
    QStringList reviewParts;
    for (const QString& key : {QStringLiteral("high-confidence candidate"), QStringLiteral("strong neighbouring light"),
             QStringLiteral("weak neighbouring light"), QStringLiteral("neighbouring light below 2 σ"),
             QStringLiteral("limited flash evidence"), QStringLiteral("near glare")})
        if (const int n = reviews.value(key))
            reviewParts << QString::number(n) + " " + (n > 1 && key.endsWith("candidate") ? key + "s" : key);
    if (!reviewParts.isEmpty()) lines << "Review: " + reviewParts.join(" · ");
    return lines;
}

// The clip's triggers without the finds of the faint searches.
qsizetype triggersOf(const Clip& clip)
{
    return clip.triggers.size() - std::count_if(clip.triggers.begin(), clip.triggers.end(), isFaint);
}

// Feature-104: which event holds each possible faint flash. A clip saved for a
// find has its number; a clip that had the moment already is named in
// faint.txt by its first trigger.
void linkFaintFinds(const QDir& root, Gallery& gallery)
{
    QMap<QString, qsizetype> clipOf;
    QSet<QString> directIds;
    for (qsizetype c = 0; c < gallery.clips.size(); ++c)
        for (const QString& trigger : gallery.clips[c].triggers)
            if (isFaint(trigger) && !isStreak(trigger))
            {
                const QString id = findId(trigger);
                clipOf[id] = c;
                directIds.insert(id);
            }
    QFile list(root.filePath("faint/faint.txt"));
    if (list.open(QIODevice::ReadOnly | QIODevice::Text))
        while (!list.atEnd())
        {
            const QString line = QString::fromUtf8(list.readLine()).trimmed();
            if (!line.contains(" clip id=") || field(line, "result") != "held") continue;
            const QString id = field(line, "id");
            if (clipOf.contains(id)) continue;
            for (qsizetype c = 0; c < gallery.clips.size(); ++c)
            {
                const QString first = " " + gallery.clips[c].triggers.value(0);
                if (field(first, "trigger_frame_index") == field(line, "clip_frame") && field(first, "trigger_time") == field(line, "clip_time"))
                {
                    clipOf[id] = c;
                    break;
                }
            }
        }
    for (auto find = clipOf.cbegin(); find != clipOf.cend(); ++find)
        for (size_t e = 0; e < gallery.events.size(); ++e)
        {
            Event& event = gallery.events[e];
            if (std::find(event.clips.begin(), event.clips.end(), static_cast<size_t>(find.value())) == event.clips.end()) continue;
            gallery.faintEvents[find.key()] = e;
            event.faintIds << find.key();
            if (!directIds.contains(find.key())) event.heldFaintIds.insert(find.key());
            if (event.description.group != ClipGroup::Faint && !event.tags.contains("faint search")) event.tags << "faint search";
        }
    for (Event& event : gallery.events)
        if (std::any_of(event.clips.begin(), event.clips.end(), [&](size_t c) {
                const QStringList& triggers = gallery.clips[static_cast<qsizetype>(c)].triggers;
                return std::any_of(triggers.begin(), triggers.end(), isStreak);
            })) event.tags << "faint meteor search";
}

// Feature-92: lines of triggers across the watch. Each trigger on one takes
// the moving-track label and the line's facts; the events it passes through
// list them.
void markTriggerLines(Gallery& gallery)
{
    std::vector<TriggerPoint> triggers;
    std::vector<std::pair<qsizetype, qsizetype>> where;
    std::vector<PatchPoint> patches;
    std::optional<double> scale;
    for (qsizetype c = 0; c < gallery.clips.size(); ++c)
    {
        const ClipSpan& span = gallery.spans[static_cast<size_t>(c)];
        Clip& clip = gallery.clips[c];
        if (span.rules != TrackRules::Moon) continue;
        if (!scale) scale = arcsecPerPixelOf(clip);
        if (const auto points = patchesOf(clip, span)) patches.insert(patches.end(), points->begin(), points->end());
        while (clip.spotNotes.size() < clip.spotLabels.size()) clip.spotNotes << QString();
        for (size_t i = 0; i < span.triggers.size(); ++i)
        {
            const TriggerPoint& t = span.triggers[i];
            const QString label = clip.spotLabels.value(static_cast<qsizetype>(i));
            // Light from the sky only: a spot sharper than a point is left out.
            if (t.change != TriggerPoint::Change::Rise || t.continuation || label.isEmpty() || label == "sensor_hit") continue;
            triggers.push_back(t);
            where.emplace_back(c, static_cast<qsizetype>(i));
        }
    }
    for (const TriggerLine& line : triggerLines(triggers, patches, scale))
    {
        std::map<size_t, int> perEvent;
        for (size_t m : line.members)
        {
            const auto [c, i] = where[m];
            gallery.clips[c].spotLabels[i] = "moving_track";
            gallery.clips[c].spotNotes[i] = line.facts;
            for (size_t e = 0; e < gallery.events.size(); ++e)
                if (std::find(gallery.events[e].clips.begin(), gallery.events[e].clips.end(), static_cast<size_t>(c))
                    != gallery.events[e].clips.end())
                    ++perEvent[e];
        }
        for (const auto& [e, n] : perEvent)
            gallery.events[e].lines << line.facts
                + (static_cast<size_t>(n) < line.members.size() ? QString(" (%1 of them in this event)").arg(n) : QString());
    }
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

bool freshThumbnail(const QFileInfo& source, const QFileInfo& thumb, int maxBytes = kThumbMaxBytes)
{
    return thumb.isFile() && thumb.size() > 0 && thumb.size() < maxBytes
        && thumb.lastModified() >= source.lastModified();
}

bool writeJpegThumbnail(QImage image, const QString& thumbPath, int maxSide = kThumbMaxSide, int maxBytes = kThumbMaxBytes)
{
    if (image.isNull()) return false;
    if (std::max(image.width(), image.height()) > maxSide)
        image = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (image.format() != QImage::Format_RGB32) image = image.convertToFormat(QImage::Format_RGB32);
    QByteArray bytes;
    for (const int quality : {85, 75, 65, 50, 35})
    {
        bytes.clear();
        QBuffer buffer(&bytes);
        if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "JPG", quality)) return false;
        if (bytes.size() < maxBytes) break;
    }
    if (bytes.isEmpty() || bytes.size() >= maxBytes) return false;
    const QFileInfo target(thumbPath);
    if (!QDir().mkpath(target.absolutePath())) return false;
    QSaveFile file(thumbPath);
    if (!file.open(QIODevice::WriteOnly)) return false;
    if (file.write(bytes) != bytes.size()) { file.cancelWriting(); return false; }
    return file.commit();
}

void ensureImageThumbnail(const Assets& assets, const QString& clipName, const QString& sourceRel,
    const QString& stem, int maxSide = kThumbMaxSide, int maxBytes = kThumbMaxBytes)
{
    const QFileInfo source(QDir(assets.watchRoot).filePath(sourceRel));
    if (!source.isFile()) return;
    const QString thumbPath = QDir(assets.thumbsDir).filePath(thumbFileName(clipName, stem));
    if (freshThumbnail(source, QFileInfo(thumbPath), maxBytes)) return;
    QImageReader reader(source.absoluteFilePath());
    reader.setDecideFormatFromContent(true);
    writeJpegThumbnail(reader.read(), thumbPath, maxSide, maxBytes);
}

// The JSON a Flash Analysis page keeps in <script id="..." type="application/json">.
QJsonObject scriptJson(const QByteArray& html, const QByteArray& id)
{
    const QByteArray start = "<script id=\"" + id + "\" type=\"application/json\">";
    const qsizetype at = html.indexOf(start);
    if (at < 0) return {};
    const qsizetype from = at + start.size();
    const qsizetype end = html.indexOf("</script>", from);
    if (end < 0) return {};
    return QJsonDocument::fromJson(html.mid(from, end - from)).object();
}

QByteArray analysisImage(const QByteArray& html)
{
    const qsizetype idPos = html.indexOf("id=\"image\"");
    if (idPos < 0) return {};
    const qsizetype marker = html.indexOf("base64,", idPos);
    if (marker < 0) return {};
    const qsizetype end = html.indexOf('"', marker);
    if (end < 0) return {};
    return QByteArray::fromBase64(html.mid(marker + 7, end - marker - 7));
}

QString neighbourReading(const QJsonObject& n)
{
    if (n.isEmpty()) return {};
    if (const QString reason = n.value("reason").toString(); !reason.isEmpty()) return reason;
    QStringList notes{n.value("aligned").toBool() ? "aligned to the Moon" : "fixed sensor positions (alignment unavailable)"};
    if (n.value("bump").toBool()) notes << "light rises over the two frames before and falls over the next two";
    if (n.value("fading").toBool()) notes << "the next three frames stay above baseline and fade in order";
    if (n.value("support").toString() == "low") notes << "neither neighbour reaches +2σ";
    if (const int controls = n.value("controls").toInt(); controls > 0)
        notes << QString("%1 of %2 background frames at the same place reached the brighter neighbour")
                     .arg(n.value("exceed").toInt()).arg(controls);
    return notes.join("; ");
}

// Where the flash of a Flash Analysis is on the Moon, from the position that is saved in it. Its
// own page works it out in the same way. Empty without a position, or outside the disk.
std::optional<SelenographicCoord> flashPlace(const QJsonObject& data, const QJsonObject& solve)
{
    const QJsonObject saved = solve.value("local_solve").toObject().value("view").toObject();
    const double width = data.value("width_px").toDouble(), height = data.value("height_px").toDouble();
    if (saved.isEmpty() || !data.value("trigger_stack_registered").toBool(true) || width <= 0 || height <= 0) return std::nullopt;
    LunarView view;
    view.valid = true;
    view.cx = saved.value("cx").toDouble();
    view.cy = saved.value("cy").toDouble();
    view.radiusPx = saved.value("R").toDouble();
    view.rhoDeg = saved.value("rho").toDouble();
    view.parity = saved.value("par").toInt(1);
    view.lon0Deg = saved.value("lon0").toDouble();
    view.lat0Deg = saved.value("lat0").toDouble();
    const double sx = solve.value("width").toDouble(width) / width, sy = solve.value("height").toDouble(height) / height;
    return view.unproject((data.value("x").toDouble() - data.value("trigger_stack_dx").toDouble() + 0.5) * sx,
        (data.value("y").toDouble() - data.value("trigger_stack_dy").toDouble() + 0.5) * sy);
}

QString lunarPositionNote(const QJsonObject& data, const QJsonObject& solve)
{
    const QString status = solve.value("local_solve_status").toString();
    if (status == "solved")
    {
        const QJsonObject local = solve.value("local_solve").toObject();
        QString by = local.value("is_local").toBool(true) ? "Compared with the NASA LRO maps" : "Compared by SkySolver";
        if (local.value("path").toString().endsWith("-locked")) by += ", with the coordinates found before the flash";
        if (local.value("undated_estimate").toBool()) by += ". An estimate, because the time of the recording is not known";
        by += ". Check the crater labels in the Flash Analysis.";
        const auto place = flashPlace(data, solve);
        if (!place) return "The Moon was found, but not the place of the flash on it. " + by;
        LunarView view;
        view.scaleKmPerPx = local.value("scale_km_px").toDouble() * solve.value("width").toDouble() / std::max(1.0, data.value("width_px").toDouble());
        return QString("%1. Good to about %2 km, an estimate. %3").arg(lunarPlaceText(*place)).arg(lunarPositionErrorKm(view), 0, 'f', 0).arg(by);
    }
    const QString note = solve.value("local_solve_note").toString();
    if (!note.isEmpty()) return note;
    return status.isEmpty() ? QString() : status;
}

// The Flash Analysis light curve for the report, at most kSparkPoints values: in
// each stretch of frames, the one furthest from zero.
QJsonObject sparkOf(const FlashCurve& curve, const FlashCurveInput& input)
{
    const bool excess = curve.baselineAdu.has_value();
    std::vector<std::optional<double>> values;
    for (size_t i = 0; i < input.frames.size(); ++i)
        values.push_back(excess ? curve.excessAdu[i] : input.frames[i].bands.empty() ? std::nullopt : input.frames[i].bands[0].netAdu);
    const size_t step = std::max<size_t>(1, (values.size() + kSparkPoints - 1) / kSparkPoints);
    QJsonArray points;
    int trigger = -1;
    for (size_t from = 0; from < values.size(); from += step)
    {
        std::optional<double> pick;
        for (size_t i = from; i < std::min(values.size(), from + step); ++i)
        {
            if (values[i] && (!pick || std::abs(*values[i]) > std::abs(*pick))) pick = values[i];
            if (input.frames[i].frame == input.triggerFrame) trigger = int(points.size());
        }
        points.append(pick ? QJsonValue(*pick) : QJsonValue());
    }
    std::vector<double> sigmas;
    for (const auto& s : curve.excessSigmaAdu)
        if (s && *s > 0) sigmas.push_back(*s);
    QJsonObject spark{{"values", points}, {"trigger", trigger}, {"excess", excess}};
    if (excess && !sigmas.empty())
    {
        std::nth_element(sigmas.begin(), sigmas.begin() + qsizetype(sigmas.size() / 2), sigmas.end());
        spark["three_sigma"] = 3 * sigmas[sigmas.size() / 2];
    }
    return spark;
}

// What the event page shows of one Flash Analysis, worked out from the
// analysis page itself and kept under thumbs/ until the page changes (its
// lunar position is filled in later, in the background).
QJsonObject sheetDigest(const Assets& assets, const Clip& clip, const QString& sheet)
{
    const QFileInfo source(QDir(assets.watchRoot).filePath(clip.path + "/" + sheet));
    if (!source.isFile()) return {};
    const QString stem = QFileInfo(sheet).completeBaseName();
    const QString cachePath = QDir(assets.thumbsDir).filePath(clip.name + "__" + stem + ".json");
    const QString imagePath = QDir(assets.thumbsDir).filePath(thumbFileName(clip.name, stem + "_page"));
    const QFileInfo cache(cachePath);
    if (cache.isFile() && cache.lastModified() >= source.lastModified())
    {
        QFile in(cachePath);
        if (in.open(QIODevice::ReadOnly))
        {
            const QJsonObject digest = QJsonDocument::fromJson(in.readAll()).object();
            if (digest.value("version").toInt() == kDigestVersion) return digest;
        }
    }
    QFile file(source.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray html = file.readAll();
    QJsonObject header = scriptJson(html, "data");
    const QJsonArray frames = header.take("frames").toArray();
    const FlashCurveInput input = flashCurveInput(header, frames);
    const QJsonArray stored = header.value("photometry").toObject().value("channels").toArray();
    // A Flash Analysis saved before SeleneWatch stored its results gets them the same way now.
    const FlashCurve curve = stored.isEmpty() ? flashCurve(input, 0) : storedFlashCurve(stored.first().toObject());
    QJsonObject digest{{"version", kDigestVersion}, {"channel", input.frames.empty() ? QString() : flashChannelNames(input).value(0)},
                       {"stored", !stored.isEmpty()},
                       {"trigger_frame", header.value("trigger_frame").toString()},
                       {"x", header.value("x")}, {"y", header.value("y")}, {"width_px", header.value("width_px")}};
    const auto value = [](const std::vector<std::optional<double>>& v, std::optional<size_t> i) {
        return i && *i < v.size() && v[*i] ? QJsonValue(*v[*i]) : QJsonValue();
    };
    if (curve.peak && *curve.peak < input.frames.size())
    {
        digest["peak_frame"] = QString::number(input.frames[*curve.peak].frame);
        digest["peak_excess_adu"] = value(curve.excessAdu, curve.peak);
        digest["peak_sigma_adu"] = value(curve.excessSigmaAdu, curve.peak);
        digest["peak_snr"] = value(curve.excessSnr, curve.peak);
    }
    if (curve.peakTemporalSnr) digest["peak_temporal_snr"] = *curve.peakTemporalSnr;
    if (curve.rangeFirst && *curve.rangeLast < input.frames.size())
    {
        digest["range_frames"] = int(*curve.rangeLast - *curve.rangeFirst + 1);
        digest["range_first_frame"] = QString::number(input.frames[*curve.rangeFirst].frame);
        digest["range_last_frame"] = QString::number(input.frames[*curve.rangeLast].frame);
    }
    if (curve.integratedExcessAdu) digest["integrated_excess_adu"] = *curve.integratedExcessAdu;
    QStringList flags;
    if (curve.rangeApertureAtCeiling.value_or(false)) flags << "aperture hit the code ceiling in the 3σ range";
    else if (curve.anyApertureAtCeiling) flags << "aperture hit the code ceiling in the clip";
    if (curve.anyAnnulusAtCeiling) flags << "annulus pixel at the ceiling";
    if (header.value("edge").toBool()) flags << "aperture or annulus at the image edge";
    if (curve.containsGap) flags << "frame gap in the clip";
    if (header.value("test_data").toBool()) flags << "TEST DATA";
    if (const QString st = header.value("stabilization").toString(); !st.isEmpty() && st != "off")
        flags << "detector stabilization: " + st;
    digest["flags"] = QJsonArray::fromStringList(flags);
    QString reading = neighbourReading(header.value("neighbours").toObject());
    // Feature-135: the search adds up the trigger frame and the two before it.
    if (const auto used = header.value("faint_search").toObject().value("frames_used").toArray(); used.size() > 1 && !reading.isEmpty())
        reading += QString("; the %1 frames before the trigger are part of the faint search's score, so light on them is no second sign")
            .arg(used.size() - 1);
    digest["reading"] = reading;
    const QJsonObject solve = scriptJson(html, "solve_images");
    digest["lunar"] = lunarPositionNote(header, solve);
    if (const auto place = flashPlace(header, solve)) digest["place"] = lunarPlaceText(*place);
    digest["spark"] = sparkOf(curve, input);
    // The Flash Analysis trigger picture, as a display copy for the event page.
    QImage image = QImage::fromData(analysisImage(html));
    if (!image.isNull())
    {
        digest["image_width"] = image.width();
        digest["image_height"] = image.height();
        if (!freshThumbnail(source, QFileInfo(imagePath), kPageMaxBytes))
            writeJpegThumbnail(image, imagePath, kSheetMaxSide, kPageMaxBytes);
    }
    if (QDir().mkpath(assets.thumbsDir))
    {
        QSaveFile out(cachePath);
        if (out.open(QIODevice::WriteOnly))
        {
            out.write(QJsonDocument(digest).toJson(QJsonDocument::Compact));
            out.commit();
        }
    }
    return digest;
}

QString trigContext(const QString& line)
{
    QStringList parts;
    QString threshold = field(line, "sigma");
    if (threshold.isEmpty()) threshold = field(line, "detection_sigma");
    if (!threshold.isEmpty()) parts << "threshold " + QString::number(threshold.toDouble()) + " σ";
    const QString shadow = field(line, "shadow_method");
    if (shadow == "motion")
    {
        QString pass = "Enhanced shadows motion pass";
        const QString motionK = field(line, "motion_k");
        const QString motionPx = field(line, "motion_min_pixels");
        if (!motionK.isEmpty() || !motionPx.isEmpty())
            pass += QString(" (K %1, %2 px)").arg(motionK, motionPx);
        parts << pass;
        // The path is the trigger frame and the two before it.
        const qulonglong frame = field(line, "trigger_frame_index").toULongLong();
        if (const QString speed = field(line, "path_px_s"); !speed.isEmpty() && frame >= 2)
            parts << QString("path over frames %1 → %2 → %3 at %4 px/s").arg(frame - 2).arg(frame - 1).arg(frame)
                .arg(qRound(speed.toDouble()));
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
        if (const QString step = field(line, "shift_step"); !step.isEmpty())
            text += ", moved " + step + " px since the frame before";
        parts << text;
    }
    if (const QString offset = field(line, "sensor_offset"); !offset.isEmpty())
        parts << "sensor offset " + offset + " px";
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
    if (field(trigger, "ground_motion") == "yes") tags << "Moving ground";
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
    case ClipGroup::Faint:
        return "Found only by the search for possible faint flashes. Most of them are noise until a second telescope confirms one.";
    case ClipGroup::Other:
        break;
    }
    return "Anything else, as measured: triggers in one place for longer, or spread out and not along a line, such as seeing or cloud.";
}

QString Assets::fileHref(const QString& watchRelative) const
{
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
    const QString base = clip.path + "/";
    ensureImageThumbnail(assets, clip.name, base + "00_overview.png", kCardStem, kCardMaxSide, kPageMaxBytes);
    for (const char* stem : {"01_baseline", "02_event_peak", "03_diff_annotated"})
        ensureImageThumbnail(assets, clip.name, base + stem + ".png", stem);
    for (const QString& file : clipDir.entryList({"comparison-*.png"}, QDir::Files, QDir::Name))
        ensureImageThumbnail(assets, clip.name, base + file, QFileInfo(file).completeBaseName());
    ensureImageThumbnail(assets, clip.name, base + "04_event_preview.gif", "04_event_preview");
}

QString fileLink(const Assets& assets, const QString& watchRelative, const QString& title)
{
    if (!assets.exists(watchRelative)) return {};
    return "<a href=\"" + h(assets.fileHref(watchRelative)) + "\" target=\"_blank\" rel=\"noopener\">" + h(title) + "</a> ";
}

QString openLink(const Assets& assets, const QString& watchRelative, const QString& action, const QString& title)
{
    if (!assets.exists(watchRelative)) return {};
    if (action == "view" && !watchRelative.endsWith(".ser", Qt::CaseInsensitive)) return {};
    const QString tip = action == "show" ? "Shows the file in Explorer, through SeleneWatch. The browser asks first."
        : action == "view" ? "Opens the SER recording in SeleneWatch's viewer and GIF exporter. The browser asks first."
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
            else ++gallery.uncertain;
            // The filter's "Review" means it could not decide: shown as uncertain.
            clip.info["meteor_result"] = decision.isEmpty() ? "Kept without automatic filtering"
                : decision == "Reject" ? "Kept because the recording could not be removed"
                : (decision == "Review" ? QStringLiteral("Uncertain") : decision) + " · " + reason;
        }
        gallery.clips << std::move(clip);
    }

    // Feature-46: each clip's group from its triggers, then consecutive clips
    // of one event together.
    for (const Clip& clip : gallery.clips)
    {
        gallery.spans.push_back(spanOf(clip));
        gallery.described.push_back(describeClip(gallery.spans.back().triggers, runOf(clip), arcsecPerPixelOf(clip),
            gallery.spans.back().rules, patchesOf(clip, gallery.spans.back()), tracesOf(clip, gallery.spans.back())));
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
    linkFaintFinds(root, gallery);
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
    {
        markTriggerLines(gallery);
        for (Event& event : gallery.events) setFlashViews(event, gallery.clips);
    }
    return gallery;
}

namespace {

QString pagesDirOf(const Assets& assets) { return QDir(assets.watchRoot).filePath("events"); }

QString pageFileName(size_t event) { return QString("event-%1.html").arg(qulonglong(event + 1), 4, 10, QChar('0')); }

const Clip& clipAt(const Gallery& gallery, size_t c) { return gallery.clips[static_cast<qsizetype>(c)]; }

QString overviewHtml(const Assets& assets, const Clip& clip, bool displayCopy)
{
    const QString rel = clip.path + "/00_overview.png";
    if (!assets.exists(rel)) return {};
    const QString full = assets.fileHref(rel);
    const bool hasCopy = displayCopy && QFileInfo(QDir(assets.thumbsDir).filePath(thumbFileName(clip.name, kCardStem))).isFile();
    const QString src = hasCopy ? assets.thumbHref(clip.name, kCardStem) : full;
    return "<a class='overview' href='" + h(full) + "' target='_blank' rel='noopener' title='Open the full overview in a new tab'>"
        "<img loading='lazy' alt='Annotated clip overview' src='" + h(src) + "'></a>";
}

// The animated preview takes the overview's place while it plays.
QString gifSource(const Assets& assets, const Clip& clip)
{
    const QString rel = clip.path + "/04_event_preview.gif";
    if (!assets.exists(rel)) return {};
    return "<span hidden class='gifSrc' data-src='" + h(assets.fileHref(rel)) + "'></span>";
}

constexpr auto kGifButton = "<button class='gifToggle' type='button' aria-pressed='false' "
                            "title='Play the animated preview in place of the overview'>▶ Play GIF</button>";

// faintList: the page with the list of possible faint flashes; empty on that page itself.
QString factsHtml(const Gallery& gallery, const Event& event, const QString& faintList)
{
    QString out = "<p class='facts'>";
    if (event.flashViews.isEmpty() || event.description.group == ClipGroup::Faint) out += badge(event.description.group);
    else if (event.flashViews.contains("moving")) out += "<span class='badge moving'>Moving object</span>";
    out += h(event.description.facts) + "</p>";
    for (const QString& line : event.lines) out += "<p class='facts'>Along one line across the watch: " + h(line) + "</p>";
    if (const QStringList verdicts = verdictLines(gallery.clips, event); !verdicts.isEmpty())
    {
        QStringList escaped;
        for (const QString& line : verdicts) escaped << h(line);
        out += "<p class='verdicts'>" + escaped.join("<br>") + "</p>";
    }
    if (!event.faintIds.isEmpty())
    {
        QStringList links;
        for (const QString& id : event.faintIds)
        {
            QString item = QString(faintList.isEmpty() ? "<a class='indexJump'" : "<a target='_blank' rel='noopener'") + " href='" + h(faintList)
                + "#faint-" + h(id) + "'>" + h(id) + "</a>";
            if (event.heldFaintIds.contains(id)) item += " (already covered by this clip)";
            links << item;
        }
        out += "<p class='facts'>In the list of possible faint flashes: " + links.join(", ") + "</p>";
    }
    return out;
}

QString tagsHtml(const Event& event)
{
    QString out;
    for (const auto& tag : event.tags.mid(1))
    {
        if (!event.flashViews.isEmpty() && tag == "moving track") continue;
        out += "<span class='tag'>" + h(tag) + "</span> ";
    }
    return out.isEmpty() ? out : "<div class='tagline'>" + out + "</div>";
}

QString titleOf(const Clip& clip)
{
    return timeOf(clip).isEmpty() ? clip.name : readableTime(timeOf(clip));
}

// Frames, span, completeness and SER size of one clip.
QStringList recordingFacts(const Assets& assets, const Clip& clip, bool withSplit)
{
    const QString frames = clip.frameCount > 0 ? QString::number(clip.frameCount) + (clip.frameCount == 1 ? " frame" : " frames")
        : QStringLiteral("frames unknown");
    QString span = "duration unknown";
    const QDateTime first = QDateTime::fromString(clip.firstFrameTime, Qt::ISODateWithMs);
    const QDateTime last = QDateTime::fromString(clip.lastFrameTime, Qt::ISODateWithMs);
    if (first.isValid() && last.isValid() && last >= first)
        span = QString::number((last.toMSecsSinceEpoch() - first.toMSecsSinceEpoch()) / 1000.0, 'f', 1) + " s";
    const QString before = clip.info.value("frames_before");
    const QString after = clip.info.value("frames_after");
    QStringList facts;
    if (withSplit && !before.isEmpty() && !after.isEmpty()) span += QString("; %1 before, %2 after").arg(before, after);
    if (clip.frameCount > 0 && !span.startsWith("duration unknown")) facts << frames + " (" + span + ")";
    else facts << frames << span;
    facts << (clip.info.value("complete") == "yes" ? "complete" : "partial");
    const QFileInfo ser(QDir(assets.watchRoot).filePath(clip.path + "/event.ser"));
    if (withSplit && ser.isFile()) facts << "SER " + humanSize(ser.size());
    // Feature-106: the frames stayed in the recording that was played.
    if (const QString left = clip.info.value("video_not_saved"); withSplit && !left.isEmpty())
        facts << QString("no video saved: frames %1 to %2 of %3").arg(field(" " + left, "first_frame"),
            field(" " + left, "last_frame").remove(';'), QFileInfo(clip.info.value("source")).fileName());
    return facts;
}

// The triggers of one clip (or a chosen subset) by trigger frame, in the order
// the frames first appear.
QList<QPair<QString, QList<qsizetype>>> triggersByFrame(const Clip& clip, const QList<qsizetype>& indices)
{
    QList<QPair<QString, QList<qsizetype>>> frames;
    for (const qsizetype i : indices)
    {
        const QString frame = field(" " + clip.triggers[i], "trigger_frame_index");
        auto it = std::find_if(frames.begin(), frames.end(), [&](const auto& f) { return f.first == frame; });
        if (it == frames.end()) frames.append({frame, {i}});
        else it->second << i;
    }
    return frames;
}

QString plural(qsizetype n, const QString& one, const QString& many) { return QString::number(n) + " " + (n == 1 ? one : many); }

QString triggerSummary(const Assets& assets, const Clip& clip)
{
    Q_UNUSED(assets);
    if (clip.triggers.isEmpty()) return {};
    double strongest = 0, bestScore = 0;
    QSet<QString> frames;
    qsizetype automaticCount = 0, manualCount = 0, faintCount = 0;
    for (const QString& t : clip.triggers)
    {
        const QString line = " " + t;
        strongest = std::max(strongest, field(line, "peak_sigma").toDouble());
        bestScore = std::max(bestScore, field(line, isStreak(t) ? "streak_sigma" : "faint_score").toDouble());
        if (isFaint(t)) ++faintCount;
        else
        {
            frames.insert(field(line, "trigger_frame_index"));
            if (field(line, "kind") == "manual") ++manualCount;
            else ++automaticCount;
        }
    }
    QStringList parts;
    const qsizetype liveCount = automaticCount + manualCount;
    if (automaticCount == 1 && manualCount == 0) parts << QStringLiteral("1 detector trigger");
    else if (automaticCount > 1 && manualCount == 0)
        parts << plural(automaticCount, "detector trigger", "detector triggers") + " on " + plural(frames.size(), "frame", "frames");
    else if (liveCount > 0 && automaticCount == 0) parts << plural(manualCount, "manual save", "manual saves");
    else if (liveCount > 0)
        parts << plural(liveCount, "trigger", "triggers") + " on " + plural(frames.size(), "frame", "frames");
    if (strongest > 0) parts << "detector peak " + QString::number(strongest, 'f', 1) + " σ";
    if (faintCount > 0)
    {
        const QString label = liveCount > 0
            ? plural(faintCount, "separate faint find", "separate faint finds")
            : plural(faintCount, "faint find", "faint finds");
        if (std::any_of(clip.triggers.begin(), clip.triggers.end(), isStreak))
            parts << label + (faintCount > 1 ? ", best " : ", ") + QString::number(bestScore, 'f', 1) + " σ in three pictures together";
        else parts << label + (faintCount > 1 ? ", best score " : ", score ") + QString::number(bestScore, 'f', 1);
    }
    return parts.join(" · ");
}

QString quickLinks(const Assets& assets, const Clip& clip)
{
    const QString base = clip.path + "/";
    const QString shown = assets.exists(base + "event.ser") ? base + "event.ser" : base + "event.txt";
    QStringList links;
    for (const QString& link : {openLink(assets, base + "event.ser", "view", "Open in SeleneWatch"),
             openLink(assets, base + "event.ser", "open", "Open SER"), openLink(assets, shown, "show", "Show in folder"),
             fileLink(assets, base + "event.txt", "Clip metadata")})
        if (!link.isEmpty()) links << link.trimmed();
    return links.isEmpty() ? QString() : "<span class='quick'>" + links.join(" · ") + "</span>";
}

QString triggerText(const Clip& clip, qsizetype i)
{
    const QString line = " " + clip.triggers[i];
    QString out;
    if (const auto label = spotTitle(clip.spotLabels.value(i)); !label.isEmpty()) out += "<b class='tag'>" + h(label) + "</b> ";
    if (!clip.spotLabels.value(i).isEmpty() && repeatsAtOnePlace(clip, i)) out += "<b class='tag'>repeats at one place</b> ";
    const QString rawTime = field(line, "trigger_time");
    if (!rawTime.isEmpty())
    {
        const QDateTime parsed = QDateTime::fromString(rawTime, Qt::ISODateWithMs);
        out += h(parsed.isValid() ? readableTime(rawTime) + " UTC" : rawTime);
    }
    if (const auto offset = field(line, "relative_s"); !offset.isEmpty()) out += h(" (+" + offset + " s)");
    if (field(line, "timing_estimated") == "yes") out += " (estimated)";
    if (isStreak(clip.triggers[i]))
    {
        const int together = field(line, "streak_frames_together").toInt();
        return out + " · found by the search for faint meteors · " + h(field(line, "streak_sigma")) + " σ in three pictures together · on "
            + h(field(line, "streak_pictures")) + " pictures" + (together > 1 ? QString(" of %1 frames each").arg(together) : QString()) + " over "
            + QString::number(field(line, "streak_seconds").toDouble(), 'f', 3) + " s · from " + h(field(line, "streak_from")) + " to "
            + h(field(line, "streak_to")) + " at " + QString::number(field(line, "streak_px_s").toDouble(), 'f', 0) + " px/s";
    }
    if (isFaint(clip.triggers[i]))
        return out + " · found by the faint search · score " + h(field(line, "faint_score")) + " · " + h(field(line, "faint_height_adu"))
            + " ADU above a background of " + h(field(line, "faint_background_adu")) + " · " + h(field(line, "faint_width_px"))
            + " px wide at " + h(field(line, "peak")) + (field(line, "faint_frames_summed") == "3" ? " · seen only in the sum of three frames" : "");
    const QString kind = field(line, "kind");
    const QString kindLabel = kind == "automatic" ? QStringLiteral("automatic trigger")
        : kind == "manual" ? QStringLiteral("manual save") : kind;
    out += " · " + h(kindLabel);
    if (const QString fall = field(line, "fall_adu"); !fall.isEmpty())
        out += " · fall " + QString::number(fall.toDouble(), 'f', 1) + " ADU";
    if (const QString share = field(line, "share"); !share.isEmpty())
        out += " · share " + QString::number(share.toDouble() * 100, 'f', 1) + "%";
    if (!field(line, "peak_sigma").isEmpty())
        out += " · " + QString::number(field(line, "peak_sigma").toDouble(), 'f', 1) + " σ · " + h(field(line, "bright_pixel_count"))
            + " px at " + h(field(line, "peak"));
    if (!field(line, "flash_score").isEmpty())
        out += " · score " + QString::number(field(line, "flash_score").toDouble(), 'f', 2) + " · FWHM "
            + h(field(line, "flash_fwhm_px")) + " px";
    for (const QString& tag : artifactLabels(line)) out += " · " + h(tag);
    if (const QString note = clip.spotNotes.value(i); !note.isEmpty()) out += "<br>On one line across the watch: " + h(note) + ".";
    else if (clip.spotLabels.value(i) == "moving_track") out += "<br>Its position and time fit the moving track.";
    // The report's fit can move a flash onto a track; its own check stays.
    if (const QString own = field(line, "spot_label"); !own.isEmpty() && own != clip.spotLabels.value(i))
        out += "<br>Its own spot check: " + h(spotTitle(own)) + ".";
    if (const QString facts = field(line, "spot_facts"); !facts.isEmpty()) out += "<br>" + h(facts);
    if (i < clip.spotLabels.size())
        if (const auto review = flashReviewText(clip, i); !review.isEmpty()) out += "<br><b>" + h(review) + "</b>";
    if (const QString ctx = trigContext(line); !ctx.isEmpty()) out += "<br><span class='ctx'>" + h(ctx) + "</span>";
    return out;
}

QString sparkSvg(const QJsonObject& spark)
{
    const QJsonArray values = spark.value("values").toArray();
    double low = 0, high = 0;
    int count = 0;
    for (const QJsonValue& v : values)
        if (v.isDouble()) { low = std::min(low, v.toDouble()); high = std::max(high, v.toDouble()); ++count; }
    if (count < 3) return {};
    const double threeSigma = spark.value("three_sigma").toDouble();
    if (threeSigma > 0) high = std::max(high, threeSigma);
    const double width = 360, height = 80, range = high - low > 0 ? high - low : 1;
    const auto x = [&](qsizetype i) { return values.size() > 1 ? i * width / double(values.size() - 1) : 0.0; };
    const auto y = [&](double v) { return height - 4 - (v - low) / range * (height - 8); };
    QString line, path;
    for (qsizetype i = 0; i < values.size(); ++i)
    {
        if (!values[i].isDouble()) { if (!line.isEmpty()) { path += "<polyline points='" + line + "'/>"; line.clear(); } continue; }
        line += QString("%1,%2 ").arg(x(i), 0, 'f', 1).arg(y(values[i].toDouble()), 0, 'f', 1);
    }
    if (!line.isEmpty()) path += "<polyline points='" + line + "'/>";
    QString svg = QString("<svg class='spark' viewBox='0 0 %1 %2' preserveAspectRatio='none' role='img' "
                          "aria-label='Light curve in the aperture'><line class='zero' x1='0' x2='%1' y1='%3' y2='%3'/>")
                      .arg(width).arg(height).arg(y(0), 0, 'f', 1);
    if (threeSigma > 0)
        svg += QString("<line class='three' x1='0' x2='%1' y1='%2' y2='%2'/>").arg(width).arg(y(threeSigma), 0, 'f', 1);
    if (const int t = spark.value("trigger").toInt(-1); t >= 0)
        svg += QString("<line class='tmark' x1='%1' x2='%1' y1='0' y2='%2'/>").arg(x(t), 0, 'f', 1).arg(height);
    return svg + path + "</svg>";
}

QString fixed(const QJsonValue& v, int digits) { return v.isDouble() ? QString::number(v.toDouble(), 'f', digits) : QString(); }

QString analysisPanel(const Assets& assets, const Clip& clip, qsizetype trigger)
{
    const QString sheet = QString("flash-%1.html").arg(trigger + 1);
    const QString rel = clip.path + "/" + sheet;
    if (!assets.exists(rel)) return {};
    const QJsonObject d = sheetDigest(assets, clip, sheet);
    const QString href = assets.fileHref(rel);
    QString pics;
    const QString stem = QFileInfo(sheet).completeBaseName() + "_page";
    if (QFileInfo(QDir(assets.thumbsDir).filePath(thumbFileName(clip.name, stem))).isFile())
    {
        const QString src = assets.thumbHref(clip.name, stem);
        pics = "<a class='wsImg' href='" + h(href) + "#trigger' target='_blank' rel='noopener' title='Open Flash Analysis at its "
            "trigger frame'><img loading='lazy' alt='Flash Analysis trigger frame with the aperture and background ring marked' src='"
            + h(src) + "'></a>";
        const double imageWidth = d.value("image_width").toDouble(), imageHeight = d.value("image_height").toDouble();
        const double nativeWidth = d.value("width_px").toDouble();
        if (imageWidth > 0 && nativeWidth > 0)
        {
            // The same picture, enlarged around the aperture by CSS.
            const double scale = imageWidth / nativeWidth, zoom = 3, side = 200;
            const double cx = d.value("x").toDouble() * scale * zoom, cy = d.value("y").toDouble() * scale * zoom;
            pics += QString("<div class='wsZoomWrap'><div class='wsZoom' title='Around the aperture, enlarged 3×' "
                            "style=\"background-image:url('%1');background-size:%2px %3px;background-position:%4px %5px\"></div>"
                            "<div class='k'>Around the aperture, 3×</div></div>")
                        .arg(h(src)).arg(imageWidth * zoom, 0, 'f', 0).arg(imageHeight * zoom, 0, 'f', 0)
                        .arg(side / 2 - cx, 0, 'f', 0).arg(side / 2 - cy, 0, 'f', 0);
        }
    }
    const auto stat = [](const QString& value, const QString& name, const QString& tip) {
        return "<div title='" + h(tip) + "'><strong>" + h(value.isEmpty() ? QStringLiteral("—") : value) + "</strong>" + h(name) + "</div>";
    };
    QString peakExcess = fixed(d.value("peak_excess_adu"), 0);
    if (!peakExcess.isEmpty() && d.value("peak_sigma_adu").isDouble()) peakExcess += " ± " + fixed(d.value("peak_sigma_adu"), 0);
    const int rangeFrames = d.value("range_frames").toInt();
    const QString peakFrame = d.value("peak_frame").toString();
    const QString triggerFrame = d.value("trigger_frame").toString();
    const QString peakLabel = (rangeFrames == 0 && !peakFrame.isEmpty())
        ? QString("Full-clip peak (frame %1)").arg(peakFrame)
        : QStringLiteral("Peak SNR (annulus)");
    const QString peakTip = (rangeFrames == 0 && !peakFrame.isEmpty())
        ? QStringLiteral("No contiguous 3σ range at the trigger frame; this is the highest aperture SNR anywhere in the clip.")
        : QStringLiteral("Highest aperture brightness above baseline divided by the noise of the surrounding background ring (annulus).");
    QString stats = stat(d.value("peak_snr").isDouble() ? fixed(d.value("peak_snr"), 1) + " σ" : QString(), peakLabel, peakTip)
        + stat(peakExcess.isEmpty() ? peakExcess : peakExcess + " ADU", "Peak excess",
            QStringLiteral("Peak brightness inside the aperture above the pre-onset baseline."))
        + stat(rangeFrames ? plural(rangeFrames, "frame", "frames") : QString(), "3σ photometric range",
            QStringLiteral("Consecutive frames at or above 3σ around the trigger, before and after it, without bridging frame gaps."))
        + stat(d.value("integrated_excess_adu").isDouble() ? fixed(d.value("integrated_excess_adu"), 0) + " ADU" : QString(),
            "Integrated 3σ excess",
            QStringLiteral("Sum of excess brightness across the consecutive 3σ range."));
    const QString explain = "<div class='k' style='margin:-4px 0 8px;font-size:.8rem'>Annulus = surrounding background ring. "
        "3σ photometric range = consecutive frames ≥ 3σ around the trigger (no gap bridging).</div>";
    const auto fact = [](const QString& key, const QString& value, const QString& cls = {}) {
        return "<div class='fact'><span class='k'>" + h(key) + "</span><span class='v" + (cls.isEmpty() ? QString() : " " + cls)
            + "'>" + h(value) + "</span></div>";
    };
    const QString support = clip.info.value(QString("flash_support_%1").arg(trigger + 1));
    QString facts = fact("Neighbouring light", neighbourLightText(support), "sup " + support);
    if (const QString reading = d.value("reading").toString(); !reading.isEmpty()) facts += fact("Neighbour frames", reading);
    QStringList flags;
    for (const QJsonValue& f : d.value("flags").toArray()) flags << f.toString();
    facts += fact("Quality flags", flags.isEmpty() ? QStringLiteral("none") : flags.join(" · "), flags.isEmpty() ? QString() : "warn");
    if (const QString lunar = d.value("lunar").toString(); !lunar.isEmpty()) facts += fact("Lunar position", lunar);
    if (rangeFrames)
        facts += fact("3σ range", "frames " + d.value("range_first_frame").toString() + " – " + d.value("range_last_frame").toString());
    else if (!peakFrame.isEmpty())
        facts += fact("Peak frame", peakFrame + " (full-clip peak; no 3σ range at trigger frame "
            + (triggerFrame.isEmpty() ? field(" " + clip.triggers.value(trigger), "trigger_frame_index") : triggerFrame) + ")");
    const QString channel = d.value("channel").toString();
    QString curve;
    if (const QString svg = sparkSvg(d.value("spark").toObject()); !svg.isEmpty())
        curve = "<div class='wsCurve'>" + svg + "<div class='k'>Light curve in the aperture"
            + (channel.isEmpty() || channel == "mono" ? QString() : " (" + h(channel) + " channel)")
            + (d.value("spark").toObject().value("excess").toBool() ? ", above the pre-onset baseline" : ", background removed")
            + ". The orange line marks the trigger frame, the dashed green one 3σ. Open Flash Analysis for every frame.</div></div>";
    QString buttons;
    for (const auto& [anchor, label] : std::initializer_list<std::pair<const char*, const char*>>{
             {"", "Open Flash Analysis"}, {"#evidence", "Flash evidence"}, {"#lightcurve", "Light curve"},
             {"#location", "Lunar position"}, {"#summarySection", "Measured summary"}})
        buttons += "<a class='wsBtn' href=\"" + h(href) + QLatin1String(anchor) + "\" target=\"_blank\" rel=\"noopener\">"
            + QLatin1String(label) + "</a>";
    return "<div class='worksheet'><div class='wsHead'>Flash Analysis " + QString::number(trigger + 1)
        + (channel.isEmpty() || channel == "mono" ? QString() : " · " + h(channel) + " channel") + "</div><div class='wsBody'>"
        + (pics.isEmpty() ? QString() : "<div class='wsPics'>" + pics + "</div>") + "<div class='wsInfo'><div class='wsStats'>"
        + stats + "</div>" + explain + facts + "</div></div>" + curve + "<div class='wsBtns'>" + buttons + "</div></div>";
}

QString faintStripHtml(const Assets& assets, const QString& faintId)
{
    if (faintId.isEmpty()) return {};
    const QString rel = "faint/" + faintId + ".png";
    if (!assets.exists(rel)) return {};
    const QString href = assets.fileHref(rel);
    return "<p class='facts'><a href=\"" + h(href) + "\" target=\"_blank\" rel=\"noopener\" "
        "title='Open the seven-frame strip from the faint search'>7-frame strip (Faint ID " + h(faintId)
        + ")</a></p><a href=\"" + h(href) + "\" target=\"_blank\" rel=\"noopener\">"
        "<img loading='lazy' style='max-width:100%;margin:4px 0 8px;border:1px solid var(--line);border-radius:4px' "
        "alt='Seven frames around faint find " + h(faintId) + "' src=\"" + h(href) + "\"></a>";
}

void writeFrameBlocks(QTextStream& out, const Assets& assets, const Clip& clip,
    const QList<QPair<QString, QList<qsizetype>>>& frames, bool showComparisons)
{
    const QString base = clip.path + "/";
    for (const auto& [frame, members] : frames)
    {
        out << "<div class='frameBlock'><div class='frameThumb'>";
        const QString comparison = base + "comparison-" + frame + ".png";
        if (showComparisons && !frame.isEmpty() && assets.exists(comparison))
            out << "<a href=\"" << h(assets.fileHref(comparison)) << "\" target=\"_blank\" rel=\"noopener\" title=\"Open frame "
                << h(frame) << " full size\"><img loading='lazy' alt='Before, during and after frame " << h(frame)
                << "' src=\"" << h(assets.fileHref(comparison)) << "\"></a>";
        const auto finds = std::count_if(members.begin(), members.end(), [&](qsizetype i) { return isFaint(clip.triggers[i]); });
        QStringList counts;
        if (members.size() > finds) counts << plural(members.size() - finds, "trigger", "triggers");
        if (finds) counts << plural(finds, "faint find", "faint finds");
        out << "<div class='fcap'>Frame " << h(frame.isEmpty() ? QStringLiteral("unknown") : frame) << " · "
            << counts.join(", ") << "</div></div><div class='trigs'>";
        for (const qsizetype i : members)
        {
            const bool faint = isFaint(clip.triggers[i]);
            const bool streak = isStreak(clip.triggers[i]);
            const QString faintId = faint ? findId(clip.triggers[i]) : QString();
            out << "<div class='trig'><div class='tnum'>" << (faint
                    ? (streak ? "Faint meteor " : "Faint find ") + faintId : "Trigger " + QString::number(i + 1))
                << "</div><div class='ttext'>"
                << triggerText(clip, i) << "</div>"
                << (faint && !streak ? faintStripHtml(assets, faintId) : QString())
                << analysisPanel(assets, clip, i) << "</div>";
        }
        out << "</div></div>";
    }
}

// The evidence sections of one clip on its event page.
void writeClipSections(QTextStream& out, const Assets& assets, const Clip& clip, const QString& motion)
{
    const QDir clipDir(QDir(assets.watchRoot).filePath(clip.path));
    const QString base = clip.path + "/";
    if (clip.info.contains("meteor_result"))
        out << "<p class='meteor'><b>Meteor filter:</b> " << h(clip.info.value("meteor_result")) << "</p>";
    QList<qsizetype> liveIndices, faintIndices;
    for (qsizetype i = 0; i < clip.triggers.size(); ++i)
        (isFaint(clip.triggers[i]) ? faintIndices : liveIndices) << i;
    const auto liveFrames = triggersByFrame(clip, liveIndices);
    const auto faintFrames = triggersByFrame(clip, faintIndices);
    const auto hasFrame = [](const QList<QPair<QString, QList<qsizetype>>>& list, const QString& frame) {
        return std::any_of(list.begin(), list.end(), [&](const auto& f) { return f.first == frame; });
    };

    QStringList pictures;
    pictures << thumbItem(assets, clip, "01_baseline", base + "01_baseline.png", "Baseline", "Baseline preview", "Open the baseline frame")
             << thumbItem(assets, clip, "02_event_peak", base + "02_event_peak.png", "Event peak", "Event peak preview",
                    "Open the event peak frame")
             << thumbItem(assets, clip, "03_diff_annotated", base + "03_diff_annotated.png", "Difference", "Difference preview",
                    "Open the annotated difference image");
    QStringList comparisons = clipDir.entryList({"comparison-*.png"}, QDir::Files, QDir::Name);
    std::sort(comparisons.begin(), comparisons.end(), [](const QString& a, const QString& b) {
        return comparisonNumber(a) < comparisonNumber(b);
    });
    for (const QString& file : comparisons)
    {
        const QString frame = comparisonFrame(file);
        if (hasFrame(liveFrames, frame) || hasFrame(faintFrames, frame)) continue;
        pictures << thumbItem(assets, clip, QFileInfo(file).completeBaseName(), base + file, "Frame " + frame,
            "Frame " + frame + " preview", "Open the comparison image for frame " + frame);
    }
    pictures << thumbItem(assets, clip, "04_event_preview", base + "04_event_preview.gif", "Preview", "Event preview thumbnail",
        "Open the animated preview GIF");
    pictures.removeAll(QString());
    if (!pictures.isEmpty())
        out << "<details class='sec' open><summary>Pictures (" << pictures.size() << ")</summary><div class='thumbs'>"
            << pictures.join("") << "</div></details>";

    if (!liveIndices.isEmpty() && !faintIndices.isEmpty())
    {
        // Mixed clip: live triggers stay open; separate faint finds are folded below.
        double strongest = 0;
        for (const qsizetype i : liveIndices) strongest = std::max(strongest, field(" " + clip.triggers[i], "peak_sigma").toDouble());
        QString liveSummary = plural(liveIndices.size(), "trigger", "triggers") + " on " + plural(liveFrames.size(), "frame", "frames");
        if (strongest > 0) liveSummary += " · detector peak " + QString::number(strongest, 'f', 1) + " σ";
        out << "<details class='sec' open><summary>Triggers &amp; evidence · " << h(liveSummary) << "</summary>";
        writeFrameBlocks(out, assets, clip, liveFrames, true);
        out << "</details>";

        QStringList ids;
        for (const qsizetype i : faintIndices) ids << findId(clip.triggers[i]);
        ids.removeAll(QString());
        out << "<details class='sec'><summary>Also found in this clip by the "
            << (isStreak(clip.triggers[faintIndices.front()]) ? "search for faint meteors" : "faint search") << " (" << faintIndices.size() << ")"
            << (ids.isEmpty() ? QString() : ": " + h(ids.join(", "))) << "</summary>";
        QList<QPair<QString, QList<qsizetype>>> faintOnlyFrames;
        for (const auto& entry : faintFrames)
        {
            if (hasFrame(liveFrames, entry.first))
            {
                // Live comparison already rendered above; render faint items without duplicating it.
                writeFrameBlocks(out, assets, clip, {entry}, false);
            }
            else
            {
                faintOnlyFrames.append(entry);
            }
        }
        if (!faintOnlyFrames.isEmpty()) writeFrameBlocks(out, assets, clip, faintOnlyFrames, true);
        out << "</details>";
    }
    else if (!liveIndices.isEmpty())
    {
        out << "<details class='sec' open><summary>Triggers &amp; evidence · " << h(triggerSummary(assets, clip)) << "</summary>";
        writeFrameBlocks(out, assets, clip, liveFrames, true);
        out << "</details>";
    }
    else if (!faintIndices.isEmpty())
    {
        out << "<details class='sec' open><summary>Triggers &amp; evidence · " << h(triggerSummary(assets, clip)) << "</summary>";
        writeFrameBlocks(out, assets, clip, faintFrames, true);
        out << "</details>";
    }
    if (!motion.isEmpty()) out << motion;
    out << "<details class='sec' open><summary>Recording · " << h(recordingFacts(assets, clip, false).join(" · "))
        << "</summary><p class='evsum'>Clip <code>" << h(clip.name) << "</code> · " << h(recordingFacts(assets, clip, true).join(" · "))
        << "</p></details>";
    const QStringList files = clipDir.entryList(QDir::Files, QDir::Name);
    if (!files.isEmpty())
    {
        qint64 total = 0;
        QStringList items;
        for (const QString& file : files)
        {
            const qint64 size = QFileInfo(clipDir.filePath(file)).size();
            total += size;
            // A recording opens through Open SER, not as a browser download.
            const bool recording = file.endsWith(".ser", Qt::CaseInsensitive) || file.endsWith(".avi", Qt::CaseInsensitive);
            items << "<li>" + (recording ? "<code>" + h(file) + "</code>" : fileLink(assets, base + file, file).trimmed()) + " — "
                + humanSize(size) + "</li>";
        }
        out << "<details class='sec files'><summary>All files (" << files.size() << " · " << humanSize(total)
            << ")</summary><ul class='filelist'>" << items.join("") << "</ul></details>";
    }
}

// The fitted motion of an event, when it moved or a trigger is on its track.
QString motionSection(const Gallery& gallery, const Event& event)
{
    QStringList onTrack;
    qsizetype count = 0;
    for (size_t c : event.clips)
    {
        const Clip& clip = clipAt(gallery, c);
        for (qsizetype i = 0; i < clip.triggers.size(); ++i, ++count)
            if (clip.spotLabels.value(i) == "moving_track") onTrack << QString::number(count + 1);
    }
    if (event.description.group != ClipGroup::Moving && onTrack.isEmpty()) return {};
    QString body = "<p>" + h(event.description.facts) + "</p>";
    if (std::any_of(event.clips.begin(), event.clips.end(), [&](size_t c) { return !clipAt(gallery, c).traces.isEmpty(); }))
        body += "<p>Traced: on these frames the light was too faint for the detector. SeleneWatch found it afterwards in the clip's "
            "frames, on the same path.</p>";
    if (event.clips.size() > 1) body += "<p>Across " + QString::number(event.clips.size()) + " clips.</p>";
    if (!onTrack.isEmpty())
        body += "<p>On the fitted track: " + QString(onTrack.size() == 1 ? "trigger " : "triggers ") + onTrack.join(", ") + " of "
            + QString::number(count) + ".</p>";
    return "<details class='sec' open><summary>Motion</summary>" + body + "</details>";
}

// The best Flash Analysis of an event, for its card: the highest peak SNR.
// Where live triggers and faint finds both have analyses, the live triggers'
// give the card's lunar position, and no peak SNR is printed. A manual save has
// no analysis, so a faint find beside it speaks for the card.
struct BestAnalysis
{
    QJsonObject digest;
    int number{0}; // 1-based flash-N.html number
    int count{0};  // number of candidate analyses considered
    bool mixed{false};
};

BestAnalysis bestAnalysis(const Assets& assets, const Gallery& gallery, const Event& event)
{
    struct Sheet
    {
        const Clip& clip;
        QString name;
        int number;
        bool faint;
    };
    std::vector<Sheet> sheets;
    for (size_t c : event.clips)
    {
        const Clip& clip = clipAt(gallery, c);
        for (const QString& name : clipSheetNames(QDir(QDir(assets.watchRoot).filePath(clip.path))))
        {
            const int number = name.section('-', 1).section('.', 0, 0).toInt();
            sheets.push_back({clip, name, number, isFaint(clip.triggers.value(number - 1))});
        }
    }
    const auto faint = std::count_if(sheets.begin(), sheets.end(), [](const Sheet& sheet) { return sheet.faint; });
    BestAnalysis result;
    result.mixed = faint > 0 && faint < std::ssize(sheets);
    for (const Sheet& sheet : sheets)
    {
        if (result.mixed && sheet.faint) continue;
        const QJsonObject d = sheetDigest(assets, sheet.clip, sheet.name);
        ++result.count;
        if (result.digest.isEmpty() || d.value("peak_snr").toDouble(-1e9) > result.digest.value("peak_snr").toDouble(-1e9))
        {
            result.digest = d;
            result.number = sheet.number;
        }
    }
    return result;
}

QString eventLine(const Assets& assets, const Gallery& gallery, const Event& event)
{
    const Clip& first = clipAt(gallery, event.clips.front());
    QStringList parts;
    if (event.clips.size() == 1)
    {
        if (const QString t = triggerSummary(assets, first); !t.isEmpty()) parts << t;
        parts << recordingFacts(assets, first, false);
    }
    else
    {
        const Clip& last = clipAt(gallery, event.clips.back());
        const QString end = last.triggers.isEmpty() ? QString() : field(" " + last.triggers.back(), "trigger_time");
        parts << QString("%1 clips, %2 – %3 UTC").arg(event.clips.size()).arg(shortTime(timeOf(first)), shortTime(end));
    }
    const BestAnalysis best = bestAnalysis(assets, gallery, event);
    if (!best.mixed)
    {
        if (const QJsonValue snr = best.digest.value("peak_snr"); snr.isDouble())
        {
            const int rangeFrames = best.digest.value("range_frames").toInt();
            const QString peakFrame = best.digest.value("peak_frame").toString();
            QString label = rangeFrames > 0 ? QStringLiteral("aperture peak ") : QStringLiteral("full-clip peak ");
            label += QString::number(snr.toDouble(), 'f', 1) + " σ";
            QStringList where;
            if (best.count > 1 && best.number > 0) where << QString("Analysis %1").arg(best.number);
            if (rangeFrames == 0 && !peakFrame.isEmpty()) where << "frame " + peakFrame;
            if (!where.isEmpty()) label += " (" + where.join(", ") + ")";
            parts << label;
        }
    }
    if (const QString place = best.digest.value("place").toString(); !place.isEmpty()) parts << "at " + place;
    return parts.join(" · ");
}

struct GalleryBlock
{
    std::optional<ClipGroup> group;
    std::vector<size_t> shown;
    std::vector<size_t> folded;
};

// One gallery for a lunar flash watch (strong candidates first, sensor-hit
// events folded), or one block per group. Previous and Next follow this order.
std::vector<GalleryBlock> galleryBlocks(const Gallery& gallery)
{
    std::vector<std::optional<ClipGroup>> groups;
    if (gallery.flashReport) groups.push_back(std::nullopt);
    else
        for (ClipGroup group : {ClipGroup::Brief, ClipGroup::Wide, ClipGroup::Other, ClipGroup::Moving, ClipGroup::Faint})
            if (gallery.counts.value(group)) groups.push_back(group);
    std::vector<GalleryBlock> blocks;
    for (const auto& group : groups)
    {
        GalleryBlock block{group, {}, {}};
        for (const SpotRank rank : {SpotRank::Strong, SpotRank::Plain, SpotRank::SensorHit})
            for (size_t e = 0; e < gallery.events.size(); ++e)
            {
                const Event& ev = gallery.events[e];
                if ((group && ev.description.group != *group) || rankOf(gallery.clips, ev.clips) != rank) continue;
                // Neighbouring light to review or a crossing keeps it in view.
                const bool inView = ev.flashViews.contains("high") || ev.flashViews.contains("review")
                    || ev.flashViews.contains("moving");
                if (rank == SpotRank::SensorHit && (group || !inView)) block.folded.push_back(e);
                else block.shown.push_back(e);
            }
        blocks.push_back(std::move(block));
    }
    return blocks;
}

QString eventPageHtml(const Assets& assets, const Gallery& gallery, size_t e, const QString& faintList, const QString& nav,
    const QString& keys)
{
    const Event& event = gallery.events[e];
    const Clip& first = clipAt(gallery, event.clips.front());
    const Clip& shown = clipAt(gallery, event.shown);
    QString html;
    QTextStream out(&html);
    const QString gif = gifSource(assets, shown);
    out << "<!doctype html><html lang='en'><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
        << "<title>" << h(titleOf(first)) << " · event</title><style>" << QString::fromUtf8(reportBaseCss)
        << QString::fromUtf8(reportNightlyCss) << "</style><main class='eventPage'>" << nav << "<div class='evhead'>"
        << overviewHtml(assets, shown, false) << gif << "<div class='info'><div class='row'><h1 class='evtitle'>"
        << h(titleOf(first)) << "</h1>" << (gif.isEmpty() ? "" : kGifButton) << "</div>" << factsHtml(gallery, event, faintList) << tagsHtml(event)
        << "<p class='evline'>" << h(eventLine(assets, gallery, event)) << "</p>"
        << (event.clips.size() == 1 ? quickLinks(assets, first) : QString()) << "</div></div>";
    const QString motion = motionSection(gallery, event);
    if (event.clips.size() == 1)
        writeClipSections(out, assets, first, motion);
    else
    {
        out << motion;
        for (size_t c : event.clips)
        {
            const Clip& clip = clipAt(gallery, c);
            out << "<section class='clipPart'><h2>Clip at " << h(shortTime(timeOf(clip), "HH:mm:ss.zzz")) << " UTC</h2><p class='facts'>"
                << badge(gallery.described[c].group) << h(gallery.described[c].facts) << "</p>" << quickLinks(assets, clip);
            writeClipSections(out, assets, clip, {});
            out << "</section>";
        }
    }
    out << QString::fromUtf8(reportOpenLinksHint) << nav << "</main><script>" << QString::fromUtf8(reportCardJs) << "\n"
        << QString::fromUtf8(reportOpenLinksJs) << "\n" << keys << "</script></html>";
    out.flush();
    return html;
}

} // namespace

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
        const Clip& first = clipAt(gallery, event.clips.front());
        double strongest = 0;
        int pixels = 0;
        qsizetype triggers = 0;
        for (size_t c : event.clips)
        {
            const Clip& clip = clipAt(gallery, c);
            triggers += triggersOf(clip);
            for (const QString& trigger : clip.triggers)
            {
                const QString line = " " + trigger;
                strongest = std::max(strongest, field(line, "peak_sigma").toDouble());
                pixels = std::max(pixels, field(line, "bright_pixel_count").toInt());
            }
        }
        const QString id = idPrefix + QString::number(e);
        const QString time = shortTime(timeOf(first), "HH:mm:ss.zzz");
        const QString tags = (verdictLines(gallery.clips, event) + event.tags.mid(1)).join(" · ");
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

void writeEventCard(QTextStream& out, const Assets& assets, const Gallery& gallery, size_t e, const QString& idPrefix)
{
    const Event& event = gallery.events[e];
    const Clip& first = clipAt(gallery, event.clips.front());
    const Clip& shown = clipAt(gallery, event.shown);
    ensureClipThumbnails(assets, shown);
    const QString gif = gifSource(assets, shown);
    const QString faintList = assets.faintListPath.isEmpty() ? QString()
        : url(QFileInfo(assets.reportPath).absoluteDir().relativeFilePath(assets.faintListPath));
    out << "<article id='" << idPrefix << e << "' data-tags=\"" << h(event.tags.join('|')) << "\"";
    if (!event.flashViews.isEmpty()) out << " data-views='" << event.flashViews.join(' ') << "'";
    out << ">" << overviewHtml(assets, shown, true) << gif << "<div class='info'><div class='row'><h3>" << h(titleOf(first))
        << "</h3>" << (gif.isEmpty() ? "" : kGifButton) << "</div>" << factsHtml(gallery, event, faintList) << tagsHtml(event)
        << "<p class='evline'>" << h(eventLine(assets, gallery, event)) << "</p><div class='cardActions'>";
    if (!assets.reportPath.isEmpty())
    {
        const QString page = QDir(pagesDirOf(assets)).filePath(pageFileName(e));
        out << "<a class='detailsBtn' href=\"" << h(url(QFileInfo(assets.reportPath).absoluteDir().relativeFilePath(page)))
            << "\" target='_blank' rel='noopener' title='All the evidence of this event, in a new tab'>Event details ↗</a>";
    }
    if (event.clips.size() == 1) out << quickLinks(assets, first);
    out << "</div></div></article>";
}

void writeGallery(QTextStream& out, const Assets& assets, const Gallery& gallery,
    const QString& idPrefix, const QString& groupIdPrefix)
{
    // The flash watch has one gallery, so a crossing found in a trigger
    // never appears under a contradictory "Other" group heading.
    for (const GalleryBlock& block : galleryBlocks(gallery))
    {
        if (block.group)
            out << "<div class='groupBlock' id='" << groupIdPrefix << groupName(*block.group) << "'><h3 class='groupTitle'>"
                << badge(*block.group) << " " << gallery.counts.value(*block.group)
                << (gallery.counts.value(*block.group) == 1 ? " event" : " events") << "</h3><p class='hint'>"
                << h(groupMeaning(*block.group)) << "</p>";
        out << "<div class='grid'>";
        for (size_t e : block.shown) writeEventCard(out, assets, gallery, e, idPrefix);
        out << "</div>";
        if (!block.folded.empty())
        {
            out << "<details class='folded'><summary>" << block.folded.size()
                << (block.folded.size() == 1 ? " event looks" : " events look") << " like a sensor hit</summary>"
                << "<p class='hint'>The trigger measurements explain each sensor warning. All recordings are kept.</p><div class='grid'>";
            for (size_t e : block.folded) writeEventCard(out, assets, gallery, e, idPrefix);
            out << "</div></details>";
        }
        if (block.group) out << "</div>";
    }
}

bool writeEventPages(const Assets& assets, const Gallery& gallery, QString& error)
{
    const QDir pages(pagesDirOf(assets));
    if (!QDir().mkpath(pages.absolutePath())) { error = "Could not create " + QDir::toNativeSeparators(pages.absolutePath()); return false; }
    Assets local = assets;
    const auto folderHref = [&](const QString& folder) {
        const QString rel = pages.relativeFilePath(folder);
        return rel.endsWith('/') ? rel : rel + "/";
    };
    local.watchHref = folderHref(assets.watchRoot);
    local.thumbsHref = folderHref(assets.thumbsDir);
    std::vector<size_t> order;
    for (const GalleryBlock& block : galleryBlocks(gallery))
    {
        order.insert(order.end(), block.shown.begin(), block.shown.end());
        order.insert(order.end(), block.folded.begin(), block.folded.end());
    }
    const QString back = url(pages.relativeFilePath(assets.reportPath));
    const QString faintList = assets.faintListPath.isEmpty() ? back : url(pages.relativeFilePath(assets.faintListPath));
    QSet<QString> written;
    for (size_t k = 0; k < order.size(); ++k)
    {
        const QString prev = k > 0 ? pageFileName(order[k - 1]) : QString();
        const QString next = k + 1 < order.size() ? pageFileName(order[k + 1]) : QString();
        const QString nav = "<nav class='evnav'><a href=\"" + h(back) + "\">← " + h(assets.reportName) + "</a>"
            + (prev.isEmpty() ? "<span class='off'>‹ Previous event</span>" : "<a href='" + prev + "'>‹ Previous event</a>")
            + "<span>Event " + QString::number(k + 1) + " of " + QString::number(order.size()) + "</span>"
            + (next.isEmpty() ? "<span class='off'>Next event ›</span>" : "<a href='" + next + "'>Next event ›</a>") + "</nav>";
        const QString keys = "document.addEventListener('keydown',e=>{if(e.altKey||e.ctrlKey||e.metaKey||e.target.closest('input,select,textarea'))return;"
            + (prev.isEmpty() ? QString() : "if(e.key==='ArrowLeft')location.href='" + prev + "';")
            + (next.isEmpty() ? QString() : "if(e.key==='ArrowRight')location.href='" + next + "';") + "});";
        const QString name = pageFileName(order[k]);
        QSaveFile file(pages.filePath(name));
        const QByteArray bytes = eventPageHtml(local, gallery, order[k], faintList, nav, keys).toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        {
            error = "Could not save " + QDir::toNativeSeparators(file.fileName()) + ": " + file.errorString();
            return false;
        }
        written.insert(name);
    }
    // Event pages are derived: a page for an event that no longer exists goes.
    for (const QString& old : pages.entryList({"event-*.html"}, QDir::Files))
        if (!written.contains(old)) QFile::remove(pages.filePath(old));
    return true;
}
} // namespace ReportCards
