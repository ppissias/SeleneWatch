#include "nightly_report.h"
#include "recording/event_metadata.h"
#include "nightly_report_style.h"

#include "recording/clip_groups.h"
#include "recording/clip_overview.h"
#include "recording/metadata_text.h"
#include "recording/moon_report.h"
#include "recording/report_cards.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QTextStream>
#include <QtCore/QTimeZone>
#include <QtCore/QUrl>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

using ReportCards::artifactLabels;
using ReportCards::h;
using ReportCards::readableTime;
using ReportCards::shortTime;
using ReportCards::timeOf;
using ReportCards::url;

namespace {
using namespace EventMetadata;

QString link(const QDir& root, const QString& file, const QString& title)
{
    if (!QFileInfo(root.filePath(file)).isFile()) return {};
    return reportFileLinkHtml(file, title);
}

QString openLink(const QDir& root, const QString& file, const QString& action, const QString& title)
{
    if (!QFileInfo(root.filePath(file)).isFile()) return {};
    return reportOpenLinkHtml(file, action, title);
}

QString duration(double seconds)
{
    const qint64 n = qRound64(seconds);
    return QString("%1h %2m %3s").arg(n / 3600).arg(n / 60 % 60).arg(n % 60);
}

// Feature-75: what the detector followed, from the patch lines. None for a
// clip saved before them, which is then grouped with the overview's run.
struct Journal
{
    QStringList starts, changes, exceptions, pending;
    QMap<QString, int> outcomes;
    int automatic = 0, manual = 0;
    // Feature-104: why the clip of a possible faint flash is not there, by the find's number.
    QMap<QString, QString> faintNotSaved;
};

QString triggerKey(const QString& line)
{
    return field(line, "record_id") + "|" + field(line, "trigger_frame_index") + "|" + field(line, "kind");
}

Journal journal(QFile& file)
{
    Journal j;
    const auto addException = [&](const QString& line, const QString& reason) {
        QString when = line.section(' ', 0, 0);
        if (const auto offset = field(line, "relative_s"); !offset.isEmpty())
            when += " (+" + offset + " s)";
        if (field(line, "timing_estimated") == "yes") when += " (estimated)";
        QStringList details{when, reason};
        details.append(artifactLabels(line));
        j.exceptions << details.join(" · ");
    };
    // A find of a faint search is no trigger. Its own section says what became of it.
    const auto count = [&](const QString& line, const QString& notSaved) {
        const QString kind = field(line, "kind");
        if (kind == "faint")
        {
            if (!notSaved.isEmpty()) j.faintNotSaved[field(line, "faint_id")] = notSaved;
            return;
        }
        if (kind == "streak")
        {
            if (!notSaved.isEmpty()) addException(line, "Faint meteor " + field(line, "streak_id") + ": " + notSaved);
            return;
        }
        if (kind == "manual") ++j.manual; else ++j.automatic;
        if (!notSaved.isEmpty()) addException(line, notSaved);
    };
    QTextStream in(&file);
    while (!in.atEnd())
    {
        const QString line = in.readLine();
        const QString kind = line.section(' ', 1, 1);
        if (kind == "session_start") j.starts << line;
        else if (kind == "exposure_change" || kind.startsWith("recording_")) j.changes << line;
        else if (kind == "candidate_pending" || kind == "manual_pending" || kind == "faint_pending" || kind == "streak_pending") j.pending << line;
        else if (line.contains(" not_saved=") || line.contains(" clip="))
        {
            ++j.outcomes[triggerKey(line)];
            count(line, line.section(" not_saved=", 1));
        }
    }
    for (const QString& line : j.pending)
    {
        auto& matches = j.outcomes[triggerKey(line)];
        if (matches > 0) { --matches; continue; }
        count(line, "outcome unknown");
    }
    return j;
}

QString activity(const QString& line)
{
    const QString action = line.section(' ', 1, 1);
    QString description;
    if (action == "monitoring_start") description = "Monitoring began";
    else if (action == "monitoring_stop") description = "Monitoring ended (" + line.section(" reason=", 1) + ")";
    else if (action == "processing_near_start") description = "Processing near capacity";
    else if (action == "processing_near_end") description = "Processing warning ended";
    else if (action == "recording_start") description = "Continuous recording began (" + field(line,"started_by") + ")";
    else if (action == "recording_stop") description = "Continuous recording ended (" + field(line,"ended") + ")";
    // Feature-32: what the mount did when the session ended by itself.
    else if (action == "mount_at_end") description = "At the end, the mount: " + field(line, "result");
    else if (action == "exposure_change") description = "Sky follower adjusted exposure and gain: " + line.section(" exposure_ms=", 1).section(" reason=",0,0);
    else if (action == "detector_change") description = "Detector settings changed: K " + field(line, "sigma") + ", patch " + field(line, "min_pixels") + "–" + field(line, "max_pixels") + " px";
    else if (action == "timelapse_start") description = "Watch time-lapse started (every " + field(line, "interval_s") + " s)";
    else if (action == "timelapse_stop") description = "Watch time-lapse ended (" + field(line, "frames") + " frames, " + field(line, "reason") + ")";
    else description = line.section(' ',1);
    return h(readableTime(line.section(' ',0,0))) + " &middot; " + h(description);
}

QString watchDisplayName(const QString& watch)
{
    if (watch == "moon_flashes") return "Moon impact flashes";
    if (watch == "moon_shadows") return "Moon / Sun shadows";
    if (watch == "sky") return "Sky watch (fast)";
    if (watch == "sky_slow") return "Sky watch (slow)";
    return watch;
}

bool hasRealValue(const QString& value)
{
    return !value.isEmpty() && value != "unknown" && value != "not entered";
}

void kvRow(QTextStream& out, const QString& label, const QString& value, const char* cssClass = nullptr)
{
    if (value.isEmpty()) return;
    out << "<tr><th>" << h(label) << "</th><td";
    if (cssClass) out << " class='" << cssClass << "'";
    out << ">" << h(value) << "</td></tr>";
}

// Multi-hour safe summary of guiding.txt: running statistics over every line,
// plus up to kGuideChartBins fixed time buckets for the offline SVG drift plot.
constexpr int kGuideChartBins = 300;

struct GuideBin
{
    int valid{0};
    int lost{0};
    double minDx{0}, maxDx{0}, sumDx{0};
    double minDy{0}, maxDy{0}, sumDy{0};
};

struct GuidingSummary
{
    bool present{false};
    QString mountName;
    QString calibrated;
    QString westVector, northVector;
    double tolerancePx{0};
    double giveUpPx{0};
    double gain{0};
    int maxPulseMs{0};
    double settleS{0};

    qint64 firstOffsetMs{0}, lastOffsetMs{0};
    uint64_t validSamples{0}, lostSamples{0};
    double sumDx2{0}, sumDy2{0}, sumR2{0};
    double maxAbsDx{0}, maxAbsDy{0}, maxR{0};
    uint64_t guidePulses{0};
    uint64_t totalGuidePulseMs{0};
    uint64_t lockLosses{0};

