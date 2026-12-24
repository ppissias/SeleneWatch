#include "collab/collab_client.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtTest/QSignalSpy>
#include <QtTest/QtTest>

#include <algorithm>
#include <memory>

// Feature-95 (H9a, L6a, M7a): what the group connection does with answers that
// arrive in an unlucky order, twice, too late, or from something that is not
// the server. The test plays the server and decides when each answer is sent.

namespace {

QString utc(qint64 addMs = 0)
{
    return QDateTime::currentDateTimeUtc().addMSecs(addMs).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

// Holds every request until the test answers it.
class HeldServer
{
public:
    struct Request
    {
        QString line; // For example "GET /v1/snapshot".
        QTcpSocket* socket{nullptr};
    };

    HeldServer()
    {
        server_.listen(QHostAddress::LocalHost);
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this] {
            while (QTcpSocket* socket = server_.nextPendingConnection())
            {
                auto received = std::make_shared<QByteArray>();
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, received] {
                    received->append(socket->readAll());
                    take(socket, *received);
                });
            }
        });
    }
    [[nodiscard]] QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort()); }

    [[nodiscard]] int waiting(const QString& start) const
    {
        return static_cast<int>(std::count_if(requests_.begin(), requests_.end(),
            [&](const Request& r) { return r.line.startsWith(start); }));
    }
    // Answers the oldest request that begins with this text, when it has come.
    bool answer(const QString& start, int status, const QByteArray& body, const QByteArray& type = "application/json")
    {
        if (!QTest::qWaitFor([&] { return waiting(start) > 0; }, 5000)) return false;
        const auto it = std::find_if(requests_.begin(), requests_.end(),
            [&](const Request& r) { return r.line.startsWith(start); });
        QTcpSocket* socket = it->socket;
        requests_.erase(it);
        socket->write("HTTP/1.1 " + QByteArray::number(status) + " Status\r\nContent-Type: " + type
            + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        return socket->flush();
    }
    bool answer(const QString& start, int status, const QJsonObject& body)
    {
        return answer(start, status, QJsonDocument(body).toJson(QJsonDocument::Compact));
    }
    [[nodiscard]] QString firstLine(const QString& start) const
    {
        for (const Request& r : requests_)
            if (r.line.startsWith(start)) return r.line;
        return {};
    }

private:
    void take(QTcpSocket* socket, QByteArray& received)
    {
        const qsizetype headEnd = received.indexOf("\r\n\r\n");
        if (headEnd < 0) return;
        qsizetype length = 0;
        for (const QByteArray& header : received.left(headEnd).split('\n'))
            if (header.toLower().startsWith("content-length:")) length = header.mid(15).trimmed().toLongLong();
        if (received.size() < headEnd + 4 + length) return;
        const QList<QByteArray> words = received.left(received.indexOf("\r\n")).split(' ');
        requests_.append({QString::fromUtf8(words.value(0) + ' ' + words.value(1)), socket});
        received.remove(0, headEnd + 4 + length);
    }

    QTcpServer server_;
    QList<Request> requests_;
};

const QString kSnapshot = QStringLiteral("GET /v1/snapshot");
const QString kUpdates = QStringLiteral("GET /v1/updates");
const QString kMessage = QStringLiteral("POST /v1/messages");
const QByteArray kLoginPage = "<html><body>Please log in to this network.</body></html>";

QJsonObject report(const QString& station, const QString& observation)
{
    return {{"type", "report"}, {"station_id", station}, {"observation_id", observation}, {"capture_utc", utc()},
        {"latitude_deg", 10.0}, {"longitude_deg", -10.0}, {"position_error_km", 8.0}, {"peak_sigma", 9.0},
        {"site_group", station}, {"nickname", station}};
}

QJsonObject snapshot(int cursor, const QJsonArray& roster = {}, const QJsonArray& events = {}, const QJsonArray& notices = {})
{
    return {{"cursor", cursor}, {"group", QJsonObject{{"group_id", "g1"}, {"name", "Night"}, {"closed", false}}},
        {"roster", roster}, {"events", events}, {"active_notices", notices}};
}

