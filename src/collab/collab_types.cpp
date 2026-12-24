#include "collab/collab_types.h"

#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QtMath>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kMoonRadiusKm = 1737.4;

QStringList parseStringList(const QJsonArray& arr)
{
    QStringList out;
    out.reserve(arr.size());
    for (const QJsonValue& v : arr)
    {
        const QString s = v.toString();
        if (!s.isEmpty()) out.append(s);
    }
    return out;
}

} // namespace

QString collabRoleToString(CollabRole role)
{
    switch (role)
    {
    case CollabRole::Follow:  return QStringLiteral("follow");
    case CollabRole::Compare: return QStringLiteral("compare");
    case CollabRole::Recover: return QStringLiteral("recover");
    }
    return QStringLiteral("follow");
}

CollabRole collabRoleFromString(const QString& text)
{
    const QString lower = text.trimmed().toLower();
    if (lower == QStringLiteral("recover")) return CollabRole::Recover;
    if (lower == QStringLiteral("compare")) return CollabRole::Compare;
    return CollabRole::Follow;
}

QString collabRoleLabel(CollabRole role)
{
    switch (role)
    {
    case CollabRole::Follow:  return QStringLiteral("Follow (read-only)");
    case CollabRole::Compare: return QStringLiteral("Compare (share reports)");
    case CollabRole::Recover: return QStringLiteral("Recover (share & check)");
    }
    return QStringLiteral("Follow");
}

double lunarGreatCircleKm(double lat1Deg, double lon1Deg, double lat2Deg, double lon2Deg)
{
    constexpr double kDeg = 3.14159265358979323846 / 180.0;
    const double p1 = lat1Deg * kDeg;
    const double p2 = lat2Deg * kDeg;
    const double dp = (lat2Deg - lat1Deg) * kDeg;
    const double dl = (lon2Deg - lon1Deg) * kDeg;
    const double sdp = std::sin(dp * 0.5);
    const double sdl = std::sin(dl * 0.5);
    const double a = std::clamp(sdp * sdp + std::cos(p1) * std::cos(p2) * sdl * sdl, 0.0, 1.0);
    return 2.0 * kMoonRadiusKm * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
}

double CollabEvent::meanLatitudeDeg() const
{
    if (reports.isEmpty()) return 0.0;
    double sum = 0.0;
    for (const auto& r : reports) sum += r.latitudeDeg;
    return sum / static_cast<double>(reports.size());
}

double CollabEvent::meanLongitudeDeg() const
{
    if (reports.isEmpty()) return 0.0;
    double sx = 0.0;
    double sy = 0.0;
    constexpr double kDeg = 3.14159265358979323846 / 180.0;
    for (const auto& r : reports)
    {
        sx += std::cos(r.longitudeDeg * kDeg);
        sy += std::sin(r.longitudeDeg * kDeg);
    }
    return std::atan2(sy, sx) / kDeg;
}

double CollabEvent::representativeErrorKm() const
{
    if (reports.isEmpty()) return 10.0;
    double best = reports.first().positionErrorKm;
    for (const auto& r : reports)
    {
        if (r.positionErrorKm > 0.0 && (best <= 0.0 || r.positionErrorKm < best))
            best = r.positionErrorKm;
    }
    return best > 0.0 ? best : 10.0;
}

double CollabEvent::maxPeakSigma() const
{
    double best = 0.0;
    for (const auto& r : reports) best = std::max(best, r.peakSigma);
    return best;
}

QString CollabEvent::earliestCaptureUtc() const
{
    QString best;
    for (const auto& r : reports)
    {
        if (r.captureUtc.isEmpty()) continue;
        if (best.isEmpty() || r.captureUtc < best) best = r.captureUtc;
    }
    return best.isEmpty() ? createdUtc : best;
}

QSet<QString> CollabEvent::distinctReportingSites() const
{
    QSet<QString> sites;
    for (const auto& r : reports)
    {
        const QString s = r.siteGroup.trimmed().toLower();
        if (!s.isEmpty()) sites.insert(s);
        else if (!r.stationId.isEmpty()) sites.insert(QStringLiteral("station:") + r.stationId);
    }
    return sites;
}

