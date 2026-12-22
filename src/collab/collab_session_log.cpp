#include "collab/collab_session_log.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>
#include <QtCore/QSet>
#include <QtCore/QUrl>

#include <algorithm>
#include <cmath>

namespace
{

constexpr double kMoonRadiusKm = 1737.4;
constexpr double kPi = 3.14159265358979323846;

QString nowUtcIso()
{
    return QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

QDateTime parseIsoUtc(const QString& s)
{
    if (s.trimmed().isEmpty()) return {};
    QDateTime dt = QDateTime::fromString(s.trimmed(), Qt::ISODateWithMs);
    if (!dt.isValid()) dt = QDateTime::fromString(s.trimmed(), Qt::ISODate);
    return dt.isValid() ? dt.toUTC() : QDateTime{};
}

QString htmlEsc(const QString& s)
{
    return s.toHtmlEscaped();
}

QString csvEsc(const QString& s)
{
    if (s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"'))
        || s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r')))
    {
        QString copy = s;
        copy.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QLatin1Char('"') + copy + QLatin1Char('"');
    }
    return s;
}

QString fileHref(const QString& path)
{
    if (path.isEmpty()) return {};
    return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString(QUrl::FullyEncoded);
}

QString fileLink(const QString& path, const QString& label)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) return {};
    return QStringLiteral("<a href='%1'>%2</a>").arg(htmlEsc(fileHref(path)), htmlEsc(label));
}

double lunarDistKm(double lat1Deg, double lon1Deg, double lat2Deg, double lon2Deg)
{
    const double p1 = lat1Deg * kPi / 180.0;
    const double p2 = lat2Deg * kPi / 180.0;
    const double dp = (lat2Deg - lat1Deg) * kPi / 180.0;
    const double dl = (lon2Deg - lon1Deg) * kPi / 180.0;
    const double a = std::sin(dp * 0.5) * std::sin(dp * 0.5)
        + std::cos(p1) * std::cos(p2) * std::sin(dl * 0.5) * std::sin(dl * 0.5);
    return 2.0 * kMoonRadiusKm * std::atan2(std::sqrt(std::max(0.0, a)), std::sqrt(std::max(0.0, 1.0 - a)));
}

QString tierBadgeColor(const CollabEvent& ev)
{
    if (ev.ambiguous) return QStringLiteral("#7c2d12;color:#fdba74;border-color:#fb923c");
    switch (ev.tier())
    {
    case CollabEventTier::ConfirmedMultiSite: return QStringLiteral("#14532d;color:#86efac;border-color:#22c55e");
    case CollabEventTier::RecoveredSupport:   return QStringLiteral("#0c4a6e;color:#7dd3fc;border-color:#38bdf8");
    case CollabEventTier::CoLocatedOnly:      return QStringLiteral("#713f12;color:#fde047;border-color:#facc15");
    case CollabEventTier::SingleSite:
        return ev.effectiveNegativeChecks() > 0
            ? QStringLiteral("#1e293b;color:#cbd5e1;border-color:#64748b")
            : QStringLiteral("#1e293b;color:#93c5fd;border-color:#60a5fa");
    }
    return QStringLiteral("#1e293b;color:#cbd5e1;border-color:#64748b");
}

QString tierKeyString(const CollabEvent& ev)
{
    if (ev.ambiguous) return QStringLiteral("ambiguous");
    switch (ev.tier())
    {
    case CollabEventTier::ConfirmedMultiSite: return QStringLiteral("confirmed_multi_site");
    case CollabEventTier::RecoveredSupport:   return QStringLiteral("faint_recovery");
    case CollabEventTier::CoLocatedOnly:      return QStringLiteral("co_located");
    case CollabEventTier::SingleSite:
        return ev.effectiveNegativeChecks() > 0
            ? QStringLiteral("checked_negative")
            : QStringLiteral("single_site");
    }
    return QStringLiteral("single_site");
}

int tierSortRank(const CollabEvent& ev)
{
    if (ev.ambiguous) return 2;
    switch (ev.tier())
    {
    case CollabEventTier::ConfirmedMultiSite: return 0;
    case CollabEventTier::RecoveredSupport:   return 1;
    case CollabEventTier::CoLocatedOnly:      return 3;
    case CollabEventTier::SingleSite:         return ev.effectiveNegativeChecks() > 0 ? 5 : 4;
    }
    return 6;
}

QString formatLatLon(double latDeg, double lonDeg)
{
    return QStringLiteral("%1° %2, %3° %4")
        .arg(std::abs(latDeg), 0, 'f', 2)
        .arg(latDeg >= 0.0 ? QStringLiteral("N") : QStringLiteral("S"))
        .arg(std::abs(lonDeg), 0, 'f', 2)
        .arg(lonDeg >= 0.0 ? QStringLiteral("E") : QStringLiteral("W"));
}

QString reportCss()
{
    return QStringLiteral(
        "body{margin:0;background:#0e1218;color:#e6edf5;font:14px/1.45 'Segoe UI',system-ui,sans-serif;}"
        "main{max-width:1280px;margin:0 auto;padding:20px 24px 48px;}"
        "h1{margin:0 0 6px;font-size:24px;}h2{margin:26px 0 10px;font-size:18px;border-bottom:1px solid #263142;padding-bottom:5px;}"
        "h3{margin:0 0 8px;font-size:15px;}.sub{color:#93a4b8;font-size:13px;margin:0 0 14px;}"
        ".banner-sim{background:#451a03;border:1px solid #f59e0b;color:#fde68a;padding:10px 14px;border-radius:8px;margin:12px 0;font-weight:600;}"
        ".stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:10px;margin:14px 0 18px;}"
        ".stat{background:#161d27;border:1px solid #263142;border-radius:8px;padding:10px 12px;}"
        ".stat b{display:block;font-size:22px;margin-top:2px;}.stat span{font-size:11px;color:#93a4b8;text-transform:uppercase;letter-spacing:.04em;}"
        ".card{background:#161d27;border:1px solid #263142;border-radius:8px;padding:14px;margin:12px 0;}"
        ".mapWrap{text-align:center;background:#090d12;border:1px solid #263142;border-radius:8px;padding:10px;margin:12px 0;}"
        ".mapWrap img{max-width:100%;max-height:460px;border-radius:6px;}"
        "table{width:100%;border-collapse:collapse;font-size:13px;margin:8px 0;}"
        "th,td{padding:6px 8px;border-bottom:1px solid #232d3d;text-align:left;vertical-align:top;}"
        "th{color:#9fb0c5;font-weight:600;font-size:12px;background:#121822;}"
        "tr:hover td{background:#1b2431;}"
        ".badge{display:inline-block;padding:2px 8px;border-radius:999px;border:1px solid;font-size:11px;font-weight:600;white-space:nowrap;}"
        "a{color:#60a5fa;text-decoration:none;}a:hover{text-decoration:underline;}"
        ".muted{color:#93a4b8;font-size:12px;}.mono{font-family:Consolas,monospace;font-size:12px;}"
        "details summary{cursor:pointer;font-weight:600;color:#dbeafe;padding:4px 0;}");
}

struct EventStats
{
    int rank{5};
    double spreadMs{0.0};
    double scatterKm{0.0};
    double maxSigma{0.0};
    QString earliestUtc;
    double meanLat{0.0};
    double meanLon{0.0};
    bool hasCoords{false};
};

EventStats computeEventStats(const CollabEvent& ev)
{
    EventStats st;
    st.rank = tierSortRank(ev);
    if (ev.reports.isEmpty()) return st;

    st.hasCoords = true;
    double sumLat = 0.0, sumLon = 0.0;
    QDateTime minDt, maxDt;
    for (const auto& r : ev.reports)
    {
        sumLat += r.latitudeDeg;
        sumLon += r.longitudeDeg;
        st.maxSigma = std::max(st.maxSigma, r.peakSigma);
        const QDateTime dt = parseIsoUtc(r.captureUtc);
        if (dt.isValid())
        {
            if (!minDt.isValid() || dt < minDt) { minDt = dt; st.earliestUtc = r.captureUtc; }
            if (!maxDt.isValid() || dt > maxDt) maxDt = dt;
        }
    }
    st.meanLat = sumLat / ev.reports.size();
    st.meanLon = sumLon / ev.reports.size();
    if (st.earliestUtc.isEmpty()) st.earliestUtc = ev.reports.first().captureUtc;
    if (minDt.isValid() && maxDt.isValid())
        st.spreadMs = static_cast<double>(minDt.msecsTo(maxDt));
    for (const auto& r : ev.reports)
        st.scatterKm = std::max(st.scatterKm, lunarDistKm(st.meanLat, st.meanLon, r.latitudeDeg, r.longitudeDeg));
    return st;
}

QJsonObject linkToJson(const CollabLocalEvidenceLink& l)
{
    return QJsonObject{
        {QStringLiteral("observation_id"), l.observationId},
        {QStringLiteral("event_id"), l.eventId},
        {QStringLiteral("mode"), l.mode},
        {QStringLiteral("capture_utc"), l.captureUtc},
        {QStringLiteral("has_coord"), l.hasCoord},
        {QStringLiteral("latitude_deg"), l.latDeg},
        {QStringLiteral("longitude_deg"), l.lonDeg},
        {QStringLiteral("peak_sigma"), l.peakSigma},
        {QStringLiteral("watch_folder"), l.watchFolder},
        {QStringLiteral("clip_folder"), l.clipFolder},
        {QStringLiteral("ser_path"), l.serPath},
        {QStringLiteral("worksheet_path"), l.worksheetPath},
        {QStringLiteral("overview_path"), l.overviewPath},
        {QStringLiteral("continuous_ser_path"), l.continuousSerPath},
        {QStringLiteral("fov_checked"), l.fovChecked},
        {QStringLiteral("in_my_fov"), l.inMyFov},
        {QStringLiteral("predicted_x"), l.predictedX},
        {QStringLiteral("predicted_y"), l.predictedY},
        {QStringLiteral("my_contribution"), l.myContribution},
        {QStringLiteral("local_clock_note"), l.localClockNote},
        {QStringLiteral("simulated_or_playback"), l.simulatedOrPlayback},
        {QStringLiteral("source_summary"), l.sourceSummary},
    };
}

} // namespace