QJsonObject update(int cursor, const QString& station, const QString& event, const QJsonObject& message)
{
    return {{"cursor", cursor}, {"station_id", station}, {"nickname", station}, {"site_group", station},
        {"event_id", event}, {"server_utc", utc()}, {"message", message}};
}

QJsonObject updates(const QJsonArray& list, int next)
{
    return {{"updates", list}, {"next_cursor", next}};
}

} // namespace

class CollabClientTests : public QObject
{
    Q_OBJECT
private slots:
    void anOlderSnapshotHidesNothing();
    void aRefreshWhileReconnectingDoesNotEndTheUpdates();
    void aNewerSnapshotDoesNotSwallowTheReport();
    void aWebPageInsteadOfAnAnswerLosesNothing();
    void aMessageThatIsTooLateFindsAClosedGroup_data();
    void aMessageThatIsTooLateFindsAClosedGroup();
    void aLostAnswerToAPartnerIsSentAgain();
    void whatIsReadyWithoutAConnectionIsKept_data();
    void whatIsReadyWithoutAConnectionIsKept();
    void partnersMessagesMissedWithoutAConnectionAreHandled();
    void afterALongInterruptionTheSnapshotIsEnough();
    void onlyCurrentNoticesAreShown();
    void aSlowApprovalJoinsOnce();

private:
    // A station that is in the group and waits for updates.
    bool connectTo(HeldServer& server, CollabClient& client, const QJsonObject& first = snapshot(5))
    {
        client.connectStation(server.url(), QStringLiteral("S1"), QStringLiteral("token"), CollabRole::Recover);
        return server.answer(kSnapshot, 200, first) && QTest::qWaitFor([&] { return client.isLive(); }, 3000)
            && QTest::qWaitFor([&] { return server.waiting(kUpdates) == 1; }, 3000);
    }
};

// The list of stations is loaded again when somebody joins. A flash that
// arrives before that answer must stay.
void CollabClientTests::anOlderSnapshotHidesNothing()
{
    HeldServer server;
    CollabClient client;
    QVERIFY(connectTo(server, client));
    QSignalSpy reports(&client, &CollabClient::remoteReportReceived);
    const QJsonArray newRoster{QJsonObject{{"station_id", "S2"}, {"nickname", "Partner"}}};

    QVERIFY(server.answer(kUpdates, 200, updates({update(6, "S2", {}, {{"type", "member_joined"}, {"nickname", "Partner"}})}, 6)));
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kSnapshot), 1, 3000);
    QVERIFY(server.answer(kUpdates, 200, updates({update(7, "S2", "1001", report("S2", "a"))}, 7)));
    QTRY_COMPARE_WITH_TIMEOUT(client.snapshot().events.size(), 1, 3000);
    QVERIFY(server.answer(kSnapshot, 200, snapshot(6, newRoster)));

    // The older answer changes nothing, and a new one is asked for.
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kSnapshot), 1, 3000);
    QCOMPARE(client.snapshot().events.size(), 1);
    const QJsonArray events{QJsonObject{{"event_id", "1001"}, {"reports", QJsonArray{report("S2", "a")}}}};
    QVERIFY(server.answer(kSnapshot, 200, snapshot(7, newRoster, events)));
    QTRY_COMPARE_WITH_TIMEOUT(client.snapshot().roster.size(), 1, 3000);
    QCOMPARE(client.snapshot().events.size(), 1);
    QCOMPARE(reports.count(), 1);
}

