#include "remote/phone_link.h"
#include "collab/collab_client.h"
#include "collab/collab_process.h"
#include "collab/collab_types.h"
#include "recording/collab_hold_store.h"
#include "recording/collab_recovery_checker.h"
#include "recording/nightly_report.h"
#include "ui/collab_dialog.h"
#include "ui/collab_moon_map.h"

#include <QtCore/QSettings>
#include <QtCore/QUuid>
#include <QtCore/QPointer>
#include <QtCore/QElapsedTimer>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTemporaryDir>
#include <QtGui/QPixmap>
#include <QtTest/QSignalSpy>
#include <QtTest/QtTest>
#include <QtNetwork/QTcpServer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableWidget>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <random>
#include <thread>

// Feature-93 tests covering JSON codecs, event confirmation tiers (Rule 4
// self-check exclusion), real SeleneWatchServer.exe + CollabClient host/client
// handshake & revocation, and live SeleneWatchTestNode.exe + CollabDialog +
// CollabMoonMapWidget rendering across all three UI themes.
class CollabTests : public QObject
{
    Q_OBJECT

private slots:
    void jsonCodecsAndEventTiers();
    void aCheckSaysWhatWasSearchedAndFound();
    void liveServerHostAndClientWorkflow();
    void liveTestFleetAndDialogMoonMap();
    void immediateFlashReportConfirmsWithoutNotice();
    void hostAndClientLoggingAndReportGeneration();
    void diskHoldAndRecoveryCheckPipeline();
    void theHostChoosesAnAddressOfThisPc();
    void aSlowClickOnApproveCounts();
    void waitingTestNodesStopAtOnce();
    void theMoonMapDoesNotWaitForASolve();
    void captureGuiGallery();
};

#ifdef SELENEWATCH_SERVER_EXE
namespace {

bool says(const CollabDialog& dialog, const QString& text)
{
    const auto labels = dialog.findChildren<QLabel*>();
    return std::any_of(labels.begin(), labels.end(), [&](const QLabel* label) { return label->text().contains(text); });
}

QPushButton* visibleButton(const QWidget& parent, const QString& text)
{
    for (auto* button : parent.findChildren<QPushButton*>())
        if (button->text() == text && button->isVisible()) return button;
    return nullptr;
}

} // namespace
#endif

void CollabTests::jsonCodecsAndEventTiers()
{
    // Verify golden conformance vectors file is readable and well-formed.
    const QString vecPath = QStringLiteral(SELENEWATCH_SOURCE_DIR)
        + QStringLiteral("/server/testdata/vectors/v1_conformance.json");
    QFile f(vecPath);
    QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(vecPath));
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    QVERIFY(doc.isObject());
    QVERIFY(doc.object().value(QStringLiteral("vectors")).toArray().size() >= 7);

    // Great-circle distance on Moon (1 degree at equator = pi/180 * 1737.4 ~= 30.323 km).
    const double d = lunarGreatCircleKm(0.0, 0.0, 0.0, 1.0);
    QVERIFY2(std::abs(d - 30.323) < 0.05, qPrintable(QString::number(d)));

    // Single-site event.
    CollabEvent ev;
    ev.eventId = QStringLiteral("1001");
    CollabReport r1;
    r1.stationId = QStringLiteral("st-1");
    r1.nickname = QStringLiteral("Athens-1");
    r1.siteGroup = QStringLiteral("athens");
    r1.latitudeDeg = 12.0;
    r1.longitudeDeg = -18.0;
    r1.positionErrorKm = 8.0;
    r1.peakSigma = 10.5;
    ev.reports.append(r1);
    QCOMPARE(ev.tier(), CollabEventTier::SingleSite);
    QCOMPARE(ev.tierLabel(), QStringLiteral("Single-site"));

    // The label says when another station looked in vain, but not when it could not tell.
    CollabEvent looked = ev;
    CollabCheck partner;
    partner.stationId = QStringLiteral("st-2");
    partner.siteGroup = QStringLiteral("patras");
    partner.result = QStringLiteral("inconclusive");
    looked.checks.insert(partner.stationId, partner);
    QCOMPARE(looked.tierLabel(), QStringLiteral("Single-site"));
    partner.result = QStringLiteral("checked_negative");
    looked.checks.insert(partner.stationId, partner);
    QCOMPARE(looked.tierLabel(), QStringLiteral("Checked negative"));

    // Self-check from the reporting station must NOT count toward effective checks (Rule 4).
    CollabCheck selfChk;
    selfChk.stationId = QStringLiteral("st-1");
    selfChk.siteGroup = QStringLiteral("athens");
    selfChk.result = QStringLiteral("supporting_signal");
    ev.checks.insert(selfChk.stationId, selfChk);
    QCOMPARE(ev.effectivePositiveChecks(), 0);
    QCOMPARE(ev.tier(), CollabEventTier::SingleSite);

    // Other-site supporting_signal check upgrades tier to RecoveredSupport.
    CollabCheck recChk;
    recChk.stationId = QStringLiteral("st-2");
    recChk.siteGroup = QStringLiteral("patras");
    recChk.result = QStringLiteral("supporting_signal");
    recChk.peakSigma = 4.6;
    ev.checks.insert(recChk.stationId, recChk);
    QCOMPARE(ev.effectivePositiveChecks(), 1);
    QCOMPARE(ev.tier(), CollabEventTier::RecoveredSupport);

    // Co-located second report (same site_group, no other-site checks) -> CoLocatedOnly.
    CollabEvent coloc;
    coloc.eventId = QStringLiteral("1002");
    coloc.reports.append(r1);
    CollabReport rSame = r1;
    rSame.stationId = QStringLiteral("st-1b");
    rSame.nickname = QStringLiteral("Athens-2");
    coloc.reports.append(rSame);
    QCOMPARE(coloc.tier(), CollabEventTier::CoLocatedOnly);

    // Distinct second reporting site -> ConfirmedMultiSite.
    CollabReport r2 = r1;
    r2.stationId = QStringLiteral("st-3");
    r2.nickname = QStringLiteral("Crete-1");
    r2.siteGroup = QStringLiteral("crete");
    coloc.reports.append(r2);
    QCOMPARE(coloc.tier(), CollabEventTier::ConfirmedMultiSite);
    QCOMPARE(coloc.distinctReportingSites().size(), 2);
}

void CollabTests::aCheckSaysWhatWasSearchedAndFound()
{
    CollabCheck sent;
    sent.eventId = QStringLiteral("1001");
    sent.result = QStringLiteral("checked_negative");
    sent.checkedStartUtc = QStringLiteral("2026-12-23T18:00:00.000Z");
    sent.checkedEndUtc = QStringLiteral("2026-12-23T18:00:02.000Z");
    sent.searchRadiusKm = 12.0;
    sent.validFrames = 60;
    sent.droppedFrames = 3;
    sent.trialsTested = 480;
    sent.exposureMs = 33.0;
    sent.apertureMm = 200;
    sent.limitSigma = 4.3;
    sent.peakSigma = 0.0; // Measured, and nothing stood out.
    sent.controlMaxSigma = 0.0;
    const CollabCheck got = parseCollabCheck(QStringLiteral("st-2"), buildCollabCheckJson(sent));
    QCOMPARE(got.peakSigma, std::optional(0.0));
    QCOMPARE(got.controlMaxSigma, std::optional(0.0));
    QVERIFY(!got.offsetKm);
    QCOMPARE(got.checkedStartUtc, sent.checkedStartUtc);
    QCOMPARE(got.timeUtc(), sent.checkedEndUtc);
    QCOMPARE(got.trialsTested, 480);
    QCOMPARE(got.exposureMs, 33.0);
    QCOMPARE(checkMeasurementText(got), QStringLiteral("nothing above the noise (limit 4.3σ)"));
    QCOMPARE(checkSearchText(got), QStringLiteral("2.0 s, 60 frames, 3 dropped, 12.0 km around the reported place"));

    CollabCheck unable;
    unable.eventId = QStringLiteral("1001");
    unable.result = QStringLiteral("unable_to_check");
    unable.reason = QStringLiteral("insufficient_frames");
    const QJsonObject json = buildCollabCheckJson(unable);
    for (const char* key : {"checked_start_utc", "checked_end_utc", "peak_sigma", "offset_km", "search_radius_km"})
        QVERIFY2(!json.contains(QLatin1String(key)), key);
    const CollabCheck gotUnable = parseCollabCheck(QStringLiteral("st-2"), json);
    QCOMPARE(gotUnable.reason, unable.reason);
    QCOMPARE(checkMeasurementText(gotUnable), QStringLiteral("not measured"));
    QVERIFY(checkSearchText(gotUnable).isEmpty());
}

