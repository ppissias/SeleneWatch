#include "collab/collab_client.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QScopeGuard>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkRequest>

#include <algorithm>
#include <utility>

namespace {

constexpr int kMaxActivityItems = 300;
constexpr int kLongPollTransferTimeoutMs = 35000;
constexpr int kMaxReportRetryAttempts = 5;
// The server's answer to a message or an invite for a group that has ended.
const QLatin1String kGroupClosedError("group_closed");

QString normalizeBaseUrl(QString url)
{
    url = url.trimmed();
    while (url.endsWith(QLatin1Char('/'))) url.chop(1);
    return url;
}

QString extractErrorText(const QByteArray& body, QNetworkReply* reply)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (doc.isObject())
    {
        const QJsonObject o = doc.object();
        const QString err = o.value(QStringLiteral("error")).toString();
        const QString detail = o.value(QStringLiteral("detail")).toString();
        if (err == kGroupClosedError) return QStringLiteral("the group is closed");
        if (!err.isEmpty() && !detail.isEmpty()) return err + QStringLiteral(": ") + detail;
        if (!err.isEmpty()) return err;
    }
    if (reply && reply->error() != QNetworkReply::NoError) return reply->errorString();
    return QStringLiteral("HTTP %1").arg(reply ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0);
}

// Some networks answer with a web page of their own, for example to ask for a
// login. An empty object means that this is not the server's answer.
QJsonObject serverAnswer(const QByteArray& body, QLatin1String requiredField)
{
    const QJsonObject answer = QJsonDocument::fromJson(body).object();
    return answer.contains(requiredField) ? answer : QJsonObject{};
}

QString formatCoordShort(double latDeg, double lonDeg)
{
    const QChar ns = latDeg >= 0.0 ? QLatin1Char('N') : QLatin1Char('S');
    const QChar ew = lonDeg >= 0.0 ? QLatin1Char('E') : QLatin1Char('W');
    return QStringLiteral("%1%2, %3%4")
        .arg(std::abs(latDeg), 0, 'f', 1).arg(ns)
        .arg(std::abs(lonDeg), 0, 'f', 1).arg(ew);
}

} // namespace

CollabClient::CollabClient(QObject* parent)
    : QObject(parent)
{
    joinPollTimer_.setInterval(1000);
    connect(&joinPollTimer_, &QTimer::timeout, this, &CollabClient::pollPendingJoinStatus);

    hostJoinsTimer_.setInterval(1500);
    connect(&hostJoinsTimer_, &QTimer::timeout, this, &CollabClient::refreshPendingJoins);

    presenceTimer_.setInterval(20000);
    connect(&presenceTimer_, &QTimer::timeout, this, [this] { sendPresence(); });

    reconnectTimer_.setSingleShot(true);
    connect(&reconnectTimer_, &QTimer::timeout, this, [this] {
        if (connState_ == CollabConnectionState::Reconnecting || connState_ == CollabConnectionState::Connecting)
            fetchSnapshot(true);
    });

    noticeTimer_.setInterval(2000);
    connect(&noticeTimer_, &QTimer::timeout, this, &CollabClient::dropExpiredNotices);
}

CollabClient::~CollabClient()
{
    disconnectSession(false);
}

QString CollabClient::connectionStateLabel(CollabConnectionState state)
{
    switch (state)
    {
    case CollabConnectionState::Offline:         return QStringLiteral("Offline");
    case CollabConnectionState::Connecting:      return QStringLiteral("Connecting…");
    case CollabConnectionState::WaitingApproval: return QStringLiteral("Waiting approval");
    case CollabConnectionState::Live:            return QStringLiteral("Live");
    case CollabConnectionState::Reconnecting:    return QStringLiteral("Reconnecting…");
    case CollabConnectionState::Revoked:         return QStringLiteral("Revoked");
    case CollabConnectionState::Closed:          return QStringLiteral("Group closed");
    }
    return QStringLiteral("Offline");
}

void CollabClient::setConnectionState(CollabConnectionState state, const QString& detail)
{
    connState_ = state;
    emit connectionStateChanged(state, detail);
}

void CollabClient::pushActivity(const QString& kind, const QString& stationLabel,
    const QString& summary, const QString& eventId)
{
    CollabActivityItem item;
    item.utc = QDateTime::currentDateTimeUtc();
    item.kind = kind;
    item.stationLabel = stationLabel;
    item.summary = summary;
    item.eventId = eventId;
    activityLog_.append(item);
    if (activityLog_.size() > kMaxActivityItems)
        activityLog_.removeFirst();
    emit activityAdded(item);
}