// A refresh was under way when the connection was lost, and is answered before
// the next try. The updates must still come back.
void CollabClientTests::aRefreshWhileReconnectingDoesNotEndTheUpdates()
{
    HeldServer server;
    CollabClient client;
    QVERIFY(connectTo(server, client));
    QSignalSpy reports(&client, &CollabClient::remoteReportReceived);
    bool refreshed = false;
    client.refreshSnapshot([&refreshed] { refreshed = true; });
    QVERIFY(QTest::qWaitFor([&] { return server.waiting(kSnapshot) == 1 && server.waiting(kUpdates) == 1; }, 3000));
    QVERIFY(server.answer(kUpdates, 502, QJsonObject{{"error", "bad gateway"}}));
    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(), CollabConnectionState::Reconnecting, 3000);
    QVERIFY(server.answer(kSnapshot, 200, snapshot(5)));
    QTRY_VERIFY_WITH_TIMEOUT(refreshed, 3000);
    QCOMPARE(client.connectionState(), CollabConnectionState::Reconnecting);
    // The next try, which starts the updates again.
    QVERIFY(server.answer(kSnapshot, 200, snapshot(5)));
    QVERIFY(server.answer(kUpdates, 200, updates({update(6, "S3", "1001", report("S3", "b"))}, 6)));
    QTRY_COMPARE_WITH_TIMEOUT(reports.count(), 1, 3000);
    QCOMPARE(client.connectionState(), CollabConnectionState::Live);
}

// The other order: the new list already contains a flash whose own update is
// still on its way. It is announced once, not never and not twice.
void CollabClientTests::aNewerSnapshotDoesNotSwallowTheReport()
{
    HeldServer server;
    CollabClient client;
    const QJsonArray before{QJsonObject{{"event_id", "1001"}, {"reports", QJsonArray{report("S2", "a")}}}};
    QVERIFY(connectTo(server, client, snapshot(5, {}, before)));
    QSignalSpy reports(&client, &CollabClient::remoteReportReceived);
    QSignalSpy changed(&client, &CollabClient::eventUpdated);
    bool loaded = false;
    client.refreshSnapshot([&loaded] { loaded = true; });
    const QJsonArray after{QJsonObject{{"event_id", "1001"},
        {"reports", QJsonArray{report("S2", "a"), report("S3", "b")}}}};
    QVERIFY(server.answer(kSnapshot, 200, snapshot(6, {}, after)));
    QTRY_VERIFY_WITH_TIMEOUT(loaded, 3000);
    QCOMPARE(client.snapshot().events.first().reports.size(), 2);

    // An empty answer that was already under way does not skip it either.
    QVERIFY(server.answer(kUpdates, 200, updates({}, 5)));
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kUpdates), 1, 3000);
    QVERIFY2(server.firstLine(kUpdates).endsWith("after=5"), qPrintable(server.firstLine(kUpdates)));
    const QJsonObject second = update(6, "S3", "1001", report("S3", "b"));
    QVERIFY(server.answer(kUpdates, 200, updates({second}, 6)));
    QTRY_COMPARE_WITH_TIMEOUT(reports.count(), 1, 3000);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().at(1).toBool(), true); // Now two sites.
    QVERIFY(server.answer(kUpdates, 200, updates({second}, 6)));
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kUpdates), 1, 3000);
    QCOMPARE(reports.count(), 1);
    QCOMPARE(client.snapshot().events.first().reports.size(), 2);
}

