#pragma once

// Asynchronous HTTP/JSON client speaking the SeleneWatch /v1 collaborative
// lunar flash watching protocol for both Host (group admin + live watcher)
// and Observer (follow / compare / recover station) sessions. Plain Qt Core +
// Qt Network code with no Qt Widgets dependency.

#include "collab/collab_types.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>

#include <functional>
#include <optional>

// Live connection lifecycle state for a host or observer collaboration client.
enum class CollabConnectionState
{
    Offline,
    Connecting,
    WaitingApproval,
    Live,
    Reconnecting,
    Revoked,
    Closed,
};

// Asynchronous /v1 protocol client maintaining live snapshot state, 25 s
// long-poll synchronization with 410 cursor resync and capped backoff,
// presence heartbeats, host join approvals, and idempotent message retries.
class CollabClient : public QObject
{
    Q_OBJECT
public:
    explicit CollabClient(QObject* parent = nullptr);
    ~CollabClient() override;

    // Current connection state and human-readable label.
    [[nodiscard]] CollabConnectionState connectionState() const { return connState_; }
    [[nodiscard]] static QString connectionStateLabel(CollabConnectionState state);
    [[nodiscard]] bool isHost() const { return isHost_; }
    [[nodiscard]] bool isLive() const { return connState_ == CollabConnectionState::Live; }
    [[nodiscard]] QString baseUrl() const { return baseUrl_; }
    [[nodiscard]] QString groupId() const { return groupId_; }
    [[nodiscard]] QString stationId() const { return stationId_; }
    [[nodiscard]] QString stationToken() const { return isHost_ ? QString() : bearerToken_; }
    [[nodiscard]] QString hostToken() const { return isHost_ ? bearerToken_ : QString(); }
    [[nodiscard]] QString nickname() const { return nickname_; }
    [[nodiscard]] QString siteGroup() const { return siteGroup_; }
    [[nodiscard]] CollabRole role() const { return role_; }
    [[nodiscard]] QString verificationCode() const { return verificationCode_; }
    [[nodiscard]] const CollabSnapshot& snapshot() const { return state_; }
    [[nodiscard]] const QList<CollabPendingJoin>& pendingJoins() const { return pendingJoins_; }
    [[nodiscard]] int localNoticesSent() const { return localNoticesSent_; }
    [[nodiscard]] int localReportsSent() const { return localReportsSent_; }
    [[nodiscard]] int localChecksSent() const { return localChecksSent_; }
    // Reports, checks and notices that the server does not have yet, with those
    // that wait for the connection.
    [[nodiscard]] int unsentMessages() const { return messagesOnTheirWay_ + static_cast<int>(keptMessages_.size()); }

    // Host operations.
    void createGroup(const QString& baseUrl, const QString& groupName, const QString& closesUtc);
    // The callback learns whether the server has closed the group.
    void closeGroup(std::function<void(bool ok, const QString& error)> callback);
    void createInvite(int expiresMinutes, const QString& label,
        std::function<void(bool ok, const CollabInviteResult& invite, const QString& error)> callback = {});
    void refreshPendingJoins();
    void approveJoin(const QString& joinId, bool approved, const QString& roleOverride = {});
    void revokeMember(const QString& stationId);
    // Fetches the complete unpruned group export (GET /v1/groups/{id}/export) for reporting.
    void fetchHostExport(std::function<void(bool ok, const QJsonObject& exportJson, const QString& error)> callback);

    // Observer (station) operations.
    void requestJoin(const QString& baseUrl, const QString& inviteCode, const QString& nickname,
        const QString& siteGroup, CollabRole role, int apertureMm);
    void connectStation(const QString& baseUrl, const QString& stationId, const QString& stationToken,
        CollabRole role, const QString& nickname = {}, const QString& siteGroup = {}, int apertureMm = 200);
    void setAcceptsNotices(bool accepts);
    void sendPresence(const QString& status = QStringLiteral("monitoring"));
    void postNotice(const QString& observationId, const QString& captureUtc,
        double exposureMs, double timeErrorMs, int ttlSec = 120);
    void postNoticeCancel(const QString& observationId, const QString& reason = QStringLiteral("solve_failed"));
    // Without a connection a report or a check is kept, and sent when it returns.
    void postReport(const CollabReport& report);
    void postCheck(const CollabCheck& check);
    // The watch ends, so nothing waits for the connection any more.
    void giveUpKeptMessages(const QString& reason);