CollabSessionLogger::CollabSessionLogger(Mode mode)
    : mode_(mode)
{
}

CollabSessionLogger::~CollabSessionLogger()
{
    closeSession();
}

bool CollabSessionLogger::startSession(const QString& sessionDir, const QJsonObject& header)
{
    closeSession();
    if (sessionDir.trimmed().isEmpty()) return false;
    if (!QDir().mkpath(sessionDir)) return false;

    sessionDir_ = QDir(sessionDir).absolutePath();
    logFilePath_ = QDir(sessionDir_).filePath(
        mode_ == Mode::Host ? QStringLiteral("host_session.jsonl") : QStringLiteral("client_session.jsonl"));
    logFile_.setFileName(logFilePath_);
    if (!logFile_.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return false;

    active_ = true;
    lastReportPath_.clear();
    byObsId_.clear();
    eventToObsId_.clear();
    byEventId_.clear();
    savedLocalClips_.clear();
    seenWatchFolders_.clear();
    if (!context_.watchFolder.isEmpty())
        seenWatchFolders_.append(QDir::cleanPath(context_.watchFolder));

    appendRecord(QStringLiteral("session_started"), header);
    return true;
}

void CollabSessionLogger::closeSession()
{
    if (active_)
    {
        appendRecord(QStringLiteral("session_ended"), {});
    }
    if (logFile_.isOpen())
    {
        logFile_.flush();
        logFile_.close();
    }
    active_ = false;
}

QStringList CollabSessionLogger::linkedWatchFolders() const
{
    QSet<QString> out;
    for (const QString& f : seenWatchFolders_)
        if (!f.isEmpty()) out.insert(QDir::cleanPath(f));
    if (!context_.watchFolder.isEmpty())
        out.insert(QDir::cleanPath(context_.watchFolder));
    for (const auto& l : byEventId_)
        if (!l.watchFolder.isEmpty()) out.insert(QDir::cleanPath(l.watchFolder));
    for (const auto& l : byObsId_)
        if (!l.watchFolder.isEmpty()) out.insert(QDir::cleanPath(l.watchFolder));
    return out.values();
}

void CollabSessionLogger::appendRecord(const QString& kind, const QJsonObject& fields)
{
    if (!active_ || !logFile_.isOpen()) return;
    QJsonObject rec = fields;
    rec.insert(QStringLiteral("utc"), nowUtcIso());
    rec.insert(QStringLiteral("kind"), kind);
    const QByteArray line = QJsonDocument(rec).toJson(QJsonDocument::Compact) + '\n';
    logFile_.write(line);
    logFile_.flush();
}

void CollabSessionLogger::updateLocalContext(const CollabLocalContext& ctx)
{
    const bool changed = !(ctx == context_);
    context_ = ctx;
    if (!ctx.watchFolder.isEmpty())
    {
        const QString clean = QDir::cleanPath(ctx.watchFolder);
        if (!seenWatchFolders_.contains(clean))
            seenWatchFolders_.append(clean);
    }
    if (active_ && changed)
    {
        appendRecord(QStringLiteral("context_changed"), QJsonObject{
            {QStringLiteral("watch_folder"), ctx.watchFolder},
            {QStringLiteral("source_name"), ctx.sourceName},
            {QStringLiteral("is_playback_or_test"), ctx.isPlaybackOrTestSource},
            {QStringLiteral("camera_summary"), ctx.cameraSummary},
            {QStringLiteral("clock_offset_note"), ctx.clockOffsetNote},
            {QStringLiteral("lunar_coords_locked"), ctx.lunarCoordsLocked},
            {QStringLiteral("lunar_coords_summary"), ctx.lunarCoordsSummary},
            {QStringLiteral("lunar_solver_name"), ctx.lunarSolverName},
            {QStringLiteral("continuous_ser_active"), !ctx.activeContinuousSerPath.isEmpty()},
        });
    }
}

void CollabSessionLogger::populateClipFiles(CollabLocalEvidenceLink& link, const QString& clipFolder) const
{
    if (clipFolder.isEmpty()) return;
    const QDir dir(clipFolder);
    link.clipFolder = dir.absolutePath();
    if (link.watchFolder.isEmpty())
    {
        // Expected layout: <watchFolder>/clips/<clipName>
        const QDir clipsDir = QFileInfo(dir.absolutePath()).dir();
        if (clipsDir.dirName() == QStringLiteral("clips"))
            link.watchFolder = clipsDir.absoluteFilePath(QStringLiteral(".."));
        link.watchFolder = QDir::cleanPath(link.watchFolder);
    }
    const QString ser = dir.filePath(QStringLiteral("event.ser"));
    if (QFileInfo::exists(ser)) link.serPath = ser;
    const QString ws = dir.filePath(QStringLiteral("flash-1.html"));
    if (QFileInfo::exists(ws)) link.worksheetPath = ws;
    const QString ov = dir.filePath(QStringLiteral("00_overview.png"));
    if (QFileInfo::exists(ov)) link.overviewPath = ov;
}

void CollabSessionLogger::recordOutgoingReport(const QString& observationId, const QString& mode,
    const QString& captureUtc, bool hasCoord, double latDeg, double lonDeg,
    double peakSigma, const QString& clipFolder)
{
    if (observationId.isEmpty()) return;
    CollabLocalEvidenceLink link;
    link.observationId = observationId;
    link.mode = mode;
    link.captureUtc = captureUtc;
    link.hasCoord = hasCoord;
    link.latDeg = latDeg;
    link.lonDeg = lonDeg;
    link.peakSigma = peakSigma;
    link.watchFolder = context_.watchFolder;
    link.continuousSerPath = context_.activeContinuousSerPath;
    link.myContribution = QStringLiteral("reported");
    link.localClockNote = context_.clockOffsetNote;
    link.simulatedOrPlayback = context_.isPlaybackOrTestSource;
    link.sourceSummary = context_.sourceName;
    if (!clipFolder.isEmpty())
    {
        populateClipFiles(link, clipFolder);
    }
    else
    {
        // Check if clip already arrived just before the report ack.
        const QDateTime repDt = parseIsoUtc(captureUtc);
        if (repDt.isValid())
        {
            for (const auto& sc : savedLocalClips_)
            {
                const QDateTime clipDt = parseIsoUtc(sc.second);
                if (clipDt.isValid() && std::abs(repDt.msecsTo(clipDt)) <= 2500)
                {
                    populateClipFiles(link, sc.first);
                    break;
                }
            }
        }
    }
    byObsId_.insert(observationId, link);
    appendRecord(QStringLiteral("local_report_sent"), linkToJson(link));
}

void CollabSessionLogger::recordReportAck(const QString& observationId, const QString& eventId,
    bool ambiguous, const QStringList& relatedEventIds)
{
    if (eventId.isEmpty()) return;
    if (byObsId_.contains(observationId))
    {
        CollabLocalEvidenceLink& link = byObsId_[observationId];
        link.eventId = eventId;
        eventToObsId_.insert(eventId, observationId);
        byEventId_.insert(eventId, link);
    }
    appendRecord(QStringLiteral("local_report_acked"), QJsonObject{
        {QStringLiteral("observation_id"), observationId},
        {QStringLiteral("event_id"), eventId},
        {QStringLiteral("ambiguous"), ambiguous},
        {QStringLiteral("related_event_ids"), QJsonArray::fromStringList(relatedEventIds)},
    });
    (void)writeEvidenceIndex();
}

void CollabSessionLogger::recordLocalClipSaved(const QString& clipFolder, const QString& captureUtcIso)
{
    if (clipFolder.isEmpty()) return;
    savedLocalClips_.append({clipFolder, captureUtcIso});
    while (savedLocalClips_.size() > 64) savedLocalClips_.removeFirst();

    const QDateTime clipDt = parseIsoUtc(captureUtcIso);
    bool bound = false;
    QString boundEventId;
    if (clipDt.isValid())
    {
        for (auto it = byObsId_.begin(); it != byObsId_.end(); ++it)
        {
            if (!it.value().clipFolder.isEmpty()) continue;
            const QDateTime repDt = parseIsoUtc(it.value().captureUtc);
            if (repDt.isValid() && std::abs(repDt.msecsTo(clipDt)) <= 2500)
            {
                populateClipFiles(it.value(), clipFolder);
                if (!it.value().eventId.isEmpty())
                {
                    byEventId_.insert(it.value().eventId, it.value());
                    boundEventId = it.value().eventId;
                }
                bound = true;
                break;
            }
        }
    }
    appendRecord(QStringLiteral("local_clip_saved"), QJsonObject{
        {QStringLiteral("clip_folder"), clipFolder},
        {QStringLiteral("capture_utc"), captureUtcIso},
        {QStringLiteral("bound_event_id"), boundEventId},
        {QStringLiteral("bound"), bound},
    });
    if (bound) (void)writeEvidenceIndex();
}

void CollabSessionLogger::recordCheckSent(const QString& eventId, const QString& result,
    double peakSigma, double limitSigma, double controlMaxSigma)
{
    if (eventId.isEmpty()) return;
    if (!byEventId_.contains(eventId))
    {
        CollabLocalEvidenceLink link;
        link.eventId = eventId;
        link.mode = QStringLiteral("remote_only");
        link.watchFolder = context_.watchFolder;
        link.continuousSerPath = context_.activeContinuousSerPath;
        link.localClockNote = context_.clockOffsetNote;
        link.simulatedOrPlayback = context_.isPlaybackOrTestSource;
        link.sourceSummary = context_.sourceName;
        byEventId_.insert(eventId, link);
    }
    CollabLocalEvidenceLink& link = byEventId_[eventId];
    if (link.myContribution != QStringLiteral("reported"))
        link.myContribution = result;
    appendRecord(QStringLiteral("local_check_sent"), QJsonObject{
        {QStringLiteral("event_id"), eventId},
        {QStringLiteral("result"), result},
        {QStringLiteral("peak_sigma"), peakSigma},
        {QStringLiteral("limit_sigma"), limitSigma},
        {QStringLiteral("control_max_sigma"), controlMaxSigma},
    });
    (void)writeEvidenceIndex();
}

void CollabSessionLogger::syncEventsFromSnapshot(const CollabSnapshot& snap, const QString& myStationId,
    const std::function<std::optional<QPointF>(double lonDeg, double latDeg)>& projectFov,
    int frameW, int frameH)
{
    if (!active_) return;
    bool dirty = false;
    for (const auto& ev : snap.events)
    {
        if (!byEventId_.contains(ev.eventId))
        {
            CollabLocalEvidenceLink link;
            link.eventId = ev.eventId;
            link.mode = QStringLiteral("remote_only");
            link.watchFolder = context_.watchFolder;
            link.continuousSerPath = context_.activeContinuousSerPath;
            link.localClockNote = context_.clockOffsetNote;
            link.simulatedOrPlayback = context_.isPlaybackOrTestSource;
            link.sourceSummary = context_.sourceName;
            link.myContribution = QStringLiteral("none");
            byEventId_.insert(ev.eventId, link);
            dirty = true;
        }
        CollabLocalEvidenceLink& link = byEventId_[ev.eventId];
        if (!ev.reports.isEmpty())
        {
            if (link.captureUtc.isEmpty()) link.captureUtc = ev.reports.first().captureUtc;
            if (!link.hasCoord)
            {
                const EventStats st = computeEventStats(ev);
                link.hasCoord = st.hasCoords;
                link.latDeg = st.meanLat;
                link.lonDeg = st.meanLon;
                link.peakSigma = std::max(link.peakSigma, st.maxSigma);
            }
        }
        for (const auto& r : ev.reports)
        {
            if (!myStationId.isEmpty() && r.stationId == myStationId)
            {
                link.myContribution = QStringLiteral("reported");
                if (link.observationId.isEmpty()) link.observationId = r.observationId;
                if (byObsId_.contains(r.observationId) && link.clipFolder.isEmpty() && !byObsId_[r.observationId].clipFolder.isEmpty())
                {
                    populateClipFiles(link, byObsId_[r.observationId].clipFolder);
                    dirty = true;
                }
            }
        }
        if (link.myContribution == QStringLiteral("none") && !myStationId.isEmpty() && ev.checks.contains(myStationId))
        {
            link.myContribution = ev.checks.value(myStationId).result;
            dirty = true;
        }
        if (link.continuousSerPath.isEmpty() && !context_.activeContinuousSerPath.isEmpty())
        {
            link.continuousSerPath = context_.activeContinuousSerPath;
            dirty = true;
        }
        // Check FOV coverage once when lunar coordinates are locked.
        if (!link.fovChecked && link.hasCoord && projectFov && frameW > 0 && frameH > 0)
        {
            link.fovChecked = true;
            const auto pt = projectFov(link.lonDeg, link.latDeg);
            if (pt && pt->x() >= 0.0 && pt->x() < frameW && pt->y() >= 0.0 && pt->y() < frameH)
            {
                link.inMyFov = true;
                link.predictedX = pt->x();
                link.predictedY = pt->y();
            }
            else
            {
                link.inMyFov = false;
            }
            dirty = true;
        }
    }
    if (dirty)
        (void)writeEvidenceIndex();
}

bool CollabSessionLogger::writeAtomicFile(const QString& path, const QByteArray& bytes, QString* errorOut) const
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
    {
        if (errorOut) *errorOut = f.errorString();
        return false;
    }
    if (f.write(bytes) != bytes.size() || !f.commit())
    {
        if (errorOut) *errorOut = f.errorString();
        return false;
    }
    return true;
}