void CollabClientTests::aWebPageInsteadOfAnAnswerLosesNothing()
{
    HeldServer server;
    CollabClient client;
    const QJsonArray events{QJsonObject{{"event_id", "1001"}, {"reports", QJsonArray{report("S2", "a")}}}};
    QVERIFY(connectTo(server, client, snapshot(5, {}, events)));

    client.refreshSnapshot([] {});
    QVERIFY(server.answer(kSnapshot, 200, kLoginPage, "text/html"));
    QTest::qWait(100);
    QCOMPARE(client.snapshot().events.size(), 1);
    QCOMPARE(client.groupId(), QStringLiteral("g1"));

    // A report is not taken as received; it is sent again.
    QSignalSpy received(&client, &CollabClient::localReportAcknowledged);
    CollabReport own;
    own.observationId = QStringLiteral("own-1");
    own.captureUtc = utc();
    client.postReport(own);
    QVERIFY(server.answer(kMessage, 200, kLoginPage, "text/html"));
    QTest::qWait(100);
    QCOMPARE(received.count(), 0);
    QCOMPARE(client.localReportsSent(), 0);
    QCOMPARE(client.unsentMessages(), 1);
    QVERIFY(server.answer(kMessage, 200, QJsonObject{{"ok", true}, {"observation_id", "own-1"}, {"event_id", "1002"}}));
    QTRY_COMPARE_WITH_TIMEOUT(received.count(), 1, 3000);
    QCOMPARE(client.unsentMessages(), 0);

    // The connection is made again, and the events are still there.
    QVERIFY(server.answer(kUpdates, 200, kLoginPage, "text/html"));
    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(), CollabConnectionState::Reconnecting, 3000);
    QCOMPARE(client.snapshot().events.size(), 1);
    QVERIFY(server.answer(kSnapshot, 200, snapshot(5, {}, events)));
    QTRY_VERIFY_WITH_TIMEOUT(client.isLive(), 3000);
}

void CollabClientTests::aMessageThatIsTooLateFindsAClosedGroup_data()
{
    QTest::addColumn<QString>("error");
    QTest::addColumn<CollabConnectionState>("state");
    QTest::newRow("closed") << QStringLiteral("group_closed") << CollabConnectionState::Closed;
    QTest::newRow("removed") << QStringLiteral("forbidden") << CollabConnectionState::Revoked;
}

void CollabClientTests::aMessageThatIsTooLateFindsAClosedGroup()
{
    QFETCH(QString, error);
    QFETCH(CollabConnectionState, state);
    HeldServer server;
    CollabClient client;
    QVERIFY(connectTo(server, client));
    QSignalSpy states(&client, &CollabClient::connectionStateChanged);
    client.postNoticeCancel(QStringLiteral("n-1"));
    QVERIFY(server.answer(kMessage, 403, QJsonObject{{"error", error}}));
    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(), state, 3000);
    if (state != CollabConnectionState::Closed) return;
    // The updates sent before the end still arrive, and the end is told once.
    QVERIFY(server.answer(kUpdates, 200, updates({update(6, "S2", "1001", report("S2", "a")),
        update(7, "server", {}, {{"type", "group_closed"}})}, 7)));
    QTRY_COMPARE_WITH_TIMEOUT(client.snapshot().events.size(), 1, 3000);
    QCOMPARE(states.count(), 1);
}

// Feature-98: a check's result is tried again like a report. A notice is not,
// because it is of use only at once.
void CollabClientTests::aLostAnswerToAPartnerIsSentAgain()
{
    HeldServer server;
    CollabClient client;
    QVERIFY(connectTo(server, client));
    QSignalSpy accepted(&client, &CollabClient::localMessageAccepted);
    QSignalSpy notSent(&client, &CollabClient::localMessageNotSent);
    CollabCheck check;
    check.eventId = QStringLiteral("1001");
    check.result = QStringLiteral("checked_negative");
    client.postCheck(check);
    QVERIFY(server.answer(kMessage, 500, QJsonObject{{"error", "busy"}}));
    QVERIFY(server.answer(kMessage, 200, QJsonObject{{"ok", true}}));
    QTRY_COMPARE_WITH_TIMEOUT(accepted.count(), 1, 3000);
    QCOMPARE(client.localChecksSent(), 1);
    QCOMPARE(notSent.count(), 0);

    // What the server refuses is not tried again, and is told with the message.
    client.postCheck(check);
    QVERIFY(server.answer(kMessage, 409, QJsonObject{{"error", "too_late"}}));
    QTRY_COMPARE_WITH_TIMEOUT(notSent.count(), 1, 3000);
    QCOMPARE(notSent[0][0].toString(), QStringLiteral("check"));
    QCOMPARE(notSent[0][1].toJsonObject()["event_id"].toString(), QStringLiteral("1001"));

    client.postNotice(QStringLiteral("own"), utc(), 33.0, 50.0);
    QVERIFY(server.answer(kMessage, 500, QJsonObject{{"error", "busy"}}));
    QTRY_COMPARE_WITH_TIMEOUT(notSent.count(), 2, 3000);
    QCOMPARE(client.unsentMessages(), 0);
    client.postNotice(QStringLiteral("old"), utc(-20000), 33.0, 50.0);
    QCOMPARE(notSent.count(), 3);
    QCOMPARE(notSent[2][1].toJsonObject()["observation_id"].toString(), QStringLiteral("old"));
}