    // Loads the group's state again, for example before the final report. The
    // callback runs when the server has answered or the request has failed.
    void refreshSnapshot(std::function<void()> callback);

    // Resets timers, aborts in-flight long-poll/requests, and clears session tokens.
    void disconnectSession(bool emitSignals = true);

signals:
    void connectionStateChanged(CollabConnectionState state, const QString& detail);
    void groupCreated(const CollabCreateGroupResult& result);
    void inviteCreated(const CollabInviteResult& invite);
    void joinSubmitted(const CollabJoinSubmitted& submitted);
    void joinApproved(const CollabJoinStatus& status);
    void joinRejected();
    void pendingJoinsUpdated(const QList<CollabPendingJoin>& joins);
    void snapshotUpdated();
    void eventUpdated(const QString& eventId, bool newlyConfirmed);
    // Something happened in the group. This client's own messages come back too.
    void activityAdded(const CollabActivityItem& item);
    void remoteNoticeReceived(const CollabNotice& notice);
    void remoteNoticeCancelled(const QString& stationId, const QString& observationId);
    void remoteReportReceived(const QString& eventId, const CollabReport& report);
    void localReportAcknowledged(const QString& observationId, const QString& eventId,
        bool ambiguous, const QStringList& relatedEventIds);
    void localMessageAccepted(const QString& kind, const QJsonObject& payload, const QJsonObject& ack);
    // A report or check that is ready while there is no connection.
    void localMessageKept(const QString& kind, const QJsonObject& payload);
    // A notice, report or check that the group does not get, after every try.
    void localMessageNotSent(const QString& kind, const QJsonObject& payload, const QString& reason);
    void errorOccurred(const QString& message);

private:
    struct KeptMessage
    {
        QJsonObject payload;
        QString kind;
    };

    void setConnectionState(CollabConnectionState state, const QString& detail = {});
    [[nodiscard]] QNetworkRequest makeRequest(const QString& path, const QString& token = {}, int timeoutMs = 10000) const;
    void abortActiveReplies();

    void pollPendingJoinStatus();
    void fetchSnapshot(bool startLoopAfter = true, std::function<void()> finished = {});
    void startUpdatesLongPoll();
    void scheduleReconnect();
    void applyUpdateEnvelope(const CollabUpdateEnvelope& env);
    void groupHasClosed();
    void dropExpiredNotices();
    void postMessageWithRetry(const QJsonObject& payload, const QString& kindLabel, int attempt = 0);
    void settleKeptMessages();

    QNetworkAccessManager nam_;
    CollabConnectionState connState_{CollabConnectionState::Offline};
    bool isHost_{false};
    QString baseUrl_;
    QString groupId_;
    QString bearerToken_;
    QString pendingToken_;
    QString verificationCode_;
    QString stationId_;
    QString nickname_;
    QString siteGroup_;
    CollabRole role_{CollabRole::Follow};
    std::optional<bool> acceptsNoticesOverride_;
    int apertureMm_{200};
    int reconnectBackoffMs_{1000};
    quint64 sessionGen_{0};

    CollabSnapshot state_;
    // The last update handled; empty until the first snapshot. A snapshot can
    // already show later updates, above all after a lost connection. Each of
    // those is still announced once, when it arrives as an update.
    std::optional<qint64> handledCursor_;
    bool joinPollRunning_{false};
    QList<CollabPendingJoin> pendingJoins_;
    int localNoticesSent_{0};
    int localReportsSent_{0};
    int localChecksSent_{0};
    int messagesOnTheirWay_{0};
    QList<KeptMessage> keptMessages_;

    QPointer<QNetworkReply> updatesReply_;
    QTimer joinPollTimer_;
    QTimer hostJoinsTimer_;
    QTimer presenceTimer_;
    QTimer reconnectTimer_;
    QTimer noticeTimer_;
};