bool CollabSessionLogger::writeEvidenceIndex(QString* errorOut) const
{
    if (sessionDir_.isEmpty()) return false;
    QJsonArray arr;
    for (const auto& l : byEventId_)
        arr.append(linkToJson(l));
    const QJsonObject root{
        {QStringLiteral("schema_version"), QStringLiteral("1.0")},
        {QStringLiteral("updated_utc"), nowUtcIso()},
        {QStringLiteral("local_context"), QJsonObject{
            {QStringLiteral("watch_folder"), context_.watchFolder},
            {QStringLiteral("source_name"), context_.sourceName},
            {QStringLiteral("is_playback_or_test"), context_.isPlaybackOrTestSource},
            {QStringLiteral("camera_summary"), context_.cameraSummary},
            {QStringLiteral("clock_offset_note"), context_.clockOffsetNote},
            {QStringLiteral("lunar_coords_locked"), context_.lunarCoordsLocked},
            {QStringLiteral("lunar_coords_summary"), context_.lunarCoordsSummary},
            {QStringLiteral("lunar_solver_name"), context_.lunarSolverName},
        }},
        {QStringLiteral("events"), arr},
    };
    return writeAtomicFile(QDir(sessionDir_).filePath(QStringLiteral("evidence_index.json")),
        QJsonDocument(root).toJson(QJsonDocument::Indented), errorOut);
}