void CollabTests::liveServerHostAndClientWorkflow()
{
#ifndef SELENEWATCH_SERVER_EXE
    QSKIP("Go toolchain not configured; SeleneWatchServer.exe not built");
#else
    CollabServerProcess server;
    server.setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    QSignalSpy serverStarted(&server, &CollabServerProcess::started);
    QVERIFY(server.start(QStringLiteral("127.0.0.1:0"), QStringLiteral(":memory:"), 5));
    QTRY_VERIFY_WITH_TIMEOUT(serverStarted.count() == 1, 8000);
    const QString url = server.localUrl();
    QVERIFY(url.startsWith(QStringLiteral("http://127.0.0.1:")));

    // Host creates group.
    CollabClient host;
    QSignalSpy groupCreated(&host, &CollabClient::groupCreated);
    const QString closes = QDateTime::currentDateTimeUtc().addSecs(3600).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ"));
    host.createGroup(url, QStringLiteral("Automated Test Watch"), closes);
    QTRY_VERIFY_WITH_TIMEOUT(groupCreated.count() == 1 && host.isLive(), 5000);

    // Host generates two single-use invites.
    QString inv1, inv2;
    host.createInvite(30, QStringLiteral("alpha"), [&](bool ok, const CollabInviteResult& inv, const QString&) {
        if (ok) inv1 = inv.inviteCode;
    });
    host.createInvite(30, QStringLiteral("beta"), [&](bool ok, const CollabInviteResult& inv, const QString&) {
        if (ok) inv2 = inv.inviteCode;
    });
    QTRY_VERIFY_WITH_TIMEOUT(!inv1.isEmpty() && !inv2.isEmpty(), 5000);

    // Two stations request join.
    CollabClient alpha, beta;
    alpha.requestJoin(url, inv1, QStringLiteral("Alpha"), QStringLiteral("athens"), CollabRole::Compare, 200);
    beta.requestJoin(url, inv2, QStringLiteral("Beta"), QStringLiteral("patras"), CollabRole::Recover, 250);
    QTRY_VERIFY_WITH_TIMEOUT(
        alpha.connectionState() == CollabConnectionState::WaitingApproval
        && beta.connectionState() == CollabConnectionState::WaitingApproval, 5000);
    QVERIFY(!alpha.verificationCode().isEmpty());
    QVERIFY(!beta.verificationCode().isEmpty());

    // Host sees both pending joins and approves them.
    host.refreshPendingJoins();
    QTRY_VERIFY_WITH_TIMEOUT(host.pendingJoins().size() == 2, 5000);
    const auto joins = host.pendingJoins();
    for (const auto& j : joins)
        host.approveJoin(j.joinId, true);

    QTRY_VERIFY_WITH_TIMEOUT(alpha.isLive() && beta.isLive(), 6000);

    // Alpha posts early notice -> Beta receives remoteNoticeReceived.
    QSignalSpy betaNotice(&beta, &CollabClient::remoteNoticeReceived);
    const QString capUtc = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    alpha.postNotice(QStringLiteral("obs-alpha-1"), capUtc, 33.0, 50.0, 120);
    QTRY_VERIFY_WITH_TIMEOUT(betaNotice.count() >= 1, 5000);

    // Alpha and Beta both post solved reports for the same flash -> ConfirmedMultiSite!
    CollabReport repA;
    repA.observationId = QStringLiteral("obs-alpha-1");
    repA.captureUtc = capUtc;
    repA.latitudeDeg = 14.2;
    repA.longitudeDeg = -21.5;
    repA.positionErrorKm = 8.0;
    repA.peakSigma = 11.2;
    alpha.postReport(repA);

    CollabReport repB = repA;
    repB.observationId = QStringLiteral("obs-beta-1");
    repB.latitudeDeg = 14.3;
    repB.longitudeDeg = -21.4;
    repB.peakSigma = 12.1;
    beta.postReport(repB);

    QTRY_VERIFY_WITH_TIMEOUT(
        host.snapshot().events.size() == 1
        && host.snapshot().events.first().tier() == CollabEventTier::ConfirmedMultiSite, 6000);
    QTRY_VERIFY_WITH_TIMEOUT(
        alpha.snapshot().events.size() == 1
        && alpha.snapshot().events.first().tier() == CollabEventTier::ConfirmedMultiSite, 6000);
    QTRY_VERIFY_WITH_TIMEOUT(
        beta.snapshot().events.size() == 1
        && beta.snapshot().events.first().tier() == CollabEventTier::ConfirmedMultiSite, 6000);

    // Alpha posts a separate single-site flash; Beta submits a checked_negative recovery check -> verify wire field "result".
    CollabReport repSolo;
    repSolo.observationId = QStringLiteral("obs-alpha-solo");
    repSolo.captureUtc = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    repSolo.latitudeDeg = -32.0;
    repSolo.longitudeDeg = 28.0;
    repSolo.positionErrorKm = 8.0;
    repSolo.peakSigma = 9.4;
    alpha.postReport(repSolo);
    QTRY_VERIFY_WITH_TIMEOUT(beta.snapshot().events.size() == 2, 5000);
    const QString soloEvId = beta.snapshot().events.last().eventId;
    CollabCheck negChk;
    negChk.eventId = soloEvId;
    negChk.result = QStringLiteral("checked_negative");
    negChk.checkedStartUtc = negChk.checkedEndUtc = repSolo.captureUtc;
    negChk.peakSigma = 2.1;
    negChk.limitSigma = 4.3;
    negChk.controlMaxSigma = 2.4;
    beta.postCheck(negChk);
    QTRY_VERIFY_WITH_TIMEOUT(
        host.snapshot().events.size() == 2
        && host.snapshot().events.last().effectiveNegativeChecks() == 1, 5000);

    // Revoking Beta must wake its active long-poll immediately into Revoked state.
    host.revokeMember(beta.stationId());
    QTRY_VERIFY_WITH_TIMEOUT(beta.connectionState() == CollabConnectionState::Revoked, 5000);

    alpha.disconnectSession();
    beta.disconnectSession();
    host.disconnectSession();
    server.stop();
#endif
}