QSet<QString> CollabEvent::distinctSupportingSites() const
{
    QSet<QString> sites = distinctReportingSites();
    QSet<QString> reportingStations;
    for (const auto& r : reports) reportingStations.insert(r.stationId);
    for (auto it = checks.cbegin(); it != checks.cend(); ++it)
    {
        if (reportingStations.contains(it.key())) continue;
        if (it.value().result != QStringLiteral("supporting_signal")) continue;
        const QString s = it.value().siteGroup.trimmed().toLower();
        if (!s.isEmpty()) sites.insert(s);
        else if (!it.key().isEmpty()) sites.insert(QStringLiteral("station:") + it.key());
    }
    return sites;
}

int CollabEvent::effectiveChecks(const QString& result) const
{
    QSet<QString> reportingStations;
    for (const auto& r : reports) reportingStations.insert(r.stationId);
    int n = 0;
    for (auto it = checks.cbegin(); it != checks.cend(); ++it)
        if (!reportingStations.contains(it.key()) && it.value().result == result) ++n;
    return n;
}

int CollabEvent::effectivePositiveChecks() const { return effectiveChecks(QStringLiteral("supporting_signal")); }
int CollabEvent::effectiveNegativeChecks() const { return effectiveChecks(QStringLiteral("checked_negative")); }
int CollabEvent::effectiveInconclusiveChecks() const { return effectiveChecks(QStringLiteral("inconclusive")); }
int CollabEvent::effectiveUnableChecks() const { return effectiveChecks(QStringLiteral("unable_to_check")); }

CollabEventTier CollabEvent::tier() const
{
    const int reportSites = distinctReportingSites().size();
    if (reportSites >= 2) return CollabEventTier::ConfirmedMultiSite;
    const int supportSites = distinctSupportingSites().size();
    if (supportSites >= 2) return CollabEventTier::RecoveredSupport;
    if (reports.size() >= 2) return CollabEventTier::CoLocatedOnly;
    return CollabEventTier::SingleSite;
}

bool CollabEvent::isFaintFind() const
{
    return tier() != CollabEventTier::ConfirmedMultiSite && effectivePositiveChecks() > 0;
}

QString CollabEvent::tierLabel() const
{
    switch (tier())
    {
    case CollabEventTier::ConfirmedMultiSite:
        return QStringLiteral("Confirmed (%1 sites)").arg(distinctReportingSites().size());
    case CollabEventTier::RecoveredSupport:
        return QStringLiteral("Supported (%1 sites +rec)").arg(distinctSupportingSites().size());
    case CollabEventTier::CoLocatedOnly:
        return QStringLiteral("Co-located (%1 reports, 1 site)").arg(reports.size());
    case CollabEventTier::SingleSite:
        // The group report counts these separately, so its rows must say so too.
        return effectiveNegativeChecks() > 0 ? QStringLiteral("Checked negative") : QStringLiteral("Single-site");
    }
    return QStringLiteral("Single-site");
}

const CollabRosterMember* CollabSnapshot::findMember(const QString& stationId) const
{
    for (const auto& m : roster)
    {
        if (m.stationId == stationId) return &m;
    }
    return nullptr;
}

int CollabSnapshot::findEventIndex(const QString& eventId) const
{
    for (int i = 0; i < events.size(); ++i)
    {
        if (events[i].eventId == eventId) return i;
    }
    return -1;
}

CollabGroupInfo parseCollabGroupInfo(const QJsonObject& obj)
{
    CollabGroupInfo g;
    g.groupId = obj.value(QStringLiteral("group_id")).toString();
    g.name = obj.value(QStringLiteral("name")).toString();
    g.closesUtc = obj.value(QStringLiteral("closes_utc")).toString();
    g.closed = obj.value(QStringLiteral("closed")).toBool();
    return g;
}