void CollabClientTests::whatIsReadyWithoutAConnectionIsKept_data()
{
    QTest::addColumn<QString>("then");
    for (const char* then : {"the connection returns", "the group has closed", "the station was removed", "the watch ends first"})
        QTest::newRow(then) << QString::fromLatin1(then);
}

// Feature-98: a report or a check's result that becomes ready while the
// connection is lost is sent once when it is back, or told as not sent.
void CollabClientTests::whatIsReadyWithoutAConnectionIsKept()
{
    QFETCH(QString, then);
    HeldServer server;
    CollabClient client;
    QVERIFY(connectTo(server, client));
    QSignalSpy accepted(&client, &CollabClient::localMessageAccepted);
    QSignalSpy kept(&client, &CollabClient::localMessageKept);
    QSignalSpy notSent(&client, &CollabClient::localMessageNotSent);
    CollabReport own;
    own.captureUtc = utc();
    own.observationId = QStringLiteral("on-its-way");
    client.postReport(own);
    QVERIFY(QTest::qWaitFor([&] { return server.waiting(kMessage) == 1; }, 3000));
    QVERIFY(server.answer(kUpdates, 500, QJsonObject{{"error", "gone"}}));
    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(), CollabConnectionState::Reconnecting, 3000);

    own.observationId = QStringLiteral("own-1");
    client.postReport(own);
    CollabCheck check;
    check.eventId = QStringLiteral("1001");
    check.result = QStringLiteral("checked_negative");
    client.postCheck(check);
    QCOMPARE(kept.count(), 2);
    // The one on its way fails too, and is kept instead of being tried in vain.
    QVERIFY(server.answer(kMessage, 502, QJsonObject{{"error", "bad gateway"}}));
    QTRY_COMPARE_WITH_TIMEOUT(kept.count(), 3, 3000);
    QCOMPARE(server.waiting(kMessage), 0);
    QCOMPARE(client.unsentMessages(), 3);

    if (then == "the connection returns")
    {
        QVERIFY(server.answer(kSnapshot, 200, snapshot(5)));
        for (int message = 0; message < 3; ++message) QVERIFY(server.answer(kMessage, 200, QJsonObject{{"ok", true}, {"event_id", "1001"}}));
        QTRY_COMPARE_WITH_TIMEOUT(accepted.count(), 3, 3000);
        QCOMPARE(client.localReportsSent(), 2);
        QCOMPARE(client.localChecksSent(), 1);
        QCOMPARE(notSent.count(), 0);
        QTest::qWait(200);
        QCOMPARE(server.waiting(kMessage), 0);
    }
    else
    {
        QString reason = QStringLiteral("the group is closed");
        if (then == "the group has closed")
        {
            QJsonObject ended = snapshot(6);
            ended["group"] = QJsonObject{{"group_id", "g1"}, {"name", "Night"}, {"closed", true}};
            QVERIFY(server.answer(kSnapshot, 200, ended));
        }
        else if (then == "the station was removed")
        {
            QVERIFY(server.answer(kSnapshot, 403, QJsonObject{{"error", "forbidden"}}));
            reason = QStringLiteral("the host removed this station from the group");
        }
        else client.giveUpKeptMessages(reason = QStringLiteral("too late"));
        QTRY_COMPARE_WITH_TIMEOUT(notSent.count(), 3, 3000);
        for (const auto& message : notSent) QCOMPARE(message[2].toString(), reason);
        QCOMPARE(accepted.count(), 0);
        // What becomes ready after the end is not kept either.
        if (then != "the watch ends first")
        {
            client.postReport(own);
            QCOMPARE(notSent.count(), 4);
            QCOMPARE(kept.count(), 3);
        }
    }
    QCOMPARE(client.unsentMessages(), 0);
}