void CollabTests::liveTestFleetAndDialogMoonMap()
{
#if !defined(SELENEWATCH_SERVER_EXE) || !defined(SELENEWATCH_TESTNODE_EXE)
    QSKIP("Go toolchain not configured; server/testnode binaries not built");
#else
    ObservingSite site;
    site.observer = "TestObserver";
    site.site = "Athens-Lab";
    site.apertureMm = 200.0;

    CollabDialog dialog({}, site);
    dialog.serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    dialog.testFleet()->setExecutableOverride(QStringLiteral(SELENEWATCH_TESTNODE_EXE));
    dialog.resize(1120, 720);

    // Start local server + host group through the dialog's components.
    QSignalSpy serverStarted(dialog.serverProcess(), &CollabServerProcess::started);
    QVERIFY(dialog.serverProcess()->start(QStringLiteral("127.0.0.1:0"), QStringLiteral(":memory:"), 5));
    QTRY_VERIFY_WITH_TIMEOUT(serverStarted.count() == 1, 8000);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->isLive(), 6000);

    // Spawn two real local SeleneWatchTestNode.exe instances and approve them.
    const QString url = dialog.serverProcess()->localUrl();
    QString invA, invB;
    dialog.hostClient()->createInvite(30, QStringLiteral("tn-a"), [&](bool ok, const CollabInviteResult& inv, const QString&) {
        if (ok) invA = inv.inviteCode;
    });
    dialog.hostClient()->createInvite(30, QStringLiteral("tn-b"), [&](bool ok, const CollabInviteResult& inv, const QString&) {
        if (ok) invB = inv.inviteCode;
    });
    QTRY_VERIFY_WITH_TIMEOUT(!invA.isEmpty() && !invB.isEmpty(), 5000);

    CollabTestNodeConfig cfgA;
    cfgA.serverUrl = url;
    cfgA.inviteCode = invA;
    cfgA.nickname = QStringLiteral("SimAthens");
    cfgA.siteGroup = QStringLiteral("athens");
    cfgA.role = CollabRole::Compare;
    cfgA.apertureMm = 200;
    cfgA.solveMinMs = 200;
    cfgA.solveMaxMs = 450;
    cfgA.randomRateSec = 0.0;
    QVERIFY(!dialog.testFleet()->spawnNode(cfgA).isEmpty());

    CollabTestNodeConfig cfgB = cfgA;
    cfgB.inviteCode = invB;
    cfgB.nickname = QStringLiteral("SimPatras");
    cfgB.siteGroup = QStringLiteral("patras");
    cfgB.role = CollabRole::Recover;
    QVERIFY(!dialog.testFleet()->spawnNode(cfgB).isEmpty());

    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->pendingJoins().size() == 2, 6000);
    for (const auto& j : dialog.hostClient()->pendingJoins())
        dialog.hostClient()->approveJoin(j.joinId, true);

    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->snapshot().roster.size() == 2, 6000);
    // Allow nodes a brief moment to finish initial snapshot load before firing flash.
    QTest::qWait(400);

    dialog.testFleet()->triggerSkyFlash(15.5, -20.0, 11.5);
    QTRY_VERIFY_WITH_TIMEOUT(
        !dialog.hostClient()->snapshot().events.isEmpty()
        && dialog.hostClient()->snapshot().events.first().tier() == CollabEventTier::ConfirmedMultiSite, 8000);

    // Verify offscreen lunar map rendering across all 3 UI themes.
    const QString qaPng = qEnvironmentVariable("SELENEWATCH_COLLAB_QA_PNG");
    for (UiTheme theme : {UiTheme::Dark, UiTheme::System, UiTheme::NightRed})
    {
        dialog.refreshTheme(theme);
        const QPixmap pm = dialog.moonMap()->grab();
        QVERIFY(!pm.isNull());
        QVERIFY(pm.width() > 200 && pm.height() > 200);
        if (!qaPng.isEmpty() && theme == UiTheme::Dark)
        {
            applyUiTheme(UiTheme::Dark);
            dialog.refreshTheme(UiTheme::Dark);
            dialog.resize(1280, 800);
            dialog.show();
            QTest::qWait(50);
            dialog.grab().save(qaPng);
        }
    }

    dialog.shutdownAll();
    QCOMPARE(dialog.testFleet()->runningCount(), 0);
    QVERIFY(!dialog.serverProcess()->isRunning());
#endif
}

void CollabTests::immediateFlashReportConfirmsWithoutNotice()
{
#if !defined(SELENEWATCH_SERVER_EXE)
    QSKIP("Go toolchain not configured; server binary not built");
#else
    ObservingSite site;
    site.observer = "LocalObserver";
    site.site = "athens";
    site.apertureMm = 200.0;

    CollabDialog dialog({}, site);
    dialog.serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    QSignalSpy serverStarted(dialog.serverProcess(), &CollabServerProcess::started);
    QVERIFY(dialog.serverProcess()->start(QStringLiteral("127.0.0.1:0"), QStringLiteral(":memory:"), 5));
    QTRY_VERIFY_WITH_TIMEOUT(serverStarted.count() == 1, 8000);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->isLive(), 6000);

    const QString url = dialog.serverProcess()->localUrl();
    QString invLocal, invBeta;
    dialog.hostClient()->createInvite(30, QStringLiteral("local-scope"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) invLocal = inv.inviteCode; });
    dialog.hostClient()->createInvite(30, QStringLiteral("patras-scope"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) invBeta = inv.inviteCode; });
    QTRY_VERIFY_WITH_TIMEOUT(!invLocal.isEmpty() && !invBeta.isEmpty(), 5000);

    // Join the dialog's observer client (default Recover role, live sharing enabled).
    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientUrl"))->setText(url);
    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientInvite"))->setText(invLocal);
    dialog.findChild<QPushButton*>(QStringLiteral("collabClientJoinBtn"))->click();

    CollabClient beta;
    beta.requestJoin(url, invBeta, QStringLiteral("PatrasScope"), QStringLiteral("patras"), CollabRole::Compare, 200);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->pendingJoins().size() == 2, 6000);
    for (const auto& j : dialog.hostClient()->pendingJoins())
        dialog.hostClient()->approveJoin(j.joinId, true);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.observerClient()->isLive() && beta.isLive(), 6000);

    // Send an immediate solved report via Option A (no prior early notice).
    QSignalSpy betaNotice(&beta, &CollabClient::remoteNoticeReceived);
    const QString capUtc = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    dialog.notifyImmediateFlashReport(capUtc, 33.0, 99.0, 3, 18.5, -24.0, 8.0, 11.4, {1});

    CollabReport repBeta;
    repBeta.observationId = QStringLiteral("obs-beta-imm");
    repBeta.captureUtc = capUtc;
    repBeta.latitudeDeg = 18.6;
    repBeta.longitudeDeg = -23.9;
    repBeta.positionErrorKm = 8.0;
    repBeta.peakSigma = 10.8;
    beta.postReport(repBeta);

    QTRY_VERIFY_WITH_TIMEOUT(
        dialog.hostClient()->snapshot().events.size() == 1
        && dialog.hostClient()->snapshot().events.first().tier() == CollabEventTier::ConfirmedMultiSite, 6000);
    QCOMPARE(betaNotice.count(), 0);

    beta.disconnectSession();
    dialog.shutdownAll();
#endif
}