CollabCreateGroupResult parseCollabCreateGroupResult(const QJsonObject& obj)
{
    CollabCreateGroupResult r;
    r.groupId = obj.value(QStringLiteral("group_id")).toString();
    r.name = obj.value(QStringLiteral("name")).toString();
    r.closesUtc = obj.value(QStringLiteral("closes_utc")).toString();
    r.hostToken = obj.value(QStringLiteral("host_token")).toString();
    return r;
}

CollabInviteResult parseCollabInviteResult(const QJsonObject& obj)
{
    CollabInviteResult r;
    r.inviteCode = obj.value(QStringLiteral("invite_code")).toString();
    r.expiresUtc = obj.value(QStringLiteral("expires_utc")).toString();
    return r;
}

CollabJoinSubmitted parseCollabJoinSubmitted(const QJsonObject& obj)
{
    CollabJoinSubmitted j;
    j.joinId = obj.value(QStringLiteral("join_id")).toString();
    j.verificationCode = obj.value(QStringLiteral("verification_code")).toString();
    j.pendingToken = obj.value(QStringLiteral("pending_token")).toString();
    j.status = obj.value(QStringLiteral("status")).toString();
    return j;
}

CollabJoinStatus parseCollabJoinStatus(const QJsonObject& obj)
{
    CollabJoinStatus s;
    s.joinId = obj.value(QStringLiteral("join_id")).toString();
    s.status = obj.value(QStringLiteral("status")).toString();
    s.groupId = obj.value(QStringLiteral("group_id")).toString();
    s.stationId = obj.value(QStringLiteral("station_id")).toString();
    s.stationToken = obj.value(QStringLiteral("station_token")).toString();
    s.role = collabRoleFromString(obj.value(QStringLiteral("role")).toString());
    return s;
}

QList<CollabPendingJoin> parseCollabPendingJoins(const QJsonObject& obj)
{
    QList<CollabPendingJoin> out;
    const QJsonArray arr = obj.value(QStringLiteral("joins")).toArray();
    out.reserve(arr.size());
    for (const QJsonValue& v : arr)
    {
        const QJsonObject o = v.toObject();
        CollabPendingJoin j;
        j.joinId = o.value(QStringLiteral("join_id")).toString();
        j.nickname = o.value(QStringLiteral("nickname")).toString();
        j.siteGroup = o.value(QStringLiteral("site_group")).toString();
        j.role = collabRoleFromString(o.value(QStringLiteral("role")).toString());
        j.apertureMm = o.value(QStringLiteral("aperture_mm")).toInt();
        j.verificationCode = o.value(QStringLiteral("verification_code")).toString();
        j.requestedUtc = o.value(QStringLiteral("requested_utc")).toString();
        out.append(j);
    }
    return out;
}

CollabRosterMember parseCollabRosterMember(const QJsonObject& obj)
{
    CollabRosterMember m;
    m.stationId = obj.value(QStringLiteral("station_id")).toString();
    m.nickname = obj.value(QStringLiteral("nickname")).toString();
    m.siteGroup = obj.value(QStringLiteral("site_group")).toString();
    m.role = collabRoleFromString(obj.value(QStringLiteral("role")).toString());
    m.apertureMm = obj.value(QStringLiteral("aperture_mm")).toInt();
    m.online = obj.value(QStringLiteral("online")).toBool();
    m.status = obj.value(QStringLiteral("status")).toString();
    m.acceptsNotices = obj.value(QStringLiteral("accepts_notices")).toBool();
    m.reportCount = obj.value(QStringLiteral("report_count")).toInt();
    m.checkCount = obj.value(QStringLiteral("check_count")).toInt();
    m.lastSeenUtc = obj.value(QStringLiteral("last_seen_utc")).toString();
    return m;
}

CollabNotice parseCollabNotice(const QJsonObject& obj)
{
    CollabNotice n;
    n.stationId = obj.value(QStringLiteral("station_id")).toString();
    n.nickname = obj.value(QStringLiteral("nickname")).toString();
    n.observationId = obj.value(QStringLiteral("observation_id")).toString();
    n.captureUtc = obj.value(QStringLiteral("capture_utc")).toString();
    n.exposureMs = obj.value(QStringLiteral("exposure_ms")).toDouble();
    n.timeErrorMs = obj.value(QStringLiteral("time_error_ms")).toDouble();
    n.expiresUtc = obj.value(QStringLiteral("expires_utc")).toString();
    return n;
}