    std::array<GuideBin, kGuideChartBins> bins{};
    int usedBins{0};
};

// The names that guiding writes for its lock (lockStateName in guiding/, which
// recording/ does not depend on). Every loss begins with a search.
constexpr const char* kLockHeld = "locked";
constexpr const char* kLockLost = "lock lost, searching";

// Two-pass streaming read so even a 12-hour guiding.txt (~43,000 lines) uses
// constant memory and emits at most kGuideChartBins SVG buckets.
GuidingSummary inspectGuiding(const QString& filePath)
{
    GuidingSummary g;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return g;
    g.present = true;

    const auto parseOffset = [](const QString& line, qint64& msOut, double& dxOut, double& dyOut, bool& validOut) {
        const QDateTime dt = QDateTime::fromString(line.section(' ', 0, 0), Qt::ISODateWithMs);
        if (!dt.isValid()) return false;
        msOut = dt.toMSecsSinceEpoch();
        const QString state = field(line, "state");
        const QString validStr = field(line, "valid");
        const QString dxStr = field(line, "dx");
        const QString dyStr = field(line, "dy");
        bool okX = false, okY = false;
        dxOut = dxStr.toDouble(&okX);
        dyOut = dyStr.toDouble(&okY);
        validOut = okX && okY && validStr == "yes" && state == kLockHeld;
        return true;
    };

    // Pass 1: settings, pulse/loss counters, time span, and exact RMS/peak stats.
    {
        QTextStream in(&file);
        while (!in.atEnd())
        {
            const QString line = in.readLine();
            const QString kind = line.section(' ', 1, 1);
            if (kind == "guide_mount_connect")
            {
                const QString m = field(line, "name");
                if (!m.isEmpty()) g.mountName = m;
            }
            else if (kind == "guide_config" || kind == "guide_start")
            {
                if (const QString m = field(line, "mount"); !m.isEmpty() && m != "none") g.mountName = m;
                if (const QString cal = field(line, "calibrated"); !cal.isEmpty()) g.calibrated = cal;
                if (const QString w = field(line, "west_px_per_s"); !w.isEmpty()) g.westVector = w;
                if (const QString n = field(line, "north_px_per_s"); !n.isEmpty()) g.northVector = n;
                if (const QString v = field(line, "tolerance_px"); !v.isEmpty()) g.tolerancePx = v.toDouble();
                if (const QString v = field(line, "give_up_px"); !v.isEmpty()) g.giveUpPx = v.toDouble();
                if (const QString v = field(line, "gain"); !v.isEmpty()) g.gain = v.toDouble();
                if (const QString v = field(line, "max_pulse_ms"); !v.isEmpty()) g.maxPulseMs = v.toInt();
                if (const QString v = field(line, "settle_s"); !v.isEmpty()) g.settleS = v.toDouble();
            }
            else if (kind == "guide_calibration")
            {
                g.calibrated = "yes";
                if (const QString w = field(line, "west_px_per_s"); !w.isEmpty()) g.westVector = w;
                if (const QString n = field(line, "north_px_per_s"); !n.isEmpty()) g.northVector = n;
            }
            else if (kind == "guide_pulse")
            {
                if (field(line, "purpose") == "calibration") continue;
                ++g.guidePulses;
                g.totalGuidePulseMs += static_cast<uint64_t>(std::max(0, field(line, "ms").toInt()));
            }
            else if (kind == "guide_state")
            {
                if (field(line, "state") == kLockLost) ++g.lockLosses;
            }
            else if (kind == "guide_offset")
            {
                qint64 ms = 0;
                double dx = 0, dy = 0;
                bool valid = false;
                if (!parseOffset(line, ms, dx, dy, valid)) continue;
                if (g.validSamples + g.lostSamples == 0) g.firstOffsetMs = g.lastOffsetMs = ms;
                else
                {
                    g.firstOffsetMs = std::min(g.firstOffsetMs, ms);
                    g.lastOffsetMs = std::max(g.lastOffsetMs, ms);
                }
                if (valid)
                {
                    ++g.validSamples;
                    g.sumDx2 += dx * dx;
                    g.sumDy2 += dy * dy;
                    const double r2 = dx * dx + dy * dy;
                    g.sumR2 += r2;
                    g.maxAbsDx = std::max(g.maxAbsDx, std::abs(dx));
                    g.maxAbsDy = std::max(g.maxAbsDy, std::abs(dy));
                    g.maxR = std::max(g.maxR, std::sqrt(r2));
                }
                else
                {
                    ++g.lostSamples;
                }
            }
        }
    }

    // Pass 2: stream offsets into fixed buckets for the SVG drift chart.
    const qint64 spanMs = g.lastOffsetMs - g.firstOffsetMs;
    if (g.validSamples + g.lostSamples >= 2 && spanMs > 0 && file.seek(0))
    {
        const int numBins = static_cast<int>(std::min<uint64_t>(kGuideChartBins, g.validSamples + g.lostSamples));
        g.usedBins = std::max(2, numBins);
        QTextStream in(&file);
        while (!in.atEnd())
        {
            const QString line = in.readLine();
            if (line.section(' ', 1, 1) != "guide_offset") continue;
            qint64 ms = 0;
            double dx = 0, dy = 0;
            bool valid = false;
            if (!parseOffset(line, ms, dx, dy, valid)) continue;
            const double frac = static_cast<double>(ms - g.firstOffsetMs) / static_cast<double>(spanMs);
            const int b = std::clamp(static_cast<int>(frac * g.usedBins), 0, g.usedBins - 1);
            GuideBin& bin = g.bins[static_cast<size_t>(b)];
            if (valid)
            {
                if (bin.valid == 0)
                {
                    bin.minDx = bin.maxDx = dx;
                    bin.minDy = bin.maxDy = dy;
                }
                else
                {
                    bin.minDx = std::min(bin.minDx, dx);
                    bin.maxDx = std::max(bin.maxDx, dx);
                    bin.minDy = std::min(bin.minDy, dy);
                    bin.maxDy = std::max(bin.maxDy, dy);
                }
                bin.sumDx += dx;
                bin.sumDy += dy;
                ++bin.valid;
            }
            else
            {
                ++bin.lost;
            }
        }
    }
    return g;
}

void writeGuidingChart(QTextStream& out, const GuidingSummary& g)
{
    if (g.usedBins < 2 || g.validSamples < 2) return;
    const double rmsTotal = std::sqrt(g.sumR2 / static_cast<double>(g.validSamples));
    const double peakAxis = std::max(g.maxAbsDx, g.maxAbsDy);
    const double capLimit = std::max({25.0, g.tolerancePx * 3.0, rmsTotal * 6.0});
    double yLimit = std::max({2.0, g.tolerancePx * 1.35, std::min(peakAxis * 1.15, capLimit)});
    // Round yLimit up to a clean tick value.
    if (yLimit <= 5.0) yLimit = std::ceil(yLimit);
    else if (yLimit <= 20.0) yLimit = std::ceil(yLimit / 2.0) * 2.0;
    else yLimit = std::ceil(yLimit / 5.0) * 5.0;
    const bool clipped = peakAxis > yLimit;

    constexpr double kW = 760.0, kH = 212.0;
    constexpr double kLeft = 52.0, kRight = 746.0, kTop = 14.0, kBot = 178.0;
    const double plotW = kRight - kLeft;
    const double plotH = kBot - kTop;
    const double midY = kTop + plotH * 0.5;
    const auto yOf = [&](double val) {
        const double clamped = std::clamp(val, -yLimit, yLimit);
        return midY - (clamped / yLimit) * (plotH * 0.5);
    };
    const double binW = plotW / static_cast<double>(g.usedBins);
    const auto xCenter = [&](int i) { return kLeft + (static_cast<double>(i) + 0.5) * binW; };

    out << "<div class='guideChart'><svg viewBox='0 0 " << kW << " " << kH
        << "' role='img' aria-label='Guiding offset over time'>";
    // Grid and zero baseline.
    out << "<rect x='" << kLeft << "' y='" << kTop << "' width='" << plotW << "' height='" << plotH
        << "' fill='#091018' stroke='#263844' stroke-width='1'/>"
        << "<line x1='" << kLeft << "' y1='" << midY << "' x2='" << kRight << "' y2='" << midY
        << "' stroke='#344954' stroke-width='1'/>";
    // Lock-loss shading.
    for (int i = 0; i < g.usedBins; ++i)
    {
        if (g.bins[static_cast<size_t>(i)].lost > 0)
        {
            out << "<rect x='" << QString::number(kLeft + i * binW, 'f', 1) << "' y='" << kTop
                << "' width='" << QString::number(std::max(1.5, binW), 'f', 1) << "' height='" << plotH
                << "' fill='#f78c6b' fill-opacity='0.18'/>";
        }
    }
    // Tolerance dashed reference lines.
    if (g.tolerancePx > 0 && g.tolerancePx <= yLimit)
    {
        const double yt = yOf(g.tolerancePx), yb = yOf(-g.tolerancePx);
        out << "<line x1='" << kLeft << "' y1='" << QString::number(yt, 'f', 1) << "' x2='" << kRight
            << "' y2='" << QString::number(yt, 'f', 1) << "' stroke='#8fb3c4' stroke-dasharray='4 4' stroke-opacity='0.65'/>"
            << "<line x1='" << kLeft << "' y1='" << QString::number(yb, 'f', 1) << "' x2='" << kRight
            << "' y2='" << QString::number(yb, 'f', 1) << "' stroke='#8fb3c4' stroke-dasharray='4 4' stroke-opacity='0.65'/>";
    }
    // Min-max vertical bands per bin so spikes in a multi-hour session remain visible.
    const auto drawBandAndLine = [&](bool isDx, const char* strokeColor) {
        QString rangePath, linePath;
        int lastPopulated = -10;
        for (int i = 0; i < g.usedBins; ++i)
        {
            const GuideBin& bin = g.bins[static_cast<size_t>(i)];
            if (bin.valid == 0) continue;
            const double x = xCenter(i);
            const double lo = isDx ? bin.minDx : bin.minDy;
            const double hi = isDx ? bin.maxDx : bin.maxDy;
            const double avg = (isDx ? bin.sumDx : bin.sumDy) / static_cast<double>(bin.valid);
            if (bin.valid > 1 && std::abs(hi - lo) > 0.05)
                rangePath += QString("M%1,%2V%3").arg(x, 0, 'f', 1).arg(yOf(hi), 0, 'f', 1).arg(yOf(lo), 0, 'f', 1);
            const char cmd = (i - lastPopulated <= 2) ? 'L' : 'M';
            linePath += QString("%1%2,%3").arg(cmd).arg(x, 0, 'f', 1).arg(yOf(avg), 0, 'f', 1);
            lastPopulated = i;
        }
        if (!rangePath.isEmpty())
            out << "<path d='" << rangePath << "' stroke='" << strokeColor << "' stroke-width='"
                << QString::number(std::max(1.5, binW), 'f', 1) << "' stroke-opacity='0.28' fill='none'/>";
        if (!linePath.isEmpty())
            out << "<path d='" << linePath << "' stroke='" << strokeColor << "' stroke-width='1.5' fill='none'/>";
    };
    drawBandAndLine(true, "#86e0c4");
    drawBandAndLine(false, "#ffd166");

    // Y-axis labels.
    out << "<g fill='#afc3ca' font-size='11' font-family='Segoe UI,system-ui,sans-serif' text-anchor='end'>"
        << "<text x='" << kLeft - 6 << "' y='" << kTop + 9 << "'>+" << QString::number(yLimit, 'g', 4) << " px</text>"
        << "<text x='" << kLeft - 6 << "' y='" << midY + 4 << "'>0</text>"
        << "<text x='" << kLeft - 6 << "' y='" << kBot << "'>-" << QString::number(yLimit, 'g', 4) << " px</text></g>";
    // X-axis UTC timestamps (start, midpoint, end).
    const auto fmtUtc = [](qint64 ms) { return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()).toString("HH:mm:ss"); };
    const qint64 midMs = g.firstOffsetMs + (g.lastOffsetMs - g.firstOffsetMs) / 2;
    out << "<g fill='#afc3ca' font-size='11' font-family='Segoe UI,system-ui,sans-serif'>"
        << "<text x='" << kLeft << "' y='" << kH - 12 << "' text-anchor='start'>" << fmtUtc(g.firstOffsetMs) << " UTC</text>"
        << "<text x='" << (kLeft + kRight) * 0.5 << "' y='" << kH - 12 << "' text-anchor='middle'>"
        << fmtUtc(midMs) << " UTC (" << duration(static_cast<double>(g.lastOffsetMs - g.firstOffsetMs) / 1000.0) << ")</text>"
        << "<text x='" << kRight << "' y='" << kH - 12 << "' text-anchor='end'>" << fmtUtc(g.lastOffsetMs) << " UTC</text></g>"
        << "</svg><div class='legend'>"
        << "<span><i class='swatch' style='background:#86e0c4'></i>dx (mean &amp; min–max)</span>"
        << "<span><i class='swatch' style='background:#ffd166'></i>dy (mean &amp; min–max)</span>";
    if (g.tolerancePx > 0)
        out << "<span><i class='swatch' style='background:#8fb3c4'></i>±" << QString::number(g.tolerancePx, 'g', 4) << " px tolerance</span>";
    if (g.lostSamples > 0)
        out << "<span><i class='swatch box' style='background:rgba(247,140,107,.45)'></i>lock lost</span>";
    if (clipped)
        out << "<span class='hint'>Chart clamped to ±" << QString::number(yLimit, 'g', 4)
            << " px (peak " << QString::number(peakAxis, 'f', 1) << " px)</span>";
    out << "</div></div>";
}