void CollabTests::hostAndClientLoggingAndReportGeneration()
{
#if !defined(SELENEWATCH_SERVER_EXE)
    QSKIP("Go toolchain not configured; server binary not built");
#else
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString outputRoot = tmp.path();

    // Build a minimal Moon Flashes watch folder + mock clip folder with read-only artifacts.
    const QString watchFolder = QDir(outputRoot).filePath(QStringLiteral("events/moon/session-test"));
    const QString clipFolder = QDir(watchFolder).filePath(QStringLiteral("clips/20261222-120000"));
    QVERIFY(QDir().mkpath(clipFolder));
    auto writeSampleFile = [](const QString& path, const QByteArray& bytes) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return false;
        return f.write(bytes) == bytes.size();
    };
    QVERIFY(writeSampleFile(QDir(watchFolder).filePath(QStringLiteral("session.txt")),
        "mode=moon_flashes\nstarted_utc=2026-12-22T12:00:00Z\n"));
    QVERIFY(writeSampleFile(QDir(watchFolder).filePath(QStringLiteral("candidates.txt")),
        "# test candidates\n"));
    QVERIFY(writeSampleFile(QDir(clipFolder).filePath(QStringLiteral("event.ser")), "LUCAM-RECORDER-TEST"));
    QVERIFY(writeSampleFile(QDir(clipFolder).filePath(QStringLiteral("flash-1.html")), "<html><body>flash</body></html>"));
    QVERIFY(writeSampleFile(QDir(clipFolder).filePath(QStringLiteral("00_overview.png")), "PNG"));

    ObservingSite site;
    site.observer = "AthensObserver";
    site.site = "athens";
    site.apertureMm = 200.0;

    CollabDialog dialog({}, site, nullptr, outputRoot);
    dialog.serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));

    // Decision 3: persistent SQLite file must be the Host DB default.
    auto* dbCombo = dialog.findChild<QComboBox*>(QStringLiteral("collabHostDbCombo"));
    QVERIFY(dbCombo != nullptr);
    QCOMPARE(dbCombo->currentData().toString(), QStringLiteral("file"));

    dialog.findChild<QSpinBox*>(QStringLiteral("collabHostPort"))->setValue(0);
    dialog.findChild<QPushButton*>(QStringLiteral("collabHostStartBtn"))->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->isLive(), 10000);

    dialog.setLocalContextProvider([watchFolder]() {
        CollabLocalContext ctx;
        ctx.watchFolder = watchFolder;
        ctx.sourceName = QStringLiteral("Test SER");
        ctx.isPlaybackOrTestSource = true;
        ctx.cameraSummary = QStringLiteral("640x480");
        ctx.clockOffsetNote = QStringLiteral("NTP +2 ms");
        ctx.lunarCoordsLocked = true;
        ctx.lunarSolverName = QStringLiteral("Local offline");
        ctx.lunarCoordsSummary = QStringLiteral("Local offline · locked · 3.10 km/px");
        return ctx;
    });
    dialog.setFieldProvider([](const QString&, double lonDeg, double latDeg) -> CollabFieldAnswer {
        if (std::abs(lonDeg + 10.0) < 0.5 && std::abs(latDeg - 10.0) < 0.5)
            return {true, true, QPointF(320.0, 240.0)};
        return {true, false, std::nullopt};
    });

    const QString url = dialog.serverProcess()->localUrl();
    QString invLocal, invBeta, invGamma;
    dialog.hostClient()->createInvite(30, QStringLiteral("local-scope"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) invLocal = inv.inviteCode; });
    dialog.hostClient()->createInvite(30, QStringLiteral("patras-scope"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) invBeta = inv.inviteCode; });
    dialog.hostClient()->createInvite(30, QStringLiteral("crete-scope"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) invGamma = inv.inviteCode; });
    QTRY_VERIFY_WITH_TIMEOUT(!invLocal.isEmpty() && !invBeta.isEmpty() && !invGamma.isEmpty(), 5000);

    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientUrl"))->setText(url);
    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientInvite"))->setText(invLocal);
    dialog.findChild<QPushButton*>(QStringLiteral("collabClientJoinBtn"))->click();

    CollabClient beta, gamma;
    beta.requestJoin(url, invBeta, QStringLiteral("PatrasScope"), QStringLiteral("patras"), CollabRole::Compare, 250);
    gamma.requestJoin(url, invGamma, QStringLiteral("CreteScope"), QStringLiteral("crete"), CollabRole::Recover, 180);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->pendingJoins().size() == 3, 6000);
    for (const auto& j : dialog.hostClient()->pendingJoins())
        dialog.hostClient()->approveJoin(j.joinId, true);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.observerClient()->isLive() && beta.isLive() && gamma.isLive(), 6000);

    const QString hostToken = dialog.hostClient()->hostToken();
    const QString obsToken = dialog.observerClient()->stationToken();
    QVERIFY(!hostToken.isEmpty() && !obsToken.isEmpty());

    // Event 1: confirmed multi-site flash reported locally with bound local clip.
    const QString capUtc1 = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    dialog.notifyImmediateFlashReport(capUtc1, 33.0, 99.0, 3, 18.5, -24.0, 8.0, 11.4, {1});
    dialog.notifyLocalClipFinished(clipFolder, capUtc1, 1);

    CollabReport repBeta1;
    repBeta1.observationId = QStringLiteral("obs-beta-ev1");
    repBeta1.captureUtc = capUtc1;
    repBeta1.latitudeDeg = 18.6;
    repBeta1.longitudeDeg = -23.9;
    repBeta1.positionErrorKm = 8.0;
    repBeta1.peakSigma = 10.8;
    beta.postReport(repBeta1);
    QTRY_VERIFY_WITH_TIMEOUT(
        dialog.hostClient()->snapshot().events.size() == 1
        && dialog.hostClient()->snapshot().events.first().tier() == CollabEventTier::ConfirmedMultiSite
        && dialog.observerClient()->snapshot().events.size() == 1, 6000);

    // Partner recovery check feedback on Event 1 from CreteScope.
    CollabCheck chkGamma;
    chkGamma.eventId = dialog.hostClient()->snapshot().events.first().eventId;
    chkGamma.result = QStringLiteral("checked_negative");
    chkGamma.checkedStartUtc = chkGamma.checkedEndUtc = capUtc1;
    chkGamma.peakSigma = 2.1;
    chkGamma.limitSigma = 4.3;
    chkGamma.controlMaxSigma = 2.4;
    gamma.postCheck(chkGamma);
    QTRY_VERIFY_WITH_TIMEOUT(
        dialog.observerClient()->snapshot().events.size() == 1
        && dialog.observerClient()->snapshot().events.first().effectiveNegativeChecks() == 1, 6000);

    // Event 2: remote-only flash reported by beta inside local locked FOV -> predicted pixel (320, 240).
    CollabReport repBeta2;
    repBeta2.observationId = QStringLiteral("obs-beta-ev2");
    repBeta2.captureUtc = QDateTime::currentDateTimeUtc().addSecs(10).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    repBeta2.latitudeDeg = 10.0;
    repBeta2.longitudeDeg = -10.0;
    repBeta2.positionErrorKm = 8.0;
    repBeta2.peakSigma = 9.2;
    beta.postReport(repBeta2);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.observerClient()->snapshot().events.size() == 2, 6000);
    // Allow report ack to settle so local clip evidence links cleanly to Event 1.
    QTest::qWait(250);

    // The reports are written once, when the watch ends.
    QSignalSpy reports(&dialog, &CollabDialog::watchReportReady);
    dialog.findChild<QPushButton*>(QStringLiteral("collabHostStopBtn"))->click();
    QTRY_COMPARE_WITH_TIMEOUT(reports.count(), 2, 10000);
    const QString hostHtmlPath = dialog.hostReportPath();
    const QString clientHtmlPath = dialog.clientReportPath();
    QVERIFY(!hostHtmlPath.isEmpty() && QFileInfo::exists(hostHtmlPath));
    QVERIFY(!clientHtmlPath.isEmpty() && QFileInfo::exists(clientHtmlPath));

    auto readAllText = [](const QString& path) -> QString {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return {};
        return QString::fromUtf8(f.readAll());
    };

    const QString hostDir = dialog.hostSessionDir();
    QVERIFY(hostDir.contains(QStringLiteral("collab/host/")));
    for (const QString& name : {QStringLiteral("server.sqlite"), QStringLiteral("server_audit.jsonl"),
             QStringLiteral("host_session.jsonl"), QStringLiteral("group_summary.json"),
             QStringLiteral("events.csv"), QStringLiteral("observations.csv"),
             QStringLiteral("group_report.html")})
    {
        QVERIFY2(QFileInfo::exists(QDir(hostDir).filePath(name)), qPrintable(name));
    }
    const QString hostHtml = readAllText(hostHtmlPath);
    QVERIFY(hostHtml.contains(QStringLiteral("AthensObserver")));
    QVERIFY(hostHtml.contains(QStringLiteral("PatrasScope")));
    QVERIFY(hostHtml.contains(QStringLiteral("Confirmed")));
    for (const QString& secretChecked : {hostHtml,
             readAllText(QDir(hostDir).filePath(QStringLiteral("server_audit.jsonl"))),
             readAllText(QDir(hostDir).filePath(QStringLiteral("host_session.jsonl")))})
    {
        QVERIFY(!secretChecked.contains(hostToken));
        QVERIFY(!secretChecked.contains(obsToken));
    }

    const QString clientDir = dialog.clientSessionDir();
    QVERIFY(clientDir.contains(QStringLiteral("collab/client/")));
    for (const QString& name : {QStringLiteral("client_session.jsonl"), QStringLiteral("evidence_index.json"),
             QStringLiteral("my_evidence.csv"), QStringLiteral("client_report.html")})
    {
        QVERIFY2(QFileInfo::exists(QDir(clientDir).filePath(name)), qPrintable(name));
    }
    const QString clientHtml = readAllText(clientHtmlPath);
    QVERIFY(clientHtml.contains(QStringLiteral("TEST / PLAYBACK SESSION")));
    QVERIFY(clientHtml.contains(QStringLiteral("flash-1.html")));
    QVERIFY(clientHtml.contains(QStringLiteral("In my field (320, 240)")));
    QVERIFY(clientHtml.contains(QStringLiteral("Feedback Received on My Submitted Observations")));
    QVERIFY(clientHtml.contains(QStringLiteral("PatrasScope")));
    QVERIFY(clientHtml.contains(QStringLiteral("CreteScope")));
    QVERIFY(clientHtml.contains(QStringLiteral("checked_negative")));
    const QString clientCsv = readAllText(QDir(clientDir).filePath(QStringLiteral("my_evidence.csv")));
    QVERIFY(clientCsv.contains(QStringLiteral("feedback_summary")));
    QVERIFY(!readAllText(QDir(clientDir).filePath(QStringLiteral("client_session.jsonl"))).contains(obsToken));

    // Verify nightly report picks up <watchFolder>/collab_summary.json.
    QVERIFY(QFileInfo::exists(QDir(watchFolder).filePath(QStringLiteral("collab_summary.json"))));
    QString repErr;
    const QString nightlyHtmlPath = writeNightlyReport(watchFolder, repErr);
    QVERIFY2(!nightlyHtmlPath.isEmpty(), qPrintable(repErr));
    const QString nightlyHtml = readAllText(nightlyHtmlPath);
    QVERIFY(nightlyHtml.contains(QStringLiteral("Collaborative Watch")));
    QVERIFY(nightlyHtml.contains(QStringLiteral("Open Collaborative Evidence Report")));
    QVERIFY(nightlyHtml.contains(QStringLiteral("Collaborative watch report")));

    gamma.disconnectSession();
    beta.disconnectSession();
    dialog.shutdownAll();