QNetworkRequest CollabClient::makeRequest(const QString& path, const QString& token, int timeoutMs) const
{
    QNetworkRequest req(QUrl(baseUrl_ + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");
    if (!token.isEmpty())
        req.setRawHeader("Authorization", QByteArray("Bearer ") + token.toUtf8());
    req.setTransferTimeout(timeoutMs);
    return req;
}

void CollabClient::abortActiveReplies()
{
    if (updatesReply_)
    {
        QNetworkReply* r = updatesReply_;
        updatesReply_.clear();
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }
}

void CollabClient::disconnectSession(bool emitSignals)
{
    ++sessionGen_;
    joinPollTimer_.stop();
    hostJoinsTimer_.stop();
    presenceTimer_.stop();
    reconnectTimer_.stop();
    noticeTimer_.stop();
    abortActiveReplies();
    isHost_ = false;
    bearerToken_.clear();
    pendingToken_.clear();
    verificationCode_.clear();
    groupId_.clear();
    stationId_.clear();
    pendingJoins_.clear();
    state_ = {};
    handledCursor_ = 0;
    joinPollRunning_ = false;
    reconnectBackoffMs_ = 1000;
    localNoticesSent_ = localReportsSent_ = localChecksSent_ = 0;
    unsentMessages_ = 0;
    if (emitSignals)
    {
        if (connState_ != CollabConnectionState::Offline)
            setConnectionState(CollabConnectionState::Offline, QStringLiteral("Disconnected"));
        emit snapshotUpdated();
        emit pendingJoinsUpdated(pendingJoins_);
    }
    else
    {
        connState_ = CollabConnectionState::Offline;
    }
}

void CollabClient::clearActivityLog()
{
    activityLog_.clear();
}

void CollabClient::createGroup(const QString& baseUrl, const QString& groupName, const QString& closesUtc)
{
    disconnectSession();
    baseUrl_ = normalizeBaseUrl(baseUrl);
    isHost_ = true;
    const quint64 gen = sessionGen_;
    setConnectionState(CollabConnectionState::Connecting, QStringLiteral("Creating watch group…"));

    QJsonObject payload{
        {QStringLiteral("name"), groupName.trimmed()},
        {QStringLiteral("closes_utc"), closesUtc.trimmed()},
    };
    QNetworkReply* reply = nam_.post(makeRequest(QStringLiteral("/v1/groups")),
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;

        if (status != 200)
        {
            setConnectionState(CollabConnectionState::Offline, errText);
            emit errorOccurred(QStringLiteral("Could not create group: ") + errText);
            return;
        }
        const CollabCreateGroupResult res = parseCollabCreateGroupResult(QJsonDocument::fromJson(body).object());
        groupId_ = res.groupId;
        bearerToken_ = res.hostToken;
        state_.group.groupId = res.groupId;
        state_.group.name = res.name;
        state_.group.closesUtc = res.closesUtc;
        state_.group.closed = false;
        pushActivity(QStringLiteral("system"), QStringLiteral("Host"),
            QStringLiteral("Watch group \"%1\" opened").arg(res.name));
        emit groupCreated(res);
        hostJoinsTimer_.start();
        fetchSnapshot(true);
    });
}

void CollabClient::closeGroup(std::function<void(bool ok, const QString& error)> callback)
{
    if (!isHost_ || groupId_.isEmpty() || bearerToken_.isEmpty())
    {
        callback(false, QStringLiteral("Not hosting a group"));
        return;
    }
    const quint64 gen = sessionGen_;
    QNetworkReply* reply = nam_.post(
        makeRequest(QStringLiteral("/v1/groups/%1/close").arg(groupId_), bearerToken_), QByteArray("{}"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, callback = std::move(callback)] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;
        if (status != 200)
        {
            emit errorOccurred(QStringLiteral("Could not close group: ") + errText);
            callback(false, errText);
            return;
        }
        state_.group.closed = true;
        hostJoinsTimer_.stop();
        pushActivity(QStringLiteral("system"), QStringLiteral("Host"), QStringLiteral("Watch group closed"));
        setConnectionState(CollabConnectionState::Closed, QStringLiteral("Watch group closed"));
        emit snapshotUpdated();
        callback(true, {});
    });
}

void CollabClient::createInvite(int expiresMinutes, const QString& label,
    std::function<void(bool ok, const CollabInviteResult& invite, const QString& error)> callback)
{
    if (!isHost_ || groupId_.isEmpty() || bearerToken_.isEmpty())
    {
        if (callback) callback(false, {}, QStringLiteral("Not hosting a group"));
        return;
    }
    const quint64 gen = sessionGen_;
    QJsonObject payload{
        {QStringLiteral("expires_minutes"), std::clamp(expiresMinutes, 1, 720)},
        {QStringLiteral("label"), label.trimmed()},
    };
    QNetworkReply* reply = nam_.post(
        makeRequest(QStringLiteral("/v1/groups/%1/invites").arg(groupId_), bearerToken_),
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, callback = std::move(callback)] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;
        if (status != 200)
        {
            emit errorOccurred(QStringLiteral("Could not create invite: ") + errText);
            if (callback) callback(false, {}, errText);
            return;
        }
        const CollabInviteResult inv = parseCollabInviteResult(QJsonDocument::fromJson(body).object());
        pushActivity(QStringLiteral("system"), QStringLiteral("Host"),
            QStringLiteral("Created single-use invite %1").arg(inv.inviteCode));
        emit inviteCreated(inv);
        if (callback) callback(true, inv, {});
    });
}