CollabReport parseCollabReport(const QJsonObject& obj)
{
    CollabReport r;
    r.stationId = obj.value(QStringLiteral("station_id")).toString();
    r.nickname = obj.value(QStringLiteral("nickname")).toString();
    r.siteGroup = obj.value(QStringLiteral("site_group")).toString();
    r.observationId = obj.value(QStringLiteral("observation_id")).toString();
    r.captureUtc = obj.value(QStringLiteral("capture_utc")).toString();
    r.timeBasis = obj.value(QStringLiteral("time_basis")).toString(QStringLiteral("host_arrival_estimated"));
    r.exposureMs = obj.value(QStringLiteral("exposure_ms")).toDouble();
    r.durationMs = obj.value(QStringLiteral("duration_ms")).toDouble();
    r.frameCount = obj.value(QStringLiteral("frame_count")).toInt();
    r.timeErrorMs = obj.value(QStringLiteral("time_error_ms")).toDouble();
    r.latitudeDeg = obj.value(QStringLiteral("latitude_deg")).toDouble();
    r.longitudeDeg = obj.value(QStringLiteral("longitude_deg")).toDouble();
    r.positionErrorKm = obj.value(QStringLiteral("position_error_km")).toDouble();
    r.peakSigma = obj.value(QStringLiteral("peak_sigma")).toDouble();
    r.receivedUtc = obj.value(QStringLiteral("received_utc")).toString();
    return r;
}

CollabCheck parseCollabCheck(const QString& stationId, const QJsonObject& obj,
    const QList<CollabRosterMember>& roster)
{
    CollabCheck c;
    c.stationId = stationId.isEmpty() ? obj.value(QStringLiteral("station_id")).toString() : stationId;
    c.nickname = obj.value(QStringLiteral("nickname")).toString();
    c.siteGroup = obj.value(QStringLiteral("site_group")).toString();
    c.eventId = obj.value(QStringLiteral("event_id")).toString();
    c.result = obj.value(QStringLiteral("result")).toString();
    const auto measured = [&obj](const QString& key) {
        const QJsonValue value = obj.value(key);
        return value.isDouble() ? std::optional(value.toDouble()) : std::nullopt;
    };
    c.reason = obj.value(QStringLiteral("reason")).toString();
    c.checkedStartUtc = obj.value(QStringLiteral("checked_start_utc")).toString();
    c.checkedEndUtc = obj.value(QStringLiteral("checked_end_utc")).toString();
    c.searchRadiusKm = obj.value(QStringLiteral("search_radius_km")).toDouble();
    c.validFrames = obj.value(QStringLiteral("valid_frames")).toInt();
    c.droppedFrames = obj.value(QStringLiteral("dropped_frames_in_window")).toInt();
    c.trialsTested = obj.value(QStringLiteral("trials_tested")).toInt();
    c.exposureMs = obj.value(QStringLiteral("exposure_ms")).toDouble();
    c.apertureMm = obj.value(QStringLiteral("aperture_mm")).toInt();
    c.peakSigma = measured(QStringLiteral("peak_sigma"));
    c.controlMaxSigma = measured(QStringLiteral("control_max_sigma"));
    c.limitSigma = obj.value(QStringLiteral("limit_sigma")).toDouble();
    c.peakUtc = obj.value(QStringLiteral("peak_utc")).toString();
    c.offsetKm = measured(QStringLiteral("offset_km"));
    if (c.nickname.isEmpty() || c.siteGroup.isEmpty())
    {
        for (const auto& m : roster)
        {
            if (m.stationId == c.stationId)
            {
                if (c.nickname.isEmpty()) c.nickname = m.nickname;
                if (c.siteGroup.isEmpty()) c.siteGroup = m.siteGroup;
                break;
            }
        }
    }
    return c;
}