QString CollabSessionLogger::writeHostReport(const CollabSnapshot& snap,
    const QJsonObject& serverExportJson, const QByteArray& mapPngB64,
    bool hasSimulatedNodes, QString& error)
{
    if (sessionDir_.isEmpty())
    {
        error = QStringLiteral("Host log session is not started.");
        return {};
    }
    const QDir dir(sessionDir_);
    QDir().mkpath(dir.absolutePath());

    // Sort events by priority tier, then earliest timestamp.
    QList<CollabEvent> events = snap.events;
    std::sort(events.begin(), events.end(), [](const CollabEvent& a, const CollabEvent& b) {
        const int ra = tierSortRank(a);
        const int rb = tierSortRank(b);
        if (ra != rb) return ra < rb;
        return a.eventId < b.eventId;
    });

    int nConf = 0, nRec = 0, nAmb = 0, nColoc = 0, nSingle = 0, nNeg = 0;
    QSet<QString> sites;
    for (const auto& m : snap.roster) sites.insert(m.siteGroup);
    for (const auto& ev : events)
    {
        const QString tk = tierKeyString(ev);
        if (tk == QStringLiteral("confirmed_multi_site")) ++nConf;
        else if (tk == QStringLiteral("faint_recovery")) ++nRec;
        else if (tk == QStringLiteral("ambiguous")) ++nAmb;
        else if (tk == QStringLiteral("co_located")) ++nColoc;
        else if (tk == QStringLiteral("checked_negative")) ++nNeg;
        else ++nSingle;
    }

    // Write group_summary.json (never includes bearer tokens).
    QJsonObject summary{
        {QStringLiteral("schema_version"), QStringLiteral("1.0")},
        {QStringLiteral("generated_utc"), nowUtcIso()},
        {QStringLiteral("group_id"), snap.group.groupId},
        {QStringLiteral("group_name"), snap.group.name},
        {QStringLiteral("closed"), snap.group.closed},
        {QStringLiteral("has_simulated_nodes"), hasSimulatedNodes},
        {QStringLiteral("stations"), snap.roster.size()},
        {QStringLiteral("distinct_sites"), sites.size()},
        {QStringLiteral("counts"), QJsonObject{
            {QStringLiteral("total_events"), events.size()},
            {QStringLiteral("confirmed_multi_site"), nConf},
            {QStringLiteral("faint_recovery"), nRec},
            {QStringLiteral("ambiguous"), nAmb},
            {QStringLiteral("co_located"), nColoc},
            {QStringLiteral("single_site"), nSingle},
            {QStringLiteral("checked_negative"), nNeg},
        }},
    };
    if (!serverExportJson.isEmpty())
        summary.insert(QStringLiteral("server_export"), serverExportJson);
    if (!writeAtomicFile(dir.filePath(QStringLiteral("group_summary.json")),
            QJsonDocument(summary).toJson(QJsonDocument::Indented), &error))
        return {};

    // Write events.csv & observations.csv.
    QByteArray evCsv = "event_id,tier,earliest_utc,spread_ms,mean_lat_deg,mean_lon_deg,scatter_km,report_count,unique_sites,effective_support,effective_negative,max_sigma,ambiguous,related_event_ids\n";
    QByteArray obsCsv = "event_id,record_kind,station_id,nickname,site_group,observation_id,utc,time_basis,exposure_ms,duration_ms,frame_count,lat_deg,lon_deg,pos_error_km,peak_sigma,check_result,effective\n";
    for (const auto& ev : events)
    {
        const EventStats st = computeEventStats(ev);
        evCsv += QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14\n")
            .arg(csvEsc(ev.eventId), csvEsc(tierKeyString(ev)), csvEsc(st.earliestUtc))
            .arg(st.spreadMs, 0, 'f', 1)
            .arg(st.hasCoords ? QString::number(st.meanLat, 'f', 4) : QString())
            .arg(st.hasCoords ? QString::number(st.meanLon, 'f', 4) : QString())
            .arg(st.scatterKm, 0, 'f', 2)
            .arg(ev.reports.size()).arg(ev.distinctReportingSites().size())
            .arg(ev.effectivePositiveChecks()).arg(ev.effectiveNegativeChecks())
            .arg(st.maxSigma, 0, 'f', 2)
            .arg(ev.ambiguous ? QStringLiteral("yes") : QStringLiteral("no"))
            .arg(csvEsc(ev.relatedEventIds.join(QLatin1Char(' '))))
            .toUtf8();
        QSet<QString> repStations;
        for (const auto& r : ev.reports)
        {
            repStations.insert(r.stationId);
            obsCsv += QStringLiteral("%1,report,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14,,yes\n")
                .arg(csvEsc(ev.eventId), csvEsc(r.stationId), csvEsc(r.nickname), csvEsc(r.siteGroup),
                     csvEsc(r.observationId), csvEsc(r.captureUtc), csvEsc(r.timeBasis))
                .arg(r.exposureMs, 0, 'f', 1).arg(r.durationMs, 0, 'f', 1).arg(r.frameCount)
                .arg(r.latitudeDeg, 0, 'f', 4).arg(r.longitudeDeg, 0, 'f', 4)
                .arg(r.positionErrorKm, 0, 'f', 2).arg(r.peakSigma, 0, 'f', 2)
                .toUtf8();
        }
        for (const auto& c : ev.checks)
        {
            const bool eff = !repStations.contains(c.stationId);
            obsCsv += QStringLiteral("%1,check,%2,%3,%4,,%5,,,,,,,,%6,%7,%8\n")
                .arg(csvEsc(ev.eventId), csvEsc(c.stationId), csvEsc(c.nickname), csvEsc(c.siteGroup),
                     csvEsc(c.measuredUtc.isEmpty() ? c.captureUtc : c.measuredUtc))
                .arg(c.peakSigma, 0, 'f', 2)
                .arg(csvEsc(c.result), eff ? QStringLiteral("yes") : QStringLiteral("no"))
                .toUtf8();
        }
    }
    if (!writeAtomicFile(dir.filePath(QStringLiteral("events.csv")), evCsv, &error)) return {};
    if (!writeAtomicFile(dir.filePath(QStringLiteral("observations.csv")), obsCsv, &error)) return {};

    // Extract unpruned server timeline per event when present.
    QMap<QString, QJsonArray> timelineByEvent;
    const QJsonArray allTimeline = serverExportJson.value(QStringLiteral("timeline")).toArray();
    for (const QJsonValue& tv : allTimeline)
    {
        const QJsonObject obj = tv.toObject();
        const QString eid = obj.value(QStringLiteral("event_id")).toString();
        if (!eid.isEmpty()) timelineByEvent[eid].append(obj);
    }

    // Build self-contained offline group_report.html.
    QString html;
    html.reserve(16384);
    html += QStringLiteral("<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>");
    html += QStringLiteral("<title>SeleneWatch Group Report — %1</title><style>%2</style></head><body><main>")
        .arg(htmlEsc(snap.group.name), reportCss());
    html += QStringLiteral("<h1>Collaborative Watch Group Report</h1>");
    html += QStringLiteral("<p class='sub'>Group <b>%1</b> (<span class='mono'>%2</span>) · %3 stations across %4 sites · Generated %5</p>")
        .arg(htmlEsc(snap.group.name), htmlEsc(snap.group.groupId))
        .arg(snap.roster.size()).arg(sites.size()).arg(htmlEsc(nowUtcIso()));
    if (hasSimulatedNodes)
    {
        html += QStringLiteral("<div class='banner-sim'>SIMULATED / TEST SESSION — One or more local SeleneWatchTestNode simulators participated in this group. Do not treat simulated detections as real lunar impacts.</div>");
    }
    html += QStringLiteral("<div class='stats'>"
        "<div class='stat'><span>Confirmed Multi-Site</span><b>%1</b></div>"
        "<div class='stat'><span>Faint Recovery</span><b>%2</b></div>"
        "<div class='stat'><span>Ambiguous</span><b>%3</b></div>"
        "<div class='stat'><span>Co-located</span><b>%4</b></div>"
        "<div class='stat'><span>Single-Site</span><b>%5</b></div>"
        "<div class='stat'><span>Checked Negative</span><b>%6</b></div>"
        "</div>").arg(nConf).arg(nRec).arg(nAmb).arg(nColoc).arg(nSingle).arg(nNeg);

    if (!mapPngB64.isEmpty())
    {
        html += QStringLiteral("<div class='mapWrap'><img alt='Collaborative lunar event map' src='data:image/png;base64,%1'>"
            "<div class='muted'>Live lunar map snapshot at report generation time.</div></div>")
            .arg(QString::fromLatin1(mapPngB64));
    }

    html += QStringLiteral("<h2>Downloads &amp; Logs</h2><div class='card'>%1 · %2 · %3 · %4</div>")
        .arg(fileLink(dir.filePath(QStringLiteral("events.csv")), QStringLiteral("events.csv")),
             fileLink(dir.filePath(QStringLiteral("observations.csv")), QStringLiteral("observations.csv")),
             fileLink(dir.filePath(QStringLiteral("group_summary.json")), QStringLiteral("group_summary.json")),
             fileLink(logFilePath_, QStringLiteral("host_session.jsonl")));
    const QString auditFile = dir.filePath(QStringLiteral("server_audit.jsonl"));
    if (QFileInfo::exists(auditFile))
        html += QStringLiteral("<p class='muted'>Server audit log: %1 (unpruned, no bearer tokens)</p>")
            .arg(fileLink(auditFile, QStringLiteral("server_audit.jsonl")));

    html += QStringLiteral("<h2>Event Summary (%1)</h2>").arg(events.size());
    if (events.isEmpty())
    {
        html += QStringLiteral("<div class='card'>No flash reports were received during this session.</div>");
    }
    else
    {
        html += QStringLiteral("<div class='card'><table><tr><th>Event</th><th>Verdict</th><th>UTC</th><th>Coords</th><th>Scatter</th><th>Reports / Sites</th><th>Checks (Sup / Neg)</th><th>Peak σ</th></tr>");
        for (const auto& ev : events)
        {
            const EventStats st = computeEventStats(ev);
            html += QStringLiteral("<tr><td class='mono'><a href='#ev-%1'>EV-%1</a></td>"
                "<td><span class='badge' style='background:%2'>%3</span></td>"
                "<td class='mono'>%4</td><td>%5</td><td>%6 km</td><td>%7 / %8</td><td>%9 / %10</td><td>%11σ</td></tr>")
                .arg(htmlEsc(ev.eventId), tierBadgeColor(ev), htmlEsc(ev.tierLabel()),
                     htmlEsc(st.earliestUtc),
                     st.hasCoords ? htmlEsc(formatLatLon(st.meanLat, st.meanLon)) : QStringLiteral("—"))
                .arg(st.scatterKm, 0, 'f', 1)
                .arg(ev.reports.size()).arg(ev.distinctReportingSites().size())
                .arg(ev.effectivePositiveChecks()).arg(ev.effectiveNegativeChecks())
                .arg(st.maxSigma, 0, 'f', 1);
        }
        html += QStringLiteral("</table></div>");

        html += QStringLiteral("<h2>Event Dossiers</h2>");
        for (const auto& ev : events)
        {
            const EventStats st = computeEventStats(ev);
            html += QStringLiteral("<div class='card' id='ev-%1'><h3>EV-%1 <span class='badge' style='background:%2'>%3</span></h3>")
                .arg(htmlEsc(ev.eventId), tierBadgeColor(ev), htmlEsc(ev.tierLabel()));
            html += QStringLiteral("<p class='muted'>Earliest UTC: %1 · Spread: %2 ms · Mean: %3 · Scatter: %4 km%5</p>")
                .arg(htmlEsc(st.earliestUtc)).arg(st.spreadMs, 0, 'f', 0)
                .arg(st.hasCoords ? htmlEsc(formatLatLon(st.meanLat, st.meanLon)) : QStringLiteral("—"))
                .arg(st.scatterKm, 0, 'f', 1)
                .arg(ev.relatedEventIds.isEmpty() ? QString() : QStringLiteral(" · Linked: ") + htmlEsc(ev.relatedEventIds.join(QStringLiteral(", "))));
            html += QStringLiteral("<table><tr><th>Station</th><th>Site</th><th>Obs ID</th><th>Capture UTC</th><th>Basis</th><th>Coords</th><th>Dur / Frames</th><th>Peak σ</th></tr>");
            QSet<QString> repStations;
            for (const auto& r : ev.reports)
            {
                repStations.insert(r.stationId);
                html += QStringLiteral("<tr><td>%1 (%2)</td><td>%3</td><td class='mono'>%4</td><td class='mono'>%5</td>"
                    "<td>%6</td><td>%7</td><td>%8 ms / %9</td><td>%10σ</td></tr>")
                    .arg(htmlEsc(r.nickname), htmlEsc(r.stationId), htmlEsc(r.siteGroup),
                         htmlEsc(r.observationId), htmlEsc(r.captureUtc), htmlEsc(r.timeBasis),
                         htmlEsc(formatLatLon(r.latitudeDeg, r.longitudeDeg)))
                    .arg(r.durationMs, 0, 'f', 0).arg(r.frameCount).arg(r.peakSigma, 0, 'f', 1);
            }
            html += QStringLiteral("</table>");
            if (!ev.checks.isEmpty())
            {
                html += QStringLiteral("<table><tr><th>Station</th><th>Site</th><th>Check Result</th><th>Peak σ</th><th>Limit σ</th><th>Control Max σ</th><th>Effective</th></tr>");
                for (const auto& c : ev.checks)
                {
                    const bool eff = !repStations.contains(c.stationId);
                    html += QStringLiteral("<tr><td>%1 (%2)</td><td>%3</td><td>%4</td><td>%5σ</td><td>%6σ</td><td>%7σ</td><td>%8</td></tr>")
                        .arg(htmlEsc(c.nickname), htmlEsc(c.stationId), htmlEsc(c.siteGroup), htmlEsc(c.result))
                        .arg(c.peakSigma, 0, 'f', 1).arg(c.limitSigma, 0, 'f', 1).arg(c.controlMaxSigma, 0, 'f', 1)
                        .arg(eff ? QStringLiteral("Yes") : QStringLiteral("No (self-check)"));
                }
                html += QStringLiteral("</table>");
            }
            const auto tl = timelineByEvent.value(ev.eventId);
            if (!tl.isEmpty())
            {
                html += QStringLiteral("<details><summary>Server Timeline (%1 entries)</summary><table><tr><th>UTC</th><th>Kind</th><th>Station</th><th>Detail</th></tr>").arg(tl.size());
                for (const QJsonValue& tv : tl)
                {
                    const QJsonObject o = tv.toObject();
                    html += QStringLiteral("<tr><td class='mono'>%1</td><td class='mono'>%2</td><td>%3</td><td class='mono'>%4</td></tr>")
                        .arg(htmlEsc(o.value(QStringLiteral("server_utc")).toString()),
                             htmlEsc(o.value(QStringLiteral("kind")).toString()),
                             htmlEsc(o.value(QStringLiteral("station_id")).toString()),
                             htmlEsc(QString::fromUtf8(QJsonDocument(o.value(QStringLiteral("payload")).toObject()).toJson(QJsonDocument::Compact))));
                }
                html += QStringLiteral("</table></details>");
            }
            html += QStringLiteral("</div>");
        }
    }

    html += QStringLiteral("<h2>Station Roster (%1)</h2><div class='card'><table><tr><th>Station</th><th>Site Group</th><th>Role</th><th>Aperture</th><th>Reports</th><th>Checks</th><th>Last Seen UTC</th></tr>")
        .arg(snap.roster.size());
    for (const auto& m : snap.roster)
    {
        html += QStringLiteral("<tr><td>%1 (%2)</td><td>%3</td><td>%4</td><td>%5 mm</td><td>%6</td><td>%7</td><td class='mono'>%8</td></tr>")
            .arg(htmlEsc(m.nickname), htmlEsc(m.stationId), htmlEsc(m.siteGroup), htmlEsc(collabRoleToString(m.role)))
            .arg(m.apertureMm).arg(m.reportCount).arg(m.checkCount).arg(htmlEsc(m.lastSeenUtc));
    }
    html += QStringLiteral("</table></div></main></body></html>");

    const QString htmlPath = dir.filePath(QStringLiteral("group_report.html"));
    if (!writeAtomicFile(htmlPath, html.toUtf8(), &error)) return {};
    lastReportPath_ = htmlPath;
    return htmlPath;
}