void CollabClient::refreshPendingJoins()
{
    if (!isHost_ || groupId_.isEmpty() || bearerToken_.isEmpty() || state_.group.closed) return;
    const quint64 gen = sessionGen_;
    QNetworkReply* reply = nam_.get(
        makeRequest(QStringLiteral("/v1/groups/%1/joins").arg(groupId_), bearerToken_, 6000));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (gen != sessionGen_ || status != 200) return;
        pendingJoins_ = parseCollabPendingJoins(QJsonDocument::fromJson(body).object());
        emit pendingJoinsUpdated(pendingJoins_);
    });
}

void CollabClient::approveJoin(const QString& joinId, bool approved, const QString& roleOverride)
{
    if (!isHost_ || bearerToken_.isEmpty() || joinId.isEmpty()) return;
    const quint64 gen = sessionGen_;
    QJsonObject payload{{QStringLiteral("approved"), approved}};
    if (!roleOverride.trimmed().isEmpty())
        payload.insert(QStringLiteral("role"), roleOverride.trimmed().toLower());
    QNetworkReply* reply = nam_.post(
        makeRequest(QStringLiteral("/v1/joins/%1/approve").arg(joinId), bearerToken_),
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, approved] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;
        if (status != 200)
        {
            emit errorOccurred(QStringLiteral("Join decision failed: ") + errText);
            return;
        }
        pushActivity(QStringLiteral("join"), QStringLiteral("Host"),
            approved ? QStringLiteral("Approved station join request") : QStringLiteral("Rejected station join request"));
        refreshPendingJoins();
        fetchSnapshot(false);
    });
}

void CollabClient::revokeMember(const QString& stationId)
{
    if (!isHost_ || groupId_.isEmpty() || bearerToken_.isEmpty() || stationId.isEmpty()) return;
    const quint64 gen = sessionGen_;
    QNetworkReply* reply = nam_.deleteResource(
        makeRequest(QStringLiteral("/v1/groups/%1/members/%2").arg(groupId_, stationId), bearerToken_));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, stationId] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;
        if (status != 200)
        {
            emit errorOccurred(QStringLiteral("Could not revoke station: ") + errText);
            return;
        }
        pushActivity(QStringLiteral("warning"), QStringLiteral("Host"),
            QStringLiteral("Revoked station %1").arg(stationId));
        fetchSnapshot(false);
    });
}

void CollabClient::requestJoin(const QString& baseUrl, const QString& inviteCode, const QString& nickname,
    const QString& siteGroup, CollabRole role, int apertureMm)
{
    disconnectSession();
    baseUrl_ = normalizeBaseUrl(baseUrl);
    isHost_ = false;
    nickname_ = nickname.trimmed();
    siteGroup_ = siteGroup.trimmed();
    role_ = role;
    apertureMm_ = std::max(0, apertureMm);
    const quint64 gen = sessionGen_;
    setConnectionState(CollabConnectionState::Connecting, QStringLiteral("Submitting invite…"));

    QJsonObject payload{
        {QStringLiteral("invite_code"), inviteCode.trimmed()},
        {QStringLiteral("nickname"), nickname_},
        {QStringLiteral("site_group"), siteGroup_},
        {QStringLiteral("role"), collabRoleToString(role_)},
        {QStringLiteral("aperture_mm"), apertureMm_},
    };
    QNetworkReply* reply = nam_.post(makeRequest(QStringLiteral("/v1/joins")),
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;
        if (status != 200)
        {
            setConnectionState(CollabConnectionState::Offline, errText);
            emit errorOccurred(QStringLiteral("Join request failed: ") + errText);
            return;
        }
        const CollabJoinSubmitted sub = parseCollabJoinSubmitted(QJsonDocument::fromJson(body).object());
        pendingToken_ = sub.pendingToken;
        verificationCode_ = sub.verificationCode;
        pushActivity(QStringLiteral("join"), nickname_,
            QStringLiteral("Waiting for host approval (verify code %1)").arg(sub.verificationCode));
        setConnectionState(CollabConnectionState::WaitingApproval,
            QStringLiteral("Verify code: %1").arg(sub.verificationCode));
        emit joinSubmitted(sub);
        joinPollTimer_.start();
    });
}