CollabEvent parseCollabEvent(const QJsonObject& obj, const QList<CollabRosterMember>& roster)
{
    CollabEvent ev;
    ev.eventId = obj.value(QStringLiteral("event_id")).toString();
    ev.createdUtc = obj.value(QStringLiteral("created_utc")).toString();
    ev.ambiguous = obj.value(QStringLiteral("ambiguous")).toBool();
    ev.relatedEventIds = parseStringList(obj.value(QStringLiteral("related_event_ids")).toArray());

    const QJsonArray reps = obj.value(QStringLiteral("reports")).toArray();
    ev.reports.reserve(reps.size());
    for (const QJsonValue& rv : reps)
        ev.reports.append(parseCollabReport(rv.toObject()));

    const QJsonObject checksObj = obj.value(QStringLiteral("checks")).toObject();
    for (auto it = checksObj.constBegin(); it != checksObj.constEnd(); ++it)
    {
        CollabCheck chk = parseCollabCheck(it.key(), it.value().toObject(), roster);
        if (chk.eventId.isEmpty()) chk.eventId = ev.eventId;
        ev.checks.insert(it.key(), chk);
    }
    return ev;
}

CollabSnapshot parseCollabSnapshot(const QJsonObject& obj)
{
    CollabSnapshot snap;
    snap.cursor = static_cast<qint64>(obj.value(QStringLiteral("cursor")).toDouble());
    snap.group = parseCollabGroupInfo(obj.value(QStringLiteral("group")).toObject());

    const QJsonArray rosterArr = obj.value(QStringLiteral("roster")).toArray();
    snap.roster.reserve(rosterArr.size());
    for (const QJsonValue& v : rosterArr)
        snap.roster.append(parseCollabRosterMember(v.toObject()));

    const QJsonArray noticeArr = obj.value(QStringLiteral("active_notices")).toArray();
    snap.activeNotices.reserve(noticeArr.size());
    for (const QJsonValue& v : noticeArr)
        snap.activeNotices.append(parseCollabNotice(v.toObject()));

    const QJsonArray evArr = obj.value(QStringLiteral("events")).toArray();
    snap.events.reserve(evArr.size());
    for (const QJsonValue& v : evArr)
        snap.events.append(parseCollabEvent(v.toObject(), snap.roster));

    return snap;
}

CollabUpdateEnvelope parseCollabUpdateEnvelope(const QJsonObject& obj)
{
    CollabUpdateEnvelope u;
    u.cursor = static_cast<qint64>(obj.value(QStringLiteral("cursor")).toDouble());
    u.stationId = obj.value(QStringLiteral("station_id")).toString();
    u.nickname = obj.value(QStringLiteral("nickname")).toString();
    u.siteGroup = obj.value(QStringLiteral("site_group")).toString();
    u.eventId = obj.value(QStringLiteral("event_id")).toString();
    u.relatedEventIds = parseStringList(obj.value(QStringLiteral("related_event_ids")).toArray());
    u.ambiguous = obj.value(QStringLiteral("ambiguous")).toBool();
    u.serverUtc = obj.value(QStringLiteral("server_utc")).toString();
    u.message = obj.value(QStringLiteral("message")).toObject();
    return u;
}

QJsonObject buildCollabNoticeJson(const QString& observationId, const QString& captureUtc,
    double exposureMs, double timeErrorMs, const QString& expiresUtc)
{
    return QJsonObject{
        {QStringLiteral("type"), QStringLiteral("notice")},
        {QStringLiteral("observation_id"), observationId},
        {QStringLiteral("capture_utc"), captureUtc},
        {QStringLiteral("exposure_ms"), exposureMs},
        {QStringLiteral("time_error_ms"), timeErrorMs},
        {QStringLiteral("expires_utc"), expiresUtc},
    };
}

QJsonObject buildCollabNoticeCancelJson(const QString& observationId, const QString& reason)
{
    return QJsonObject{
        {QStringLiteral("type"), QStringLiteral("notice_cancel")},
        {QStringLiteral("observation_id"), observationId},
        {QStringLiteral("reason"), reason},
    };
}