#endif
}

void CollabTests::diskHoldAndRecoveryCheckPipeline()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    CollabHoldStore store;
    store.configure(tmp.path(), uint64_t{5} * 1024 * 1024 * 1024, 0);
    store.setEnabled(true);

    // Locked solve centered at (80, 80) on a 160x160 Mono8 frame.
    LockedLunarSolve locked;
    locked.view.valid = true;
    locked.view.solved = true;
    locked.view.path = QStringLiteral("local");
    locked.view.cx = 80.0;
    locked.view.cy = 80.0;
    locked.view.radiusPx = 400.0;
    locked.view.lon0Deg = 0.0;
    locked.view.lat0Deg = 0.0;
    locked.view.parity = 1;
    locked.view.rhoDeg = 0.0;
    locked.view.scaleKmPerPx = 4.3435;
    locked.baseSensorDx = 0.0;
    locked.baseSensorDy = 0.0;
    locked.solvedAtUtc = std::chrono::system_clock::now();

    // E. Unlocked solve must refuse notice hold and write zero files.
    LockedLunarSolve unlocked;
    const auto t0 = std::chrono::system_clock::now() - std::chrono::seconds(4);
    QVERIFY(!store.requestNoticeHold(QStringLiteral("S1:unlocked"), t0, t0 + std::chrono::seconds(60), unlocked, 1, 1.0));
    QCOMPARE(store.status().activeHolds, 0);

    // D. Notices of the same flash share a copy; the last release deletes it.
    const auto now = std::chrono::system_clock::now();
    QVERIFY(store.requestNoticeHold(QStringLiteral("A:1"), now, now + std::chrono::seconds(60), locked, 7, 1.0));
    QVERIFY(store.requestNoticeHold(QStringLiteral("B:1"), now + std::chrono::milliseconds(400), now + std::chrono::seconds(70), locked, 7, 1.0));
    QCOMPARE(store.status().activeHolds, 1);
    store.cancelNoticeHold(QStringLiteral("A:1"));
    QCOMPARE(store.status().activeHolds, 1);
    store.cancelNoticeHold(QStringLiteral("B:1"));
    store.waitIdle();
    QCOMPARE(store.status().activeHolds, 0);

    // Feed 120 raw Mono8 frames (30 fps, 4 s) with linear lunar drift (+0.08, +0.05 px/frame).
    // Inject: (1) a 2D Gaussian flash (FWHM 3 px) moving with lunar coord (0, 0) on frames 58..60,
    //         (2) a 1-pixel cosmic ray spike at (45, 45) on frame 60,
    //         (3) a persistent fixed-sensor hot pixel at (110, 110) on every frame.
    StreamInfo stream;
    stream.camera = "TestCam";
    stream.liveExposureSeconds = 1.0 / 30.0;
    ObservingSite site;
    site.site = "athens-test";
    site.apertureMm = 200.0;
    // Monitoring had begun long before the notice.
    auto early = std::make_shared<Frame>();
    early->width = early->height = 160;
    early->timestamp = now - std::chrono::minutes(1);
    early->data.assign(160 * 160, 80);
    store.onFrame(early, early->timestamp, 0, 0, 9, StabilizationState::Locked, stream, site);
    const auto capTarget = now + std::chrono::milliseconds(2000);
    QVERIFY(store.requestNoticeHold(QStringLiteral("P:flash"), capTarget, now + std::chrono::seconds(90), locked, 9, 2.0));

    std::mt19937 rng(42);
    std::normal_distribution<double> noise(0.0, 2.0);
    const double gSigma = 3.0 / 2.35482;

    uint8_t expectedFlashCenterByte = 0;
    for (int i = 0; i < 120; ++i)
    {
        auto f = std::make_shared<Frame>();
        f->width = 160;
        f->height = 160;
        f->format = PixelFormat::Mono8;
        f->significantBits = 8;
        f->frameIndex = static_cast<uint64_t>(100 + i);
        const auto t = now + std::chrono::milliseconds(static_cast<qint64>(std::llround(i * 1000.0 / 30.0)));
        f->timestamp = t;
        f->timestampKnown = true;
        f->data.resize(static_cast<size_t>(f->width * f->height));

        const double dx = i * 0.08;
        const double dy = i * 0.05;
        for (int y = 0; y < f->height; ++y)
        {
            for (int x = 0; x < f->width; ++x)
            {
                double val = 80.0 + noise(rng);
                if (i >= 58 && i <= 60)
                {
                    const double fx = 80.0 + dx;
                    const double fy = 80.0 + dy;
                    const double r2 = (x - fx) * (x - fx) + (y - fy) * (y - fy);
                    val += 14.0 * std::exp(-0.5 * r2 / (gSigma * gSigma));
                }
                if (i == 60 && x == 45 && y == 45)
                    val += 80.0; // 1-pixel cosmic ray
                if (x == 110 && y == 110)
                    val += 24.0; // fixed-sensor hot pixel
                f->data[static_cast<size_t>(y) * f->width + x] =
                    static_cast<uint8_t>(std::clamp(std::lround(val), 0l, 255l));
            }
        }
        if (i == 60)
        {
            const int fx = static_cast<int>(std::lround(80.0 + dx));
            const int fy = static_cast<int>(std::lround(80.0 + dy));
            expectedFlashCenterByte = f->data[static_cast<size_t>(fy) * f->width + fx];
        }
        // The camera lost two frames during the search, and an early frame has a
        // test flash; the disk keeps both facts.
        f->sourceDroppedFrames = i < 62 ? 5 : 7;
        if (i == 3) f->blip.emplace();
        store.onFrame(f, t, dx, dy, 9, StabilizationState::Locked, stream, site);
    }
    const CollabKeptFrames diskFrames = store.acquireFrames(QStringLiteral("P:flash"));
    QVERIFY2(diskFrames.ok, qPrintable(diskFrames.failReason));
    QVERIFY(diskFrames.sourceLabel.startsWith(QStringLiteral("collab_cache/")));
    QVERIFY(diskFrames.frames.size() >= 100);
    // Verify raw pixel bytes round-tripped unmodified through hold.ser!
    const FramePtr frame60 = diskFrames.load(60);
    QVERIFY(frame60);
    const int fx60 = static_cast<int>(std::lround(80.0 + 60 * 0.08));
    const int fy60 = static_cast<int>(std::lround(80.0 + 60 * 0.05));
    QCOMPARE(frame60->data[static_cast<size_t>(fy60) * frame60->width + fx60], expectedFlashCenterByte);

    QVERIFY(hasTestFlash(diskFrames.frames[3].info));
    QVERIFY(!isTestFrame(*frame60));
    QCOMPARE(frame60->sourceDroppedFrames, std::optional<uint64_t>(5));

    // A. Faint lunar Gaussian flash -> supporting_signal + promoted raw clip.
    CollabRecoveryRequest reqFlash;
    reqFlash.eventId = QStringLiteral("2001");
    reqFlash.senderStationId = QStringLiteral("P");
    reqFlash.observationId = QStringLiteral("flash");
    reqFlash.captureUtc = capTarget;
    reqFlash.latitudeDeg = 0.0;
    reqFlash.longitudeDeg = 0.0;
    reqFlash.positionErrorKm = 4.0;
    reqFlash.configuredHalfWinSec = 0.5;
    reqFlash.apertureMm = 200;
    const CollabRecoveryOutcome outFlash = evaluateCollabRecovery(reqFlash, diskFrames);
    QVERIFY2(outFlash.result == QStringLiteral("supporting_signal"),
        qPrintable(QStringLiteral("%1 (%2) peak=%3 lim=%4 ctrl=%5")
            .arg(outFlash.result, outFlash.reason)
            .arg(outFlash.peakSigma.value_or(-1)).arg(outFlash.limitSigma).arg(outFlash.controlMaxSigma.value_or(-1))));
    QVERIFY(outFlash.peakSigma >= outFlash.limitSigma);
    QVERIFY(outFlash.peakSigma >= 1.3 * std::max(1.5, outFlash.controlMaxSigma.value_or(0.0)));
    QVERIFY(outFlash.promotedClip.has_value());
    QVERIFY(!outFlash.promotedClip->frames.empty());
    QVERIFY(outFlash.promotedClip->collabOrigin.find("2001") != std::string::npos);

    // What the partners are told about the search is what was done.
    QVERIFY(outFlash.offsetKm && *outFlash.offsetKm < 1.5 * locked.view.scaleKmPerPx);
    QVERIFY(std::abs(outFlash.exposureMs - 1000.0 / 30.0) < 0.1);
    QCOMPARE(outFlash.droppedFramesInWindow, 2);
    const auto checkedStart = QDateTime::fromString(outFlash.checkedStartUtc, Qt::ISODateWithMs);
    const auto checkedEnd = QDateTime::fromString(outFlash.checkedEndUtc, Qt::ISODateWithMs);
    QVERIFY(std::abs(checkedStart.msecsTo(checkedEnd) - 1000) <= 40);
    const ClipTrigger& found = outFlash.promotedClip->triggers.front();
    QVERIFY(found.intervalTime.count() != 0);
    QVERIFY(found.peakAdu > 8.0 && found.peakAdu < 24.0);
    QVERIFY(found.brightPixelCount >= 3 && found.brightPixelCount < 40);
    QVERIFY(outFlash.promotedClip->framesBefore > 0 && outFlash.promotedClip->framesAfter > 0);
    QCOMPARE(outFlash.promotedClip->framesBefore + outFlash.promotedClip->framesAfter + 1,
        static_cast<int>(outFlash.promotedClip->frames.size()));
    QVERIFY(outFlash.promotedClip->payloadBytes > 0);

    // The distance does not depend on the uncertainty that the partner gives.
    CollabRecoveryRequest reqVague = reqFlash;
    reqVague.positionErrorKm = 20.0;
    const CollabRecoveryOutcome outVague = evaluateCollabRecovery(reqVague, diskFrames);
    QCOMPARE(outVague.offsetKm.value_or(-1), *outFlash.offsetKm);
    QVERIFY(outVague.searchRadiusKm > outFlash.searchRadiusKm);
    // A flash two pixels beside the reported place.
    CollabRecoveryRequest reqBeside = reqFlash;
    reqBeside.longitudeDeg = 2.0 / 400.0 * 57.29578;
    const CollabRecoveryOutcome outBeside = evaluateCollabRecovery(reqBeside, diskFrames);
    QCOMPARE(outBeside.result, QStringLiteral("supporting_signal"));
    QVERIFY2(outBeside.offsetKm && std::abs(*outBeside.offsetKm - 2.0 * locked.view.scaleKmPerPx) < 1.2 * locked.view.scaleKmPerPx,
        qPrintable(QString::number(outBeside.offsetKm.value_or(-1))));

    // A fine image scale: the search stops at 20 pixels and says so.
    CollabKeptFrames fine = diskFrames;
    fine.lockedSolve.view.scaleKmPerPx = 0.3;
    QCOMPARE(evaluateCollabRecovery(reqFlash, fine).searchRadiusKm, 6.0);

    // The same spot drawn in by Inject blip is evidence of nothing.
    CollabKeptFrames drawn = diskFrames;
    for (int i = 58; i <= 60; ++i) drawn.frames[i].info.blip.emplace();
    const CollabRecoveryOutcome outDrawn = evaluateCollabRecovery(reqFlash, drawn);
    QCOMPARE(outDrawn.result, QStringLiteral("inconclusive"));
    QCOMPARE(outDrawn.reason, QStringLiteral("test_flash_in_window"));
    QVERIFY(!outDrawn.promotedClip.has_value());

    // Nothing to search: a reason, and nothing that suggests a search.
    CollabRecoveryRequest reqLate = reqFlash;
    reqLate.captureUtc = capTarget + std::chrono::minutes(5);
    const CollabRecoveryOutcome outNothing = evaluateCollabRecovery(reqLate, diskFrames);
    QCOMPARE(outNothing.result, QStringLiteral("unable_to_check"));
    QVERIFY(!outNothing.reason.isEmpty());
    QVERIFY(outNothing.checkedStartUtc.isEmpty() && outNothing.checkedEndUtc.isEmpty());
    QVERIFY(!outNothing.peakSigma && !outNothing.offsetKm);

    // B. Quiet lunar patch -> checked_negative (no promoted clip).
    CollabRecoveryRequest reqQuiet = reqFlash;
    reqQuiet.eventId = QStringLiteral("2002");
    reqQuiet.longitudeDeg = -4.0;
    const CollabRecoveryOutcome outQuiet = evaluateCollabRecovery(reqQuiet, diskFrames);
    QCOMPARE(outQuiet.result, QStringLiteral("checked_negative"));
    QVERIFY(!outQuiet.promotedClip.has_value());

    // C1. Single-pixel cosmic ray at (45, 45) on frame 60 -> rejected by fitFlashSpot.
    const auto crCoord = locked.view.unproject(45.0, 45.0, 60 * 0.08, 60 * 0.05);
    QVERIFY(crCoord.has_value());
    CollabRecoveryRequest reqCr = reqFlash;
    reqCr.eventId = QStringLiteral("2003");
    reqCr.latitudeDeg = crCoord->latDeg;
    reqCr.longitudeDeg = crCoord->lonDeg;
    const CollabRecoveryOutcome outCr = evaluateCollabRecovery(reqCr, diskFrames);
    QVERIFY(outCr.result != QStringLiteral("supporting_signal"));

    // C2. Persistent fixed-sensor hot pixel at (110, 110) -> rejected.
    const auto hotCoord = locked.view.unproject(110.0, 110.0, 60 * 0.08, 60 * 0.05);
    QVERIFY(hotCoord.has_value());
    CollabRecoveryRequest reqHot = reqFlash;
    reqHot.eventId = QStringLiteral("2004");
    reqHot.latitudeDeg = hotCoord->latDeg;
    reqHot.longitudeDeg = hotCoord->lonDeg;
    const CollabRecoveryOutcome outHot = evaluateCollabRecovery(reqHot, diskFrames);
    QVERIFY(outHot.result != QStringLiteral("supporting_signal"));

    store.shutdown();
}

