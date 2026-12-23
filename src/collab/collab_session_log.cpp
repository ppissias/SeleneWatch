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

QString searchedOrNothing(const CollabCheck& check)
{
    const QString searched = checkSearchText(check);
    return searched.isEmpty() ? QStringLiteral("nothing") : searched;
}

QString fileHref(const QString& path)
{
    if (path.isEmpty()) return {};
    return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString(QUrl::FullyEncoded);
}

QString fileLink(const QString& path, const QString& label)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) return {};
    return QStringLiteral("<a href=\"%1\">%2</a>").arg(htmlEsc(fileHref(path)), htmlEsc(label));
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

// How near in time a clip must be to a report to be its clip.
constexpr qint64 kClipMatchMs = 2500;

bool isReported(const CollabLocalEvidenceLink& link)
{
    return link.myContribution == QStringLiteral("reported");
}

// Only a report, or a check that found the flash, is this station's evidence.
bool iSawIt(const CollabLocalEvidenceLink& link)
{
    return isReported(link) || link.myContribution == QStringLiteral("supporting_signal");
}

QString myRoleText(const CollabLocalEvidenceLink& link)
{
    if (isReported(link)) return QStringLiteral("I reported it");
    if (link.myContribution == QStringLiteral("supporting_signal")) return QStringLiteral("I found it in a check");
    if (link.myContribution == QStringLiteral("checked_negative")) return QStringLiteral("I looked and did not see it");
    if (link.myContribution == QStringLiteral("inconclusive")) return QStringLiteral("I looked, without a clear result");
    if (link.myContribution == QStringLiteral("unable_to_check")) return QStringLiteral("I could not check");
    return QStringLiteral("No report or check");
}

// A flash that this station's camera saw was in its image, also when its
// expected pixel is not known. A report typed in by hand says nothing about that.
CollabFieldAnswer fieldAnswer(const CollabLocalEvidenceLink& link)
{
    if (!iSawIt(link) || link.mode == QStringLiteral("manual")) return link.field;
    return {true, true, link.field.pixel};
}

QString fieldKey(const CollabLocalEvidenceLink& link)
{
    const CollabFieldAnswer field = fieldAnswer(link);
    if (!field.known) return QStringLiteral("unknown");
    return field.inside ? QStringLiteral("yes") : QStringLiteral("no");
}

QString fieldLabel(const CollabLocalEvidenceLink& link)
{
    const CollabFieldAnswer field = fieldAnswer(link);
    if (!field.known) return QStringLiteral("Unknown");
    if (!field.inside) return QStringLiteral("Outside my field");
    if (!field.pixel) return QStringLiteral("In my field");
    return QStringLiteral("In my field (%1, %2)")
        .arg(field.pixel->x(), 0, 'f', 0).arg(field.pixel->y(), 0, 'f', 0);
}

// The section of the observer's report that an event belongs to. The page, the
// tables and collab_summary.json all use this.
enum class ReportSection
{
    ConfirmedWithMyEvidence,
    InMyField,
    MyEvidenceOnly,
    Other,
};

ReportSection reportSection(const CollabEvent& ev, const CollabLocalEvidenceLink& link)
{
    if (iSawIt(link))
    {
        const auto tier = ev.tier();
        return tier == CollabEventTier::ConfirmedMultiSite || tier == CollabEventTier::RecoveredSupport || ev.ambiguous
            ? ReportSection::ConfirmedWithMyEvidence : ReportSection::MyEvidenceOnly;
    }
    const CollabFieldAnswer field = fieldAnswer(link);
    return field.known && field.inside ? ReportSection::InMyField : ReportSection::Other;
}

// What the partners answered about an event: their reports, and the checks they
// did not replace by a report of their own. This station is not in it.
struct PartnerResults
{
    QList<CollabReport> reports;
    QList<CollabCheck> checks;
    int supporting{0};
    int negative{0};
    int inconclusive{0};
};

PartnerResults partnerResults(const CollabEvent& ev, const QString& myStationId)
{
    PartnerResults out;
    QSet<QString> reported;
    for (const auto& r : ev.reports)
    {
        reported.insert(r.stationId);
        if (r.stationId != myStationId) out.reports.append(r);
    }
    for (const auto& c : ev.checks)
    {
        if (c.stationId == myStationId || reported.contains(c.stationId)) continue;
        out.checks.append(c);
        if (c.result == QStringLiteral("supporting_signal")) ++out.supporting;
        else if (c.result == QStringLiteral("checked_negative")) ++out.negative;
        else ++out.inconclusive;
    }
    return out;
}

// The watch folder of a clip saved as <watch folder>/clips/<clip>, or empty.
QString clipWatchFolder(const QString& clipFolder)
{
    const QDir clips = QFileInfo(clipFolder).dir();
    return clips.dirName() == QStringLiteral("clips")
        ? QDir::cleanPath(clips.absoluteFilePath(QStringLiteral(".."))) : QString{};
}