QJsonObject buildCollabReportJson(const CollabReport& report)
{
    return QJsonObject{
        {QStringLiteral("type"), QStringLiteral("report")},
        {QStringLiteral("observation_id"), report.observationId},
        {QStringLiteral("capture_utc"), report.captureUtc},
        {QStringLiteral("time_basis"), report.timeBasis},
        {QStringLiteral("exposure_ms"), report.exposureMs},
        {QStringLiteral("duration_ms"), report.durationMs},
        {QStringLiteral("frame_count"), report.frameCount},
        {QStringLiteral("time_error_ms"), report.timeErrorMs},
        {QStringLiteral("latitude_deg"), report.latitudeDeg},
        {QStringLiteral("longitude_deg"), report.longitudeDeg},
        {QStringLiteral("position_error_km"), report.positionErrorKm},
        {QStringLiteral("peak_sigma"), report.peakSigma},
    };
}

QJsonObject buildCollabCheckJson(const CollabCheck& check)
{
    QJsonObject obj{
        {QStringLiteral("type"), QStringLiteral("check")},
        {QStringLiteral("event_id"), check.eventId},
        {QStringLiteral("result"), check.result},
    };
    if (!check.reason.isEmpty()) obj.insert(QStringLiteral("reason"), check.reason);
    if (check.apertureMm > 0) obj.insert(QStringLiteral("aperture_mm"), check.apertureMm);
    if (check.exposureMs > 0.0) obj.insert(QStringLiteral("exposure_ms"), check.exposureMs);
    // A time would say that a search was made.
    if (check.checkedStartUtc.isEmpty()) return obj;
    obj.insert(QStringLiteral("checked_start_utc"), check.checkedStartUtc);
    obj.insert(QStringLiteral("checked_end_utc"), check.checkedEndUtc);
    obj.insert(QStringLiteral("search_radius_km"), check.searchRadiusKm);
    obj.insert(QStringLiteral("valid_frames"), check.validFrames);
    obj.insert(QStringLiteral("dropped_frames_in_window"), check.droppedFrames);
    obj.insert(QStringLiteral("trials_tested"), check.trialsTested);
    obj.insert(QStringLiteral("limit_sigma"), check.limitSigma);
    if (check.peakSigma) obj.insert(QStringLiteral("peak_sigma"), *check.peakSigma);
    if (check.controlMaxSigma) obj.insert(QStringLiteral("control_max_sigma"), *check.controlMaxSigma);
    if (!check.peakUtc.isEmpty()) obj.insert(QStringLiteral("peak_utc"), check.peakUtc);
    if (check.offsetKm) obj.insert(QStringLiteral("offset_km"), *check.offsetKm);
    return obj;
}

QString collabResultText(const QString& result)
{
    if (result == QStringLiteral("supporting_signal")) return QStringLiteral("Found");
    if (result == QStringLiteral("inconclusive")) return QStringLiteral("Possible (inconclusive)");
    if (result == QStringLiteral("checked_negative")) return QStringLiteral("Not seen");
    if (result == QStringLiteral("unable_to_check")) return QStringLiteral("Could not check");
    return result;
}