void CollabTests::theHostChoosesAnAddressOfThisPc()
{
#ifndef SELENEWATCH_SERVER_EXE
    QSKIP("Go toolchain not configured; server not built");
#else
    QTemporaryDir out;
    QCoreApplication::setOrganizationName(QStringLiteral("SeleneWatchTests"));
    QCoreApplication::setApplicationName(QStringLiteral("CollabHost-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
    QSettings().setValue(QStringLiteral("collab/hostAddress"), QStringLiteral("203.0.113.7")); // For documentation, never real.
    QSettings().setValue(QStringLiteral("collab/hostPort"), 8787);
    CollabDialog dialog({}, {}, nullptr, out.path());
    dialog.serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    dialog.show();
    auto* address = dialog.findChild<QComboBox*>(QStringLiteral("collabHostAddress"));
    auto* port = dialog.findChild<QSpinBox*>(QStringLiteral("collabHostPort"));
    auto* start = dialog.findChild<QPushButton*>(QStringLiteral("collabHostStartBtn"));
    QCOMPARE(port->value(), 8787);
    QVERIFY(address->findData(QStringLiteral("127.0.0.1")) == 0);
    for (const StatusAddress& own : computerAddresses()) QVERIFY(address->findData(own.host) > 0);
    QCOMPARE(address->findData(QStringLiteral("0.0.0.0")), -1);

    // The network of last time is gone: hosting does not move to another address.
    QCOMPARE(address->currentText(), QStringLiteral("203.0.113.7 (not available now)"));
    start->click();
    QVERIFY(!dialog.serverProcess()->isRunning());
    QVERIFY(says(dialog, QStringLiteral("does not have the address 203.0.113.7")));

    // Another program has the port.
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::LocalHost));
    address->setCurrentIndex(0);
    port->setValue(other.serverPort());
    start->click();
    QVERIFY(!dialog.serverProcess()->isRunning());
    QVERIFY(says(dialog, QStringLiteral("Port %1 is already in use").arg(other.serverPort())));
    QVERIFY(!QDir(out.filePath(QStringLiteral("collab/host"))).exists()); // No empty log folders.

    // Another address than 127.0.0.1. This one is never offered, but no firewall asks about it.
    address->addItem(QStringLiteral("test"), QStringLiteral("127.0.0.2"));
    address->setCurrentIndex(address->count() - 1);
    other.close();
    const int freePort = port->value();
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->isLive(), 10000);
    QCOMPARE(dialog.serverProcess()->localUrl(), QStringLiteral("http://127.0.0.2:%1").arg(freePort));
    QCOMPARE(QSettings().value(QStringLiteral("collab/hostAddress")).toString(), QStringLiteral("127.0.0.2"));
    QVERIFY(!address->isEnabled() && !port->isEnabled());
    dialog.shutdownAll();
    QSettings().clear();