QString formatExposure(const QString& raw)
{
    static const QRegularExpression usRe(R"(^\s*(\d+(?:\.\d+)?)\s*us\s*$)", QRegularExpression::CaseInsensitiveOption);
    if (const auto m = usRe.match(raw); m.hasMatch())
    {
        const double us = m.captured(1).toDouble();
        if (us >= 1000.0) return QString::number(us / 1000.0, 'f', 1) + " ms";
    }
    return raw;
}

QString formatRoi(const QString& raw)
{
    static const QRegularExpression roiRe(R"((?:ROI\s+)?x=(\d+)\s+y=(\d+)\s+width=(\d+)\s+height=(\d+))");
    if (const auto m = roiRe.match(raw); m.hasMatch())
        return QString("%1 × %2 at (%3, %4)").arg(m.captured(3), m.captured(4), m.captured(1), m.captured(2));
    return raw;
}

QString conditions(const QString& line)
{
    QStringList values;
    for (const QString key : {"camera", "exposure", "gain", "offset", "binning", "roi", "observer", "site", "clock_check", "playback"})
    {
        QString value = field(line, key);
        if (value.isEmpty()) continue;
        if (key == "clock_check") value = QString::fromStdString(clockCheckSummary(value.toStdString()));
        else if (key == "exposure") value = formatExposure(value);
        else if (key == "roi") value = formatRoi(value);
        values << h(key) + " <b>" + h(value) + "</b>";
    }
    return values.join(" · ");
}

// Plot only paired start/stop boundaries. A legacy opening time alone does
// not establish an interval. Host-clock changes can also disallow a UTC plot.
void coverageStrip(QTextStream& out, const QStringList& lines)
{
    QList<QPair<qint64,qint64>> intervals;
    QDateTime start;
    for (const auto& line : lines)
    {
        const auto time = QDateTime::fromString(line.section(' ',0,0), Qt::ISODateWithMs);
        if (line.contains(" monitoring_start ")) start = time;
        else if (line.contains(" monitoring_stop ") && start.isValid() && time > start)
        {
            intervals.append({start.toMSecsSinceEpoch(), time.toMSecsSinceEpoch()});
            start = {};
        }
    }
    if (intervals.isEmpty()) return;
    const qint64 origin = intervals.first().first;
    const double span = static_cast<double>(intervals.last().second - origin);
    if (span <= 0) return;
    out << "<div class='coverage' aria-label='Recorded monitoring intervals'>";
    for (const auto& [a,b] : intervals)
    {
        if (a < origin || b > intervals.last().second) continue;
        out << "<span style='left:" << 100 * (a-origin)/span << "%;width:" << 100 * (b-a)/span
            << "%' title='" << duration((b-a)/1000.0) << " monitored'></span>";
    }
    out << "</div><small>Green · Monitoring active &nbsp; / &nbsp; Grey · Between intervals</small>";
}

const std::vector<ClipGroup> kGroupOrder = {ClipGroup::Brief, ClipGroup::Wide, ClipGroup::Other, ClipGroup::Moving, ClipGroup::Faint};

// Feature-100: what the faint search listed. Spots that came back at one place
// on the Moon are probably the ground, so they are folded away.
struct FaintFinds
{
    QStringList single, repeated;
    QString end;
    bool present{false};
    QMap<QString, QString> noClip; // The reason for each find without a clip.
    QSet<QString> held;            // Find IDs already covered by an existing clip.
};