// The snapshot shows what was missed, and the updates after it start the checks.
void CollabClientTests::partnersMessagesMissedWithoutAConnectionAreHandled()
{
    HeldServer server;
    CollabClient client;
    const QJsonArray before{QJsonObject{{"event_id", "1001"}, {"reports", QJsonArray{report("S2", "a")}}}};
    QVERIFY(connectTo(server, client, snapshot(5, {}, before)));
    QSignalSpy notices(&client, &CollabClient::remoteNoticeReceived);
    QSignalSpy cancelled(&client, &CollabClient::remoteNoticeCancelled);
    QSignalSpy reports(&client, &CollabClient::remoteReportReceived);

    QVERIFY(server.answer(kUpdates, 502, QByteArray("no connection")));
    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(), CollabConnectionState::Reconnecting, 3000);
    const QJsonArray after{before.first(), QJsonObject{{"event_id", "1002"}, {"reports", QJsonArray{report("S2", "b")}}},
        QJsonObject{{"event_id", "1003"}, {"reports", QJsonArray{report("S1", "own")}}}};
    const QJsonObject waiting{{"type", "notice"}, {"station_id", "S3"}, {"observation_id", "c"}, {"capture_utc", utc()}, {"expires_utc", utc(60000)}};
    QVERIFY(server.answer(kSnapshot, 200, snapshot(11, {}, after, {waiting})));
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kUpdates), 1, 3000);
    QVERIFY2(server.firstLine(kUpdates).endsWith("after=5"), qPrintable(server.firstLine(kUpdates)));
    QCOMPARE(client.snapshot().events.size(), 3); // Shown at once.

    const auto notice = [](const QString& id) {
        return QJsonObject{{"type", "notice"}, {"observation_id", id}, {"capture_utc", utc()}, {"expires_utc", utc(60000)}};
    };
    const QJsonArray missed{update(6, "S2", {}, notice("b")), update(7, "S2", "1002", report("S2", "b")),
        update(8, "S1", "1003", report("S1", "own")), update(9, "S3", {}, notice("false")),
        update(10, "S3", {}, {{"type", "notice_cancel"}, {"observation_id", "false"}, {"reason", "not_on_moon"}}),
        update(11, "S3", {}, notice("c"))};
    QVERIFY(server.answer(kUpdates, 200, updates(missed, 11)));
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kUpdates), 1, 3000);
    QVERIFY2(server.firstLine(kUpdates).endsWith("after=11"), qPrintable(server.firstLine(kUpdates)));
    QCOMPARE(notices.count(), 3);
    QCOMPARE(cancelled.count(), 1);
    QCOMPARE(reports.count(), 1); // Not the one from before, and not the own one.
    QCOMPARE(reports.first().first().toString(), QStringLiteral("1002"));
    // The same picture as before: nothing twice, and no notice that is over.
    QCOMPARE(client.snapshot().events.size(), 3);
    QCOMPARE(client.snapshot().events.at(1).reports.size(), 1);
    QCOMPARE(client.snapshot().activeNotices.size(), 1);
    QCOMPARE(client.snapshot().activeNotices.first().observationId, QStringLiteral("c"));

    // A second interruption does not bring them again.
    QVERIFY(server.answer(kUpdates, 502, QByteArray("no connection")));
    QVERIFY(server.answer(kSnapshot, 200, snapshot(11, {}, after, {waiting})));
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kUpdates), 1, 3000);
    QVERIFY2(server.firstLine(kUpdates).endsWith("after=11"), qPrintable(server.firstLine(kUpdates)));
    QCOMPARE(reports.count(), 1);
}