#endif
}

void CollabTests::aSlowClickOnApproveCounts()
{
#ifndef SELENEWATCH_SERVER_EXE
    QSKIP("Go toolchain not configured; server not built");
#else
    QTemporaryDir out;
    CollabDialog dialog({}, {}, nullptr, out.path());
    dialog.serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    dialog.show();
    dialog.findChild<QTabWidget*>(QStringLiteral("collabTabs"))->setCurrentIndex(2);
    QVERIFY(dialog.serverProcess()->start(QStringLiteral("127.0.0.1:0"), QStringLiteral(":memory:"), 5));
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->isLive(), 10000);
    QString invite;
    dialog.hostClient()->createInvite(30, QStringLiteral("guest"),
        [&](bool ok, const CollabInviteResult& made, const QString&) { if (ok) invite = made.inviteCode; });
    QTRY_VERIFY_WITH_TIMEOUT(!invite.isEmpty(), 5000);
    CollabClient guest;
    guest.requestJoin(dialog.serverProcess()->localUrl(), invite, QStringLiteral("Guest"), QStringLiteral("crete"),
        CollabRole::Compare, 200);

    // The list is loaded again every 1.5 s, here at least twice while the button is down.
    QTRY_VERIFY_WITH_TIMEOUT(visibleButton(dialog, QStringLiteral("Approve")), 5000);
    QPointer<QPushButton> approve = visibleButton(dialog, QStringLiteral("Approve"));
    QTest::mousePress(approve, Qt::LeftButton);
    QSignalSpy loaded(dialog.hostClient(), &CollabClient::pendingJoinsUpdated);
    QTRY_VERIFY_WITH_TIMEOUT(loaded.count() >= 2, 6000);
    QVERIFY(approve);
    QTest::mouseRelease(approve, Qt::LeftButton);
    QTRY_VERIFY_WITH_TIMEOUT(guest.isLive(), 6000);

    // The buttons of a row follow its station.
    QTRY_VERIFY_WITH_TIMEOUT(!visibleButton(dialog, QStringLiteral("Approve")), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(visibleButton(dialog, QStringLiteral("Revoke")), 5000);
    visibleButton(dialog, QStringLiteral("Revoke"))->click();
    QTRY_COMPARE_WITH_TIMEOUT(guest.connectionState(), CollabConnectionState::Revoked, 6000);
    guest.disconnectSession();
    dialog.shutdownAll();
#endif
}