bool CollabSessionLogger::writeWatchFolderSummary(const QString& watchFolder, const CollabSnapshot& snap,
    const QString& myStationId, const QString& myNickname, const QString& mySiteGroup,
    CollabRole myRole, bool hasSimulatedNodes, QString* errorOut) const
{
    if (watchFolder.isEmpty() || !QDir(watchFolder).exists()) return true;
    const QString cleanWatch = QDir::cleanPath(watchFolder);

    int nConf = 0, nRec = 0, nAmb = 0, nColoc = 0, nSingle = 0, nNeg = 0;
    int myReports = 0, myChecks = 0, inFovMissed = 0;
    QJsonArray clipArr;
    for (const auto& ev : snap.events)
    {
        const QString tk = tierKeyString(ev);
        if (tk == QStringLiteral("confirmed_multi_site")) ++nConf;
        else if (tk == QStringLiteral("faint_recovery")) ++nRec;
        else if (tk == QStringLiteral("ambiguous")) ++nAmb;
        else if (tk == QStringLiteral("co_located")) ++nColoc;
        else if (tk == QStringLiteral("checked_negative")) ++nNeg;
        else ++nSingle;
        const auto link = byEventId_.value(ev.eventId);
        if (link.myContribution == QStringLiteral("reported")) ++myReports;
        else if (link.myContribution != QStringLiteral("none") && !link.myContribution.isEmpty()) ++myChecks;
        else if (link.fovChecked && link.inMyFov) ++inFovMissed;

        if (!link.clipFolder.isEmpty() && QDir::cleanPath(link.watchFolder) == cleanWatch)
        {
            QStringList stationLabels;
            for (const auto& r : ev.reports)
                stationLabels.append(QStringLiteral("%1 (%2)").arg(r.nickname, r.siteGroup));
            clipArr.append(QJsonObject{
                {QStringLiteral("clip_name"), QFileInfo(link.clipFolder).fileName()},
                {QStringLiteral("clip_folder"), link.clipFolder},
                {QStringLiteral("event_id"), ev.eventId},
                {QStringLiteral("tier"), tk},
                {QStringLiteral("tier_label"), ev.tierLabel()},
                {QStringLiteral("stations"), stationLabels.join(QStringLiteral(", "))},
                {QStringLiteral("worksheet_path"), link.worksheetPath},
            });
        }
    }

    const QJsonObject summary{
        {QStringLiteral("schema_version"), QStringLiteral("1.0")},
        {QStringLiteral("updated_utc"), nowUtcIso()},
        {QStringLiteral("group_id"), snap.group.groupId},
        {QStringLiteral("group_name"), snap.group.name},
        {QStringLiteral("station_id"), myStationId},
        {QStringLiteral("nickname"), myNickname},
        {QStringLiteral("site_group"), mySiteGroup},
        {QStringLiteral("role"), collabRoleToString(myRole)},
        {QStringLiteral("client_report_path"), QDir(sessionDir_).filePath(QStringLiteral("client_report.html"))},
        {QStringLiteral("client_log_dir"), sessionDir_},
        {QStringLiteral("simulated_or_playback"), context_.isPlaybackOrTestSource},
        {QStringLiteral("has_simulated_nodes"), hasSimulatedNodes},
        {QStringLiteral("source_summary"), context_.sourceName},
        {QStringLiteral("counts"), QJsonObject{
            {QStringLiteral("confirmed_multi_site"), nConf},
            {QStringLiteral("faint_recovery"), nRec},
            {QStringLiteral("ambiguous"), nAmb},
            {QStringLiteral("co_located"), nColoc},
            {QStringLiteral("single_site"), nSingle},
            {QStringLiteral("checked_negative"), nNeg},
            {QStringLiteral("my_reports"), myReports},
            {QStringLiteral("my_checks"), myChecks},
            {QStringLiteral("in_fov_missed"), inFovMissed},
        }},
        {QStringLiteral("clips"), clipArr},
    };
    return writeAtomicFile(QDir(cleanWatch).filePath(QStringLiteral("collab_summary.json")),
        QJsonDocument(summary).toJson(QJsonDocument::Indented), errorOut);
}

