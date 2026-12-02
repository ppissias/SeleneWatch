#include "cli/cli_report.h"

#include "detection/target_defaults.h"
#include "recording/nightly_report_style.h"
#include "settings/watch_settings.h"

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

QString normalizeKey(const QString& path)
{
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    QString resolved = canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : QDir::cleanPath(canonical);
#ifdef Q_OS_WIN
    resolved = resolved.toLower();
#endif
    return resolved;
}

QJsonObject candidateToJson(const CliCandidateRecord& c)
{
    return QJsonObject{
        {QStringLiteral("recording_path"), c.recordingPath},
        {QStringLiteral("relative_path"), c.relativePath},
        {QStringLiteral("onset_frame_index"), static_cast<qint64>(c.onsetFrameIndex)},
        {QStringLiteral("trigger_frame_index"), static_cast<qint64>(c.triggerFrameIndex)},
        {QStringLiteral("time_utc"), c.timeUtc},
        {QStringLiteral("change_kind"), c.changeKind},
        {QStringLiteral("pixels"), c.pixels},
        {QStringLiteral("peak_sigma"), c.peakSigma},
        {QStringLiteral("noise_floor_adu"), c.noiseFloorAdu},
        {QStringLiteral("peak_x"), c.peakX},
        {QStringLiteral("peak_y"), c.peakY},
        {QStringLiteral("box_x"), c.boxX},
        {QStringLiteral("box_y"), c.boxY},
        {QStringLiteral("box_width"), c.boxWidth},
        {QStringLiteral("box_height"), c.boxHeight},
        {QStringLiteral("share"), c.share},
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
    c.changeKind = obj.value(QStringLiteral("change_kind")).toString();
    c.pixels = obj.value(QStringLiteral("pixels")).toInt(0);
    c.peakSigma = obj.value(QStringLiteral("peak_sigma")).toDouble(0.0);
    c.noiseFloorAdu = obj.value(QStringLiteral("noise_floor_adu")).toDouble(0.0);
    c.peakX = obj.value(QStringLiteral("peak_x")).toInt(0);
    c.peakY = obj.value(QStringLiteral("peak_y")).toInt(0);
    c.boxX = obj.value(QStringLiteral("box_x")).toInt(0);
    c.boxY = obj.value(QStringLiteral("box_y")).toInt(0);
    c.boxWidth = obj.value(QStringLiteral("box_width")).toInt(0);
    c.boxHeight = obj.value(QStringLiteral("box_height")).toInt(0);
    c.share = obj.value(QStringLiteral("share")).toDouble(0.0);
    return c;
}

QJsonObject tuneRowToJson(const CliTuneRowRecord& row)
{
    return QJsonObject{
        {QStringLiteral("k"), row.k},
        {QStringLiteral("frames"), static_cast<qint64>(row.frames)},
        {QStringLiteral("seconds"), row.seconds},
        {QStringLiteral("limited_frames"), static_cast<qint64>(row.limitedFrames)},
        {QStringLiteral("events"), static_cast<qint64>(row.events)},
        {QStringLiteral("stopped"), row.stopped},
    };
}

CliTuneRowRecord tuneRowFromJson(const QJsonObject& obj)
{
    CliTuneRowRecord row;
    row.k = obj.value(QStringLiteral("k")).toDouble(0.0);
    row.frames = static_cast<uint64_t>(obj.value(QStringLiteral("frames")).toInteger(0));
    row.seconds = obj.value(QStringLiteral("seconds")).toDouble(0.0);
    row.limitedFrames = static_cast<uint64_t>(obj.value(QStringLiteral("limited_frames")).toInteger(0));
    row.events = static_cast<uint64_t>(obj.value(QStringLiteral("events")).toInteger(0));
    row.stopped = obj.value(QStringLiteral("stopped")).toString();
    return row;
}

QJsonObject recordingToJson(const CliRecordingResult& r)
{
    QJsonArray tuneRows;
    for (const auto& row : r.tuneRows) tuneRows.append(tuneRowToJson(row));
    QJsonArray candidates;
    for (const auto& c : r.candidates) candidates.append(candidateToJson(c));

    return QJsonObject{
        {QStringLiteral("input_path"), r.inputPath},
        {QStringLiteral("relative_path"), r.relativePath},
        {QStringLiteral("canonical_key"), r.canonicalKey},
        {QStringLiteral("status"), r.status},
        {QStringLiteral("watch"), r.watch},
        {QStringLiteral("scan_only"), r.scanOnly},
        {QStringLiteral("frames_total"), r.framesTotal},
        {QStringLiteral("frames_processed"), static_cast<qint64>(r.framesProcessed)},
        {QStringLiteral("duration_seconds"), r.durationSeconds},
        {QStringLiteral("width"), r.width},
        {QStringLiteral("height"), r.height},
        {QStringLiteral("pixel_format"), r.pixelFormat},
        {QStringLiteral("significant_bits"), r.significantBits},
        {QStringLiteral("used_k"), r.usedK},
        {QStringLiteral("auto_tuned"), r.autoTuned},
        {QStringLiteral("auto_tune_note"), r.autoTuneNote},
        {QStringLiteral("tune_rows"), tuneRows},
        {QStringLiteral("candidate_count"), r.candidateCount},
        {QStringLiteral("clips_saved"), r.clipsSaved},
        {QStringLiteral("clips_not_saved"), r.clipsNotSaved},
        {QStringLiteral("watch_folder"), r.watchFolder},
        {QStringLiteral("report_path"), r.reportPath},
        {QStringLiteral("error"), r.error},
        {QStringLiteral("elapsed_seconds"), r.elapsedSeconds},
        {QStringLiteral("candidates"), candidates},
    };
}

CliRecordingResult recordingFromJson(const QJsonObject& obj)
{
    CliRecordingResult r;
    r.inputPath = obj.value(QStringLiteral("input_path")).toString();
    r.relativePath = obj.value(QStringLiteral("relative_path")).toString();
    r.canonicalKey = obj.value(QStringLiteral("canonical_key")).toString();
    if (r.canonicalKey.isEmpty() && !r.inputPath.isEmpty()) r.canonicalKey = normalizeKey(r.inputPath);
    r.status = obj.value(QStringLiteral("status")).toString();
    r.watch = obj.value(QStringLiteral("watch")).toString();
    r.scanOnly = obj.value(QStringLiteral("scan_only")).toBool(false);
    r.framesTotal = obj.value(QStringLiteral("frames_total")).toInt(0);
    r.framesProcessed = static_cast<uint64_t>(obj.value(QStringLiteral("frames_processed")).toInteger(0));
    r.durationSeconds = obj.value(QStringLiteral("duration_seconds")).toDouble(0.0);
    r.width = obj.value(QStringLiteral("width")).toInt(0);
    r.height = obj.value(QStringLiteral("height")).toInt(0);
    r.pixelFormat = obj.value(QStringLiteral("pixel_format")).toString();
    r.significantBits = obj.value(QStringLiteral("significant_bits")).toInt(0);
    r.usedK = obj.value(QStringLiteral("used_k")).toDouble(0.0);
    r.autoTuned = obj.value(QStringLiteral("auto_tuned")).toBool(false);
    r.autoTuneNote = obj.value(QStringLiteral("auto_tune_note")).toString();
    for (const QJsonValue& v : obj.value(QStringLiteral("tune_rows")).toArray())
        if (v.isObject()) r.tuneRows.push_back(tuneRowFromJson(v.toObject()));
    r.candidateCount = obj.value(QStringLiteral("candidate_count")).toInt(0);
    r.clipsSaved = obj.value(QStringLiteral("clips_saved")).toInt(0);
    r.clipsNotSaved = obj.value(QStringLiteral("clips_not_saved")).toInt(0);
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
           "watch_folder,report_path,auto_tune_note,error,elapsed_seconds\n";
    for (const CliRecordingResult& r : report.results)
    {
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
           "pixels,peak_sigma,noise_floor_adu,peak_x,peak_y,box_x,box_y,box_width,box_height,share\n";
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
    if (status == QStringLiteral("needs_manual_k"))
        return QStringLiteral("<span class='pill manual'>needs manual K</span>");
    if (status == QStringLiteral("skipped"))
        return QStringLiteral("<span class='pill skipped'>skipped</span>");
    return QStringLiteral("<span class='pill err'>error</span>");
}

QString buildBatchReportHtml(const CliBatchReport& report)
{
    int okCount = 0;
    int withCandidates = 0;
    int manualKCount = 0;
    int errorCount = 0;
    int totalCandidates = 0;
    int totalClips = 0;
    for (const CliRecordingResult& r : report.results)
    {
        if (r.status == QStringLiteral("ok")) ++okCount;
        else if (r.status == QStringLiteral("needs_manual_k")) ++manualKCount;
        else if (r.status == QStringLiteral("error")) ++errorCount;
        if (r.candidateCount > 0) ++withCandidates;
        totalCandidates += r.candidateCount;
        totalClips += r.clipsSaved;
    }

    QString html;
    QTextStream out(&html);
    out << "<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
        << "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        << "<title>SeleneWatch CLI Batch Report</title><style>"
        << reportBaseCss
        << "\ntable.data{width:100%;border-collapse:collapse;font-size:.86rem;background:var(--panel);border:1px solid var(--line);border-radius:8px;overflow:hidden}"
        << "table.data th,table.data td{padding:8px 10px;text-align:left;border-bottom:1px solid rgba(52,73,84,.65);vertical-align:top}"
        << "table.data th{background:#14202b;color:var(--muted);font-weight:600;white-space:nowrap}"
        << "table.data td.num,table.data th.num{text-align:right;font-variant-numeric:tabular-nums}"
        << ".pill{display:inline-block;padding:2px 8px;border-radius:4px;font-size:.78rem;font-weight:700;color:#0b1218;white-space:nowrap}"
        << ".pill.ok{background:#86e0c4}.pill.manual{background:#ffd166}.pill.err{background:#f78c6b}.pill.skipped{background:#8fb3c4}"
        << ".mono{font-family:Consolas,ui-monospace,monospace;font-size:.82rem}"
        << "details.tuneDetails{margin-top:4px;font-size:.82rem;color:var(--muted)}"
        << "</style></head><body><main>\n";

    out << "<header><div class='brand'>SELENEWATCH CLI</div>"
        << "<h1>Offline Batch Report</h1>"
        << "<p>Generated " << h(report.createdUtc) << " &middot; Watch: <b>" << h(QString::fromLatin1(watchName(report.watch)))
        << "</b> &middot; Mode: <b>" << (report.command == QStringLiteral("tune") ? "Auto-tune only"
            : (report.scanOnly ? "Scan only (no clips written)" : "Full evidence export"))
        << "</b></p></header>\n";

    out << "<div class='stats'>"
        << "<div>Recordings<strong>" << report.results.size() << "</strong></div>"
        << "<div>Completed<strong>" << okCount << "</strong></div>"
        << "<div>With candidates<strong>" << withCandidates << "</strong></div>"
        << "<div>Total candidates<strong>" << totalCandidates << "</strong></div>"
        << "<div>Clips saved<strong>" << totalClips << "</strong></div>"
        << "<div>Needs manual K<strong>" << manualKCount << "</strong></div>"
        << "<div>Errors<strong>" << errorCount << "</strong></div>"
        << "</div>\n";

    out << "<section><h2>Effective Settings</h2><div class='configGrid'><div class='configCard'><h3>Detection</h3><table class='kv'>"
        << "<tr><th>Source</th><td>" << h(report.settingsSource) << "</td></tr>"
        << "<tr><th>Base K</th><td>" << QString::number(report.detection.sigma, 'g', 6) << "</td></tr>"
        << "<tr><th>Patch pixels</th><td>" << report.detection.minPixels << " &ndash; " << report.detection.patchMaxPixels() << " px</td></tr>"
        << "<tr><th>Max box / patch</th><td>" << QString::number(report.detection.patchMaxBoxRatio(), 'g', 6) << "</td></tr>"
        << "<tr><th>Confirmation</th><td>" << (report.detection.oneFrame ? "1 frame" : "2 consecutive frames") << "</td></tr>"
        << "<tr><th>Reference time</th><td>" << QString::number(report.detection.referenceTimeConstantSeconds, 'g', 6) << " s</td></tr>"
        << "<tr><th>Warmup (Feature-52)</th><td>" << (report.warmupEnabled ? "Enabled" : "Disabled (--no-warmup)") << "</td></tr>";
    if (report.watch == Watch::MoonFlashes)
        out << "<tr><th>Ignore above</th><td>" << QString::number(report.detection.ignoreAboveShare * 100.0, 'f', 1) << "%</td></tr>";
    if (watchTarget(report.watch) == Target::Moon)
        out << "<tr><th>Stabilization</th><td>" << (report.detection.stabilizeDetection ? "On" : "Off") << "</td></tr>";
    if (watchTarget(report.watch) == Target::Sky)
        out << "<tr><th>Star drift</th><td>" << (report.detection.compensateStarDrift ? "On" : "Off") << "</td></tr>";
    out << "</table></div><div class='configCard'><h3>Auto-tune &amp; Output</h3><table class='kv'>"
        << "<tr><th>Auto-tune K</th><td>" << (report.autoTuneK ? "On" : "Off") << "</td></tr>";
    if (report.autoTuneK)
    {
        out << "<tr><th>Tune span</th><td>" << QString::number(report.autoTuneSeconds, 'g', 6) << " s</td></tr>"
            << "<tr><th>Max K cap</th><td>"
            << (report.autoTuneMaxK ? QString::number(*report.autoTuneMaxK, 'g', 6) : QStringLiteral("single 4-value round"))
            << "</td></tr>";
    }
    out << "<tr><th>Files</th><td>"
        << reportFileLinkHtml(QStringLiteral("batch_summary.csv"), QStringLiteral("batch_summary.csv")) << "&middot; "
        << reportFileLinkHtml(QStringLiteral("batch_candidates.csv"), QStringLiteral("batch_candidates.csv")) << "&middot; "
        << reportFileLinkHtml(QStringLiteral("batch_summary.json"), QStringLiteral("batch_summary.json"))
        << "</td></tr>"
        << "<tr><th>Software</th><td>" << h(report.software) << "</td></tr>"
        << "</table></div></div></section>\n";

    if (manualKCount > 0)
    {
        out << "<section><h2>Recordings Needing Manual K</h2>"
            << "<p class='hint'>Auto-tune could not find a quiet K for these recordings. Review the tested K counts below and re-run with an explicit <span class='mono'>--k</span> value or open the file in SeleneWatch.</p>"
            << "<table class='data'><thead><tr><th>Recording</th><th>Reason</th><th>Tested K rows</th></tr></thead><tbody>\n";
        for (const CliRecordingResult& r : report.results)
        {
            if (r.status != QStringLiteral("needs_manual_k")) continue;
            out << "<tr><td class='mono'>" << h(r.relativePath) << "</td><td>" << h(r.autoTuneNote) << "</td><td class='mono'>";
            for (size_t i = 0; i < r.tuneRows.size(); ++i)
            {
                const CliTuneRowRecord& row = r.tuneRows[i];
                if (i > 0) out << "<br>";
                out << "K=" << QString::number(row.k, 'g', 6)
                    << ": events=" << row.events
                    << ", frames=" << row.frames
                    << ", span=" << QString::number(row.seconds, 'f', 1) << "s";
                if (row.limitedFrames > 0) out << ", limited=" << row.limitedFrames;
                if (!row.stopped.isEmpty()) out << " (" << h(row.stopped) << ")";
            }
            out << "</td></tr>\n";
        }
        out << "</tbody></table></section>\n";
    }

    out << "<section><h2>Recordings</h2><table class='data'><thead><tr>"
        << "<th>Recording</th><th>Status</th><th class='num'>Frames</th><th class='num'>Span (s)</th>"
        << "<th class='num'>K</th><th class='num'>Candidates</th><th class='num'>Clips</th><th>Report / Notes</th>"
        << "</tr></thead><tbody>\n";
    for (const CliRecordingResult& r : report.results)
    {
        out << "<tr><td class='mono'>" << h(r.relativePath) << "</td>"
            << "<td>" << statusBadgeHtml(r.status) << "</td>"
            << "<td class='num'>" << r.framesProcessed << " / " << r.framesTotal << "</td>"
            << "<td class='num'>" << QString::number(r.durationSeconds, 'f', 1) << "</td>"
            << "<td class='num'>" << (r.usedK > 0.0 ? QString::number(r.usedK, 'g', 6) : QStringLiteral("&mdash;"))
            << (r.autoTuned ? QStringLiteral(" (auto)") : QString()) << "</td>"
            << "<td class='num'>" << r.candidateCount << "</td>"
            << "<td class='num'>" << r.clipsSaved << "</td><td>";
        if (!r.reportPath.isEmpty())
            out << reportFileLinkHtml(r.reportPath, QStringLiteral("Open report.html"));
        if (!r.error.isEmpty())
            out << "<span class='warn'>" << h(r.error) << "</span> ";
        if (!r.autoTuneNote.isEmpty())
            out << h(r.autoTuneNote);
        if (!r.tuneRows.empty())
        {
            out << "<details class='tuneDetails'><summary>Auto-tune rows (" << r.tuneRows.size() << ")</summary><div class='mono'>";
            for (const CliTuneRowRecord& row : r.tuneRows)
            {
                out << "K=" << QString::number(row.k, 'g', 6) << " events=" << row.events
                    << " span=" << QString::number(row.seconds, 'f', 1) << "s";
                if (row.limitedFrames > 0) out << " limited=" << row.limitedFrames;
                out << "<br>";
            }
            out << "</div></details>";
        }
        out << "</td></tr>\n";
    }
    out << "</tbody></table></section>\n";

    out << "<section><h2>Detected Candidates</h2>";
    if (totalCandidates == 0)
    {
        out << "<p class='hint'>No candidates were detected in this batch.</p>";
    }
    else
    {
        out << "<p class='hint'>A detection is a candidate, not a confirmed event. Re-run promising scan-only recordings without <span class='mono'>--scan-only</span> or open them in SeleneWatch to inspect lossless clips.</p>"
            << "<table class='data'><thead><tr>"
            << "<th>Recording</th><th class='num'>Frame</th><th>Time (UTC)</th><th>Kind</th>"
            << "<th class='num'>Pixels</th><th class='num'>Peak &sigma;</th><th>Peak (x, y)</th><th>Box (x, y, w&times;h)</th>"
            << "</tr></thead><tbody>\n";
        for (const CliRecordingResult& r : report.results)
        {
            for (const CliCandidateRecord& c : r.candidates)
            {
                out << "<tr><td class='mono'>" << h(c.relativePath) << "</td>"
                    << "<td class='num'>" << c.triggerFrameIndex << "</td>"
                    << "<td class='mono'>" << h(c.timeUtc) << "</td>"
                    << "<td>" << h(c.changeKind) << "</td>"
                    << "<td class='num'>" << c.pixels << "</td>"
                    << "<td class='num'>" << QString::number(c.peakSigma, 'f', 1) << "</td>"
                    << "<td class='mono'>(" << c.peakX << ", " << c.peakY << ")</td>"
                    << "<td class='mono'>(" << c.boxX << ", " << c.boxY << ", " << c.boxWidth << "&times;" << c.boxHeight << ")</td>"
                    << "</tr>\n";
            }
        }
        out << "</tbody></table>";
    }
    out << "</section>\n";

    out << "<footer><span>" << h(report.software) << "</span><span>Offline batch report &mdash; no network access required.</span></footer>\n"
        << "</main></body></html>\n";
    return html;
}

} // namespace

QJsonObject batchReportToJson(const CliBatchReport& report)
{
    int okCount = 0;
    int manualKCount = 0;
    int errorCount = 0;
    int skippedCount = 0;
    int totalCandidates = 0;
    int totalClipsSaved = 0;
    QJsonArray recordings;
    for (const CliRecordingResult& r : report.results)
    {
        if (r.status == QStringLiteral("ok")) ++okCount;
        else if (r.status == QStringLiteral("needs_manual_k")) ++manualKCount;
        else if (r.status == QStringLiteral("error")) ++errorCount;
        else if (r.status == QStringLiteral("skipped")) ++skippedCount;
        totalCandidates += r.candidateCount;
        totalClipsSaved += r.clipsSaved;
        recordings.append(recordingToJson(r));
    }

    QJsonObject detJson = QJsonObject::fromVariantMap(detectionFields(report.detection, report.watch));
    if (!report.detection.mask.empty())
        detJson.insert(QStringLiteral("mask"), QString::fromStdString(report.detection.mask.text()));

    QJsonObject capJson{
        {QStringLiteral("historySeconds"), report.capture.historySeconds},
        {QStringLiteral("postSeconds"), report.capture.postSeconds},
        {QStringLiteral("maxPostSeconds"), report.capture.maxPostSeconds},
        {QStringLiteral("memoryMiB"), static_cast<qint64>(report.capture.memoryBytes / (1024 * 1024))},
        {QStringLiteral("diskReserveGiB"), static_cast<qint64>(report.capture.diskReserveBytes / (uint64_t{1024} * 1024 * 1024))},
    };

    QJsonObject autoTuneJson{
        {QStringLiteral("enabled"), report.autoTuneK},
        {QStringLiteral("seconds"), report.autoTuneSeconds},
    };
    if (report.autoTuneMaxK)
        autoTuneJson.insert(QStringLiteral("max_k"), *report.autoTuneMaxK);

    return QJsonObject{
        {QStringLiteral("software"), report.software},
        {QStringLiteral("created_utc"), report.createdUtc},
        {QStringLiteral("command"), report.command},
        {QStringLiteral("watch"), QString::fromLatin1(watchName(report.watch))},
        {QStringLiteral("scan_only"), report.scanOnly},
        {QStringLiteral("settings_source"), report.settingsSource},
        {QStringLiteral("warmup_enabled"), report.warmupEnabled},
        {QStringLiteral("detection"), detJson},
        {QStringLiteral("capture"), capJson},
        {QStringLiteral("auto_tune"), autoTuneJson},
        {QStringLiteral("summary"), QJsonObject{
            {QStringLiteral("recordings"), static_cast<int>(report.results.size())},
            {QStringLiteral("ok"), okCount},
            {QStringLiteral("needs_manual_k"), manualKCount},
            {QStringLiteral("errors"), errorCount},
            {QStringLiteral("skipped"), skippedCount},
            {QStringLiteral("candidates"), totalCandidates},
            {QStringLiteral("clips_saved"), totalClipsSaved},
        }},
        {QStringLiteral("recordings"), recordings},
    };
}

bool loadExistingBatchResults(const QString& outputDir,
    std::map<QString, CliRecordingResult>& completedByKeyOut, QString& warning)
{
    completedByKeyOut.clear();
    warning.clear();
    const QString path = QDir(outputDir).filePath(QStringLiteral("batch_summary.json"));
    if (!QFileInfo::exists(path))
        return true;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        warning = QString("Could not read existing %1 for --resume: %2").arg(path, file.errorString());
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
    {
        warning = QString("Existing %1 is not valid JSON (%2); starting fresh.").arg(path, parseError.errorString());
        return false;
    }
    const QJsonArray arr = doc.object().value(QStringLiteral("recordings")).toArray();
    for (const QJsonValue& val : arr)
    {
        if (!val.isObject()) continue;
        CliRecordingResult rec = recordingFromJson(val.toObject());
        if (rec.status == QStringLiteral("ok") && !rec.canonicalKey.isEmpty())
            completedByKeyOut[rec.canonicalKey] = std::move(rec);
    }
    return true;
}

bool writeCliBatchOutputs(const QString& outputDir, const CliBatchReport& report, QString& error)
{
    error.clear();
    if (!QDir().mkpath(outputDir))
    {
        error = QString("Could not create output directory: %1").arg(outputDir);
        return false;
    }
    const QDir dir(outputDir);

    const QByteArray jsonBytes = QJsonDocument(batchReportToJson(report)).toJson(QJsonDocument::Indented);
    if (!writeTextAtomic(dir.filePath(QStringLiteral("batch_summary.json")), jsonBytes, error)) return false;

    const QByteArray summaryCsv = buildSummaryCsv(report).toUtf8();
    if (!writeTextAtomic(dir.filePath(QStringLiteral("batch_summary.csv")), summaryCsv, error)) return false;

    const QByteArray candidatesCsv = buildCandidatesCsv(report).toUtf8();
    if (!writeTextAtomic(dir.filePath(QStringLiteral("batch_candidates.csv")), candidatesCsv, error)) return false;

    const QByteArray htmlBytes = buildBatchReportHtml(report).toUtf8();
    if (!writeTextAtomic(dir.filePath(QStringLiteral("batch_report.html")), htmlBytes, error)) return false;

    return true;
}