void CollabTests::waitingTestNodesStopAtOnce()
{
#if !defined(SELENEWATCH_SERVER_EXE) || !defined(SELENEWATCH_TESTNODE_EXE)
    QSKIP("Go toolchain not configured; server/testnode binaries not built");
#else
    CollabServerProcess server;
    server.setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    QVERIFY(server.start(QStringLiteral("127.0.0.1:0"), QStringLiteral(":memory:"), 5));
    QTRY_VERIFY_WITH_TIMEOUT(!server.localUrl().isEmpty(), 8000);
    CollabClient host;
    host.createGroup(server.localUrl(), QStringLiteral("nodes"),
        QDateTime::currentDateTimeUtc().addSecs(3600).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ")));
    QTRY_VERIFY_WITH_TIMEOUT(host.isLive(), 6000);
    CollabTestFleet fleet;
    fleet.setExecutableOverride(QStringLiteral(SELENEWATCH_TESTNODE_EXE));
    for (int i = 0; i < 6; ++i)
        host.createInvite(30, QStringLiteral("node"), [&, i](bool ok, const CollabInviteResult& invite, const QString&) {
            if (!ok) return;
            CollabTestNodeConfig node;
            node.serverUrl = server.localUrl();
            node.nickname = QStringLiteral("waiting-%1").arg(i);
            node.inviteCode = invite.inviteCode;
            fleet.spawnNode(node);
        });
    QTRY_VERIFY_WITH_TIMEOUT((host.refreshPendingJoins(), host.pendingJoins().size() == 6), 10000);
    fleet.triggerSkyFlash(10.0, 10.0, 20.0); // Ignored: nobody has been approved.
    QElapsedTimer timer;
    timer.start();
    fleet.stopAll();
    QVERIFY2(timer.elapsed() < 1400, qPrintable(QString::number(timer.elapsed()))); // One that does not listen takes 2.3 s.
    QVERIFY(host.snapshot().events.isEmpty());
    host.disconnectSession();
    server.stop();
#endif
}

void CollabTests::theMoonMapDoesNotWaitForASolve()
{
    auto solver = std::make_shared<LocalLunarSolver>();
    QVERIFY(solver->loadMaps());
    MoonSolveStack noise; // Nothing to find in it, which takes the solver longest.
    {
        std::mt19937 random(3);
        LunarFloatStacker stacker(4);
        Frame frame;
        frame.width = 1280;
        frame.height = 960;
        frame.format = PixelFormat::Mono8;
        frame.significantBits = 8;
        QImage seeds(320, 240, QImage::Format_Grayscale8);
        for (int y = 0; y < 240; ++y)
            for (int x = 0; x < 320; ++x) seeds.scanLine(y)[x] = static_cast<uint8_t>(random() % 256);
        const QImage spots = seeds.scaled(1280, 960, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_Grayscale8);
        frame.data.assign(spots.constBits(), spots.constBits() + spots.sizeInBytes());
        QVERIFY(stacker.addFrame(frame, 0, 0));
        noise = stacker.finalize();
    }
    std::atomic<bool> solved{false};
    std::jthread solve([&] {
        LocalLunarSolveOptions options;
        options.utc = std::chrono::system_clock::now();
        options.timestampReliable = true;
        (void)solver->solve(noise, options);
        solved = true;
    });
    QTest::qWait(100);

    CollabMoonMapWidget map(solver);
    map.resize(480, 460);
    QElapsedTimer timer;
    timer.start();
    const auto moon = [&map] { return map.grab().toImage().copy(200, 180, 80, 80); };
    const QImage plain = moon();
    QVERIFY(!solved);
    QVERIFY2(timer.elapsed() < 300, qPrintable(QString::number(timer.elapsed())));
    // The Moon follows when the solver is free. Then the shading changes.
    QTRY_VERIFY_WITH_TIMEOUT(solved, 60000);
    QTRY_VERIFY_WITH_TIMEOUT(moon() != plain, 10000);
    const QImage shaded = moon();
    map.setPhaseShaded(false);
    QCOMPARE(moon(), shaded); // The previous picture meanwhile.
    QTRY_VERIFY_WITH_TIMEOUT(moon() != shaded, 10000);
}

void CollabTests::captureGuiGallery()
{
    const QString outDir = qEnvironmentVariable("SELENEWATCH_COLLAB_QA_DIR");
    if (outDir.isEmpty()) QSKIP("SELENEWATCH_COLLAB_QA_DIR not set");
#if !defined(SELENEWATCH_SERVER_EXE) || !defined(SELENEWATCH_TESTNODE_EXE)
    QSKIP("Go binaries not built");
#else
    QDir().mkpath(outDir);
    QTemporaryDir tempOut;
    QVERIFY(tempOut.isValid());
    applyUiTheme(UiTheme::Dark);

    ObservingSite site;
    site.observer = "Observer-1";
    site.site = "site-east";
    site.apertureMm = 235.0;

    CollabDialog dialog({}, site, nullptr, tempOut.path());
    dialog.serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    dialog.testFleet()->setExecutableOverride(QStringLiteral(SELENEWATCH_TESTNODE_EXE));
    dialog.setLocalContextProvider([]() {
        CollabLocalContext ctx;
        ctx.sourceName = QStringLiteral("Simulated Demo Session");
        ctx.isPlaybackOrTestSource = true;
        ctx.cameraSummary = QStringLiteral("Mono8 (1280×960)");
        ctx.clockOffsetNote = QStringLiteral("NTP verified (+2 ms)");
        ctx.lunarCoordsLocked = true;
        ctx.lunarSolverName = QStringLiteral("Local offline");
        ctx.lunarCoordsSummary = QStringLiteral("Local offline · 12°N 18°W · 3.10 km/px");
        return ctx;
    });
    dialog.setFieldProvider([](const QString&, double lonDeg, double latDeg) -> CollabFieldAnswer {
        if (std::abs(lonDeg + 44.0) < 2.0 && std::abs(latDeg + 11.5) < 2.0)
            return {true, true, QPointF(640.0, 480.0)};
        return {true, false, std::nullopt};
    });
    // No camera runs here. The answers of the search are made up: only the
    // faint flashes are found.
    CollabRecoveryBridge bridge;
    bridge.requestNoticeHold = [](const QString&, auto, auto, double) { return true; };
    bridge.requestRecoveryCheck = [&dialog](const CollabRecoveryRequest& request) {
        CollabRecoveryOutcome outcome;
        outcome.checkId = request.checkId;
        outcome.eventId = request.eventId;
        outcome.checkedStartUtc = QDateTime::currentDateTimeUtc().addSecs(-2).toString(Qt::ISODateWithMs);
        outcome.checkedEndUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        outcome.validFrames = 60;
        outcome.limitSigma = 4.2;
        const bool faint = request.latitudeDeg > -14.0 && request.latitudeDeg < 10.0;
        outcome.result = faint ? QStringLiteral("supporting_signal") : QStringLiteral("checked_negative");
        outcome.peakSigma = faint ? 5.6 : 0.0;
        if (faint) outcome.promotedClip = EventClip{};
        outcome.clipWanted = faint;
        QTimer::singleShot(300, &dialog, [&dialog, outcome] {
            dialog.onRecoveryCheckFinished(outcome);
            if (outcome.clipWanted)
                dialog.notifyLocalClipFinished(QStringLiteral("clip"), {}, 0, outcome.eventId);
        });
        return true;
    };
    bridge.promoteClip = [](EventClip, std::optional<LockedLunarSolve>) { return true; };
    dialog.setRecoveryBridge(std::move(bridge));
    dialog.resize(1320, 820);
    dialog.move(-3200, -3200);
    dialog.show();

    for (QCheckBox* cb : dialog.findChildren<QCheckBox*>())
    {
        if (cb->text().contains(QStringLiteral("Random background")))
            cb->setChecked(false);
    }

    auto* launchDemo = dialog.findChild<QPushButton*>(QStringLiteral("collabLaunchDemoBtn"));
    auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("collabTabs"));
    QVERIFY(launchDemo && tabs);

    launchDemo->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->isLive(), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->snapshot().roster.size() >= 6, 12000);
    QTest::qWait(800);

    QString clientInvite;
    dialog.hostClient()->createInvite(60, QStringLiteral("Observer-1"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) clientInvite = inv.inviteCode; });
    QTRY_VERIFY_WITH_TIMEOUT(!clientInvite.isEmpty(), 5000);
    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientUrl"))->setText(dialog.serverProcess()->localUrl());
    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientInvite"))->setText(clientInvite);
    dialog.findChild<QPushButton*>(QStringLiteral("collabClientJoinBtn"))->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->pendingJoins().size() >= 1, 6000);
    for (const auto& j : dialog.hostClient()->pendingJoins())
        dialog.hostClient()->approveJoin(j.joinId, true);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.observerClient()->isLive(), 6000);

    dialog.setLunarCoordsLockStatus(true,
        QStringLiteral("Locked (Local offline · 12°N 18°W · 3.10 km/px · drift 0.4 px) — instant full reports active"));
    dialog.setRecoveryReadiness(true, true);

    QString pendingInvite;
    dialog.hostClient()->createInvite(60, QStringLiteral("Guest-Observer"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) pendingInvite = inv.inviteCode; });
    QTRY_VERIFY_WITH_TIMEOUT(!pendingInvite.isEmpty(), 5000);
    CollabClient pendingGuest;
    pendingGuest.requestJoin(dialog.serverProcess()->localUrl(), pendingInvite,
        QStringLiteral("Guest-C11"), QStringLiteral("site-west"), CollabRole::Recover, 280);
    QTRY_VERIFY_WITH_TIMEOUT(pendingGuest.connectionState() == CollabConnectionState::WaitingApproval, 5000);
    dialog.hostClient()->refreshPendingJoins();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->pendingJoins().size() == 1, 5000);

    // 1) Co-located glint (athens only -> amber + negative recovery checks from other sites!)
    dialog.testFleet()->triggerSkyFlash(-26.0, 22.0, 10.3, QStringLiteral("athens"));
    QTest::qWait(3400);
    // 2) Faint flash (5.9 sigma -> inside Observer-1's locked FOV, triggers +Recovery!)
    dialog.testFleet()->triggerSkyFlash(-11.5, -44.0, 5.9);
    QTest::qWait(4400);
    // Another one, which only one site reports.
    dialog.testFleet()->triggerSkyFlash(8.0, 38.0, 8.4, QStringLiteral("crete"));
    QTest::qWait(6000);
    // 3) Bright multi-site flash (11.8 sigma -> emerald Confirmed across sites + Observer-1 immediate report!)
    const QString brightUtc = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    dialog.testFleet()->triggerSkyFlash(16.0, -21.0, 11.8);
    dialog.notifyImmediateFlashReport(brightUtc, 33.0, 99.0, 3, 16.0, -21.0, 6.0, 11.8, {1});
    QTest::qWait(4600);

    // Select the newest confirmed event so the Event Detail pane displays the multi-site dossier.
    if (auto* tbl = dialog.findChild<QTableWidget*>(QStringLiteral("collabEventsTable")))
    {
        if (tbl->rowCount() > 0) tbl->selectRow(0);
    }

    const auto liveNodes = dialog.testFleet()->nodes();
    if (liveNodes.size() >= 3)
        dialog.testFleet()->setNodeNetworkPaused(liveNodes[2].nodeId, true);
    QTest::qWait(300);

    dialog.findChild<QPushButton*>(QStringLiteral("collabGenerateInviteBtn"))->click();
    QTest::qWait(400);

    // Windows does not paint a window outside the screen, so the Moon is first
    // asked for here. It is drawn in the background.
    (void)dialog.moonMap()->grab();
    QTest::qWait(2000);

    auto snapTab = [&](int tabIndex, const QString& fileName) {
        tabs->setCurrentIndex(tabIndex);
        QTest::qWait(200);
        dialog.grab().save(QDir(outDir).filePath(fileName));
    };

    snapTab(0, QStringLiteral("manual-collab-live.png"));
    snapTab(1, QStringLiteral("manual-collab-station.png"));
    snapTab(2, QStringLiteral("manual-collab-server.png"));
    snapTab(3, QStringLiteral("manual-collab-client.png"));
    snapTab(4, QStringLiteral("manual-collab-testlab.png"));

    QSignalSpy reports(&dialog, &CollabDialog::watchReportReady);
    dialog.findChild<QPushButton*>(QStringLiteral("collabClientDisconnectBtn"))->click();
    QTRY_COMPARE_WITH_TIMEOUT(reports.count(), 1, 10000);
    const QString clientHtml = dialog.clientReportPath();
    if (!clientHtml.isEmpty() && QFileInfo::exists(clientHtml))
    {
        const QString copyDest = QDir(outDir).filePath(QStringLiteral("sample_client_report.html"));
        QFile::remove(copyDest);
        QFile::copy(clientHtml, copyDest);
    }

    pendingGuest.disconnectSession();
    dialog.shutdownAll();
#endif
}

QTEST_MAIN(CollabTests)
#include "collab_tests.moc"