void CollabClient::pollPendingJoinStatus()
{
    if (pendingToken_.isEmpty() || connState_ != CollabConnectionState::WaitingApproval)
    {
        joinPollTimer_.stop();
        return;
    }
    if (joinPollRunning_) return; // Two answers would join the group twice.
    joinPollRunning_ = true;
    const quint64 gen = sessionGen_;
    QNetworkReply* reply = nam_.get(makeRequest(QStringLiteral("/v1/join"), pendingToken_, 6000));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (gen != sessionGen_) return;
        joinPollRunning_ = false;
        if (status == 403 || status == 404)
        {
            joinPollTimer_.stop();
            setConnectionState(CollabConnectionState::Offline, QStringLiteral("Join expired or rejected"));
            emit joinRejected();
            return;
        }
        if (status != 200) return;

        const CollabJoinStatus js = parseCollabJoinStatus(QJsonDocument::fromJson(body).object());
        if (js.status == QStringLiteral("approved"))
        {
            joinPollTimer_.stop();
            pendingToken_.clear();
            groupId_ = js.groupId;
            stationId_ = js.stationId;
            bearerToken_ = js.stationToken;
            role_ = js.role;
            pushActivity(QStringLiteral("join"), nickname_,
                QStringLiteral("Approved as %1 (%2)").arg(collabRoleLabel(role_), stationId_));
            emit joinApproved(js);
            presenceTimer_.start();
            sendPresence();
            fetchSnapshot(true);
        }
        else if (js.status == QStringLiteral("rejected"))
        {
            joinPollTimer_.stop();
            pendingToken_.clear();
            pushActivity(QStringLiteral("warning"), nickname_, QStringLiteral("Join request rejected by host"));
            setConnectionState(CollabConnectionState::Offline, QStringLiteral("Rejected by host"));
            emit joinRejected();
        }
    });
}

void CollabClient::connectStation(const QString& baseUrl, const QString& stationId, const QString& stationToken,
    CollabRole role, const QString& nickname, const QString& siteGroup, int apertureMm)
{
    disconnectSession();
    baseUrl_ = normalizeBaseUrl(baseUrl);
    isHost_ = false;
    stationId_ = stationId;
    bearerToken_ = stationToken;
    role_ = role;
    nickname_ = nickname;
    siteGroup_ = siteGroup;
    apertureMm_ = apertureMm;
    setConnectionState(CollabConnectionState::Connecting, QStringLiteral("Connecting to watch group…"));
    presenceTimer_.start();
    sendPresence();
    fetchSnapshot(true);
}

void CollabClient::setAcceptsNotices(bool accepts)
{
    const bool prev = acceptsNoticesOverride_.value_or(role_ == CollabRole::Recover);
    acceptsNoticesOverride_ = accepts;
    if (isLive() && !isHost_ && prev != accepts)
        sendPresence();
}

void CollabClient::sendPresence(const QString& status)
{
    if (isHost_ || bearerToken_.isEmpty()) return;
    const quint64 gen = sessionGen_;
    const bool accepts = acceptsNoticesOverride_.has_value()
        ? (*acceptsNoticesOverride_ && role_ == CollabRole::Recover)
        : (role_ == CollabRole::Recover);
    QJsonObject payload{
        {QStringLiteral("status"), status},
        {QStringLiteral("accepts_notices"), accepts},
        {QStringLiteral("aperture_mm"), apertureMm_},
    };
    QNetworkReply* reply = nam_.put(makeRequest(QStringLiteral("/v1/presence"), bearerToken_, 6000),
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen] {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (gen != sessionGen_) return;
        if (code == 403)
        {
            presenceTimer_.stop();
            abortActiveReplies();
            setConnectionState(CollabConnectionState::Revoked, QStringLiteral("Station access revoked"));
        }
    });
}