// One path of every clip, for a table cell.
QString clipPaths(const CollabLocalEvidenceLink& link, QString CollabClipFiles::* path)
{
    QStringList out;
    for (const auto& clip : link.clips)
        if (!(clip.*path).isEmpty()) out.append(clip.*path);
    return out.join(QStringLiteral("; "));
}

// Links to an event's local files that exist, or a note that there are none.
QString evidenceLinksHtml(const CollabLocalEvidenceLink& link)
{
    QStringList links;
    for (const auto& clip : link.clips)
        links << fileLink(clip.worksheetPath, QStringLiteral("flash-1.html"))
              << fileLink(clip.overviewPath, QStringLiteral("overview"))
              << fileLink(clip.serPath, QStringLiteral("event.ser"));
    links << fileLink(link.continuousSerPath, QStringLiteral("recording.ser"));
    links.removeAll(QString{});
    return links.isEmpty() ? QStringLiteral("<span class='muted'>No local clip</span>") : links.join(QStringLiteral(" · "));
}

QString unfinishedHtml(const QStringList& unfinished)
{
    if (unfinished.isEmpty()) return {};
    return QStringLiteral("<div class='banner-sim'>This report was written before everything had finished. "
        "Not included: %1.</div>").arg(htmlEsc(unfinished.join(QStringLiteral("; "))));
}