QString collabReasonText(const QString& reason)
{
    static const QHash<QString, QString> words{
        // Why a search has no clear answer.
        {QStringLiteral("elevated_control_noise"), QStringLiteral("the quiet frames are as noisy")},
        {QStringLiteral("possible_flash"), QStringLiteral("a spot, but too weak to be sure")},
        {QStringLiteral("fixed_sensor_pixel_rejected"), QStringLiteral("only a fixed bright pixel")},
        {QStringLiteral("test_flash_in_window"), QStringLiteral("a test flash is in these frames")},
        // Why nothing was searched.
        {QStringLiteral("outside_fov"), QStringLiteral("the place is outside this station's image")},
        {QStringLiteral("insufficient_frames"), QStringLiteral("too few frames")},
        {QStringLiteral("frames_missing_in_window"), QStringLiteral("frames are missing at that time")},
        {QStringLiteral("frames_not_kept"), QStringLiteral("the frames were not kept")},
        {QStringLiteral("frames_no_longer_kept"), QStringLiteral("the frames are no longer kept")},
        {QStringLiteral("frames_expired_before_report"), QStringLiteral("the position came too late")},
        {QStringLiteral("frames_or_solve_unavailable"), QStringLiteral("no frames or no lunar coordinates")},
        {QStringLiteral("raw_bayer_unsupported"), QStringLiteral("not available for raw colour cameras")},
        {QStringLiteral("cache_limit"), QStringLiteral("the frames need more space than the cache cap")},
        {QStringLiteral("disk_reserve"), QStringLiteral("the disk is almost full")},
        {QStringLiteral("disk_too_slow"), QStringLiteral("the disk is too slow")},
        // Why a check was given up.
        {QStringLiteral("own_report"), QStringLiteral("this station reported the flash itself")},
        {QStringLiteral("stopped_by_the_observer"), QStringLiteral("stopped by the observer")},
        // Why a notice was cancelled.
        {QStringLiteral("solve_unavailable"), QStringLiteral("no position was found")},
        {QStringLiteral("solve_failed"), QStringLiteral("no position was found")},
        {QStringLiteral("clip_not_saved"), QStringLiteral("the clip was not saved")},
    };
    // Every other code is readable as it is, for example "monitoring_ended".
    return words.value(reason, QString(reason).replace(QLatin1Char('_'), QLatin1Char(' ')));
}

QString lunarPlaceText(double latDeg, double lonDeg, int decimals)
{
    return QStringLiteral("%1°%2, %3°%4")
        .arg(std::abs(latDeg), 0, 'f', decimals).arg(latDeg >= 0.0 ? QLatin1Char('N') : QLatin1Char('S'))
        .arg(std::abs(lonDeg), 0, 'f', decimals).arg(lonDeg >= 0.0 ? QLatin1Char('E') : QLatin1Char('W'));
}

QString checkMeasurementText(const CollabCheck& check)
{
    if (!check.peakSigma) return QStringLiteral("not measured");
    QStringList context;
    if (check.limitSigma > 0.0) context.append(QStringLiteral("limit %1σ").arg(check.limitSigma, 0, 'f', 1));
    if (check.controlMaxSigma && *check.controlMaxSigma > 0.0)
        context.append(QStringLiteral("quiet frames up to %1σ").arg(*check.controlMaxSigma, 0, 'f', 1));
    if (check.offsetKm) context.append(QStringLiteral("%1 km from the reported place").arg(*check.offsetKm, 0, 'f', 1));
    const QString found = *check.peakSigma > 0.0
        ? QStringLiteral("strongest spot %1σ").arg(*check.peakSigma, 0, 'f', 1) : QStringLiteral("nothing above the noise");
    return context.isEmpty() ? found : QStringLiteral("%1 (%2)").arg(found, context.join(QStringLiteral(", ")));
}

QString checkResultText(const CollabCheck& check)
{
    QStringList parts{collabResultText(check.result)};
    if (!check.reason.isEmpty()) parts.append(collabReasonText(check.reason));
    if (check.peakSigma) parts.append(checkMeasurementText(check));
    return parts.join(QStringLiteral(" · "));
}

QString checkSearchText(const CollabCheck& check)
{
    const QDateTime start = QDateTime::fromString(check.checkedStartUtc, Qt::ISODateWithMs);
    const QDateTime end = QDateTime::fromString(check.checkedEndUtc, Qt::ISODateWithMs);
    if (!start.isValid() || !end.isValid()) return {};
    QString text = QStringLiteral("%1 s, %2 frames").arg(start.msecsTo(end) / 1000.0, 0, 'f', 1).arg(check.validFrames);
    if (check.droppedFrames > 0) text += QStringLiteral(", %1 dropped").arg(check.droppedFrames);
    if (check.searchRadiusKm > 0.0)
        text += QStringLiteral(", %1 km around the reported place").arg(check.searchRadiusKm, 0, 'f', 1);
    return text;
}