void CollabClient::postNotice(const QString& observationId, const QString& captureUtc,
    double exposureMs, double timeErrorMs, int ttlSec)
{
    if (isHost_ || bearerToken_.isEmpty() || role_ == CollabRole::Follow) return;
    // Rule 4: drop stale notices older than the 9 s RAM-ring horizon before hitting the wire.
    QDateTime capDt = QDateTime::fromString(captureUtc.trimmed(), Qt::ISODateWithMs);
    if (!capDt.isValid()) capDt = QDateTime::fromString(captureUtc.trimmed(), Qt::ISODate);
    if (capDt.isValid() && capDt.toUTC().msecsTo(QDateTime::currentDateTimeUtc()) > 9000)
        return;
    const QDateTime exp = QDateTime::currentDateTimeUtc().addSecs(std::clamp(ttlSec, 15, 120));
    const QJsonObject payload = buildCollabNoticeJson(observationId, captureUtc, exposureMs, timeErrorMs,
        exp.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ")));
    postMessageWithRetry(payload, QStringLiteral("notice"), 0);
}

void CollabClient::postNoticeCancel(const QString& observationId, const QString& reason)
{
    if (isHost_ || bearerToken_.isEmpty() || role_ == CollabRole::Follow) return;
    postMessageWithRetry(buildCollabNoticeCancelJson(observationId, reason), QStringLiteral("notice_cancel"), 0);
}

void CollabClient::postReport(const CollabReport& report)
{
    if (isHost_ || bearerToken_.isEmpty() || role_ == CollabRole::Follow) return;
    postMessageWithRetry(buildCollabReportJson(report), QStringLiteral("report"), 0);
}

void CollabClient::postCheck(const CollabCheck& check)
{
    if (isHost_ || bearerToken_.isEmpty() || role_ != CollabRole::Recover) return;
    postMessageWithRetry(buildCollabCheckJson(check), QStringLiteral("check"), 0);
}

void CollabClient::postMessageWithRetry(const QJsonObject& payload, const QString& kindLabel, int attempt)
{
    const quint64 gen = sessionGen_;
    if (attempt == 0) ++unsentMessages_;
    QNetworkReply* reply = nam_.post(makeRequest(QStringLiteral("/v1/messages"), bearerToken_, 10000),
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, payload, kindLabel, attempt] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;

        const QJsonObject ack = serverAnswer(body, QLatin1String("ok"));
        const bool accepted = status == 200 && ack.value(QStringLiteral("ok")).toBool();
        const bool tryAgain = kindLabel == QStringLiteral("report") && attempt + 1 < kMaxReportRetryAttempts
            && !accepted && status != 400 && status != 403 && status != 409 && status != 429;
        if (!tryAgain) --unsentMessages_;
        if (accepted)
        {
            if (kindLabel == QStringLiteral("notice")) ++localNoticesSent_;
            else if (kindLabel == QStringLiteral("report"))
            {
                ++localReportsSent_;
                QStringList relIds;
                for (const QJsonValue& rv : ack.value(QStringLiteral("related_event_ids")).toArray())
                    if (!rv.toString().isEmpty()) relIds.append(rv.toString());
                emit localReportAcknowledged(
                    ack.value(QStringLiteral("observation_id")).toString(payload.value(QStringLiteral("observation_id")).toString()),
                    ack.value(QStringLiteral("event_id")).toString(),
                    ack.value(QStringLiteral("ambiguous")).toBool(),
                    relIds);
            }
            else if (kindLabel == QStringLiteral("check")) ++localChecksSent_;
            emit localMessageAccepted(kindLabel, payload, ack);
            return;
        }
        if (status == 403 && QJsonDocument::fromJson(body).object().value(QStringLiteral("error")) == kGroupClosedError)
        {
            emit errorOccurred(QStringLiteral("The group was closed before this %1 arrived.").arg(kindLabel));
            groupHasClosed();
            return;
        }
        if (status == 403)
        {
            presenceTimer_.stop();
            abortActiveReplies();
            setConnectionState(CollabConnectionState::Revoked, QStringLiteral("Access revoked"));
            emit errorOccurred(QStringLiteral("Message rejected (403): ") + errText);
            return;
        }
        if (status == 400 || status == 409 || status == 429)
        {
            emit errorOccurred(QStringLiteral("Message %1 rejected (%2): %3").arg(kindLabel).arg(status).arg(errText));
            return;
        }
        if (tryAgain)
        {
            const int delayMs = 1000 * (1 << std::min(attempt, 3));
            QTimer::singleShot(delayMs, this, [this, gen, payload, kindLabel, next = attempt + 1] {
                if (gen == sessionGen_ && !bearerToken_.isEmpty())
                    postMessageWithRetry(payload, kindLabel, next);
            });
            return;
        }
        emit errorOccurred(QStringLiteral("Could not send %1: %2").arg(kindLabel, errText));
    });
}

void CollabClient::fetchHostExport(
    std::function<void(bool ok, const QJsonObject& exportJson, const QString& error)> callback)
{
    if (!callback) return;
    if (!isHost_ || bearerToken_.isEmpty() || groupId_.isEmpty() || baseUrl_.isEmpty())
    {
        callback(false, {}, QStringLiteral("Not connected as Host."));
        return;
    }
    const quint64 gen = sessionGen_;
    const QString path = QStringLiteral("/v1/groups/%1/export").arg(groupId_);
    QNetworkReply* reply = nam_.get(makeRequest(path, bearerToken_, 15000));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, callback = std::move(callback)] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_)
        {
            callback(false, {}, QStringLiteral("Session ended before export completed."));
            return;
        }
        if (status != 200)
        {
            callback(false, {}, QStringLiteral("Export failed (%1): %2").arg(status).arg(errText));
            return;
        }
        QJsonParseError perr{};
        const QJsonDocument doc = QJsonDocument::fromJson(body, &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject())
        {
            callback(false, {}, QStringLiteral("Invalid export JSON: ") + perr.errorString());
            return;
        }
        callback(true, doc.object(), {});
    });
}

void CollabClient::refreshSnapshot(std::function<void()> callback)
{
    fetchSnapshot(false, std::move(callback));
}

