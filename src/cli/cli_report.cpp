#include "cli/cli_report.h"

#include "detection/target_defaults.h"
#include "recording/nightly_report_style.h"
#include "recording/report_cards.h"
#include "settings/watch_settings.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>
#include <QtCore/QTextStream>

namespace {

QString csvCell(const QString& text)
{
    QString out = text;
    if (out.contains('"') || out.contains(',') || out.contains('\n') || out.contains('\r'))
    {
        out.replace('"', QStringLiteral("\"\""));
        return '"' + out + '"';
    }
    return out;
}

QString h(const QString& text)
{
    return text.toHtmlEscaped();
}

bool writeTextAtomic(const QString& path, const QByteArray& bytes, QString& error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        error = QString("Could not open %1 for writing: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(bytes) != bytes.size())
    {
        error = QString("Failed writing %1: %2").arg(path, file.errorString());
        file.cancelWriting();
        return false;
    }
    if (!file.commit())
    {
        error = QString("Could not commit %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

constexpr int kCheckpointVersion = 2;

QJsonObject candidateToJson(const CliCandidateRecord& c)
{
    return QJsonObject{
        {QStringLiteral("recording_path"), c.recordingPath},
        {QStringLiteral("relative_path"), c.relativePath},
        {QStringLiteral("onset_frame_index"), static_cast<qint64>(c.onsetFrameIndex)},
        {QStringLiteral("trigger_frame_index"), static_cast<qint64>(c.triggerFrameIndex)},
        {QStringLiteral("time_utc"), c.timeUtc},
        {QStringLiteral("relative_s"), c.relativeSeconds},
        {QStringLiteral("timing_estimated"), c.timingEstimated},
        {QStringLiteral("change_kind"), c.changeKind},
        {QStringLiteral("pixels"), c.pixels},
        {QStringLiteral("peak_sigma"), c.peakSigma},
        {QStringLiteral("shadow_method"), c.shadowMethod},
        {QStringLiteral("flash_method"), c.flashMethod},
        {QStringLiteral("flash_score"), c.flashWidth ? QJsonValue(c.flashScore) : QJsonValue::Null},
        {QStringLiteral("flash_fwhm_px"), c.flashWidth ? QJsonValue(c.flashWidth) : QJsonValue::Null},
        {QStringLiteral("noise_floor_adu"), c.noiseFloorAdu},
        {QStringLiteral("peak_x"), c.peakX},
        {QStringLiteral("peak_y"), c.peakY},
        {QStringLiteral("box_x"), c.boxX},
        {QStringLiteral("box_y"), c.boxY},
        {QStringLiteral("box_width"), c.boxWidth},
        {QStringLiteral("box_height"), c.boxHeight},
        {QStringLiteral("share"), c.share},
        {QStringLiteral("fresh_reference"), c.freshReference},
        {QStringLiteral("limb_motion"), c.limbMotion},
        {QStringLiteral("ground_motion"), c.groundMotion},
        {QStringLiteral("limb_unchecked"), c.limbUnchecked},
        {QStringLiteral("patch_search_limited"), c.patchSearchLimited},
    };
}

CliCandidateRecord candidateFromJson(const QJsonObject& obj)
{
    CliCandidateRecord c;
    c.recordingPath = obj.value(QStringLiteral("recording_path")).toString();
    c.relativePath = obj.value(QStringLiteral("relative_path")).toString();
    c.onsetFrameIndex = static_cast<uint64_t>(obj.value(QStringLiteral("onset_frame_index")).toInteger(0));
    c.triggerFrameIndex = static_cast<uint64_t>(obj.value(QStringLiteral("trigger_frame_index")).toInteger(0));
    c.timeUtc = obj.value(QStringLiteral("time_utc")).toString();
    c.relativeSeconds = obj.value(QStringLiteral("relative_s")).toString();
    c.timingEstimated = obj.value(QStringLiteral("timing_estimated")).toBool();
    c.changeKind = obj.value(QStringLiteral("change_kind")).toString();
    c.pixels = obj.value(QStringLiteral("pixels")).toInt(0);
    c.shadowMethod = obj.value("shadow_method").toString();
    c.flashMethod = obj.value("flash_method").toString();
    c.flashScore = obj.value("flash_score").toDouble();
    c.flashWidth = obj.value("flash_fwhm_px").toInt();
    c.peakSigma = obj.value(QStringLiteral("peak_sigma")).toDouble(0.0);
    c.noiseFloorAdu = obj.value(QStringLiteral("noise_floor_adu")).toDouble(0.0);
    c.peakX = obj.value(QStringLiteral("peak_x")).toInt(0);
    c.peakY = obj.value(QStringLiteral("peak_y")).toInt(0);
    c.boxX = obj.value(QStringLiteral("box_x")).toInt(0);
    c.boxY = obj.value(QStringLiteral("box_y")).toInt(0);
    c.boxWidth = obj.value(QStringLiteral("box_width")).toInt(0);
    c.boxHeight = obj.value(QStringLiteral("box_height")).toInt(0);
    c.share = obj.value(QStringLiteral("share")).toDouble(0.0);
    c.freshReference = obj.value(QStringLiteral("fresh_reference")).toBool();
    c.limbMotion = obj.value(QStringLiteral("limb_motion")).toBool();
    c.groundMotion = obj.value(QStringLiteral("ground_motion")).toBool();
    c.limbUnchecked = obj.value(QStringLiteral("limb_unchecked")).toBool();
    c.patchSearchLimited = obj.value(QStringLiteral("patch_search_limited")).toBool();
    return c;
}

QJsonArray noiseLevelsToJson(const std::vector<NoiseLevel>& levels)
{
    QJsonArray json;
    for (const NoiseLevel& level : levels)
        json.append(QJsonObject{{QStringLiteral("pixels"), level.pixels}, {QStringLiteral("k"), level.sigma}});
    return json;
}

std::vector<NoiseLevel> noiseLevelsFromJson(const QJsonArray& json)
{
    std::vector<NoiseLevel> levels;
    for (const QJsonValue& level : json)
        levels.push_back({level[QStringLiteral("pixels")].toInt(), level[QStringLiteral("k")].toDouble()});
    return levels;
}

// The noise level for each patch size, with the K that stays just above it.
QString noiseLevelsHtml(const std::vector<NoiseLevel>& levels, int usedMinPixels)
{
    QString html;
    QTextStream out(&html);
    out << "<div class='tableScroll'><table class='data'><thead><tr><th>Patch (px)</th><th>Noise reaches K</th>"
        << "<th>K just above it</th></tr></thead><tbody>";
    for (const NoiseLevel& level : levels)
        out << "<tr><td>" << level.pixels << (level.pixels == usedMinPixels ? " (used)" : "") << "</td><td>"
            << QString::number(level.sigma, 'f', 1) << "</td><td>"
            << QString::number(suggestSigma(levels, level.pixels)->sigma, 'f', 1) << "</td></tr>";
    out << "</tbody></table></div>";
    return html;
}

QJsonObject calibrationToJson(const CliSharedCalibration& calibration)
{
    QJsonObject json{
        {QStringLiteral("reference_path"), calibration.referencePath},
        {QStringLiteral("note"), calibration.measurement.note},
        {QStringLiteral("noise_levels"), noiseLevelsToJson(calibration.measurement.levels)},
    };
    if (const auto& chosen = calibration.measurement.suggestion)
    {
        json.insert(QStringLiteral("chosen_k"), chosen->sigma);
        json.insert(QStringLiteral("chosen_min_pixels"), chosen->minPixels);
        json.insert(QStringLiteral("noise_k"), chosen->noiseSigma);
    }
    writeBatchFileIdentity(json, calibration.identity);
    return json;
}

CliSharedCalibration calibrationFromJson(const QJsonObject& json)
{
    CliSharedCalibration calibration;
    calibration.referencePath = json.value(QStringLiteral("reference_path")).toString();
    calibration.identity = readBatchFileIdentity(json);
    if (json.contains(QStringLiteral("chosen_k")))
        calibration.measurement.suggestion = NoiseSuggestion{json.value(QStringLiteral("chosen_k")).toDouble(),
            json.value(QStringLiteral("chosen_min_pixels")).toInt(), json.value(QStringLiteral("noise_k")).toDouble()};
    calibration.measurement.note = json.value(QStringLiteral("note")).toString();
    calibration.measurement.levels = noiseLevelsFromJson(json.value(QStringLiteral("noise_levels")).toArray());
    return calibration;
}

QJsonObject recordingToJson(const CliRecordingResult& r)
{
    QJsonArray candidates;
    for (const auto& c : r.candidates) candidates.append(candidateToJson(c));

    QJsonObject json{
        {QStringLiteral("input_path"), r.inputPath},
        {QStringLiteral("relative_path"), r.relativePath},
        {QStringLiteral("status"), r.status},
        {QStringLiteral("watch"), r.watch},
        {QStringLiteral("scan_only"), r.scanOnly},
        {QStringLiteral("frames_total"), r.framesTotal},
        {QStringLiteral("frames_processed"), static_cast<qint64>(r.framesProcessed)},
        {QStringLiteral("limited_frames"), static_cast<qint64>(r.limitedFrames)},
        {"skipped_shadow_frames", static_cast<qint64>(r.skippedShadowFrames)},
        {"limited_flash_frames", static_cast<qint64>(r.limitedFlashFrames)},
        {"unsupported_flash_frames", static_cast<qint64>(r.unsupportedFlashFrames)},
        {QStringLiteral("duration_seconds"), r.durationSeconds},
        {QStringLiteral("width"), r.width},
        {QStringLiteral("height"), r.height},
        {QStringLiteral("pixel_format"), r.pixelFormat},
        {QStringLiteral("significant_bits"), r.significantBits},
        {QStringLiteral("used_k"), r.usedK},
        {QStringLiteral("used_min_pixels"), r.usedMinPixels},
        {QStringLiteral("tuned_min_pixels"), r.tunedMinPixels},
        {QStringLiteral("auto_tuned"), r.autoTuned},
        {QStringLiteral("used_fallback_k"), r.usedFallbackK},
        {QStringLiteral("reused_k"), r.reusedK},
        {QStringLiteral("auto_tune_note"), r.autoTuneNote},
        {QStringLiteral("noise_levels"), noiseLevelsToJson(r.noiseLevels)},
        {QStringLiteral("candidate_count"), r.candidateCount},
        {QStringLiteral("clips_saved"), r.clipsSaved},
        {QStringLiteral("clips_not_saved"), r.clipsNotSaved},
        {QStringLiteral("faint_count"), r.faintCount},
        {QStringLiteral("faint_note"), r.faintNote},
        {QStringLiteral("watch_folder"), r.watchFolder},
        {QStringLiteral("report_path"), r.reportPath},
        {QStringLiteral("error"), r.error},
        {QStringLiteral("elapsed_seconds"), r.elapsedSeconds},
        {QStringLiteral("candidates"), candidates},
    };
    writeBatchFileIdentity(json, r.identity);
    return json;
}

CliRecordingResult recordingFromJson(const QJsonObject& obj)
{
    CliRecordingResult r;
    r.inputPath = obj.value(QStringLiteral("input_path")).toString();
    r.relativePath = obj.value(QStringLiteral("relative_path")).toString();
    r.identity = readBatchFileIdentity(obj);
    r.status = obj.value(QStringLiteral("status")).toString();
    r.watch = obj.value(QStringLiteral("watch")).toString();
    r.scanOnly = obj.value(QStringLiteral("scan_only")).toBool(false);
    r.framesTotal = obj.value(QStringLiteral("frames_total")).toInt(0);
    r.framesProcessed = static_cast<uint64_t>(obj.value(QStringLiteral("frames_processed")).toInteger(0));
    r.skippedShadowFrames = obj.value("skipped_shadow_frames").toInteger();
    r.limitedFlashFrames = obj.value("limited_flash_frames").toInteger();
    r.unsupportedFlashFrames = obj.value("unsupported_flash_frames").toInteger();
    r.limitedFrames = static_cast<uint64_t>(obj.value(QStringLiteral("limited_frames")).toInteger(0));
    r.durationSeconds = obj.value(QStringLiteral("duration_seconds")).toDouble(0.0);
    r.width = obj.value(QStringLiteral("width")).toInt(0);
    r.height = obj.value(QStringLiteral("height")).toInt(0);
    r.pixelFormat = obj.value(QStringLiteral("pixel_format")).toString();
    r.significantBits = obj.value(QStringLiteral("significant_bits")).toInt(0);
    r.usedK = obj.value(QStringLiteral("used_k")).toDouble(0.0);
    r.usedMinPixels = obj.value(QStringLiteral("used_min_pixels")).toInt(0);
    r.tunedMinPixels = obj.value(QStringLiteral("tuned_min_pixels")).toInt(0);
    r.autoTuned = obj.value(QStringLiteral("auto_tuned")).toBool(false);
    r.usedFallbackK = obj.value(QStringLiteral("used_fallback_k")).toBool(false);
    r.reusedK = obj.value(QStringLiteral("reused_k")).toBool(false);
    r.autoTuneNote = obj.value(QStringLiteral("auto_tune_note")).toString();
    r.noiseLevels = noiseLevelsFromJson(obj.value(QStringLiteral("noise_levels")).toArray());
    r.candidateCount = obj.value(QStringLiteral("candidate_count")).toInt(0);
    r.clipsSaved = obj.value(QStringLiteral("clips_saved")).toInt(0);
    r.clipsNotSaved = obj.value(QStringLiteral("clips_not_saved")).toInt(0);
    r.faintCount = obj.value(QStringLiteral("faint_count")).toInt(0);
    r.faintNote = obj.value(QStringLiteral("faint_note")).toString();
    r.watchFolder = obj.value(QStringLiteral("watch_folder")).toString();
    r.reportPath = obj.value(QStringLiteral("report_path")).toString();
    r.error = obj.value(QStringLiteral("error")).toString();
    r.elapsedSeconds = obj.value(QStringLiteral("elapsed_seconds")).toDouble(0.0);
    for (const QJsonValue& v : obj.value(QStringLiteral("candidates")).toArray())
        if (v.isObject()) r.candidates.push_back(candidateFromJson(v.toObject()));
    return r;
}

QString buildSummaryCsv(const CliBatchReport& report)
{
    QString text;
    QTextStream out(&text);
    out << "relative_path,input_path,status,watch,scan_only,frames_total,frames_processed,duration_seconds,"
           "width,height,pixel_format,bits,used_k,auto_tuned,candidate_count,clips_saved,clips_not_saved,"
           "watch_folder,report_path,auto_tune_note,error,elapsed_seconds,limited_frames,limited_flash_frames,unsupported_flash_frames,skipped_shadow_frames,possible_faint_flashes,"
           "used_min_pixels,noise_k\n";
    for (const CliRecordingResult& r : report.results)
    {
        const auto noise = suggestSigma(r.noiseLevels, r.usedMinPixels);
        const QStringList cols{
            r.relativePath,
            r.inputPath,
            r.status,
            r.watch,
            r.scanOnly ? QStringLiteral("yes") : QStringLiteral("no"),
            QString::number(r.framesTotal),
            QString::number(r.framesProcessed),
            QString::number(r.durationSeconds, 'f', 3),
            QString::number(r.width),
            QString::number(r.height),
            r.pixelFormat,
            QString::number(r.significantBits),
            r.usedK > 0.0 ? QString::number(r.usedK, 'g', 6) : QString(),
            r.autoTuned ? QStringLiteral("yes") : QStringLiteral("no"),
            QString::number(r.candidateCount),
            QString::number(r.clipsSaved),
            QString::number(r.clipsNotSaved),
            r.watchFolder,
            r.reportPath,
            r.autoTuneNote,
            r.error,
            QString::number(r.elapsedSeconds, 'f', 3),
            QString::number(r.limitedFrames),
            QString::number(r.limitedFlashFrames),
            QString::number(r.unsupportedFlashFrames),
            QString::number(r.skippedShadowFrames),
            report.faintSearch ? QString::number(r.faintCount) : QString(),
            r.usedMinPixels > 0 ? QString::number(r.usedMinPixels) : QString(),
            noise ? QString::number(noise->noiseSigma, 'f', 2) : QString(),
        };
        for (qsizetype i = 0; i < cols.size(); ++i)
        {
            if (i > 0) out << ',';
            out << csvCell(cols[i]);
        }
        out << '\n';
    }
    return text;
}

QString buildCandidatesCsv(const CliBatchReport& report)
{
    QString text;
    QTextStream out(&text);
    out << "relative_path,recording_path,onset_frame_index,trigger_frame_index,time_utc,change_kind,"
           "pixels,peak_sigma,noise_floor_adu,peak_x,peak_y,box_x,box_y,box_width,box_height,share,fresh_reference,limb_motion,relative_s,timing_estimated,limb_unchecked,patch_search_limited,flash_method,flash_score,flash_fwhm_px,shadow_method,ground_motion\n";
    for (const CliRecordingResult& r : report.results)
    {
        for (const CliCandidateRecord& c : r.candidates)
        {
            const QStringList cols{
                c.relativePath,
                c.recordingPath,
                QString::number(c.onsetFrameIndex),
                QString::number(c.triggerFrameIndex),
                c.timeUtc,
                c.changeKind,
                QString::number(c.pixels),
                QString::number(c.peakSigma, 'f', 3),
                QString::number(c.noiseFloorAdu, 'f', 3),
                QString::number(c.peakX),
                QString::number(c.peakY),
                QString::number(c.boxX),
                QString::number(c.boxY),
                QString::number(c.boxWidth),
                QString::number(c.boxHeight),
                QString::number(c.share, 'f', 6),
                c.freshReference ? "yes" : "no",
                c.limbMotion ? "yes" : "no",
                c.relativeSeconds,
                c.timingEstimated ? "yes" : "no",
                c.limbUnchecked ? "yes" : "no",
                c.patchSearchLimited ? "yes" : "no",
                c.flashMethod,
                c.flashWidth ? QString::number(c.flashScore, 'g', 17) : QString(),
                c.flashWidth ? QString::number(c.flashWidth) : QString(),
                c.shadowMethod,
                c.groundMotion ? "yes" : "no",
            };
            for (qsizetype i = 0; i < cols.size(); ++i)
            {
                if (i > 0) out << ',';
                out << csvCell(cols[i]);
            }
            out << '\n';
        }
    }
    return text;
}

QString statusBadgeHtml(const QString& status)
{
    if (status == QStringLiteral("ok"))
        return QStringLiteral("<span class='pill ok'>ok</span>");
    if (status == QStringLiteral("skipped"))
        return QStringLiteral("<span class='pill skipped'>skipped</span>");
    return QStringLiteral("<span class='pill err'>error</span>");
}

QString usedKText(const CliRecordingResult& result)
{
    if (result.usedK <= 0) return QStringLiteral("&mdash;");
    return QString::number(result.usedK, 'g', 6) + (result.reusedK ? QStringLiteral(" (reused)")
        : result.usedFallbackK ? QStringLiteral(" (as set; the noise could not be measured)")
        : result.autoTuned ? QStringLiteral(" (auto)") : QString());
}

QString usedPatchText(const CliRecordingResult& result)
{
    if (result.usedMinPixels <= 0) return QStringLiteral("&mdash;");
    return QString("%1 px%2").arg(result.usedMinPixels)
        .arg(result.tunedMinPixels <= 0 ? "" : result.reusedK ? " (reused)" : " (auto)");
}

constexpr auto batchCss = R"CSS(
.tableScroll{overflow:auto}table.data{width:100%;border-collapse:collapse;font-size:.86rem;background:var(--panel);border:1px solid var(--line)}
table.data th,table.data td{padding:8px 10px;text-align:left;border-bottom:1px solid var(--line);vertical-align:top}
table.data th{background:#14202b;color:var(--muted);font-weight:600;white-space:nowrap}
table.data td.num,table.data th.num{text-align:right;font-variant-numeric:tabular-nums}
.pill{display:inline-block;padding:2px 8px;border-radius:4px;font-size:.78rem;font-weight:700;color:#0b1218;white-space:nowrap}
.pill.ok{background:#86e0c4}.pill.err{background:#f78c6b}.pill.skipped{background:#8fb3c4}
.mono{font-family:Consolas,ui-monospace,monospace;font-size:.82rem}details.tuneDetails{margin-top:4px;font-size:.82rem;color:var(--muted)}
.recLinks{display:flex;gap:10px;flex-wrap:wrap;margin:8px 0;font-size:.84rem}
.recording{border-top:1px solid var(--line);padding:22px 0 26px}
.recording h3 .pill{margin-left:6px}
.recording h4{margin:20px 0 6px;font:normal 1.3rem Georgia,serif}
.recording .kv{max-width:860px;margin:10px 0}
details.tuneDetails{margin:8px 0 4px}
)CSS";

void startReport(QTextStream& out, const QString& title)
{
    out << "<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
        << "<meta name='viewport' content='width=device-width,initial-scale=1'><title>" << h(title)
        << "</title><style>" << reportBaseCss << reportNightlyCss << batchCss << "</style></head><body><main>\n";
}

QString recordingPage(const CliRecordingResult& result)
{
    const auto key = result.identity.canonicalKey.isEmpty() ? result.inputPath : result.identity.canonicalKey;
    const auto id = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex();
    return "recording-reports/" + QString::fromLatin1(id) + ".html";
}

constexpr auto candidateTable = "<div class='tableScroll'><table class='data'><thead><tr>"
    "<th>Recording</th><th class='num'>Frame</th><th>Time (UTC)</th><th>Kind</th>"
    "<th class='num'>Pixels</th><th class='num'>Peak &sigma;</th><th>Peak (x, y)</th><th>Box (x, y, w&times;h)</th><th>Flags</th>"
    "</tr></thead><tbody>\n";

void writeCandidateRows(QTextStream& out, const CliRecordingResult& result)
{
    for (const CliCandidateRecord& c : result.candidates)
    {
        QStringList flags;
        if (c.shadowMethod == "motion") flags << "Enhanced shadow (motion)";
        if (!c.flashMethod.isEmpty()) flags << c.flashMethod;
        if (c.flashWidth) flags << QString("score %1, FWHM %2 px").arg(c.flashScore, 0, 'f', 2).arg(c.flashWidth);
        if (c.freshReference) flags << "Newly exposed strip";
        if (c.limbMotion) flags << "Limb motion";
        if (c.groundMotion) flags << "Moving ground";
        if (c.limbUnchecked) flags << "Limb unchecked";
        if (c.patchSearchLimited) flags << "Limited patch search";
        out << "<tr><td class='mono'>" << h(c.relativePath) << "</td>"
            << "<td class='num'>" << c.triggerFrameIndex << "</td>"
            << "<td class='mono'>" << h(c.timeUtc)
            << (c.relativeSeconds.isEmpty() ? QString() : h(" (+" + c.relativeSeconds + " s)"))
            << (c.timingEstimated ? " (estimated)" : "") << "</td>"
            << "<td>" << h(c.changeKind) << "</td>"
            << "<td class='num'>" << c.pixels << "</td>"
            << "<td class='num'>" << QString::number(c.peakSigma, 'f', 1) << "</td>"
            << "<td class='mono'>(" << c.peakX << ", " << c.peakY << ")</td>"
            << "<td class='mono'>(" << c.boxX << ", " << c.boxY << ", " << c.boxWidth << "&times;" << c.boxHeight << ")</td>"
            << "<td>" << h(flags.join(" · ")) << "</td></tr>\n";
    }
}

QString openRecordingLabel(const QString& inputPath)
{
    return QFileInfo(inputPath).suffix().compare(QStringLiteral("avi"), Qt::CaseInsensitive) == 0
        ? QStringLiteral("Open AVI")
        : QStringLiteral("Open SER");
}

QString recordingActionLinksHtml(const QString& inputPath, const QString& batchSummaryHref)
{
    if (inputPath.isEmpty()) return {};
    const bool ser = QFileInfo(inputPath).suffix().compare(QStringLiteral("ser"), Qt::CaseInsensitive) == 0;
    return (ser ? reportBatchOpenLinkHtml(inputPath, batchSummaryHref, QStringLiteral("view"), QStringLiteral("Open in SeleneWatch")) : QString())
        + reportBatchOpenLinkHtml(inputPath, batchSummaryHref, QStringLiteral("open"), openRecordingLabel(inputPath))
        + reportBatchOpenLinkHtml(inputPath, batchSummaryHref, QStringLiteral("show"), QStringLiteral("Show in folder"));
}

// What the faint search of this watch looks for.
QString faintTitle(const CliBatchReport& report)
{
    return report.watch == Watch::Sky ? QStringLiteral("Possible faint meteors") : QStringLiteral("Possible faint flashes");
}

// Feature-105: the finds of the faint search, linked to their list in the evidence report.
QString faintRowHtml(const CliBatchReport& report, const CliRecordingResult& result, const QString& base)
{
    if (!report.faintSearch || !result.framesProcessed) return {};
    QString row = "<tr><th>" + faintTitle(report) + "</th><td>" + QString::number(result.faintCount);
    if (!result.reportPath.isEmpty())
        row += " &middot; <a href=\"" + reportUrlEncode(base + result.reportPath)
            + (report.watch == Watch::Sky ? "#faint-meteors" : "#faint") + "\" target=\"_blank\" rel=\"noopener\">Show the list</a>";
    if (!result.faintNote.isEmpty()) row += "<br><span class='warn'>" + h(result.faintNote) + "</span>";
    return row + "</td></tr>";
}

QString buildRecordingReportHtml(const CliBatchReport& report, const CliRecordingResult& result)
{
    QString html;
    QTextStream out(&html);
    startReport(out, result.relativePath + " — SeleneWatch");
    out << "<header><div class='brand'>SELENEWATCH</div><h1>Recording results</h1><p>"
        << h(result.relativePath) << " &middot; " << h(QString::fromLatin1(watchName(report.watch))) << "</p></header>"
        << "<nav>" << reportFileLinkHtml(QStringLiteral("../batch_report.html"), QStringLiteral("Back to batch report"))
        << recordingActionLinksHtml(result.inputPath, QStringLiteral("../batch_summary.json"));
    if (!result.reportPath.isEmpty()) out << reportFileLinkHtml("../" + result.reportPath, "Open evidence report");
    out << "</nav><section><h2>Recording</h2><table class='kv'>"
        << "<tr><th>Source</th><td>" << h(QDir::toNativeSeparators(result.inputPath)) << "</td></tr>"
        << "<tr><th>Result</th><td>" << statusBadgeHtml(result.status) << "</td></tr>"
        << "<tr><th>Format</th><td>" << h(result.pixelFormat.isEmpty() ? QStringLiteral("Unavailable") : result.pixelFormat)
        << (result.significantBits ? QString(" · %1 bits · %2 × %3").arg(result.significantBits).arg(result.width).arg(result.height) : QString()) << "</td></tr>"
        << "<tr><th>Span</th><td>" << QString::number(result.durationSeconds, 'f', 2) << " s</td></tr>"
        << "<tr><th>Frames processed</th><td>" << result.framesProcessed << " / " << result.framesTotal << "</td></tr>"
        << "<tr><th>Shadow motion skipped (frames)</th><td>" << result.skippedShadowFrames << "</td></tr>"
        << "<tr><th>Limited flash fits / unsupported frames</th><td>" << result.limitedFlashFrames << " / " << result.unsupportedFlashFrames << "</td></tr>"
        << "<tr><th>Frames with limited patch search</th><td>" << result.limitedFrames << "</td></tr>"
        << "<tr><th>K</th><td>" << usedKText(result) << "</td></tr>"
        << "<tr><th>Minimum patch</th><td>" << usedPatchText(result) << "</td></tr>"
        << "<tr><th>Clips saved</th><td>" << result.clipsSaved << "</td></tr>" << faintRowHtml(report, result, "../") << "</table>"
        << reportBatchOpenLinksHint;
    if (!result.autoTuneNote.isEmpty()) out << "<p>" << h(result.autoTuneNote) << "</p>";
    if (!result.error.isEmpty()) out << "<p class='warn'>" << h(result.error) << "</p>";
    out << "</section>";
    if (!result.noiseLevels.empty())
        out << "<section><h2>Noise level</h2>" << noiseLevelsHtml(result.noiseLevels, result.usedMinPixels) << "</section>";
    out << "<footer>" << h(report.software) << "</footer></main><script>" << reportOpenLinksJs << "</script></body></html>\n";
    return html;
}

QString buildBatchReportHtml(const CliBatchReport& report, const QDir& outputDir)
{
    int okCount = 0;
    int withCandidates = 0;
    int errorCount = 0;
    int totalCandidates = 0;
    int totalClips = 0;
    int totalFaint = 0;
    double scannedSeconds = 0;
    for (const CliRecordingResult& r : report.results)
    {
        if (r.status == QStringLiteral("ok"))
        {
            ++okCount;
            if (r.framesProcessed) scannedSeconds += r.durationSeconds;
        }
        else if (r.status == QStringLiteral("error")) ++errorCount;
        if (r.candidateCount > 0) ++withCandidates;
        totalCandidates += r.candidateCount;
        totalClips += r.clipsSaved;
        totalFaint += r.faintCount;
    }

    QString html;
    QTextStream out(&html);
    startReport(out, QStringLiteral("SeleneWatch Batch Report"));

    out << "<header><div class='brand'>SELENEWATCH CLI</div>"
        << "<h1>Offline Batch Report</h1>"
        << "<p>Generated " << h(report.createdUtc) << " &middot; Watch: <b>" << h(QString::fromLatin1(watchName(report.watch)))
        << "</b> &middot; Mode: <b>" << (report.command == QStringLiteral("tune") ? "Auto-tune only"
            : report.scanOnly ? "Scan only (no clips written)"
            : report.capture.recordingClipVideo ? "Full evidence export" : "Full evidence export, without clip videos")
        << "</b></p></header>\n";

    if (report.interrupted)
        out << "<p class='warn'>Stopped between recordings. " << report.selectedRecordings << " recording(s) were selected. "
            << "Resume the batch with the same settings to continue.</p>\n";

    out << "<div class='stats'>"
        << "<div>Recordings<strong>" << report.results.size() << "</strong></div>"
        << "<div>Completed<strong>" << okCount << "</strong></div>"
        << "<div>Footage scanned<strong>" << QString::number(scannedSeconds / 60.0, 'f', 2) << " min</strong></div>"
        << "<div>With candidates<strong>" << withCandidates << "</strong></div>"
        << "<div>Total candidates<strong>" << totalCandidates << "</strong></div>"
        << "<div>Clips saved<strong>" << totalClips << "</strong></div>"
        << (report.faintSearch ? QString("<div>%1<strong>%2</strong></div>").arg(faintTitle(report)).arg(totalFaint) : QString())
        << "<div>Errors<strong>" << errorCount << "</strong></div>"
        << "</div>\n";

    out << "<section><h2>Effective Settings</h2><div class='configGrid'><div class='configCard'><h3>Detection</h3><table class='kv'>"
        << "<tr><th>Source</th><td>" << h(report.settingsSource) << "</td></tr>"
        << "<tr><th>Base K</th><td>" << QString::number(report.detection.sigma, 'g', 6) << "</td></tr>"
        << "<tr><th>Patch pixels</th><td>" << report.detection.minPixels << " &ndash; " << report.detection.patchMaxPixels() << " px</td></tr>"
        << "<tr><th>Max box / patch</th><td>" << QString::number(report.detection.patchMaxBoxRatio(), 'g', 6) << "</td></tr>"
        << "<tr><th>Confirmation</th><td>" << (report.detection.oneFrame ? "1 frame" : "2 consecutive frames") << "</td></tr>"
        << "<tr><th>Reference time</th><td>" << QString::number(report.detection.referenceTimeConstantSeconds, 'g', 6) << " s</td></tr>"
        << "<tr><th>Minimum noise</th><td>" << QString::number(report.detection.minNoiseAdu, 'g', 6) << " ADU</td></tr>"
        << "<tr><th>Warmup (Feature-52)</th><td>" << (report.warmupEnabled ? "Enabled" : "Disabled (--no-warmup)") << "</td></tr>";
    if (report.detection.enhancedShadows)
        out << "<tr><th>Enhanced shadows (experimental)</th><td>Three-frame motion check</td></tr>";
    if (report.detection.enhancedFlashes)
        out << "<tr><th>Enhanced flashes (experimental)</th><td>Minimum score " << report.detection.minFlashScore << "</td></tr>";
    if (report.watch == Watch::MoonFlashes)
        out << "<tr><th>Ignore above</th><td>" << QString::number(report.detection.ignoreAboveShare * 100.0, 'f', 1) << "%"
            << (report.detection.ignoreAboveShare > 0 && report.detection.ignoreMarginPixels > 0
                ? QString(" + %1 px margin").arg(report.detection.ignoreMarginPixels) : QString()) << "</td></tr>";
    if (report.faintSearch)
        out << "<tr><th>Faint search (experimental)</th><td>On</td></tr>";
    if (report.pointWidthPixels > 0)
        out << "<tr><th>Width of a point of light</th><td>" << report.pointWidthPixels << " px</td></tr>";
    if (!report.detection.mask.empty())
        out << "<tr><th>Mask</th><td>" << report.detection.mask.count() << (report.detection.mask.count() == 1 ? " shape" : " shapes") << "</td></tr>";
    if (report.watch == Watch::MoonShadows)
        out << "<tr><th>Lunar edge artifacts</th><td>" << (report.detection.filterLunarArtifacts ? "Discard" : "Keep and label")
            << "</td></tr><tr><th>Large darkening</th><td>" << report.detection.darkeningShare * 100 << "%</td></tr>";
    if (watchTarget(report.watch) == Target::Moon)
        out << "<tr><th>Stabilization</th><td>" << (report.detection.stabilizeDetection ? "On" : "Off") << "</td></tr>";
    if (watchTarget(report.watch) == Target::Sky)
        out << "<tr><th>Star drift</th><td>" << (report.detection.compensateStarDrift ? "On" : "Off") << "</td></tr>";
    out << "</table></div><div class='configCard'><h3>Auto-tune &amp; Output</h3><table class='kv'>"
        << "<tr><th>Auto-tune</th><td>" << (!report.autoTuneK ? "Off" : report.autoTunePatch ? "K and minimum patch" : "K") << "</td></tr>";
    if (report.autoTuneK)
        out << "<tr><th>Tune span</th><td>" << QString::number(report.autoTuneSeconds, 'g', 6) << " s</td></tr>";
    if (report.kFromCount > 0)
        out << "<tr><th>Prior K map</th><td>Reused up to " << report.kFromCount << " recording(s)</td></tr>";
    out << "<tr><th>Files</th><td>"
        << reportFileLinkHtml(QStringLiteral("batch_summary.csv"), QStringLiteral("batch_summary.csv")) << "&middot; "
        << reportFileLinkHtml(QStringLiteral("batch_candidates.csv"), QStringLiteral("batch_candidates.csv")) << "&middot; "
        << reportFileLinkHtml(QStringLiteral("batch_summary.json"), QStringLiteral("batch_summary.json"))
        << "</td></tr>"
        << "<tr><th>Software</th><td>" << h(report.software) << "</td></tr>"
        << "</table></div></div></section>\n";

    // Feature-86: one top-level report. Each recording is a section with its
    // status and measurements, its auto-tune rows, and — when clips exist —
    // its finding cards with the same overviews, thumbnails and links as the
    // nightly report.
    out << "<section id='recordings'><h2>Recordings</h2>" << reportBatchOpenLinksHint << "\n";
    int recIndex = 0;
    for (const CliRecordingResult& r : report.results)
    {
        const QString idPrefix = QStringLiteral("recording-%1-event-").arg(recIndex);
        const QString groupPrefix = QStringLiteral("recording-%1-group-").arg(recIndex);
        out << "<section class='recording' id='recording-" << recIndex << "'>"
            << "<div class='row'><h3>" << reportFileLinkHtml(recordingPage(r), r.relativePath) << " "
            << statusBadgeHtml(r.status) << "</h3></div>"
            << "<p class='hint'>" << h(QDir::toNativeSeparators(QFileInfo(r.inputPath).absolutePath())) << "</p>";
        QString links = recordingActionLinksHtml(r.inputPath, QStringLiteral("batch_summary.json"));
        if (!r.reportPath.isEmpty()) links += reportFileLinkHtml(r.reportPath, QStringLiteral("Open evidence report"));
        links += reportFileLinkHtml(recordingPage(r), QStringLiteral("Recording details"));
        out << "<div class='recLinks'>" << links << "</div>"
            << "<table class='kv'>"
            << "<tr><th>Format</th><td>" << h(r.pixelFormat.isEmpty() ? QStringLiteral("Unavailable") : r.pixelFormat)
            << (r.significantBits ? QString(" · %1 bits · %2 × %3").arg(r.significantBits).arg(r.width).arg(r.height) : QString()) << "</td></tr>"
            << "<tr><th>Span</th><td>" << QString::number(r.durationSeconds, 'f', 2) << " s</td></tr>"
            << "<tr><th>Frames processed</th><td>" << r.framesProcessed << " / " << r.framesTotal << "</td></tr>";
        if (r.skippedShadowFrames)
            out << "<tr><th>Shadow motion skipped (frames)</th><td class='warn'>" << r.skippedShadowFrames << "</td></tr>";
        if (r.limitedFlashFrames || r.unsupportedFlashFrames)
            out << "<tr><th>Limited flash fits / unsupported frames</th><td>" << r.limitedFlashFrames << " / " << r.unsupportedFlashFrames << "</td></tr>";
        if (r.limitedFrames)
            out << "<tr><th>Frames with limited patch search</th><td>" << r.limitedFrames << "</td></tr>";
        out << "<tr><th>K</th><td>" << usedKText(r) << "</td></tr>"
            << "<tr><th>Minimum patch</th><td>" << usedPatchText(r) << "</td></tr>"
            << "<tr><th>Candidates</th><td>" << r.candidateCount << "</td></tr>"
            << "<tr><th>Clips saved</th><td>" << r.clipsSaved << "</td></tr>";
        if (r.clipsNotSaved)
            out << "<tr><th>Clips not saved</th><td class='warn'>" << r.clipsNotSaved << "</td></tr>";
        out << faintRowHtml(report, r, {});
        out << "</table>";
        if (!r.error.isEmpty()) out << "<p class='warn'>" << h(r.error) << "</p>";
        if (!r.autoTuneNote.isEmpty()) out << "<p>" << h(r.autoTuneNote) << "</p>";
        if (!r.noiseLevels.empty())
            out << "<details class='tuneDetails'><summary>Noise level by patch size</summary>"
                << noiseLevelsHtml(r.noiseLevels, r.usedMinPixels) << "</details>";
        QString watchRel = r.watchFolder;
        if (watchRel.isEmpty() && !r.reportPath.isEmpty())
            watchRel = outputDir.relativeFilePath(QFileInfo(outputDir.filePath(r.reportPath)).absolutePath());
        ReportCards::Gallery gallery;
        ReportCards::Assets assets;
        if (!watchRel.isEmpty() && QDir(outputDir.filePath(watchRel)).exists())
        {
            assets.watchRoot = outputDir.absoluteFilePath(watchRel);
            assets.thumbsDir = QDir(assets.watchRoot).filePath("thumbs");
            assets.watchHref = watchRel + "/";
            assets.thumbsHref = watchRel + "/thumbs/";
            assets.reportPath = outputDir.absoluteFilePath(QStringLiteral("batch_report.html"));
            assets.reportName = QStringLiteral("Batch report");
            assets.faintListPath = QDir(assets.watchRoot).filePath("report.html");
            gallery = ReportCards::buildGallery(QDir(assets.watchRoot));
        }
        if (!gallery.events.empty())
        {
            out << "<h4>Findings</h4>\n";
            ReportCards::writeFindingsIndex(out, assets, gallery, idPrefix);
            ReportCards::writeGallery(out, assets, gallery, idPrefix, groupPrefix);
            QString pageError;
            if (!ReportCards::writeEventPages(assets, gallery, pageError))
                out << "<p class='warn'>" << h(pageError) << "</p>";
        }
        else if (!r.candidates.empty())
        {
            out << "<h4>Candidates (" << r.candidateCount << ")</h4>"
                << "<p class='hint'>Review each candidate to determine what caused it.</p>" << candidateTable;
            writeCandidateRows(out, r);
            out << "</tbody></table></div>";
        }
        else if (report.scanOnly && r.framesProcessed)
        {
            out << "<p class='hint'>No candidates were detected in this recording.</p>";
        }
        out << "</section>\n";
        ++recIndex;
    }
    if (report.scanOnly && totalCandidates == 0)
        out << "<p class='hint'>No candidates were detected in this batch.</p>";
    out << "</section>\n";

    out << "<footer><span>" << h(report.software) << "</span><span>Offline batch report &mdash; no network access required.</span></footer>\n"
        << "</main><script>" << reportCardJs << "\n" << reportOpenLinksJs << "\n" << reportFoldedAnchorJs << "</script></body></html>\n";
    return html;
}

QJsonObject batchSettingsToJson(const CliBatchReport& report)
{
    QJsonObject detJson = QJsonObject::fromVariantMap(detectionFields(report.detection, report.watch));
    // Preserve the settings of existing checkpoints when motion is off.
    if (!report.detection.enhancedShadows) detJson.remove("enhancedShadows");
    if (!report.detection.mask.empty())
        detJson.insert(QStringLiteral("mask"), QString::fromStdString(report.detection.mask.text()));

    QJsonObject capJson{
        {QStringLiteral("historySeconds"), report.capture.historySeconds},
        {QStringLiteral("postSeconds"), report.capture.postSeconds},
        {QStringLiteral("maxPostSeconds"), report.capture.maxPostSeconds},
        {QStringLiteral("memoryMiB"), static_cast<qint64>(report.capture.memoryBytes / (1024 * 1024))},
        {QStringLiteral("diskReserveGiB"), static_cast<qint64>(report.capture.diskReserveBytes / (uint64_t{1024} * 1024 * 1024))},
        {QStringLiteral("recordingClipVideo"), report.capture.recordingClipVideo},
    };

    QJsonObject autoTuneJson{
        {QStringLiteral("enabled"), report.autoTuneK},
        {QStringLiteral("patch"), report.autoTunePatch},
        {QStringLiteral("seconds"), report.autoTuneSeconds},
        {QStringLiteral("once"), report.tuneOnce},
        {QStringLiteral("reference_key"), report.tuneFromKey},
    };
    if (!report.kFromHash.isEmpty())
        autoTuneJson.insert(QStringLiteral("k_from_hash"), report.kFromHash);

    return QJsonObject{
        {QStringLiteral("checkpoint_version"), kCheckpointVersion},
        {QStringLiteral("software"), report.software},
        {QStringLiteral("command"), report.command},
        {QStringLiteral("watch"), QString::fromLatin1(watchName(report.watch))},
        {QStringLiteral("scan_only"), report.scanOnly},
        {QStringLiteral("warmup_enabled"), report.warmupEnabled},
        {QStringLiteral("fallback_fps"), report.fallbackFps},
        {QStringLiteral("keep_empty"), report.keepEmpty},
        {QStringLiteral("lunar_solve_enabled"), report.lunarSolveEnabled},
        {QStringLiteral("faint_search_enabled"), report.faintSearch},
        {QStringLiteral("point_width_px"), report.pointWidthPixels},
        {QStringLiteral("detection"), detJson},
        {QStringLiteral("capture"), capJson},
        {QStringLiteral("auto_tune"), autoTuneJson},
    };
}

} // namespace

QJsonObject batchReportToJson(const CliBatchReport& report)
{
    int okCount = 0;
    int errorCount = 0;
    int skippedCount = 0;
    int totalCandidates = 0;
    int totalClipsSaved = 0;
    int totalFaint = 0;
    QJsonArray recordings;
    for (const CliRecordingResult& r : report.results)
    {
        if (r.status == QStringLiteral("ok")) ++okCount;
        else if (r.status == QStringLiteral("error")) ++errorCount;
        else if (r.status == QStringLiteral("skipped")) ++skippedCount;
        totalCandidates += r.candidateCount;
        totalClipsSaved += r.clipsSaved;
        totalFaint += r.faintCount;
        recordings.append(recordingToJson(r));
    }

    QJsonObject json = batchSettingsToJson(report);
    json.insert(QStringLiteral("created_utc"), report.createdUtc);
    json.insert(QStringLiteral("settings_source"), report.settingsSource);
    json.insert(QStringLiteral("interrupted"), report.interrupted);
    json.insert(QStringLiteral("selected_recordings"), static_cast<qint64>(report.selectedRecordings));
    if (report.sharedCalibration)
        json.insert(QStringLiteral("shared_calibration"), calibrationToJson(*report.sharedCalibration));
    json.insert(QStringLiteral("summary"), QJsonObject{
        {QStringLiteral("recordings"), static_cast<int>(report.results.size())},
        {QStringLiteral("ok"), okCount},
        {QStringLiteral("errors"), errorCount},
        {QStringLiteral("skipped"), skippedCount},
        {QStringLiteral("candidates"), totalCandidates},
        {QStringLiteral("clips_saved"), totalClipsSaved},
        {QStringLiteral("faint_finds"), totalFaint},
    });
    json.insert(QStringLiteral("recordings"), recordings);
    return json;
}

bool loadCliBatchCheckpoint(const QString& outputDir, CliBatchReport& report, QString& error)
{
    const QString path = QDir(outputDir).filePath(QStringLiteral("batch_summary.json"));
    if (!QFileInfo::exists(path))
        return true;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = QString("Could not read existing %1 for --resume: %2").arg(path, file.errorString());
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
    {
        error = QString("Existing %1 is not a readable batch checkpoint. Use a new --output directory.").arg(path);
        return false;
    }
    const QJsonObject saved = doc.object();
    const QJsonObject expected = batchSettingsToJson(report);
    for (auto field = expected.constBegin(); field != expected.constEnd(); ++field)
    {
        if (saved.value(field.key()) == field.value()) continue;
        error = QString("Cannot resume %1 because %2 differs. Use a new --output directory.").arg(path, field.key());
        return false;
    }

    if (saved.contains(QStringLiteral("shared_calibration")))
    {
        CliSharedCalibration calibration = calibrationFromJson(saved.value(QStringLiteral("shared_calibration")).toObject());
        const auto& chosen = calibration.measurement.suggestion;
        if ((!report.tuneOnce && report.tuneFromKey.isEmpty())
            || (!report.tuneFromKey.isEmpty() && report.tuneFromKey != calibration.identity.canonicalKey)
            || (chosen && (chosen->sigma <= 0 || chosen->minPixels < 1)))
        {
            error = QString("Existing %1 has an invalid shared calibration. Use a new --output directory.").arg(path);
            return false;
        }
        if (calibration.identity.sizeBytes < 0 || cliFileIdentity(calibration.referencePath) != calibration.identity)
        {
            error = QString("Cannot resume because the calibration recording changed or is missing: %1. Use a new --output directory.")
                        .arg(calibration.referencePath);
            return false;
        }
        report.sharedCalibration = std::move(calibration);
    }

    if (!saved.value(QStringLiteral("recordings")).isArray())
    {
        error = QString("Existing %1 has no recording list. Use a new --output directory.").arg(path);
        return false;
    }
    report.createdUtc = saved.value(QStringLiteral("created_utc")).toString();
    report.settingsSource = saved.value(QStringLiteral("settings_source")).toString();
    for (const QJsonValue& val : saved.value(QStringLiteral("recordings")).toArray())
    {
        CliRecordingResult rec = recordingFromJson(val.toObject());
        if (rec.status == QStringLiteral("ok") && rec.identity.sizeBytes >= 0 && !rec.identity.canonicalKey.isEmpty())
            report.results.push_back(std::move(rec));
    }

    // With --tune-once, none of the recordings so far may have been long enough to measure.
    const bool calibrated = !report.tuneFromKey.isEmpty() ? !report.results.empty()
        : report.tuneOnce && std::any_of(report.results.begin(), report.results.end(), [](const CliRecordingResult& r) { return r.autoTuned; });
    if (calibrated && !report.sharedCalibration)
    {
        error = QString("Existing %1 has no shared calibration. Use a new --output directory.").arg(path);
        return false;
    }
    return true;
}

bool writeCliBatchCheckpoint(const QString& outputDir, const CliBatchReport& report, QString& error)
{
    error.clear();
    if (!QDir().mkpath(outputDir))
    {
        error = QString("Could not create output directory: %1").arg(outputDir);
        return false;
    }
    const QByteArray jsonBytes = QJsonDocument(batchReportToJson(report)).toJson(QJsonDocument::Indented);
    return writeTextAtomic(QDir(outputDir).filePath(QStringLiteral("batch_summary.json")), jsonBytes, error);
}

bool writeCliBatchOutputs(const QString& outputDir, const CliBatchReport& report, QString& error)
{
    if (!writeCliBatchCheckpoint(outputDir, report, error)) return false;
    const QDir dir(outputDir);
    const QByteArray summaryCsv = buildSummaryCsv(report).toUtf8();
    if (!writeTextAtomic(dir.filePath(QStringLiteral("batch_summary.csv")), summaryCsv, error)) return false;

    const QByteArray candidatesCsv = buildCandidatesCsv(report).toUtf8();
    if (!writeTextAtomic(dir.filePath(QStringLiteral("batch_candidates.csv")), candidatesCsv, error)) return false;

    if (!report.results.empty() && !dir.mkpath(QStringLiteral("recording-reports")))
    {
        error = QString("Could not create recording reports in %1").arg(outputDir);
        return false;
    }
    for (const auto& result : report.results)
    {
        if (!writeTextAtomic(dir.filePath(recordingPage(result)), buildRecordingReportHtml(report, result).toUtf8(), error))
            return false;
    }
    const QByteArray htmlBytes = buildBatchReportHtml(report, dir).toUtf8();
    if (!writeTextAtomic(dir.filePath(QStringLiteral("batch_report.html")), htmlBytes, error)) return false;

    return true;
}