QString CollabSessionLogger::writeClientReport(const CollabSnapshot& snap, const QString& myStationId,
    const QString& myNickname, const QString& mySiteGroup, CollabRole myRole,
    const QByteArray& mapPngB64, bool hasSimulatedNodes,
    QStringList* updatedWatchFoldersOut, QString& error)
{
    if (sessionDir_.isEmpty())
    {
        error = QStringLiteral("Client log session is not started.");
        return {};
    }
    const QDir dir(sessionDir_);
    QDir().mkpath(dir.absolutePath());
    if (!writeEvidenceIndex(&error)) return {};

    // Bucket events for actionable observer review.
    QList<CollabEvent> confirmedMine, inFovMissed, mineSoloOrColoc, outsideOrOther;
    for (const auto& ev : snap.events)
    {
        const auto link = byEventId_.value(ev.eventId);
        const bool iReported = (link.myContribution == QStringLiteral("reported"));
        const bool iChecked = (link.myContribution != QStringLiteral("none") && !link.myContribution.isEmpty() && !iReported);
        const auto tier = ev.tier();
        if ((iReported || iChecked) && (tier == CollabEventTier::ConfirmedMultiSite
                || tier == CollabEventTier::RecoveredSupport || ev.ambiguous))
        {
            confirmedMine.append(ev);
        }
        else if (!iReported && !iChecked && link.fovChecked && link.inMyFov)
        {
            inFovMissed.append(ev);
        }
        else if (iReported || iChecked)
        {
            mineSoloOrColoc.append(ev);
        }
        else
        {
            outsideOrOther.append(ev);
        }
    }

    QByteArray csv = "event_id,bucket,tier,capture_utc,lat_deg,lon_deg,my_contribution,in_my_fov,predicted_x,predicted_y,other_reports,supporting_checks,negative_checks,inconclusive_checks,feedback_summary,clip_folder,worksheet_path,ser_path,continuous_ser_path\n";
    auto appendBucketCsv = [&](const QList<CollabEvent>& list, const QString& bucket) {
        for (const auto& ev : list)
        {
            const auto l = byEventId_.value(ev.eventId);
            int otherRep = 0;
            QStringList fbParts;
            for (const auto& r : ev.reports)
            {
                if (myStationId.isEmpty() || r.stationId != myStationId)
                {
                    ++otherRep;
                    fbParts.append(QStringLiteral("report:%1(%2,%3s)")
                        .arg(r.nickname, r.siteGroup).arg(r.peakSigma, 0, 'f', 1));
                }
            }
            for (const auto& c : ev.checks)
            {
                if (myStationId.isEmpty() || c.stationId != myStationId)
                {
                    fbParts.append(QStringLiteral("check:%1=%2(%3s)")
                        .arg(c.nickname, c.result).arg(c.peakSigma, 0, 'f', 1));
                }
            }
            csv += QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14,%15,%16,%17,%18,%19\n")
                .arg(csvEsc(ev.eventId), csvEsc(bucket), csvEsc(tierKeyString(ev)),
                     csvEsc(l.captureUtc),
                     l.hasCoord ? QString::number(l.latDeg, 'f', 4) : QString(),
                     l.hasCoord ? QString::number(l.lonDeg, 'f', 4) : QString(),
                     csvEsc(l.myContribution),
                     l.fovChecked ? (l.inMyFov ? QStringLiteral("yes") : QStringLiteral("no")) : QStringLiteral("unknown"),
                     l.inMyFov ? QString::number(l.predictedX, 'f', 1) : QString(),
                     l.inMyFov ? QString::number(l.predictedY, 'f', 1) : QString())
                .arg(otherRep)
                .arg(ev.effectivePositiveChecks())
                .arg(ev.effectiveNegativeChecks())
                .arg(ev.effectiveInconclusiveChecks())
                .arg(csvEsc(fbParts.join(QStringLiteral("; "))),
                     csvEsc(l.clipFolder), csvEsc(l.worksheetPath), csvEsc(l.serPath), csvEsc(l.continuousSerPath))
                .toUtf8();
        }
    };
    appendBucketCsv(confirmedMine, QStringLiteral("confirmed_with_my_evidence"));
    appendBucketCsv(inFovMissed, QStringLiteral("in_my_fov_inspect_manually"));
    appendBucketCsv(mineSoloOrColoc, QStringLiteral("my_single_or_colocated"));
    appendBucketCsv(outsideOrOther, QStringLiteral("outside_fov_or_offline"));
    if (!writeAtomicFile(dir.filePath(QStringLiteral("my_evidence.csv")), csv, &error)) return {};

    QString html;
    html.reserve(16384);
    html += QStringLiteral("<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>");
    html += QStringLiteral("<title>My Collaborative Evidence Report — %1</title><style>%2</style></head><body><main>")
        .arg(htmlEsc(snap.group.name), reportCss());
    html += QStringLiteral("<h1>My Collaborative Watch &amp; Evidence Report</h1>");
    html += QStringLiteral("<p class='sub'>Group <b>%1</b> (<span class='mono'>%2</span>) · Station <b>%3</b> (%4, %5, %6) · Generated %7</p>")
        .arg(htmlEsc(snap.group.name), htmlEsc(snap.group.groupId),
             htmlEsc(myNickname), htmlEsc(myStationId), htmlEsc(mySiteGroup),
             htmlEsc(collabRoleToString(myRole)), htmlEsc(nowUtcIso()));

    if (hasSimulatedNodes || context_.isPlaybackOrTestSource)
    {
        QString reason;
        if (hasSimulatedNodes && context_.isPlaybackOrTestSource)
            reason = QStringLiteral("Simulated test nodes participated and this client used a playback / test source.");
        else if (hasSimulatedNodes)
            reason = QStringLiteral("One or more local SeleneWatchTestNode simulators participated in this group.");
        else
            reason = QStringLiteral("This client used a playback / test video source (%1).").arg(context_.sourceName);
        html += QStringLiteral("<div class='banner-sim'>TEST / PLAYBACK SESSION — %1</div>").arg(htmlEsc(reason));
    }

    html += QStringLiteral("<div class='stats'>"
        "<div class='stat'><span>Confirmed w/ My Evidence</span><b>%1</b></div>"
        "<div class='stat'><span>In My FOV (Inspect)</span><b>%2</b></div>"
        "<div class='stat'><span>My Single / Co-located</span><b>%3</b></div>"
        "<div class='stat'><span>Outside FOV / Other</span><b>%4</b></div>"
        "</div>").arg(confirmedMine.size()).arg(inFovMissed.size())
                 .arg(mineSoloOrColoc.size()).arg(outsideOrOther.size());

    html += QStringLiteral("<div class='card'><h3>Local Observing Context (Private — Never Uploaded)</h3>"
        "<p class='muted'>Source: %1 · Camera: %2<br>Clock check: %3<br>Lunar coordinates: %4<br>Watch folder: %5</p>"
        "<p class='muted'>Downloads: %6 · %7 · %8</p></div>")
        .arg(htmlEsc(context_.sourceName.isEmpty() ? QStringLiteral("unknown") : context_.sourceName),
             htmlEsc(context_.cameraSummary.isEmpty() ? QStringLiteral("—") : context_.cameraSummary),
             htmlEsc(context_.clockOffsetNote.isEmpty() ? QStringLiteral("not recorded") : context_.clockOffsetNote),
             htmlEsc(context_.lunarCoordsLocked ? context_.lunarCoordsSummary : QStringLiteral("not locked")),
             htmlEsc(context_.watchFolder.isEmpty() ? QStringLiteral("none active") : context_.watchFolder),
             fileLink(dir.filePath(QStringLiteral("my_evidence.csv")), QStringLiteral("my_evidence.csv")),
             fileLink(dir.filePath(QStringLiteral("evidence_index.json")), QStringLiteral("evidence_index.json")),
             fileLink(logFilePath_, QStringLiteral("client_session.jsonl")));

    if (!mapPngB64.isEmpty())
    {
        html += QStringLiteral("<div class='mapWrap'><img alt='Collaborative lunar event map' src='data:image/png;base64,%1'>"
            "<div class='muted'>Live lunar map snapshot at report generation time.</div></div>")
            .arg(QString::fromLatin1(mapPngB64));
    }

    auto renderBucket = [&](const QString& title, const QString& hint, const QList<CollabEvent>& list, bool showFovHint) {
        html += QStringLiteral("<h2>%1 (%2)</h2><p class='muted'>%3</p>").arg(htmlEsc(title)).arg(list.size()).arg(htmlEsc(hint));
        if (list.isEmpty())
        {
            html += QStringLiteral("<div class='card muted'>None.</div>");
            return;
        }
        html += QStringLiteral("<div class='card'><table><tr><th>Event</th><th>Verdict</th><th>UTC</th><th>Coords</th><th>My Role</th><th>Stations</th><th>Local Evidence / Hint</th></tr>");
        for (const auto& ev : list)
        {
            const auto l = byEventId_.value(ev.eventId);
            QStringList stNames;
            for (const auto& r : ev.reports)
                stNames.append(QStringLiteral("%1 (%2)").arg(r.nickname, r.siteGroup));
            QStringList links;
            if (!l.worksheetPath.isEmpty()) links.append(fileLink(l.worksheetPath, QStringLiteral("flash-1.html")));
            if (!l.overviewPath.isEmpty()) links.append(fileLink(l.overviewPath, QStringLiteral("overview")));
            if (!l.serPath.isEmpty()) links.append(fileLink(l.serPath, QStringLiteral("event.ser")));
            if (!l.continuousSerPath.isEmpty()) links.append(fileLink(l.continuousSerPath, QStringLiteral("recording.ser")));
            if (showFovHint && l.inMyFov)
                links.prepend(QStringLiteral("<b>Predicted pixel (%1, %2)</b>")
                    .arg(l.predictedX, 0, 'f', 0).arg(l.predictedY, 0, 'f', 0));
            const QString evLinks = links.isEmpty() ? QStringLiteral("<span class='muted'>No local clip bound</span>") : links.join(QStringLiteral(" · "));
            html += QStringLiteral("<tr><td class='mono'>EV-%1</td><td><span class='badge' style='background:%2'>%3</span></td>"
                "<td class='mono'>%4</td><td>%5</td><td>%6</td><td>%7</td><td>%8</td></tr>")
                .arg(htmlEsc(ev.eventId), tierBadgeColor(ev), htmlEsc(ev.tierLabel()),
                     htmlEsc(l.captureUtc),
                     l.hasCoord ? htmlEsc(formatLatLon(l.latDeg, l.lonDeg)) : QStringLiteral("—"),
                     htmlEsc(l.myContribution),
                     htmlEsc(stNames.join(QStringLiteral(", "))),
                     evLinks);
        }
        html += QStringLiteral("</table></div>");
    };

    renderBucket(QStringLiteral("1. Confirmed / Corroborated Hits With My Evidence"),
        QStringLiteral("Multi-site confirmations, faint recoveries, or ambiguous proximity events where you contributed a report or check."),
        confirmedMine, false);
    renderBucket(QStringLiteral("2. Group Hits Inside My FOV — Inspect Manually"),
        QStringLiteral("Events reported by other stations that fell inside your locked lunar FOV where no local trigger fired. Check the predicted pixel around that UTC."),
        inFovMissed, true);
    renderBucket(QStringLiteral("3. My Single-Site & Co-Located Detections"),
        QStringLiteral("Events where you reported or checked without independent multi-site confirmation yet."),
        mineSoloOrColoc, false);
    renderBucket(QStringLiteral("4. Outside My FOV / Offline / Unchecked"),
        QStringLiteral("Other group events outside your locked lunar field or with no locked FOV geometry."),
        outsideOrOther, false);

    // Per-observation feedback summary for every flash report submitted by this station.
    QList<CollabEvent> mySubmitted;
    for (const auto& ev : snap.events)
    {
        const auto l = byEventId_.value(ev.eventId);
        bool mine = (l.myContribution == QStringLiteral("reported"));
        if (!mine && !myStationId.isEmpty())
        {
            for (const auto& r : ev.reports)
                if (r.stationId == myStationId) { mine = true; break; }
        }
        if (mine) mySubmitted.append(ev);
    }
    html += QStringLiteral("<h2>Feedback Received on My Submitted Observations (%1)</h2>"
        "<p class='muted'>All confirming reports and recovery checks received from partner stations for every observation you submitted.</p>")
        .arg(mySubmitted.size());
    if (mySubmitted.isEmpty())
    {
        html += QStringLiteral("<div class='card muted'>You did not submit any flash observations during this session.</div>");
    }
    else
    {
        for (const auto& ev : mySubmitted)
        {
            const auto l = byEventId_.value(ev.eventId);
            const CollabReport* myRep = nullptr;
            QSet<QString> repStations;
            for (const auto& r : ev.reports)
            {
                repStations.insert(r.stationId);
                if (!myStationId.isEmpty() && r.stationId == myStationId && !myRep)
                    myRep = &r;
            }
            const QDateTime myDt = myRep ? parseIsoUtc(myRep->captureUtc) : parseIsoUtc(l.captureUtc);
            const double myLat = myRep ? myRep->latitudeDeg : l.latDeg;
            const double myLon = myRep ? myRep->longitudeDeg : l.lonDeg;
            QStringList localLinks;
            if (!l.worksheetPath.isEmpty()) localLinks.append(fileLink(l.worksheetPath, QStringLiteral("flash-1.html")));
            if (!l.serPath.isEmpty()) localLinks.append(fileLink(l.serPath, QStringLiteral("event.ser")));

            int otherReports = 0;
            for (const auto& r : ev.reports)
                if (myStationId.isEmpty() || r.stationId != myStationId) ++otherReports;

            html += QStringLiteral("<div class='card'><h3>EV-%1 <span class='badge' style='background:%2'>%3</span></h3>"
                "<p class='muted'>My observation: %4 · %5 · %6σ · Partner reports: %7 · Checks: +%8 supporting / -%9 negative / ?%10 inconclusive%11</p>")
                .arg(htmlEsc(ev.eventId), tierBadgeColor(ev), htmlEsc(ev.tierLabel()),
                     htmlEsc(myRep ? myRep->captureUtc : l.captureUtc),
                     l.hasCoord ? htmlEsc(formatLatLon(myLat, myLon)) : QStringLiteral("—"))
                .arg(myRep ? myRep->peakSigma : l.peakSigma, 0, 'f', 1)
                .arg(otherReports)
                .arg(ev.effectivePositiveChecks())
                .arg(ev.effectiveNegativeChecks())
                .arg(ev.effectiveInconclusiveChecks())
                .arg(localLinks.isEmpty() ? QString() : QStringLiteral(" · ") + localLinks.join(QStringLiteral(" · ")));

            bool anyPartnerFeedback = false;
            for (const auto& r : ev.reports)
                if (myStationId.isEmpty() || r.stationId != myStationId) { anyPartnerFeedback = true; break; }
            for (const auto& c : ev.checks)
                if (myStationId.isEmpty() || c.stationId != myStationId) { anyPartnerFeedback = true; break; }

            if (!anyPartnerFeedback)
            {
                html += QStringLiteral("<p class='muted'>No partner reports or recovery checks received yet for this observation.</p>");
            }
            else
            {
                html += QStringLiteral("<table><tr><th>Partner</th><th>Site</th><th>Feedback Type</th><th>Timing / Δt</th><th>Offset / Detail</th><th>Peak σ (Limit / Ctrl)</th></tr>");
                for (const auto& r : ev.reports)
                {
                    if (!myStationId.isEmpty() && r.stationId == myStationId) continue;
                    const QDateTime rDt = parseIsoUtc(r.captureUtc);
                    const QString dtStr = (myDt.isValid() && rDt.isValid())
                        ? QStringLiteral("%1 (%2 ms)").arg(r.captureUtc).arg(myDt.msecsTo(rDt))
                        : r.captureUtc;
                    const double distKm = l.hasCoord ? lunarDistKm(myLat, myLon, r.latitudeDeg, r.longitudeDeg) : 0.0;
                    const auto* mem = snap.findMember(r.stationId);
                    const QString apStr = (mem && mem->apertureMm > 0) ? QStringLiteral(" (%1 mm)").arg(mem->apertureMm) : QString();
                    html += QStringLiteral("<tr><td>%1%2</td><td>%3</td><td><b>Independent report</b></td><td class='mono'>%4</td><td>%5 km · %6 (%7)</td><td><b>%8σ</b></td></tr>")
                        .arg(htmlEsc(r.nickname), htmlEsc(apStr), htmlEsc(r.siteGroup),
                             htmlEsc(dtStr))
                        .arg(distKm, 0, 'f', 1)
                        .arg(htmlEsc(formatLatLon(r.latitudeDeg, r.longitudeDeg)), htmlEsc(r.timeBasis))
                        .arg(r.peakSigma, 0, 'f', 1);
                }
                for (const auto& c : ev.checks)
                {
                    if (!myStationId.isEmpty() && c.stationId == myStationId) continue;
                    const bool superseded = repStations.contains(c.stationId);
                    const auto* mem = snap.findMember(c.stationId);
                    const QString apStr = (mem && mem->apertureMm > 0) ? QStringLiteral(" (%1 mm)").arg(mem->apertureMm) : QString();
                    const QString detail = !c.reason.isEmpty()
                        ? c.reason
                        : (superseded ? QStringLiteral("superseded by partner's own report") : QStringLiteral("effective recovery check"));
                    html += QStringLiteral("<tr><td>%1%2</td><td>%3</td><td><code>%4</code></td><td class='mono'>%5</td><td>%6</td><td>%7σ (lim %8σ · ctrl %9σ)</td></tr>")
                        .arg(htmlEsc(c.nickname), htmlEsc(apStr), htmlEsc(c.siteGroup),
                             htmlEsc(c.result),
                             htmlEsc(c.measuredUtc.isEmpty() ? c.captureUtc : c.measuredUtc),
                             htmlEsc(detail))
                        .arg(c.peakSigma, 0, 'f', 1)
                        .arg(c.limitSigma, 0, 'f', 1)
                        .arg(c.controlMaxSigma, 0, 'f', 1);
                }
                html += QStringLiteral("</table>");
            }
            html += QStringLiteral("</div>");
        }
    }

    html += QStringLiteral("</main></body></html>");
    const QString htmlPath = dir.filePath(QStringLiteral("client_report.html"));
    if (!writeAtomicFile(htmlPath, html.toUtf8(), &error)) return {};
    lastReportPath_ = htmlPath;

    // Decision 4: write collab_summary.json into every linked Moon Flashes watch folder.
    const QStringList watches = linkedWatchFolders();
    for (const QString& wf : watches)
    {
        if (writeWatchFolderSummary(wf, snap, myStationId, myNickname, mySiteGroup, myRole, hasSimulatedNodes, nullptr))
        {
            if (updatedWatchFoldersOut) updatedWatchFoldersOut->append(wf);
        }
    }
    return htmlPath;
}