void CollabClient::fetchSnapshot(bool startLoopAfter, std::function<void()> finished)
{
    if (bearerToken_.isEmpty() || baseUrl_.isEmpty())
    {
        if (finished) finished();
        return;
    }
    const quint64 gen = sessionGen_;
    QNetworkReply* reply = nam_.get(makeRequest(QStringLiteral("/v1/snapshot"), bearerToken_, 12000));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, startLoopAfter, finished = std::move(finished)]() mutable {
        // Last of all, whatever the answer was.
        const auto atExit = qScopeGuard([&finished] { if (finished) finished(); });
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = extractErrorText(body, reply);
        reply->deleteLater();
        if (gen != sessionGen_) return;

        if (status == 403)
        {
            presenceTimer_.stop();
            hostJoinsTimer_.stop();
            abortActiveReplies();
            setConnectionState(CollabConnectionState::Revoked, QStringLiteral("Revoked or unauthorized"));
            return;
        }
        const QJsonObject answer = serverAnswer(body, QLatin1String("group"));
        if (status != 200 || answer.isEmpty())
        {
            if (startLoopAfter) scheduleReconnect();
            return;
        }
        CollabSnapshot loaded = parseCollabSnapshot(answer);
        // An update that arrived meanwhile is newer than this. Ask again, for
        // what else has changed.
        if (!startLoopAfter && loaded.cursor < state_.cursor)
        {
            fetchSnapshot(false, std::exchange(finished, {}));
            return;
        }

        // Preserve local ripple timestamps for already-known events.
        QMap<QString, qint64> prevUpdated;
        for (const auto& ev : state_.events) prevUpdated.insert(ev.eventId, ev.lastUpdatedMs);

        state_ = std::move(loaded);
        if (startLoopAfter) handledCursor_ = state_.cursor;
        noticeTimer_.start();
        for (auto& ev : state_.events)
        {
            if (prevUpdated.contains(ev.eventId)) ev.lastUpdatedMs = prevUpdated.value(ev.eventId);
        }
        groupId_ = state_.group.groupId;
        reconnectBackoffMs_ = 1000;

        if (state_.group.closed)
        {
            hostJoinsTimer_.stop();
            presenceTimer_.stop();
            setConnectionState(CollabConnectionState::Closed, QStringLiteral("Group closed"));
        }
        else
        {
            setConnectionState(CollabConnectionState::Live,
                QStringLiteral("%1 · cursor #%2").arg(state_.group.name).arg(state_.cursor));
        }
        emit snapshotUpdated();

        if (startLoopAfter && !state_.group.closed)
            startUpdatesLongPoll();
    });
}

void CollabClient::startUpdatesLongPoll()
{
    if (bearerToken_.isEmpty() || baseUrl_.isEmpty() || state_.group.closed) return;
    abortActiveReplies();
    const quint64 gen = sessionGen_;
    const QString path = QStringLiteral("/v1/updates?after=%1").arg(handledCursor_);
    QNetworkReply* reply = nam_.get(makeRequest(path, bearerToken_, kLongPollTransferTimeoutMs));
    updatesReply_ = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, gen] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (updatesReply_ == reply) updatesReply_.clear();
        reply->deleteLater();
        if (gen != sessionGen_) return;

        if (status == 410)
        {
            pushActivity(QStringLiteral("warning"), QStringLiteral("Sync"),
                QStringLiteral("Update cursor expired (410) — reloading full snapshot"));
            fetchSnapshot(true);
            return;
        }
        if (status == 403)
        {
            presenceTimer_.stop();
            hostJoinsTimer_.stop();
            pushActivity(QStringLiteral("warning"), QStringLiteral("Sync"),
                QStringLiteral("Access revoked or group closed (403)"));
            setConnectionState(CollabConnectionState::Revoked, QStringLiteral("Access revoked"));
            return;
        }
        const QJsonObject obj = serverAnswer(body, QLatin1String("updates"));
        if (status != 200 || obj.isEmpty())
        {
            scheduleReconnect();
            return;
        }

        reconnectBackoffMs_ = 1000;
        const QJsonArray arr = obj.value(QStringLiteral("updates")).toArray();
        const qint64 nextCursor = static_cast<qint64>(obj.value(QStringLiteral("next_cursor")).toDouble());
        bool rosterChanged = false;
        for (const QJsonValue& v : arr)
        {
            const CollabUpdateEnvelope env = parseCollabUpdateEnvelope(v.toObject());
            if (env.cursor <= handledCursor_) continue;
            handledCursor_ = env.cursor;
            if (env.cursor > state_.cursor) state_.cursor = env.cursor;
            const QString msgType = env.message.value(QStringLiteral("type")).toString();
            if (msgType == QStringLiteral("member_joined") || msgType == QStringLiteral("member_revoked"))
                rosterChanged = true;
            applyUpdateEnvelope(env);
        }
        handledCursor_ = std::max(handledCursor_, nextCursor);
        if (nextCursor > state_.cursor) state_.cursor = nextCursor;
        if (connState_ != CollabConnectionState::Live && !state_.group.closed)
        {
            setConnectionState(CollabConnectionState::Live,
                QStringLiteral("%1 · cursor #%2").arg(state_.group.name).arg(state_.cursor));
        }
        if (!arr.isEmpty()) emit snapshotUpdated();
        if (rosterChanged) fetchSnapshot(false);
        if (!state_.group.closed) startUpdatesLongPoll();
    });
}

void CollabClient::scheduleReconnect()
{
    if (connState_ == CollabConnectionState::Offline || connState_ == CollabConnectionState::Revoked
        || connState_ == CollabConnectionState::Closed)
        return;
    setConnectionState(CollabConnectionState::Reconnecting,
        QStringLiteral("Retrying in %1 s…").arg(reconnectBackoffMs_ / 1000.0, 0, 'f', 1));
    reconnectTimer_.start(reconnectBackoffMs_);
    reconnectBackoffMs_ = std::min(reconnectBackoffMs_ * 2, 8000);
}