QJsonObject linkToJson(const CollabLocalEvidenceLink& l)
{
    QJsonArray clips;
    for (const auto& clip : l.clips)
        clips.append(QJsonObject{
            {QStringLiteral("clip_folder"), clip.folder},
            {QStringLiteral("ser_path"), clip.serPath},
            {QStringLiteral("worksheet_path"), clip.worksheetPath},
            {QStringLiteral("overview_path"), clip.overviewPath},
        });
    QJsonObject out{
        {QStringLiteral("observation_id"), l.observationId},
        {QStringLiteral("event_id"), l.eventId},
        {QStringLiteral("mode"), l.mode},
        {QStringLiteral("capture_utc"), l.captureUtc},
        {QStringLiteral("has_coord"), l.hasCoord},
        {QStringLiteral("latitude_deg"), l.latDeg},
        {QStringLiteral("longitude_deg"), l.lonDeg},
        {QStringLiteral("peak_sigma"), l.peakSigma},
        {QStringLiteral("watch_folder"), l.watchFolder},
        {QStringLiteral("clips"), clips},
        {QStringLiteral("continuous_ser_path"), l.continuousSerPath},
        {QStringLiteral("in_my_fov"), fieldKey(l)},
        {QStringLiteral("my_contribution"), l.myContribution},
        {QStringLiteral("local_clock_note"), l.localClockNote},
        {QStringLiteral("simulated_or_playback"), l.simulatedOrPlayback},
        {QStringLiteral("source_summary"), l.sourceSummary},
    };
    if (const auto pixel = fieldAnswer(l).pixel)
    {
        out.insert(QStringLiteral("predicted_x"), pixel->x());
        out.insert(QStringLiteral("predicted_y"), pixel->y());
    }
    return out;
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
    // Forget the last watch first: when this one has no folder, its report must
    // not overwrite the last one's.
    sessionDir_.clear();
    logFilePath_.clear();
    lastReportPath_.clear();
    byObsId_.clear();
    byEventId_.clear();
    savedLocalClips_.clear();
    seenWatchFolders_.clear();
    if (sessionDir.trimmed().isEmpty() || !QDir().mkpath(sessionDir)) return false;

    sessionDir_ = QDir(sessionDir).absolutePath();
    logFilePath_ = QDir(sessionDir_).filePath(
        mode_ == Mode::Host ? QStringLiteral("host_session.jsonl") : QStringLiteral("client_session.jsonl"));
    logFile_.setFileName(logFilePath_);
    if (!logFile_.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
    {
        sessionDir_.clear();
        logFilePath_.clear();
        return false;
    }

    active_ = true;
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
    for (const auto* links : {&byEventId_, &byObsId_})
    {
        for (const auto& l : *links)
        {
            if (!l.watchFolder.isEmpty()) out.insert(QDir::cleanPath(l.watchFolder));
            for (const auto& clip : l.clips)
                if (const QString folder = clipWatchFolder(clip.folder); !folder.isEmpty()) out.insert(folder);
        }
    }
    QStringList folders = out.values();
    folders.sort();
    return folders;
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

CollabLocalEvidenceLink CollabSessionLogger::newLink() const
{
    CollabLocalEvidenceLink link;
    link.watchFolder = context_.watchFolder;
    link.continuousSerPath = context_.activeContinuousSerPath;
    link.localClockNote = context_.clockOffsetNote;
    link.simulatedOrPlayback = context_.isPlaybackOrTestSource;
    link.sourceSummary = context_.sourceName;
    return link;
}

CollabLocalEvidenceLink& CollabSessionLogger::eventLink(const QString& eventId)
{
    if (!byEventId_.contains(eventId))
    {
        CollabLocalEvidenceLink link = newLink();
        link.eventId = eventId;
        link.mode = QStringLiteral("remote_only");
        byEventId_.insert(eventId, link);
    }
    return byEventId_[eventId];
}

void CollabSessionLogger::addClip(CollabLocalEvidenceLink& link, const QString& clipFolder) const
{
    const QDir dir(clipFolder);
    CollabClipFiles clip;
    clip.folder = dir.absolutePath();
    for (const auto& known : link.clips)
        if (known.folder == clip.folder) return;
    const auto existing = [&dir](const QString& name) {
        const QString path = dir.filePath(name);
        return QFileInfo::exists(path) ? path : QString{};
    };
    clip.serPath = existing(QStringLiteral("event.ser"));
    clip.worksheetPath = existing(QStringLiteral("flash-1.html"));
    clip.overviewPath = existing(QStringLiteral("00_overview.png"));
    link.clips.append(clip);
    if (link.watchFolder.isEmpty()) link.watchFolder = clipWatchFolder(clip.folder);
}

void CollabSessionLogger::addReportToEvent(const CollabLocalEvidenceLink& report)
{
    CollabLocalEvidenceLink& event = eventLink(report.eventId);
    const CollabFieldAnswer field = event.field;
    const QList<CollabClipFiles> clips = event.clips;
    event = report;
    event.field = field;
    for (const auto& clip : clips) addClip(event, clip.folder);
}

void CollabSessionLogger::unlinkClip(const QString& clipFolder)
{
    const auto remove = [folder = QDir(clipFolder).absolutePath()](QMap<QString, CollabLocalEvidenceLink>& links) {
        for (auto& link : links)
            link.clips.removeIf([&folder](const CollabClipFiles& clip) { return clip.folder == folder; });
    };
    remove(byObsId_);
    remove(byEventId_);
}

void CollabSessionLogger::recordOutgoingReport(const QString& observationId, const QString& mode,
    const QString& captureUtc, bool hasCoord, double latDeg, double lonDeg,
    double peakSigma, const QString& clipFolder)
{
    if (!active_ || observationId.isEmpty()) return;
    CollabLocalEvidenceLink link = newLink();
    link.observationId = observationId;
    link.mode = mode;
    link.captureUtc = captureUtc;
    link.hasCoord = hasCoord;
    link.latDeg = latDeg;
    link.lonDeg = lonDeg;
    link.peakSigma = peakSigma;
    link.myContribution = QStringLiteral("reported");
    if (!clipFolder.isEmpty())
    {
        // The report was solved from this clip, so it belongs to no other.
        unlinkClip(clipFolder);
        for (auto& saved : savedLocalClips_)
            if (QDir(saved.folder) == QDir(clipFolder)) saved.linked = true;
        addClip(link, clipFolder);
    }
    else if (const QDateTime reported = parseIsoUtc(captureUtc); reported.isValid())
    {
        // The clip can be saved before its report is made.
        SavedClip* nearest = nullptr;
        qint64 nearestMs = kClipMatchMs + 1;
        for (auto& saved : savedLocalClips_)
        {
            const QDateTime clipTime = parseIsoUtc(saved.captureUtc);
            if (saved.linked || !clipTime.isValid()) continue;
            const qint64 apart = std::abs(reported.msecsTo(clipTime));
            if (apart < nearestMs) { nearest = &saved; nearestMs = apart; }
        }
        if (nearest)
        {
            nearest->linked = true;
            addClip(link, nearest->folder);
        }
    }
    byObsId_.insert(observationId, link);
    appendRecord(QStringLiteral("local_report_sent"), linkToJson(link));
}

void CollabSessionLogger::recordReportAck(const QString& observationId, const QString& eventId,
    bool ambiguous, const QStringList& relatedEventIds)
{
    if (!active_ || eventId.isEmpty()) return;
    if (const auto report = byObsId_.find(observationId); report != byObsId_.end())
    {
        report->eventId = eventId;
        addReportToEvent(*report);
    }
    appendRecord(QStringLiteral("local_report_acked"), QJsonObject{
        {QStringLiteral("observation_id"), observationId},
        {QStringLiteral("event_id"), eventId},
        {QStringLiteral("ambiguous"), ambiguous},
        {QStringLiteral("related_event_ids"), QJsonArray::fromStringList(relatedEventIds)},
    });
    (void)writeEvidenceIndex();
}

void CollabSessionLogger::recordLocalClipSaved(const QString& clipFolder, const QString& captureUtcIso,
    const QString& eventId)
{
    if (!active_ || clipFolder.isEmpty()) return;
    QString linkedEventId = eventId;
    bool linked = false;
    if (!eventId.isEmpty())
    {
        addClip(eventLink(eventId), clipFolder);
        linked = true;
    }
    else if (const QDateTime clipTime = parseIsoUtc(captureUtcIso); clipTime.isValid())
    {
        CollabLocalEvidenceLink* nearest = nullptr;
        qint64 nearestMs = kClipMatchMs + 1;
        for (auto& report : byObsId_)
        {
            const QDateTime reported = parseIsoUtc(report.captureUtc);
            if (!report.clips.isEmpty() || !reported.isValid()) continue;
            const qint64 apart = std::abs(reported.msecsTo(clipTime));
            if (apart < nearestMs) { nearest = &report; nearestMs = apart; }
        }
        if (nearest)
        {
            addClip(*nearest, clipFolder);
            linkedEventId = nearest->eventId;
            if (!linkedEventId.isEmpty()) addReportToEvent(*nearest);
            linked = true;
        }
    }
    savedLocalClips_.append({clipFolder, captureUtcIso, linked});
    while (savedLocalClips_.size() > 64) savedLocalClips_.removeFirst();
    appendRecord(QStringLiteral("local_clip_saved"), QJsonObject{
        {QStringLiteral("clip_folder"), clipFolder},
        {QStringLiteral("capture_utc"), captureUtcIso},
        {QStringLiteral("bound_event_id"), linkedEventId},
        {QStringLiteral("bound"), linked},
    });
    if (linked) (void)writeEvidenceIndex();
}

void CollabSessionLogger::recordCheckResult(const CollabCheck& check)
{
    if (!active_ || check.eventId.isEmpty()) return;
    CollabLocalEvidenceLink& link = eventLink(check.eventId);
    if (!isReported(link)) link.myContribution = check.result;
    QJsonObject record = buildCollabCheckJson(check);
    record.remove(QStringLiteral("type"));
    appendRecord(QStringLiteral("local_check_finished"), record);
    (void)writeEvidenceIndex();
}

void CollabSessionLogger::syncEventsFromSnapshot(const CollabSnapshot& snap, const QString& myStationId,
    const FieldOf& fieldOf)
{
    if (!active_) return;
    bool dirty = false;
    for (const auto& ev : snap.events)
    {
        if (!byEventId_.contains(ev.eventId)) dirty = true;
        CollabLocalEvidenceLink& link = eventLink(ev.eventId);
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
            if (myStationId.isEmpty() || r.stationId != myStationId || !link.observationId.isEmpty()) continue;
            if (const auto report = byObsId_.find(r.observationId); report != byObsId_.end())
            {
                // The server has the report, but its answer never arrived.
                report->eventId = ev.eventId;
                addReportToEvent(*report);
            }
            else
            {
                link.observationId = r.observationId;
                link.myContribution = QStringLiteral("reported");
            }
            dirty = true;
        }
        if (link.myContribution == QStringLiteral("none") && !myStationId.isEmpty() && ev.checks.contains(myStationId))
        {
            link.myContribution = ev.checks.value(myStationId).result;
            dirty = true;
        }
        if (!link.field.known && link.hasCoord && fieldOf)
        {
            link.field = fieldOf(link.captureUtc, link.lonDeg, link.latDeg);
            dirty = dirty || link.field.known;
        }
    }
    if (dirty)
        (void)writeEvidenceIndex();
}

QString CollabSessionLogger::fieldText(const QString& eventId) const
{
    return fieldLabel(byEventId_.value(eventId));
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

QString CollabSessionLogger::writeHostReport(const CollabWatchRecord& watch, QString& error)
{
    if (sessionDir_.isEmpty())
    {
        error = QStringLiteral("Host log session is not started.");
        return {};
    }
    const QDir dir(sessionDir_);
    QDir().mkpath(dir.absolutePath());

    // Sort events by priority tier, then earliest timestamp.
    const CollabSnapshot& snap = watch.snapshot;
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
        {QStringLiteral("has_simulated_nodes"), watch.hasSimulatedNodes},
        {QStringLiteral("unfinished"), QJsonArray::fromStringList(watch.unfinished)},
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
    if (!watch.serverExport.isEmpty())
        summary.insert(QStringLiteral("server_export"), watch.serverExport);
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
            obsCsv += QStringLiteral("%1,check,%2,%3,%4,,%5,,%6,,%7,,,,%8,%9,%10\n")
                .arg(csvEsc(ev.eventId), csvEsc(c.stationId), csvEsc(c.nickname), csvEsc(c.siteGroup), csvEsc(c.timeUtc()),
                     c.exposureMs > 0.0 ? QString::number(c.exposureMs, 'f', 1) : QString(),
                     c.validFrames > 0 ? QString::number(c.validFrames) : QString(),
                     c.peakSigma ? QString::number(*c.peakSigma, 'f', 2) : QString(),
                     csvEsc(c.result))
                .arg(eff ? QStringLiteral("yes") : QStringLiteral("no"))
                .toUtf8();
        }
    }
    if (!writeAtomicFile(dir.filePath(QStringLiteral("events.csv")), evCsv, &error)) return {};
    if (!writeAtomicFile(dir.filePath(QStringLiteral("observations.csv")), obsCsv, &error)) return {};

    // Extract unpruned server timeline per event when present.
    QMap<QString, QJsonArray> timelineByEvent;
    const QJsonArray allTimeline = watch.serverExport.value(QStringLiteral("timeline")).toArray();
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
    html += unfinishedHtml(watch.unfinished);
    if (watch.hasSimulatedNodes)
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

    if (!watch.mapPngB64.isEmpty())
    {
        html += QStringLiteral("<div class='mapWrap'><img alt='Collaborative lunar event map' src='data:image/png;base64,%1'>"
            "<div class='muted'>The lunar map when the group watch ended.</div></div>")
            .arg(QString::fromLatin1(watch.mapPngB64));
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
                html += QStringLiteral("<table><tr><th>Station</th><th>Site</th><th>Check Result</th><th>Measured</th><th>Searched</th><th>Effective</th></tr>");
                for (const auto& c : ev.checks)
                {
                    const bool eff = !repStations.contains(c.stationId);
                    html += QStringLiteral("<tr><td>%1 (%2)</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td><td>%7</td></tr>")
                        .arg(htmlEsc(c.nickname), htmlEsc(c.stationId), htmlEsc(c.siteGroup),
                             htmlEsc(c.reason.isEmpty() ? c.result : c.result + QStringLiteral(" · ") + c.reason),
                             htmlEsc(checkMeasurementText(c)), htmlEsc(searchedOrNothing(c)))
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

bool CollabSessionLogger::writeWatchFolderSummary(const QString& watchFolder, const CollabWatchRecord& watch,
    QString* errorOut) const
{
    if (watchFolder.isEmpty() || !QDir(watchFolder).exists()) return true;
    const QString cleanWatch = QDir::cleanPath(watchFolder);
    const CollabSnapshot& snap = watch.snapshot;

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
        if (isReported(link)) ++myReports;
        else if (link.myContribution != QStringLiteral("none")) ++myChecks;
        if (reportSection(ev, link) == ReportSection::InMyField) ++inFovMissed;

        for (const auto& clip : link.clips)
        {
            if (clipWatchFolder(clip.folder) != cleanWatch) continue;
            QStringList stationLabels;
            for (const auto& r : ev.reports)
                stationLabels.append(QStringLiteral("%1 (%2)").arg(r.nickname, r.siteGroup));
            clipArr.append(QJsonObject{
                {QStringLiteral("clip_name"), QFileInfo(clip.folder).fileName()},
                {QStringLiteral("clip_folder"), clip.folder},
                {QStringLiteral("event_id"), ev.eventId},
                {QStringLiteral("tier"), tk},
                {QStringLiteral("tier_label"), ev.tierLabel()},
                {QStringLiteral("stations"), stationLabels.join(QStringLiteral(", "))},
                {QStringLiteral("worksheet_path"), clip.worksheetPath},
            });
        }
    }

    const QJsonObject summary{
        {QStringLiteral("schema_version"), QStringLiteral("1.0")},
        {QStringLiteral("updated_utc"), nowUtcIso()},
        {QStringLiteral("group_id"), snap.group.groupId},
        {QStringLiteral("group_name"), snap.group.name},
        {QStringLiteral("station_id"), watch.stationId},
        {QStringLiteral("nickname"), watch.nickname},
        {QStringLiteral("site_group"), watch.siteGroup},
        {QStringLiteral("role"), collabRoleToString(watch.role)},
        {QStringLiteral("client_report_path"), QDir(sessionDir_).filePath(QStringLiteral("client_report.html"))},
        {QStringLiteral("client_log_dir"), sessionDir_},
        {QStringLiteral("simulated_or_playback"), context_.isPlaybackOrTestSource},
        {QStringLiteral("has_simulated_nodes"), watch.hasSimulatedNodes},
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

QString CollabSessionLogger::writeClientReport(const CollabWatchRecord& watch,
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

    const CollabSnapshot& snap = watch.snapshot;
    QMap<ReportSection, QList<CollabEvent>> sections;
    for (const auto& ev : snap.events)
        sections[reportSection(ev, byEventId_.value(ev.eventId))].append(ev);
    // Reports that this station made and the group never received: a flash
    // solved after the group was closed, or while the connection was lost.
    QList<CollabLocalEvidenceLink> notReceived;
    for (const auto& report : byObsId_)
        if (report.eventId.isEmpty()) notReceived.append(report);

    QByteArray csv = "event_id,bucket,tier,capture_utc,lat_deg,lon_deg,my_contribution,in_my_fov,predicted_x,predicted_y,other_reports,supporting_checks,negative_checks,inconclusive_checks,feedback_summary,clip_folder,worksheet_path,ser_path,continuous_ser_path\n";
    const auto appendCsv = [&csv](const QString& bucket, const QString& tier, const CollabLocalEvidenceLink& l,
        const PartnerResults& partners) {
        QStringList feedback;
        for (const auto& r : partners.reports)
            feedback.append(QStringLiteral("report:%1(%2,%3s)").arg(r.nickname, r.siteGroup).arg(r.peakSigma, 0, 'f', 1));
        for (const auto& c : partners.checks)
            feedback.append(QStringLiteral("check:%1=%2(%3)").arg(c.nickname, c.result,
                c.peakSigma ? QString::number(*c.peakSigma, 'f', 1) + QLatin1Char('s') : QStringLiteral("not measured")));
        const auto pixel = fieldAnswer(l).pixel;
        const QStringList cells{
            l.eventId, bucket, tier, l.captureUtc,
            l.hasCoord ? QString::number(l.latDeg, 'f', 4) : QString(),
            l.hasCoord ? QString::number(l.lonDeg, 'f', 4) : QString(),
            l.myContribution, fieldKey(l),
            pixel ? QString::number(pixel->x(), 'f', 1) : QString(),
            pixel ? QString::number(pixel->y(), 'f', 1) : QString(),
            QString::number(partners.reports.size()), QString::number(partners.supporting),
            QString::number(partners.negative), QString::number(partners.inconclusive),
            feedback.join(QStringLiteral("; ")),
            clipPaths(l, &CollabClipFiles::folder), clipPaths(l, &CollabClipFiles::worksheetPath),
            clipPaths(l, &CollabClipFiles::serPath), l.continuousSerPath,
        };
        QStringList escaped;
        for (const QString& cell : cells) escaped.append(csvEsc(cell));
        csv += escaped.join(QLatin1Char(',')).toUtf8() + '\n';
    };
    const auto appendSectionCsv = [&](ReportSection section, const QString& bucket) {
        for (const auto& ev : sections.value(section))
            appendCsv(bucket, tierKeyString(ev), byEventId_.value(ev.eventId), partnerResults(ev, watch.stationId));
    };
    appendSectionCsv(ReportSection::ConfirmedWithMyEvidence, QStringLiteral("confirmed_with_my_evidence"));
    appendSectionCsv(ReportSection::InMyField, QStringLiteral("in_my_fov_inspect_manually"));
    appendSectionCsv(ReportSection::MyEvidenceOnly, QStringLiteral("my_single_or_colocated"));
    appendSectionCsv(ReportSection::Other, QStringLiteral("outside_fov_or_offline"));
    for (const auto& report : notReceived) appendCsv(QStringLiteral("not_received_by_group"), {}, report, {});
    if (!writeAtomicFile(dir.filePath(QStringLiteral("my_evidence.csv")), csv, &error)) return {};

    QString html;
    html.reserve(16384);
    html += QStringLiteral("<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>");
    html += QStringLiteral("<title>My Collaborative Evidence Report — %1</title><style>%2</style></head><body><main>")
        .arg(htmlEsc(snap.group.name), reportCss());
    html += QStringLiteral("<h1>My Collaborative Watch &amp; Evidence Report</h1>");
    html += QStringLiteral("<p class='sub'>Group <b>%1</b> (<span class='mono'>%2</span>) · Station <b>%3</b> (%4, %5, %6) · Generated %7</p>")
        .arg(htmlEsc(snap.group.name), htmlEsc(snap.group.groupId),
             htmlEsc(watch.nickname), htmlEsc(watch.stationId), htmlEsc(watch.siteGroup),
             htmlEsc(collabRoleToString(watch.role)), htmlEsc(nowUtcIso()));
    html += unfinishedHtml(watch.unfinished);

    if (watch.hasSimulatedNodes || context_.isPlaybackOrTestSource)
    {
        QString reason;
        if (watch.hasSimulatedNodes && context_.isPlaybackOrTestSource)
            reason = QStringLiteral("Simulated test nodes participated and this client used a playback / test source.");
        else if (watch.hasSimulatedNodes)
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
        "</div>").arg(sections.value(ReportSection::ConfirmedWithMyEvidence).size())
                 .arg(sections.value(ReportSection::InMyField).size())
                 .arg(sections.value(ReportSection::MyEvidenceOnly).size())
                 .arg(sections.value(ReportSection::Other).size());

    QStringList watchFolders;
    for (const QString& folder : linkedWatchFolders()) watchFolders.append(QDir::toNativeSeparators(folder));
    html += QStringLiteral("<div class='card'><h3>Local Observing Context (Private — Never Uploaded)</h3>"
        "<p class='muted'>Source: %1 · Camera: %2<br>Clock check: %3<br>Lunar coordinates: %4<br>Watch folders: %5</p>"
        "<p class='muted'>Downloads: %6 · %7 · %8</p></div>")
        .arg(htmlEsc(context_.sourceName.isEmpty() ? QStringLiteral("unknown") : context_.sourceName),
             htmlEsc(context_.cameraSummary.isEmpty() ? QStringLiteral("—") : context_.cameraSummary),
             htmlEsc(context_.clockOffsetNote.isEmpty() ? QStringLiteral("not recorded") : context_.clockOffsetNote),
             htmlEsc(context_.lunarCoordsLocked ? context_.lunarCoordsSummary : QStringLiteral("not locked")),
             htmlEsc(watchFolders.isEmpty() ? QStringLiteral("none") : watchFolders.join(QStringLiteral(" · "))),
             fileLink(dir.filePath(QStringLiteral("my_evidence.csv")), QStringLiteral("my_evidence.csv")),
             fileLink(dir.filePath(QStringLiteral("evidence_index.json")), QStringLiteral("evidence_index.json")),
             fileLink(logFilePath_, QStringLiteral("client_session.jsonl")));

    if (!watch.mapPngB64.isEmpty())
    {
        html += QStringLiteral("<div class='mapWrap'><img alt='Collaborative lunar event map' src='data:image/png;base64,%1'>"
            "<div class='muted'>The lunar map when the group watch ended.</div></div>")
            .arg(QString::fromLatin1(watch.mapPngB64));
    }

    const auto renderSection = [&](const QString& title, const QString& hint, ReportSection section) {
        const QList<CollabEvent> list = sections.value(section);
        html += QStringLiteral("<h2>%1 (%2)</h2><p class='muted'>%3</p>").arg(htmlEsc(title)).arg(list.size()).arg(htmlEsc(hint));
        if (list.isEmpty())
        {
            html += QStringLiteral("<div class='card muted'>None.</div>");
            return;
        }
        html += QStringLiteral("<div class='card'><table><tr><th>Event</th><th>Verdict</th><th>UTC</th><th>Coords</th><th>What I did</th><th>My field (expected pixel)</th><th>Stations that reported it</th><th>Local Evidence</th></tr>");
        for (const auto& ev : list)
        {
            const auto l = byEventId_.value(ev.eventId);
            QStringList stNames;
            for (const auto& r : ev.reports)
                stNames.append(QStringLiteral("%1 (%2)").arg(r.nickname, r.siteGroup));
            html += QStringLiteral("<tr><td class='mono'>EV-%1</td><td><span class='badge' style='background:%2'>%3</span></td>"
                "<td class='mono'>%4</td><td>%5</td><td>%6</td><td>%7</td><td>%8</td><td>%9</td></tr>")
                .arg(htmlEsc(ev.eventId), tierBadgeColor(ev), htmlEsc(ev.tierLabel()),
                     htmlEsc(l.captureUtc),
                     l.hasCoord ? htmlEsc(formatLatLon(l.latDeg, l.lonDeg)) : QStringLiteral("—"),
                     htmlEsc(myRoleText(l)), htmlEsc(fieldLabel(l)),
                     htmlEsc(stNames.join(QStringLiteral(", "))),
                     evidenceLinksHtml(l));
        }
        html += QStringLiteral("</table></div>");
    };

    renderSection(QStringLiteral("1. Confirmed / Corroborated Hits With My Evidence"),
        QStringLiteral("Flashes confirmed from more than one site, supported by a recovery check, or close to another event, "
            "that this station reported or found in a check."),
        ReportSection::ConfirmedWithMyEvidence);
    renderSection(QStringLiteral("2. Group Hits Inside My FOV — Inspect Manually"),
        QStringLiteral("Flashes from other stations that fell inside this station's image, and that it neither reported nor "
            "found in a check. Look at the expected pixel around that UTC."),
        ReportSection::InMyField);
    renderSection(QStringLiteral("3. My Single-Site & Co-Located Detections"),
        QStringLiteral("Flashes that this station reported or found in a check, without confirmation from another site."),
        ReportSection::MyEvidenceOnly);
    renderSection(QStringLiteral("4. Outside My FOV / Offline / Unchecked"),
        QStringLiteral("All other flashes: outside this station's image, or its position in the image is unknown because the "
            "lunar coordinates were not locked at that time."),
        ReportSection::Other);

    if (!notReceived.isEmpty())
    {
        html += QStringLiteral("<h2>My Reports That Did Not Reach the Group (%1)</h2>"
            "<p class='muted'>This station found these flashes, but the group was already closed or could not be reached.</p>"
            "<div class='card'><table><tr><th>UTC</th><th>Coords</th><th>Peak σ</th><th>Local Evidence</th></tr>")
            .arg(notReceived.size());
        for (const auto& l : notReceived)
            html += QStringLiteral("<tr><td class='mono'>%1</td><td>%2</td><td>%3σ</td><td>%4</td></tr>")
                .arg(htmlEsc(l.captureUtc), l.hasCoord ? htmlEsc(formatLatLon(l.latDeg, l.lonDeg)) : QStringLiteral("—"))
                .arg(l.peakSigma, 0, 'f', 1).arg(evidenceLinksHtml(l));
        html += QStringLiteral("</table></div>");
    }

    // Per-observation feedback summary for every flash report submitted by this station.
    QList<CollabEvent> mySubmitted;
    for (const auto& ev : snap.events)
        if (isReported(byEventId_.value(ev.eventId))) mySubmitted.append(ev);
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
            for (const auto& r : ev.reports)
                if (r.stationId == watch.stationId && !myRep) myRep = &r;
            const PartnerResults partners = partnerResults(ev, watch.stationId);
            const QDateTime myDt = myRep ? parseIsoUtc(myRep->captureUtc) : parseIsoUtc(l.captureUtc);
            const double myLat = myRep ? myRep->latitudeDeg : l.latDeg;
            const double myLon = myRep ? myRep->longitudeDeg : l.lonDeg;
            html += QStringLiteral("<div class='card'><h3>EV-%1 <span class='badge' style='background:%2'>%3</span></h3>"
                "<p class='muted'>My observation: %4 · %5 · %6σ · Partner reports: %7 · Checks: +%8 supporting / -%9 negative / ?%10 inconclusive · %11</p>")
                .arg(htmlEsc(ev.eventId), tierBadgeColor(ev), htmlEsc(ev.tierLabel()),
                     htmlEsc(myRep ? myRep->captureUtc : l.captureUtc),
                     l.hasCoord ? htmlEsc(formatLatLon(myLat, myLon)) : QStringLiteral("—"))
                .arg(myRep ? myRep->peakSigma : l.peakSigma, 0, 'f', 1)
                .arg(partners.reports.size())
                .arg(partners.supporting).arg(partners.negative).arg(partners.inconclusive)
                .arg(evidenceLinksHtml(l));

            if (partners.reports.isEmpty() && partners.checks.isEmpty())
            {
                html += QStringLiteral("<p class='muted'>No partner reported or checked this observation.</p>");
            }
            else
            {
                html += QStringLiteral("<table><tr><th>Partner</th><th>Site</th><th>Feedback Type</th><th>Timing / Δt</th><th>Offset / Detail</th><th>Measured</th></tr>");
                for (const auto& r : partners.reports)
                {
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
                for (const auto& c : partners.checks)
                {
                    const auto* mem = snap.findMember(c.stationId);
                    const QString apStr = (mem && mem->apertureMm > 0) ? QStringLiteral(" (%1 mm)").arg(mem->apertureMm) : QString();
                    QString detail = QStringLiteral("Searched: ") + searchedOrNothing(c);
                    if (!c.reason.isEmpty()) detail = c.reason + QStringLiteral(" · ") + detail;
                    html += QStringLiteral("<tr><td>%1%2</td><td>%3</td><td><code>%4</code></td><td class='mono'>%5</td><td>%6</td><td>%7</td></tr>")
                        .arg(htmlEsc(c.nickname), htmlEsc(apStr), htmlEsc(c.siteGroup),
                             htmlEsc(c.result), htmlEsc(c.timeUtc()),
                             htmlEsc(detail), htmlEsc(checkMeasurementText(c)));
                }
                html += QStringLiteral("</table>");
            }
            html += QStringLiteral("</div>");
        }
    }

    html += QStringLiteral("</main></body></html>");
    const QString htmlPath = dir.filePath(QStringLiteral("client_report.html"));
    if (!writeAtomicFile(htmlPath, html.toUtf8(), &error)) return {};

    // Decision 4: write collab_summary.json into every linked Moon Flashes watch folder.
    for (const QString& wf : linkedWatchFolders())
    {
        if (!writeWatchFolderSummary(wf, watch, &error)) return {};
        if (updatedWatchFoldersOut) updatedWatchFoldersOut->append(wf);
    }
    lastReportPath_ = htmlPath;
    return htmlPath;
}