// The server keeps a limited number of updates. When the missed ones are gone,
// the station goes on from the snapshot.
void CollabClientTests::afterALongInterruptionTheSnapshotIsEnough()
{
    HeldServer server;
    CollabClient client;
    QVERIFY(connectTo(server, client));
    QSignalSpy reports(&client, &CollabClient::remoteReportReceived);
    QVERIFY(server.answer(kUpdates, 502, QByteArray("no connection")));
    const QJsonArray events{QJsonObject{{"event_id", "1001"}, {"reports", QJsonArray{report("S2", "a")}}}};
    QVERIFY(server.answer(kSnapshot, 200, snapshot(900, {}, events)));
    QVERIFY(server.answer(kUpdates, 410, QJsonObject{{"error", "cursor_expired"}}));
    QVERIFY(server.answer(kSnapshot, 200, snapshot(901, {}, events)));
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(kUpdates), 1, 3000);
    QVERIFY2(server.firstLine(kUpdates).endsWith("after=901"), qPrintable(server.firstLine(kUpdates)));
    QVERIFY(client.isLive());
    QCOMPARE(client.snapshot().events.size(), 1);
    QCOMPARE(reports.count(), 0);
}

void CollabClientTests::onlyCurrentNoticesAreShown()
{
    HeldServer server;
    CollabClient client;
    const auto notice = [](const QString& id, qint64 ms) {
        return QJsonObject{{"station_id", "S2"}, {"observation_id", id}, {"capture_utc", utc()}, {"expires_utc", utc(ms)}};
    };
    QVERIFY(connectTo(server, client, snapshot(5, {}, {}, {notice("soon", 500), notice("later", 60000)})));
    QCOMPARE(client.snapshot().activeNotices.size(), 2);
    QTRY_COMPARE_WITH_TIMEOUT(client.snapshot().activeNotices.size(), 1, 5000);
    QCOMPARE(client.snapshot().activeNotices.first().observationId, QStringLiteral("later"));

    client.postNotice(QStringLiteral("own"), utc(), 33.0, 50.0);
    QVERIFY(server.answer(kMessage, 200, QJsonObject{{"ok", true}}));
    QTRY_COMPARE_WITH_TIMEOUT(client.localNoticesSent(), 1, 3000);
    client.disconnectSession();
    QCOMPARE(client.localNoticesSent(), 0);
    QVERIFY(client.snapshot().activeNotices.isEmpty());
}

void CollabClientTests::aSlowApprovalJoinsOnce()
{
    HeldServer server;
    CollabClient client;
    QSignalSpy approved(&client, &CollabClient::joinApproved);
    client.requestJoin(server.url(), QStringLiteral("inv"), QStringLiteral("Me"), QStringLiteral("athens"), CollabRole::Compare, 200);
    QVERIFY(server.answer(QStringLiteral("POST /v1/joins"), 200,
        QJsonObject{{"join_id", "j1"}, {"verification_code", "ABC-123"}, {"pending_token", "p1"}, {"status", "pending"}}));
    const QString poll = QStringLiteral("GET /v1/join");
    QTRY_COMPARE_WITH_TIMEOUT(server.waiting(poll), 1, 3000);
    QTest::qWait(2300); // Two more turns of the timer, while the answer is slow.
    QCOMPARE(server.waiting(poll), 1);
    QVERIFY(server.answer(poll, 200, QJsonObject{{"join_id", "j1"}, {"status", "approved"}, {"group_id", "g1"},
        {"station_id", "S1"}, {"station_token", "t1"}, {"role", "compare"}}));
    QVERIFY(server.answer(kSnapshot, 200, snapshot(1)));
    QTRY_VERIFY_WITH_TIMEOUT(client.isLive(), 3000);
    QCOMPARE(approved.count(), 1);
}

QTEST_GUILESS_MAIN(CollabClientTests)
#include "collab_client_tests.moc"