void CollabClient::groupHasClosed()
{
    if (state_.group.closed) return;
    state_.group.closed = true;
    hostJoinsTimer_.stop();
    presenceTimer_.stop();
    pushActivity(QStringLiteral("system"), QStringLiteral("Server"), QStringLiteral("Watch group closed"));
    setConnectionState(CollabConnectionState::Closed, QStringLiteral("Watch group closed"));
}

// A partner whose connection ends cannot cancel its notice.
void CollabClient::dropExpiredNotices()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto removed = state_.activeNotices.removeIf([&now](const CollabNotice& notice) {
        const QDateTime expires = QDateTime::fromString(notice.expiresUtc.trimmed(), Qt::ISODateWithMs);
        return expires.isValid() && expires < now;
    });
    if (removed > 0) emit snapshotUpdated();
}

void CollabClient::applyUpdateEnvelope(const CollabUpdateEnvelope& env)
{
    const QString type = env.message.value(QStringLiteral("type")).toString();
    const QString who = !env.nickname.isEmpty() ? env.nickname : env.stationId;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

    if (type == QStringLiteral("group_closed"))
    {
        groupHasClosed();
        return;
    }

    if (type == QStringLiteral("member_joined"))
    {
        const QString nick = env.message.value(QStringLiteral("nickname")).toString(who);
        const QString role = env.message.value(QStringLiteral("role")).toString();
        const QString site = env.message.value(QStringLiteral("site_group")).toString();
        pushActivity(QStringLiteral("join"), nick,
            QStringLiteral("Joined as %1 (%2)").arg(role, site));
        return;
    }

    if (type == QStringLiteral("member_revoked"))
    {
        const QString nick = env.message.value(QStringLiteral("nickname")).toString(who);
        pushActivity(QStringLiteral("warning"), nick, QStringLiteral("Station revoked by host"));
        return;
    }

    if (type == QStringLiteral("notice"))
    {
        CollabNotice n = parseCollabNotice(env.message);
        if (n.stationId.isEmpty()) n.stationId = env.stationId;
        if (n.nickname.isEmpty()) n.nickname = who;
        state_.activeNotices.erase(std::remove_if(state_.activeNotices.begin(), state_.activeNotices.end(),
            [&](const CollabNotice& existing) {
                return existing.stationId == n.stationId && existing.observationId == n.observationId;
            }), state_.activeNotices.end());
        state_.activeNotices.append(n);
        pushActivity(QStringLiteral("notice"), n.nickname,
            QStringLiteral("Early notice %1 — holding buffer while solving").arg(n.observationId));
        if (n.stationId != stationId_)
            emit remoteNoticeReceived(n);
        return;
    }

    if (type == QStringLiteral("notice_cancel"))
    {
        const QString obsId = env.message.value(QStringLiteral("observation_id")).toString();
        const QString reason = env.message.value(QStringLiteral("reason")).toString();
        state_.activeNotices.erase(std::remove_if(state_.activeNotices.begin(), state_.activeNotices.end(),
            [&](const CollabNotice& existing) {
                return existing.stationId == env.stationId && existing.observationId == obsId;
            }), state_.activeNotices.end());
        pushActivity(QStringLiteral("notice"), who,
            QStringLiteral("Cancelled notice %1 (%2)").arg(obsId, reason));
        if (env.stationId != stationId_)
            emit remoteNoticeCancelled(env.stationId, obsId);
        return;
    }

    if (type == QStringLiteral("report"))
    {
        CollabReport r = parseCollabReport(env.message);
        if (r.stationId.isEmpty()) r.stationId = env.stationId;
        if (r.nickname.isEmpty()) r.nickname = who;
        if (r.siteGroup.isEmpty()) r.siteGroup = env.siteGroup;
        if (r.receivedUtc.isEmpty()) r.receivedUtc = env.serverUtc;

        // Clear any matching early notice once the solved report arrives.
        state_.activeNotices.erase(std::remove_if(state_.activeNotices.begin(), state_.activeNotices.end(),
            [&](const CollabNotice& existing) {
                return existing.stationId == r.stationId && existing.observationId == r.observationId;
            }), state_.activeNotices.end());

        int idx = state_.findEventIndex(env.eventId);
        CollabEventTier beforeTier = CollabEventTier::SingleSite;
        if (idx < 0)
        {
            CollabEvent ev;
            ev.eventId = env.eventId;
            ev.createdUtc = env.serverUtc;
            ev.lastUpdatedMs = nowMs;
            state_.events.append(ev);
            idx = state_.events.size() - 1;
        }
        else
        {
            // Without this report, which a snapshot can already contain.
            CollabEvent before = state_.events[idx];
            before.reports.removeIf([&r](const CollabReport& existing) {
                return existing.stationId == r.stationId && existing.observationId == r.observationId;
            });
            beforeTier = before.tier();
        }
        CollabEvent& ev = state_.events[idx];
        bool duplicateObs = false;
        for (const auto& existing : ev.reports)
        {
            if (existing.stationId == r.stationId && existing.observationId == r.observationId)
            {
                duplicateObs = true;
                break;
            }
        }
        if (!duplicateObs) ev.reports.append(r);
        if (!env.relatedEventIds.isEmpty())
        {
            for (const QString& rel : env.relatedEventIds)
                if (!ev.relatedEventIds.contains(rel)) ev.relatedEventIds.append(rel);
        }
        if (env.ambiguous) ev.ambiguous = true;
        ev.lastUpdatedMs = nowMs;

        for (auto& m : state_.roster)
        {
            if (m.stationId == r.stationId && !duplicateObs)
            {
                ++m.reportCount;
                m.online = true;
                m.lastSeenUtc = env.serverUtc;
                break;
            }
        }

        const CollabEventTier afterTier = ev.tier();
        const bool newlyConfirmed = (beforeTier != CollabEventTier::ConfirmedMultiSite
            && afterTier == CollabEventTier::ConfirmedMultiSite);

        pushActivity(newlyConfirmed ? QStringLiteral("confirmed") : QStringLiteral("report"),
            r.nickname,
            newlyConfirmed
                ? QStringLiteral("CONFIRMED ev#%1 (%2 sites) at %3 · %4σ")
                      .arg(ev.eventId)
                      .arg(ev.distinctReportingSites().size())
                      .arg(formatCoordShort(r.latitudeDeg, r.longitudeDeg))
                      .arg(r.peakSigma, 0, 'f', 1)
                : QStringLiteral("Report ev#%1 at %2 (±%3 km, %4σ)")
                      .arg(ev.eventId)
                      .arg(formatCoordShort(r.latitudeDeg, r.longitudeDeg))
                      .arg(r.positionErrorKm, 0, 'f', 0)
                      .arg(r.peakSigma, 0, 'f', 1),
            ev.eventId);

        emit eventUpdated(ev.eventId, newlyConfirmed);
        if (r.stationId != stationId_)
            emit remoteReportReceived(ev.eventId, r);
        return;
    }

    if (type == QStringLiteral("check"))
    {
        CollabCheck c = parseCollabCheck(env.stationId, env.message, state_.roster);
        if (c.nickname.isEmpty()) c.nickname = who;
        if (c.siteGroup.isEmpty()) c.siteGroup = env.siteGroup;
        const QString evId = !env.eventId.isEmpty() ? env.eventId : c.eventId;
        c.eventId = evId;

        int idx = state_.findEventIndex(evId);
        if (idx >= 0)
        {
            CollabEvent& ev = state_.events[idx];
            const bool existed = ev.checks.contains(c.stationId);
            ev.checks.insert(c.stationId, c);
            ev.lastUpdatedMs = nowMs;
            for (auto& m : state_.roster)
            {
                if (m.stationId == c.stationId && !existed)
                {
                    ++m.checkCount;
                    m.online = true;
                    m.lastSeenUtc = env.serverUtc;
                    break;
                }
            }
            QString summary;
            if (c.result == QStringLiteral("supporting_signal"))
                summary = QStringLiteral("Supporting signal recovered on ev#%1 (%2σ)").arg(evId).arg(c.peakSigma, 0, 'f', 1);
            else if (c.result == QStringLiteral("checked_negative"))
                summary = QStringLiteral("Checked ev#%1: negative (peak %2σ < limit)").arg(evId).arg(c.peakSigma, 0, 'f', 1);
            else
                summary = QStringLiteral("Checked ev#%1: %2%3")
                    .arg(evId, c.result, c.reason.isEmpty() ? QString() : QStringLiteral(" (") + c.reason + QLatin1Char(')'));
            pushActivity(QStringLiteral("check"), c.nickname, summary, evId);
            emit eventUpdated(evId, false);
        }
        return;
    }

    if (type == QStringLiteral("event_link"))
    {
        const QString evId = !env.eventId.isEmpty() ? env.eventId : env.message.value(QStringLiteral("event_id")).toString();
        const int idx = state_.findEventIndex(evId);
        if (idx >= 0)
        {
            CollabEvent& ev = state_.events[idx];
            ev.ambiguous = true;
            QStringList rels = env.relatedEventIds;
            for (const QJsonValue& rv : env.message.value(QStringLiteral("related_event_ids")).toArray())
                if (!rv.toString().isEmpty()) rels.append(rv.toString());
            for (const QString& r : rels)
                if (!ev.relatedEventIds.contains(r)) ev.relatedEventIds.append(r);
            ev.lastUpdatedMs = nowMs;
            pushActivity(QStringLiteral("warning"), QStringLiteral("Matcher"),
                QStringLiteral("Ambiguous proximity link on ev#%1 <-> [%2]")
                    .arg(evId, ev.relatedEventIds.join(QStringLiteral(", "))),
                evId);
            emit eventUpdated(evId, false);
        }
    }
}