FaintFinds readFaintFinds(const QDir& root)
{
    FaintFinds finds;
    QFile file(root.filePath("faint/faint.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return finds;
    finds.present = true;
    QStringList all;
    while (!file.atEnd())
    {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith('#')) continue;
        if (line.contains(" possible id=")) all << line;
        else if (line.contains(" clip id=") && field(line, "result") == "none") finds.noClip[field(line, "id")] = field(line, "reason");
        else if (line.contains(" clip id=") && field(line, "result") == "held") finds.held.insert(field(line, "id"));
        else if (line.contains(" end searched_frames=")) finds.end = line;
    }
    // Lists from before Feature-126 name only the place on the camera.
    const auto place = [](const QString& line, const QString& axis) {
        const QString ground = field(line, "ground_" + axis);
        return (ground.isEmpty() ? field(line, axis) : ground).toInt();
    };
    const auto samePlace = [&place](const QString& a, const QString& b) {
        return std::abs(place(a, "x") - place(b, "x")) <= 12 && std::abs(place(a, "y") - place(b, "y")) <= 12;
    };
    for (const QString& line : all)
        (std::count_if(all.begin(), all.end(), [&](const QString& other) { return samePlace(line, other); }) > 1
            ? finds.repeated : finds.single) << line;
    // The strongest first.
    for (QStringList* list : {&finds.single, &finds.repeated})
        std::stable_sort(list->begin(), list->end(), [](const QString& a, const QString& b) {
            return field(a, "score").toDouble() > field(b, "score").toDouble();
        });
    return finds;
}

// Feature-104: the event with the find's clip, or why it has none.
QString faintClipText(const QString& find, const FaintFinds& finds, const QMap<QString, size_t>& events, const Journal& journal)
{
    const QString id = field(find, "id");
    if (const auto event = events.constFind(id); event != events.cend())
        return QString("Clip: <a class='indexJump' href='#event-%1'>event %2</a>%3").arg(*event).arg(*event + 1)
            .arg(finds.held.contains(id) ? QStringLiteral(" (already covered by this clip)") : QString());
    const QString reason = finds.noClip.value(id);
    QString why;
    if (const QString notSaved = journal.faintNotSaved.value(id); !notSaved.isEmpty()) why = notSaved;
    else if (reason == "left_memory") why = "the flash was no longer in memory when the search had decided. A larger RAM ceiling keeps more frames";
    else if (reason == "watch_ended") why = "Monitoring ended before the search had decided";
    else why = "the reason is not recorded";
    return "No clip: " + h(why) + ".";
}

void writeFaintFinds(QTextStream& out, const QDir& root, const FaintFinds& finds, const QMap<QString, size_t>& events, const Journal& journal)
{
    constexpr qsizetype kMostShown = 40;
    const QString problem = finds.end.section(" problem=\"", 1).section('"', 0, 0);
    // The search is on for every camera, but not every camera suits it.
    if (!problem.isEmpty() && field(finds.end, "searched_frames") == "0")
    {
        out << "<section id='faint'><h2>Possible faint flashes</h2><p class='hint'>Not searched. " << h(problem) << "</p></section>";
        return;
    }
    out << "<section id='faint'><h2>Possible faint flashes</h2><p class='hint'>Spots with the shape of a point of light, from "
           "a search that goes fainter than the live detection. Look under <a href='#findings'>Events</a> for saved clips. "
           "Several finds can share one clip. One telescope alone cannot tell a faint spot "
           "from noise: ask whether a second one saw light at the same second and place.</p>";
    const auto list = [&](const QStringList& lines) {
        for (const QString& line : lines.mid(0, kMostShown))
        {
            const QString png = field(line, "png");
            out << "<div class='configCard' id='faint-" << h(field(line, "id")) << "'><h3>" << h(readableTime(line.section(' ', 0, 0)))
                << "</h3><p>Score " << h(field(line, "score"))
                << " · " << h(field(line, "height_adu")) << " ADU above a background of " << h(field(line, "background_adu"))
                << " · pixel (" << h(field(line, "x")) << ", " << h(field(line, "y")) << ")"
                << (field(line, "frames_summed") == "3" ? " · seen only in the sum of three frames" : "")
                << (field(line, "contains_test_signal") == "yes" ? " · contains a test signal" : "") << "</p>";
            if (const QString after = field(line, "ended_after"); !after.isEmpty())
                out << "<p>Only " << h(after) << " frames after it. That is too few to see whether the light stays or flickers, so no group was told.</p>";
            if (!png.isEmpty())
                out << "<img loading='lazy' style='max-width:100%' alt='The place on seven frames, from two before the flash to four after it' src='faint/"
                    << h(png) << "'>";
            out << "<p>" << faintClipText(line, finds, events, journal) << "</p></div>";
        }
        if (lines.size() <= kMostShown) return;
        // Their events lead to these numbers.
        QStringList weaker;
        for (const QString& line : lines.mid(kMostShown))
            weaker << "<span id='faint-" + h(field(line, "id")) + "'>" + h(field(line, "id")) + "</span>";
        out << "<p>" << weaker.size() << " weaker ones are in " << link(root, "faint/faint.txt", "faint.txt") << ": " << weaker.join(", ") << "</p>";
    };
    if (finds.single.isEmpty())
        out << (finds.repeated.isEmpty() ? "<p>No faint finds.</p>" : "<p>All finds occurred at repeated positions.</p>");
    list(finds.single);
    if (!finds.repeated.isEmpty())
    {
        out << "<details class='folded'><summary>" << finds.repeated.size() << " came back at the same place</summary>";
        list(finds.repeated);
        out << "</details>";
    }
    if (!finds.end.isEmpty())
    {
        const auto count = [&](const char* key) { return field(finds.end, key); };
        out << "<p class='hint'>" << h(count("searched_frames")) << " frames searched, " << h(count("skipped_frames"))
            << " skipped because the computer was busy, " << h(count("disturbed_frames")) << " too disturbed to judge.<br>Spots left out: too sharp for light "
               "through the telescope: " << h(count("sharp")) << "; irregular shape: " << h(count("irregular")) << "; moving in a line: "
            << h(count("satellites")) << "; stayed or flickered: " << h(count("lasting")) << ".</p>";
        if (!problem.isEmpty()) out << "<p class='warn'>The search stopped early: " << h(problem) << "</p>";
        const QString advice = finds.end.section(" advice=\"", 1).section('"', 0, 0);
        if (!advice.isEmpty()) out << "<p class='warn'>" << h(advice) << "</p>";
    }
    else out << "<p class='warn'>The search did not end properly, so this list may be incomplete.</p>";
    out << "<p class='hint'>" << link(root, "faint/faint.txt", "All values (faint.txt)") << "</p></section>";
}

// Feature-148: what the search for faint meteors did during the watch. Its clips are among the events.
void writeFaintMeteors(QTextStream& out, const QDir& root)
{
    QFile file(root.filePath("faint_meteors.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QStringList withoutClip;
    int finds = 0;
    QString end;
    while (!file.atEnd())
    {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.contains(" end searched_s=")) end = line;
        if (!line.contains(" find id=")) continue;
        ++finds;
        if (field(line, "result") == "none")
            withoutClip << readableTime(line.section(' ', 0, 0)) + (field(line, "reason") == "left_memory"
                ? ": its frames had left the memory. A larger RAM ceiling keeps more of them" : ": Monitoring ended before");
    }
    out << "<section id='faint-meteors'><h2>Faint meteors</h2><p>The search for meteors that are too faint for the detector found <b>" << finds
        << (finds == 1 ? "</b> light" : "</b> lights") << " that moved on evenly over three pictures or more. Each one with a clip is among the "
           "<a href='#findings'>events</a>, where the detector may have seen it too. A bird, an insect or an aircraft can look the same.</p>";
    if (end.isEmpty()) out << "<p class='warn'>The search did not end properly, so its list may be incomplete.</p>";
    else
    {
        const double frames = field(end, "frames").toDouble(), skipped = field(end, "skipped_frames").toDouble();
        out << "<p>It was able to find one for " << h(duration(field(end, "searched_s").toDouble())) << ". "
            << (skipped > 0 ? QString("%1 of %2 frames (%3%) were not searched, because the computer was busy.")
                .arg(skipped, 0, 'f', 0).arg(frames, 0, 'f', 0).arg(100 * skipped / std::max(1.0, frames), 0, 'f', 1) : QString("Every frame was searched.")) << "</p>";
        if (const QString problem = end.section(" problem=\"", 1).section('"', 0, 0); !problem.isEmpty())
            out << "<p class='warn'>The search stopped early: " << h(problem) << "</p>";
    }
    if (!withoutClip.isEmpty())
    {
        out << "<p class='warn'>Without a clip:</p><ul>";
        for (const QString& line : withoutClip) out << "<li>" << h(line) << "</li>";
        out << "</ul>";
    }
    out << "<p class='hint'>" << link(root, "faint_meteors.txt", "All values (faint_meteors.txt)") << "</p></section>";
}

// Feature-99: where the Moon was and how large it looked during a Moon watch.
// boundaries: the monitoring starts and stops, in host UTC.
void writeMoon(QTextStream& out, const QString& sessionStart, const QStringList& boundaries, const QList<Clip>& clips)
{
    out << "<section id='moon'><h2>The Moon during this watch</h2>";
    const auto number = [&](const QString& key) -> std::optional<double> {
        bool ok = false;
        const double value = field(sessionStart, key).toDouble(&ok);
        return ok ? std::optional(value) : std::nullopt;
    };
    const auto latitude = number("latitude_deg"), longitude = number("longitude_deg");
    // A played recording has its own time, which only its clips carry. The
    // host's clock says when it was played.
    QList<QDateTime> times;
    const auto note = [&times](const QString& text) {
        if (const QDateTime at = QDateTime::fromString(text, Qt::ISODateWithMs); at.isValid()) times << at;
    };
    if (field(sessionStart, "playback").isEmpty())
        for (const QString& line : boundaries) note(line.section(' ', 0, 0));
    else
        for (const Clip& clip : clips) note(timeOf(clip));
    if (!latitude || !longitude)
        out << "<p>Not calculated: the latitude and longitude of the site are not entered. They are under Settings → Site and instrument…</p>";
    else if (times.isEmpty())
        out << "<p>Not calculated: the recording has no capture time.</p>";
    else
    {
        const auto [first, last] = std::minmax_element(times.cbegin(), times.cend());
        const auto period = MoonReport::period(first->toStdSysMilliseconds(), last->toStdSysMilliseconds(),
            *latitude, *longitude, number("height_m").value_or(0));
        if (period.aboveHorizon())
            MoonReport::write(out, period, number("image_scale_arcsec_per_pixel"), "from the entered focal length and pixel size");
        else
            out << "<p>At this site and time the Moon was below the horizon. If this was a watch of the Moon, check the site and the clock.</p>";
    }
    out << "</section>";
}

// Feature-85: says that the watch saved patches the lunar artifact filter
// leaves out, how many there were, and where to turn that filter on. The
// configuration is a line with a "lunar_artifacts=" field.
QString keptArtifactsNote(const QString& configuration, const QList<Clip>& clips)
{
    if (field(configuration, "lunar_artifacts") != "keep") return {};
    int triggers = 0, explained = 0;
    for (const Clip& clip : clips)
        for (const QString& trigger : clip.triggers)
        {
            const QString line = " " + trigger;
            if (field(line, "kind") != "darkening") continue;
            ++triggers;
            if (field(line, "fresh_reference") == "yes" || field(line, "limb_motion") == "yes" || field(line, "ground_motion") == "yes")
                ++explained;
        }
    return QString("<p class='hint' id='keptArtifacts'><b>Lunar edge artifacts were kept.</b> %1 of the %2 dark patches are labelled "
        "<i>Newly exposed strip</i>, <i>Limb motion</i> or <i>Moving ground</i>. To leave such patches out, tick <b>Filter out "
        "lunar edge artifacts</b> in the Detection panel.</p>").arg(explained).arg(triggers);
}

void flashFilters(QTextStream& out, const std::vector<ReportCards::Event>& events)
{
    out << "<p class='hint'>Related clips are grouped into one event; a moving object tracked over many frames can have a single "
           "trigger. Filters can overlap, and <b>Faint search</b> counts separate faint entries.</p>"
           "<div class='flashFilters' role='group' aria-label='Filter lunar events'>";
    const auto button = [&](const QString& key, const QString& title, const QString& hint) {
        const auto count = std::count_if(events.begin(), events.end(), [&](const ReportCards::Event& ev) {
            return key.isEmpty() || ev.flashViews.contains(key);
        });
        int triggers = 0;
        for (const ReportCards::Event& ev : events)
            for (auto view = ev.viewTriggers.cbegin(); view != ev.viewTriggers.cend(); ++view)
                if (key.isEmpty() ? view.key() != "faint" : view.key() == key) triggers += view.value();
        const bool finds = key == "faint";
        out << "<button type='button' value='" << key << "' aria-pressed='" << (key.isEmpty() ? "true" : "false")
            << "' title='" << h(hint) << "'>" << title << " <b>" << count << "</b> <small>" << triggers
            << (finds ? (triggers == 1 ? " separate find" : " separate finds") : triggers == 1 ? " trigger" : " triggers") << "</small></button>";
    };
    button({}, "All events", "Every event, counted once, and every flash trigger.");
    button("high", "High confidence", "A strong candidate with at least 4σ in a Moon-aligned neighbour, at a sensor pixel "
        "that had not fired before. Independent confirmation is still needed.");
    button("review", "Review neighbouring light", "Inspect fainter or uncertain light before or after a hit, or a strong "
        "flash where the same sensor pixel fired before. Check the sensor warnings too.");
    button("moving", "Moving objects", "Motion measured across the event, a trigger on a fitted track, or triggers on one "
        "line across the watch.");
    button("other", "Other events", "Events with a flash trigger outside the three selections above, including those "
        "with limited evidence.");
    if (std::any_of(events.begin(), events.end(), [](const ReportCards::Event& ev) { return ev.flashViews.contains("faint"); }))
        button("faint", "Faint search", "Events with a possible faint flash. They are not counted as triggers, and most of "
            "them are noise until a second telescope confirms one.");
    out << "</div>";
}
} // namespace

QString writeNightlyReport(const QString& folder, QString& error)
{
    const QDir root(QFileInfo(folder).absoluteFilePath());
    QFile log(root.filePath("candidates.txt"));
    if (!log.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        error = "Cannot read monitoring journal: " + log.fileName();
        return {};
    }
    Journal j = journal(log);
    QList<Clip> recordings;
    for (const QString& name : QDir(root.filePath("recordings")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        recordings << inspect(root, "recordings/" + name, "recording.txt");

    ReportCards::Gallery gallery = ReportCards::buildGallery(root);
    const QList<Clip>& clips = gallery.clips;
    const std::vector<ReportCards::Event>& events = gallery.events;
    const QMap<ClipGroup, int>& counts = gallery.counts;
    const int likely = gallery.likely, uncertain = gallery.uncertain;
    QStringList filtered;
    for (const auto& f : gallery.filtered)
        filtered << "<li>" + link(root, f.path + "/event.txt", f.name) + " · " + h(f.reason)
            + " " + link(root, f.path + "/00_overview.png", "Overview") + "</li>";

    QStringList boundaries, detectorChanges;
    QString watchKind, detectorConfigLine, timelapseStartLine, timelapseStopLine;
    int starts = 0, ends = 0;
    bool transitEnded = false;
    double seconds = 0;
    uint64_t totalFrames = 0, totalFrameGaps = 0, totalSourceDrops = 0;
    uint64_t totalStabActive = 0, totalStabFallback = 0;
    uint64_t skippedShadows = 0;
    uint64_t limitedFits = 0, unsupportedFits = 0, limitedSearches = 0, timedFrames = 0;
    double processingMs = 0, pacedMs = 0, budgetMs = 0, peakLoad = 0, nearSeconds = 0;
    QStringList processingChanges;
    bool hasFrames = false, hasSourceDrops = false;
    QFile manifest(root.filePath("session.txt"));
    if (manifest.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QTextStream in(&manifest);
        while (!in.atEnd())
        {
            const QString line = in.readLine();
            if (line.contains(" monitoring_start "))
            {
                ++starts;
                boundaries << line;
                const QString watch = field(line, "watch");
                if (!watch.isEmpty() && watchKind.isEmpty()) watchKind = watch;
            }
            else if (line.contains(" monitoring_stop "))
            {
                ++ends;
                seconds += field(line, "seconds").toDouble();
                boundaries << line;
                if (const QString f = field(line, "frames"); !f.isEmpty())
                {
                    hasFrames = true;
                    totalFrames += f.toULongLong();
                    totalFrameGaps += field(line, "frame_gaps").toULongLong();
                }
                if (const QString sd = field(line, "source_drops"); !sd.isEmpty())
                {
                    hasSourceDrops = true;
                    totalSourceDrops += sd.toULongLong();
                }
                timedFrames += field(line, "processing_frames").toULongLong();
                processingMs += field(line, "processing_ms").toDouble();
                pacedMs += field(line, "processing_paced_ms").toDouble();
                budgetMs += field(line, "processing_budget_ms").toDouble();
                peakLoad = std::max(peakLoad, field(line, "processing_peak_pct").toDouble());
                nearSeconds += field(line, "processing_near_s").toDouble();
                limitedSearches += field(line, "limited_search_frames").toULongLong();
                skippedShadows += field(line, "skipped_shadow_frames").toULongLong();
                limitedFits += field(line, "limited_flash_frames").toULongLong();
                unsupportedFits += field(line, "unsupported_flash_frames").toULongLong();
                totalStabActive += field(line, "stab_active").toULongLong();
                totalStabFallback += field(line, "stab_fallback").toULongLong();
            }
            else if (line.endsWith(" processing_near_start") || line.endsWith(" processing_near_end"))
                processingChanges << line;
            else if (line.endsWith(" transit_end")) transitEnded = true;
            else if (line.contains(" mount_at_end ")) boundaries << line;
            else if (line.contains(" detector_config "))
            {
                if (detectorConfigLine.isEmpty()) detectorConfigLine = line;
            }
            else if (line.contains(" detector_change "))
            {
                detectorChanges << line;
                boundaries << line;
            }
            else if (line.contains(" timelapse_start "))
            {
                if (timelapseStartLine.isEmpty()) timelapseStartLine = line;
                boundaries << line;
            }
            else if (line.contains(" timelapse_stop "))
            {
                timelapseStopLine = line;
                boundaries << line;
            }
        }
    }
    const GuidingSummary guiding = inspectGuiding(root.filePath("guiding.txt"));
    const QString firstStart = j.starts.isEmpty() ? QString() : j.starts.front();
    std::optional<double> sessionArcsecPerPx;
    if (!firstStart.isEmpty())
    {
        bool ok = false;
        const double sc = field(firstStart, "image_scale_arcsec_per_pixel").toDouble(&ok);
        if (ok && sc > 0) sessionArcsecPerPx = sc;
    }
    if (!sessionArcsecPerPx && !clips.isEmpty()) sessionArcsecPerPx = arcsecPerPixelOf(clips.front());
    const bool hasTimelapse = !timelapseStartLine.isEmpty() || !timelapseStopLine.isEmpty()
        || QFileInfo(root.filePath("timelapse/timelapse.mp4")).isFile()
        || QFileInfo(root.filePath("timelapse/timelapse.txt")).isFile();
    const FaintFinds faint = readFaintFinds(root);
    const bool betweenBursts = root.dirName() == "transits";
    const bool shadowsOnly = gallery.shadowsOnly;
    const bool flashReport = gallery.flashReport;
    QDir parent = root;
    parent.cdUp();
    const QString targetName = parent.dirName();
    const QString first = j.starts.isEmpty() ? root.dirName() : j.starts.front().section(' ',0,0);
    const QString label = betweenBursts ? "Time-lapse transit" : targetName.compare("sky", Qt::CaseInsensitive) == 0 ? "Sky" :
        targetName.compare("moon", Qt::CaseInsensitive) == 0
            ? (shadowsOnly ? "Moon (or Sun) shadows" : "Moon")
            : "Monitoring";
    const bool moonWatch = betweenBursts || targetName.compare("moon", Qt::CaseInsensitive) == 0;
    // The timeline as it is now: the report later adds made-up lines to it.
    const QStringList moonTimes = boundaries.isEmpty() ? j.starts : boundaries;
    QSaveFile report(root.filePath("report.html"));
    if (!report.open(QIODevice::WriteOnly)) { error = report.errorString(); return {}; }
    QTextStream out(&report);
    out << "<!doctype html><html lang='en'><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
        << "<title>" << label << " watch · " << h(first) << "</title><style>"
        << QString::fromUtf8(reportBaseCss) << QString::fromUtf8(reportNightlyCss) << "</style>"
        << "<main><header><div class='brand'>SELENEWATCH &nbsp; / &nbsp; OBSERVING REPORT</div><h1>" << label << " watch</h1>"
        << "<p>" << h(shortTime(first, "dd MMM yyyy, HH:mm:ss")) << " &nbsp;·&nbsp; UTC</p>";
    if (likely || uncertain || !filtered.isEmpty())
    {
        out << "<p>Meteor filter · " << likely << " likely · " << uncertain << " uncertain, kept · "
            << filtered.size() << " recordings removed</p>";
        if (!filtered.isEmpty())
            out << "<details><summary>Filtered clips and reasons</summary><ul>" << filtered.join("") << "</ul></details>";
    }
    if (!clips.isEmpty())
    {
        QStringList parts;
        for (ClipGroup group : kGroupOrder)
            if (counts.value(group))
                parts << "<a href='#group-" + groupName(group) + "'>" + QString::number(counts.value(group)) + " " + groupName(group) + "</a>";
        out << "<p class='summary'>" << events.size() << (events.size() == 1 ? " event" : " events") << " in " << clips.size()
            << (clips.size() == 1 ? " clip" : " clips");
        if (flashReport) out << " · <a href='#findings'>Browse events</a>";
        else out << ": " << parts.join(" · ");
        out << "</p>";
    }
    // Feature-79: the clock at the top. A flash needs a second observer at
    // the same moment, so an unchecked clock is said first, not buried.
    if (const QString clock = field(firstStart, "clock_check"); !clock.isEmpty() && clock != "not made")
    {
        const auto warning = clockWarning(clock.toStdString());
        const QString summary = QString::fromStdString(clockCheckSummary(clock.toStdString()));
        out << "<p class='clock" << (warning.empty() ? "" : " warn") << "'>"
            << h(warning.empty() ? ("Clock: " + summary + ".") : QString::fromStdString(warning))
            << "</p>";
    }
    out << "</header><div class='stats'>";
    const auto metric = [&](const QString& value, const QString& name) {
        out << "<div><strong>" << h(value) << "</strong>" << h(name) << "</div>";
    };
    const bool completeCoverage = starts == ends && (starts > 0 || transitEnded);
    metric(completeCoverage ? duration(seconds) : "Unknown", "Monitoring time");
    metric(QString::number(events.size()), events.size() == 1 ? "Event" : "Events");
    metric(QString::number(clips.size()), clips.size() == 1 ? "Clip" : "Clips");
    metric(QString::number(j.automatic), j.automatic == 1 ? "Automatic trigger logged" : "Automatic triggers logged");
    if (j.manual) metric(QString::number(j.manual), j.manual == 1 ? "Manual save" : "Manual saves");
    if (!gallery.faintEvents.isEmpty())
        metric(QString::number(gallery.faintEvents.size()),
            gallery.faintEvents.size() == 1 ? "Faint find with a clip" : "Faint finds with a clip");
    if (!j.exceptions.isEmpty())
        metric(QString::number(j.exceptions.size()),
            j.exceptions.size() == 1 ? "Unsaved or unresolved trigger" : "Unsaved or unresolved triggers");
    if (hasFrames)
    {
        const double avgFps = seconds > 0.0 ? static_cast<double>(totalFrames) / seconds : 0.0;
        metric(QString("%1 (%2 fps)").arg(totalFrames).arg(avgFps, 0, 'f', 1), "Frames processed");
        if (totalFrameGaps > 0) metric(QString::number(totalFrameGaps), "Frame gaps");
    }
    if (guiding.validSamples > 0)
    {
        const double rmsTotal = std::sqrt(guiding.sumR2 / static_cast<double>(guiding.validSamples));
        QString rmsText = QString::number(rmsTotal, 'f', 2) + " px";
        if (sessionArcsecPerPx) rmsText += QString(" (%1″)").arg(rmsTotal * *sessionArcsecPerPx, 0, 'f', 2);
        metric(rmsText, "Guiding RMS");
    }
    out << "</div><nav><a href='#setup'>Setup</a><a href='#coverage'>Coverage</a>";
    if (moonWatch) out << "<a href='#moon'>The Moon</a>";
    out << "<a href='#findings'>Events</a>";
    if (guiding.present) out << "<a href='#guiding'>Guiding</a>";
    if (faint.present) out << "<a href='#faint'>Faint flashes</a>";
    if (QFileInfo::exists(root.filePath("faint_meteors.txt"))) out << "<a href='#faint-meteors'>Faint meteors</a>";
    if (hasTimelapse) out << "<a href='#timelapse'>Time-lapse</a>";
    if (!recordings.isEmpty()) out << "<a href='#recordings'>Recordings</a>";
    out << "<a href='#conditions'>Source files</a></nav>";

    // Setup & Configuration: Camera/Optics, Detector/Capture, and Timing/Stream Health.
    out << "<section id='setup'><h2>Setup &amp; configuration</h2><div class='configGrid'>";
    {
        // Card 1: Camera & Optics
        out << "<div class='configCard'><h3>Camera &amp; optics</h3><table class='kv'>";
        const auto sf = [&](const QString& key) { return field(firstStart, key); };
        if (hasRealValue(sf("camera"))) kvRow(out, "Camera", sf("camera"));
        QStringList expGain;
        if (hasRealValue(sf("exposure"))) expGain << formatExposure(sf("exposure"));
        if (hasRealValue(sf("gain"))) expGain << "gain " + sf("gain");
        if (hasRealValue(sf("offset"))) expGain << "offset " + sf("offset");
        if (!expGain.isEmpty()) kvRow(out, "Exposure / gain", expGain.join(" · "));
        QStringList geom;
        if (hasRealValue(sf("binning"))) geom << "bin " + sf("binning");
        if (hasRealValue(sf("roi"))) geom << "ROI " + formatRoi(sf("roi"));
        if (!geom.isEmpty()) kvRow(out, "Binning / ROI", geom.join(" · "));
        QStringList format;
        if (hasRealValue(sf("sensor_adc_bits"))) format << sf("sensor_adc_bits") + "-bit ADC";
        if (hasRealValue(sf("sample_layout"))) format << sf("sample_layout");
        if (!format.isEmpty()) kvRow(out, "Sample layout", format.join(" · "));
        QStringList usb;
        if (hasRealValue(sf("usb_bandwidth"))) usb << "USB " + sf("usb_bandwidth");
        if (hasRealValue(sf("high_speed"))) usb << "high-speed " + sf("high_speed");
        if (!usb.isEmpty()) kvRow(out, "Transfer", usb.join(" · "));
        QStringList optics;
        if (hasRealValue(sf("telescope"))) optics << sf("telescope");
        if (hasRealValue(sf("aperture_mm"))) optics << sf("aperture_mm") + " mm";
        if (hasRealValue(sf("focal_length_mm"))) optics << "f=" + sf("focal_length_mm") + " mm";
        if (!optics.isEmpty()) kvRow(out, "Telescope", optics.join(" · "));
        QStringList scale;
        if (hasRealValue(sf("pixel_size_um"))) scale << sf("pixel_size_um") + " µm";
        if (sessionArcsecPerPx) scale << QString::number(*sessionArcsecPerPx, 'f', 3) + "″/px";
        if (!scale.isEmpty()) kvRow(out, "Image scale", scale.join(" · "));
        QStringList who;
        if (hasRealValue(sf("observer"))) who << sf("observer");
        if (hasRealValue(sf("site"))) who << sf("site");
        if (!who.isEmpty()) kvRow(out, "Observer / site", who.join(" · "));
        if (hasRealValue(sf("playback"))) kvRow(out, "Playback", sf("playback"));
        const QString sw = hasRealValue(sf("software")) ? sf("software")
            : (!clips.isEmpty() ? clips.front().info.value("software") : QString());
        if (hasRealValue(sw)) kvRow(out, "Software", sw);
        out << "</table></div>";

        // Card 2: Detector & Capture (from session.txt detector_config, falling back to first clip for older watches).
        out << "<div class='configCard'><h3>Detector &amp; capture</h3><table class='kv'>";
        const QString detSrc = !detectorConfigLine.isEmpty() ? detectorConfigLine
            : (!clips.isEmpty() && !clips.front().triggers.isEmpty() ? (" " + clips.front().triggers.front()) : QString());
        const auto df = [&](const QString& key, const QString& fallback = {}) {
            const QString v = field(detSrc, key);
            return !v.isEmpty() ? v : (fallback.isEmpty() ? QString() : field(detSrc, fallback));
        };
        if (!watchKind.isEmpty()) kvRow(out, "Watch", watchDisplayName(watchKind));
        const QString kVal = df("sigma", "detection_sigma");
        if (!kVal.isEmpty()) kvRow(out, "Threshold (K)", kVal + " σ");
        const QString minPx = df("min_pixels", "detection_min_pixels");
        const QString maxPx = df("max_pixels", "detection_max_pixels");
        if (!minPx.isEmpty() && !maxPx.isEmpty()) kvRow(out, "Patch size", minPx + " – " + maxPx + " px");
        if (df("enhanced_shadows") == "yes")
            kvRow(out, "Enhanced shadows", "Three-frame motion check (experimental)");
        if (df("enhanced_flashes") == "yes")
            kvRow(out, "Enhanced flashes", "Minimum score " + df("min_flash_score"));
        const QString oneFrame = df("one_frame", "detection_one_frame");
        if (!oneFrame.isEmpty()) kvRow(out, "Confirmation", oneFrame == "yes" ? "1 frame" : "2 consecutive frames");
        const QString refS = df("ref_s", "reference_time_constant_seconds");
        if (!refS.isEmpty()) kvRow(out, "Reference time", refS + " s");
        const QString minNoise = df("min_noise_adu");
        if (!minNoise.isEmpty()) kvRow(out, "Min noise floor", minNoise + " ADU");
        const QString boxRatio = df("max_box_ratio", "max_patch_box_ratio");
        if (!boxRatio.isEmpty()) kvRow(out, "Max box ratio", boxRatio);
        const QString dark = df("darkening");
        if (dark == "yes")
        {
            const QString maxDark = df("max_dark_pixels");
            kvRow(out, "Darkening", maxDark.isEmpty() ? "On" : ("On (max " + maxDark + " px)"));
        }
        else if (dark == "no") kvRow(out, "Darkening", "Off");
        QStringList wide;
        if (const QString bs = df("brightening_share"); !bs.isEmpty())
            wide << QString("bright ≥%1%").arg(bs.toDouble() * 100.0, 0, 'f', 1);
        if (const QString ds = df("darkening_share"); !ds.isEmpty())
            wide << QString("dark ≥%1%").arg(ds.toDouble() * 100.0, 0, 'f', 1);
        if (!wide.isEmpty()) kvRow(out, "Wide change", wide.join(" · "));
        if (const QString ig = df("ignore_above_share"); !ig.isEmpty())
            kvRow(out, "Ignore above", QString("%1% of full scale").arg(ig.toDouble() * 100.0, 0, 'f', 0));
        if (const QString ms = df("mask_shapes"); !ms.isEmpty())
            kvRow(out, "Mask", ms + (ms == "1" ? " shape" : " shapes"));
        else if (!df("mask").isEmpty())
            kvRow(out, "Mask", "Active");
        else if (!detSrc.isEmpty())
            kvRow(out, "Mask", "None");
        const QString stab = df("stabilize", "stabilize_detection");
        if (!detSrc.isEmpty()) kvRow(out, "Stabilization", stab == "yes" ? "On" : "Off");
        const QString histS = df("history_s"), postS = df("post_s"), maxPostS = df("max_post_s");
        if (!histS.isEmpty() && !postS.isEmpty())
            kvRow(out, "Clip buffers", QString("%1 s pre · %2–%3 s post").arg(histS, postS, maxPostS.isEmpty() ? postS : maxPostS));
        if (detSrc.isEmpty()) kvRow(out, "Status", "Not recorded for this watch");
        out << "</table>";
        if (!detectorChanges.isEmpty())
        {
            out << "<details><summary>" << detectorChanges.size()
                << (detectorChanges.size() == 1 ? " mid-watch change" : " mid-watch changes") << "</summary><ul>";
            for (const QString& ch : detectorChanges) out << "<li>" << activity(ch) << "</li>";
            out << "</ul></details>";
        }
        out << "</div>";

        // Card 3: Timing & Stream Health
        out << "<div class='configCard'><h3>Timing &amp; stream health</h3><table class='kv'>";
        const QString clk = sf("clock_check");
        const bool clkWarn = !clk.isEmpty() && !clockWarning(clk.toStdString()).empty();
        kvRow(out, "Clock check", clk.isEmpty() ? "Not recorded" : QString::fromStdString(clockCheckSummary(clk.toStdString())),
            clkWarn ? "warn" : nullptr);
        if (hasRealValue(sf("frame_time"))) kvRow(out, "Frame timestamps", sf("frame_time"));
        if (hasRealValue(sf("frame_index"))) kvRow(out, "Frame index", sf("frame_index"));
        if (sf("testing_tools") == "on") kvRow(out, "Testing tools", "On (test signals enabled)", "warn");
        if (skippedShadows) kvRow(out, "Motion check", QString("Skipped on %1 frame%2").arg(skippedShadows).arg(skippedShadows == 1 ? "" : "s"), "warn");
        if (hasFrames)
        {
            const double avgFps = seconds > 0.0 ? static_cast<double>(totalFrames) / seconds : 0.0;
            kvRow(out, "Frames processed", QString("%1 (avg %2 fps)").arg(totalFrames).arg(avgFps, 0, 'f', 2));
            kvRow(out, "Frame gaps", QString::number(totalFrameGaps), totalFrameGaps > 0 ? "warn" : nullptr);
            if (hasSourceDrops)
                kvRow(out, "Camera drops", QString::number(totalSourceDrops), totalSourceDrops > 0 ? "warn" : nullptr);
            if (timedFrames)
                kvRow(out, "Mean processing time", QString("%1 ms/frame").arg(processingMs / timedFrames, 0, 'f', 2));
            if (budgetMs > 0)
                kvRow(out, "Mean processing load (paced)", QString("%1%").arg(100 * pacedMs / budgetMs, 0, 'f', 1));
            if (peakLoad > 0)
                kvRow(out, "Peak rolling load", QString("%1% · %2 s near capacity")
                    .arg(peakLoad, 0, 'f', 1).arg(nearSeconds, 0, 'f', 1), nearSeconds > 0 ? "warn" : nullptr);
            if (limitedSearches) kvRow(out, "Frames with limited patch searches", QString::number(limitedSearches), "warn");
            if (limitedFits) kvRow(out, "Frames with limited flash fits", QString::number(limitedFits), "warn");
            if (unsupportedFits) kvRow(out, "Raw Bayer frames with standard detection only", QString::number(unsupportedFits), "warn");
            if (totalStabActive + totalStabFallback > 0)
            {
                const double pct = 100.0 * static_cast<double>(totalStabActive) / static_cast<double>(totalStabActive + totalStabFallback);
                kvRow(out, "Stabilizer lock", QString("%1% (%2 active, %3 fallback)")
                    .arg(pct, 0, 'f', 1).arg(totalStabActive).arg(totalStabFallback),
                    totalStabFallback > 0 ? "warn" : nullptr);
            }
        }
        if (!j.exceptions.isEmpty())
            kvRow(out, "Unsaved triggers", QString::number(j.exceptions.size()), "warn");
        out << "</table></div>";
    }
    out << "</div></section>";

    out << "<section id='coverage'><h2>Coverage</h2>";
    if (completeCoverage)
        out << "<p>" << starts << (starts == 1 ? " monitoring interval" : " monitoring intervals")
            << " · " << h(duration(seconds)) << " monitored. Times below are host UTC.</p>";
    else
        out << "<p>Monitoring end times are incomplete. Total monitored time and the duration of gaps are unknown.</p>";
    coverageStrip(out, boundaries);
    if (boundaries.isEmpty()) for (const auto& s : j.starts)
        boundaries << s.section(' ',0,0) + " monitoring_start";
    QStringList timeline = boundaries + j.changes + processingChanges;
    timeline.sort();
    out << "<details open><summary>Monitoring and recording timeline · UTC</summary><ul>";
    for (const auto& line : timeline) out << "<li>" << activity(line) << "</li>";
    out << "</ul></details>";
    if (!events.empty())
    {
        out << "<h3>Event times · source UTC</h3><div class='ruler'>";
        const auto ms = [](const Clip& c) { return QDateTime::fromString(timeOf(c),Qt::ISODateWithMs).toMSecsSinceEpoch(); };
        const auto start = ms(clips.first()), end = ms(clips.last());
        for (size_t e = 0; e < events.size(); ++e)
        {
            const Clip& clip = clips[static_cast<qsizetype>(events[e].clips.front())];
            const double portion = end > start ? double(ms(clip) - start) / double(end - start) : 0.5;
            out << "<a class='" << groupName(events[e].description.group) << "' style='left:"
                << QString::number(100 * std::clamp(portion,0.0,1.0),'f',3) << "%' href='#event-" << e
                << "' aria-label='Event " << e+1 << "' title='" << h(shortTime(timeOf(clip))) << " UTC · "
                << groupName(events[e].description.group) << "'></a>";
        }
        out << "</div><div class='ends'><span>" << h(shortTime(timeOf(clips.first()), "dd MMM HH:mm:ss")) << " UTC</span><span>"
            << h(shortTime(timeOf(clips.last()), "dd MMM HH:mm:ss")) << " UTC</span></div>";
    }
    out << "</section>";
    if (moonWatch) writeMoon(out, firstStart, moonTimes, clips);
    out << "<section id='findings'><h2>Events</h2>";
    if (clips.isEmpty()) out << "<p>No saved clips for this watch.</p>";
    else
    {
        if (flashReport)
        {
            flashFilters(out, events);
            out << "<div class='tools'>";
        }
        else
        {
            out << "<p class='hint'>Each clip is grouped by what was measured, not by what the object was. Consecutive clips "
                   "of one crossing, or of activity that went on past a clip's length, are shown as one event.</p><p class='kinds'>";
            for (ClipGroup group : kGroupOrder)
                if (counts.value(group))
                    out << "<button class='kindFilter' value='" << groupName(group) << "'>" << groupTitle(group) << " <b>"
                        << counts.value(group) << "</b></button> ";
            out << "</p>" << keptArtifactsNote(!detectorConfigLine.isEmpty() ? detectorConfigLine
                : clips.front().triggers.isEmpty() ? QString() : " " + clips.front().triggers.front(), clips);
            out << "<div class='tools'><label>Show <select id='filter'><option value=''>All events</option></select></label>";
        }
        out << "<span id='count' aria-live='polite'></span></div>";
        ReportCards::Assets assets;
        assets.watchRoot = root.absolutePath();
        assets.thumbsDir = root.filePath("thumbs");
        assets.thumbsHref = "thumbs/";
        assets.reportPath = root.filePath("report.html");
        assets.reportName = "Observing report";
        ReportCards::writeFindingsIndex(out, assets, gallery);
        ReportCards::writeGallery(out, assets, gallery);
        if (!ReportCards::writeEventPages(assets, gallery, error)) return {};
        out << QString::fromUtf8(reportOpenLinksHint);
    }
    if (!j.exceptions.isEmpty())
    {
        out << "<details open><summary>Unsaved or unresolved triggers (" << j.exceptions.size() << ")</summary><ul>";
        for (const auto& s : j.exceptions) out << "<li>" << h(s) << "</li>";
        out << "</ul></details>";
    }
    out << "</section>";

    // Feature-93: optional Collaborative Watch summary written by CollabSessionLogger.
    QString collabReportHref;
    const QString collabSummaryPath = root.filePath(QStringLiteral("collab_summary.json"));
    if (QFile cf(collabSummaryPath); cf.open(QIODevice::ReadOnly))
    {
        const QJsonObject cs = QJsonDocument::fromJson(cf.readAll()).object();
        if (!cs.isEmpty() && !cs.value(QStringLiteral("group_name")).toString().isEmpty())
        {
            const QString repPath = cs.value(QStringLiteral("client_report_path")).toString();
            const QString logDir = cs.value(QStringLiteral("client_log_dir")).toString();
            if (!repPath.isEmpty() && QFileInfo::exists(repPath))
                collabReportHref = QUrl::fromLocalFile(QFileInfo(repPath).absoluteFilePath()).toString(QUrl::FullyEncoded);
            const QJsonObject countsObj = cs.value(QStringLiteral("counts")).toObject();
            out << "<section id='collab'><h2>Collaborative Watch</h2><div class='configGrid'><div class='configCard'><h3>Watch group</h3><table class='kv'>";
            kvRow(out, "Group", cs.value(QStringLiteral("group_name")).toString());
            kvRow(out, "Station", QStringLiteral("%1 (%2, %3, %4)")
                .arg(cs.value(QStringLiteral("nickname")).toString(),
                     cs.value(QStringLiteral("station_id")).toString(),
                     cs.value(QStringLiteral("site_group")).toString(),
                     cs.value(QStringLiteral("role")).toString()));
            kvRow(out, "Confirmed multi-site", QString::number(countsObj.value(QStringLiteral("confirmed_multi_site")).toInt()));
            kvRow(out, "Faint recovery", QString::number(countsObj.value(QStringLiteral("faint_recovery")).toInt()));
            kvRow(out, "My reports / checks", QStringLiteral("%1 / %2")
                .arg(countsObj.value(QStringLiteral("my_reports")).toInt())
                .arg(countsObj.value(QStringLiteral("my_checks")).toInt()));
            const int inFovMissed = countsObj.value(QStringLiteral("in_fov_missed")).toInt();
            if (inFovMissed > 0) kvRow(out, "In my FOV (inspect)", QString::number(inFovMissed));
            if (cs.value(QStringLiteral("has_simulated_nodes")).toBool()
                || cs.value(QStringLiteral("simulated_or_playback")).toBool())
            {
                kvRow(out, "Session note", QStringLiteral("Test / simulated nodes or playback source participated"));
            }
            out << "</table><p class='hint'>";
            if (!collabReportHref.isEmpty())
                out << "<a href=\"" << h(collabReportHref) << "\">Open Collaborative Evidence Report</a>";
            if (!logDir.isEmpty() && QFileInfo::exists(logDir))
            {
                const QString dirHref = QUrl::fromLocalFile(QFileInfo(logDir).absoluteFilePath()).toString(QUrl::FullyEncoded);
                if (!collabReportHref.isEmpty()) out << " · ";
                out << "<a href=\"" << h(dirHref) << "\">Open collab log folder</a>";
            }
            out << "</p></div></div>";

            const QJsonArray matchedClips = cs.value(QStringLiteral("clips")).toArray();
            if (!matchedClips.isEmpty())
            {
                out << "<table class='kv'><tr><th>Clip</th><th>Event</th><th>Verdict</th><th>Stations</th><th>Analysis</th></tr>";
                for (const QJsonValue& cv : matchedClips)
                {
                    const QJsonObject co = cv.toObject();
                    const QString analysis = co.value(QStringLiteral("analysis_path")).toString();
                    out << "<tr><td>" << h(co.value(QStringLiteral("clip_name")).toString())
                        << "</td><td>EV-" << h(co.value(QStringLiteral("event_id")).toString())
                        << "</td><td>" << h(co.value(QStringLiteral("tier_label")).toString())
                        << "</td><td>" << h(co.value(QStringLiteral("stations")).toString())
                        << "</td><td>";
                    if (!analysis.isEmpty() && QFileInfo::exists(analysis))
                        out << "<a href=\"" << h(QUrl::fromLocalFile(QFileInfo(analysis).absoluteFilePath()).toString(QUrl::FullyEncoded)) << "\">Open Flash Analysis</a>";
                    else
                        out << "—";
                    out << "</td></tr>";
                }
                out << "</table>";
            }
            out << "</section>";
        }
    }

    if (guiding.present)
    {
        out << "<section id='guiding'><h2>Guiding</h2><div class='configGrid'>";
        out << "<div class='configCard'><h3>Guiding configuration</h3><table class='kv'>";
        if (!guiding.mountName.isEmpty()) kvRow(out, "Mount", guiding.mountName);
        if (!guiding.calibrated.isEmpty()) kvRow(out, "Calibrated", guiding.calibrated == "yes" ? "Yes" : "No");
        if (!guiding.westVector.isEmpty() || !guiding.northVector.isEmpty())
            kvRow(out, "Calibration (px/s)", QString("W (%1) · N (%2)").arg(guiding.westVector, guiding.northVector));
        if (guiding.tolerancePx > 0)
        {
            QString tol = QString::number(guiding.tolerancePx, 'f', 1) + " px";
            if (guiding.giveUpPx > 0) tol += QString(" (give up %1 px)").arg(guiding.giveUpPx, 0, 'f', 1);
            kvRow(out, "Tolerance", tol);
        }
        if (guiding.gain > 0 || guiding.maxPulseMs > 0)
            kvRow(out, "Correction tuning", QString("gain %1 · max pulse %2 ms · settle %3 s")
                .arg(guiding.gain, 0, 'g', 4).arg(guiding.maxPulseMs).arg(guiding.settleS, 0, 'g', 4));
        out << "</table></div>";

        out << "<div class='configCard'><h3>Tracking performance</h3><table class='kv'>";
        const uint64_t totalSamples = guiding.validSamples + guiding.lostSamples;
        if (totalSamples > 0)
        {
            const double lockedPct = 100.0 * static_cast<double>(guiding.validSamples) / static_cast<double>(totalSamples);
            kvRow(out, "Lock coverage", QString("%1% (%2 locked, %3 lost)")
                .arg(lockedPct, 0, 'f', 1).arg(guiding.validSamples).arg(guiding.lostSamples),
                guiding.lostSamples > 0 ? "warn" : nullptr);
        }
        if (guiding.validSamples > 0)
        {
            const double n = static_cast<double>(guiding.validSamples);
            const double rmsDx = std::sqrt(guiding.sumDx2 / n);
            const double rmsDy = std::sqrt(guiding.sumDy2 / n);
            const double rmsR = std::sqrt(guiding.sumR2 / n);
            const auto fmtPx = [&](double px) {
                if (sessionArcsecPerPx)
                    return QString("%1 px (%2″)").arg(px, 0, 'f', 2).arg(px * *sessionArcsecPerPx, 0, 'f', 2);
                return QString("%1 px").arg(px, 0, 'f', 2);
            };
            kvRow(out, "RMS error (total)", fmtPx(rmsR));
            kvRow(out, "RMS dx / dy", QString("%1 / %2").arg(fmtPx(rmsDx), fmtPx(rmsDy)));
            kvRow(out, "Peak excursion", QString("%1 (max |dx| %2, |dy| %3)")
                .arg(fmtPx(guiding.maxR)).arg(guiding.maxAbsDx, 0, 'f', 2).arg(guiding.maxAbsDy, 0, 'f', 2));
        }
        kvRow(out, "Guide pulses", guiding.guidePulses > 0
            ? QString("%1 (%2 ms total)").arg(guiding.guidePulses).arg(guiding.totalGuidePulseMs)
            : QString("0"));
        if (guiding.lockLosses > 0) kvRow(out, "Lock losses", QString::number(guiding.lockLosses), "warn");
        out << "</table></div></div>";
        writeGuidingChart(out, guiding);
        out << "<p class='hint'>" << link(root, "guiding.txt", "Open full guiding log") << "</p></section>";
    }

    if (faint.present) writeFaintFinds(out, root, faint, gallery.faintEvents, j);
    writeFaintMeteors(out, root);

    if (hasTimelapse)
    {
        out << "<section id='timelapse'><h2>Watch time-lapse</h2><div class='configCard'><table class='kv'>";
        if (const QString iv = field(timelapseStartLine, "interval_s"); !iv.isEmpty())
            kvRow(out, "Cadence", "1 frame every " + iv + " s");
        if (const QString fr = field(timelapseStopLine, "frames"); !fr.isEmpty())
        {
            const QString sk = field(timelapseStopLine, "skipped");
            kvRow(out, "Frames saved", sk.isEmpty() || sk == "0" ? fr : (fr + " (" + sk + " skipped)"));
        }
        if (const QString rsn = field(timelapseStopLine, "reason"); !rsn.isEmpty())
            kvRow(out, "Ended", rsn);
        if (const QString prob = field(timelapseStopLine, "problem"); !prob.isEmpty())
            kvRow(out, "Problem", prob, "warn");
        out << "</table><footer>"
            << openLink(root, "timelapse/timelapse.mp4", "open", "Open video")
            << openLink(root, "timelapse/timelapse.mp4", "show", "Show in folder")
            << link(root, "timelapse/timelapse.txt", "Time-lapse metadata")
            << "</footer></div></section>";
    }

    if (!recordings.isEmpty())
    {
        out << "<section id='recordings'><h2>Continuous recordings</h2><ul>";
        for (const auto& r : recordings)
        {
            const QString firstUtc = r.info.value("first_frame_utc");
            const QString when = (!firstUtc.isEmpty() && firstUtc != "unknown")
                ? firstUtc : r.info.value("recorded_at_utc", r.name);
            out << "<li>" << h(when) << " · " << h(r.info.value("started_by"))
                << " · " << h(r.info.value("frames_written", "unknown")) << " frames · "
                << (r.info.value("complete") == "yes" ? "complete" : "partial") << " "
                << openLink(root, r.path + "/recording.ser", "view", "Open in SeleneWatch")
                << openLink(root, r.path + "/recording.ser", "open", "Open SER") << openLink(root, r.path + "/recording.ser", "show", "Show in folder")
                << link(root, r.path + "/recording.txt", "Metadata") << "</li>";
        }
        out << "</ul></section>";
    }
    out << "<section id='conditions'><h2>Source files</h2><footer>"
        << link(root, "candidates.txt", "Candidate journal")
        << link(root, "session.txt", "Session record")
        << link(root, "guiding.txt", "Guiding log")
        << link(root, "autotune.txt", "Auto-tune log")
        << (collabReportHref.isEmpty() ? QString() : QStringLiteral("<a href=\"%1\">Collaborative watch report</a>").arg(h(collabReportHref)))
        << "</footer>";
    if (j.starts.size() > 1)
    {
        out << "<details><summary>Stream starts (" << j.starts.size() << ")</summary>";
        for (const auto& s : j.starts) out << "<p>" << h(s.section(' ', 0, 0)) << " · " << conditions(s) << "</p>";
        out << "</details>";
    }
    out << "</section></main><script>" << QString::fromUtf8(reportCardJs) << "\n" << QString::fromUtf8(reportNightlyScriptBody) << "\n"
        << QString::fromUtf8(reportOpenLinksJs) << "\n</script></html>";
    out.flush();
    if (out.status() != QTextStream::Ok || !report.commit()) { error = "Could not save report: " + report.errorString(); return {}; }
    return report.fileName();
}
