#include "collab/collab_client.h"
#include "collab/collab_process.h"
#include "collab/collab_types.h"
#include "ui/collab_dialog.h"
#include "ui/collab_moon_map.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtGui/QPixmap>
#include <QtTest/QSignalSpy>
#include <QtTest/QtTest>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTabWidget>

#include <cmath>

// Feature-93 tests covering JSON codecs, event confirmation tiers (Rule 4
// self-check exclusion), real SeleneWatchServer.exe + CollabClient host/client
// handshake & revocation, and live SeleneWatchTestNode.exe + CollabDialog +
// CollabMoonMapWidget rendering across all three UI themes.
class CollabTests : public QObject
{
    Q_OBJECT

private slots:
    void jsonCodecsAndEventTiers();
    void liveServerHostAndClientWorkflow();
    void liveTestFleetAndDialogMoonMap();
    void immediateFlashReportConfirmsWithoutNotice();
    void captureGuiGallery();
};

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
    dialog.notifyImmediateFlashReport(capUtc, 33.0, 99.0, 3, 18.5, -24.0, 8.0, 11.4);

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

void CollabTests::captureGuiGallery()
{
    const QString outDir = qEnvironmentVariable("SELENEWATCH_COLLAB_QA_DIR");
    if (outDir.isEmpty()) QSKIP("SELENEWATCH_COLLAB_QA_DIR not set");
#if !defined(SELENEWATCH_SERVER_EXE) || !defined(SELENEWATCH_TESTNODE_EXE)
    QSKIP("Go binaries not built");
#else
    QDir().mkpath(outDir);
    applyUiTheme(UiTheme::Dark);

    ObservingSite site;
    site.observer = "Petros-Obs";
    site.site = "athens-home";
    site.apertureMm = 235.0;

    CollabDialog dialog({}, site);
    dialog.serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
    dialog.testFleet()->setExecutableOverride(QStringLiteral(SELENEWATCH_TESTNODE_EXE));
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
    dialog.hostClient()->createInvite(60, QStringLiteral("MySeleneWatch"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) clientInvite = inv.inviteCode; });
    QTRY_VERIFY_WITH_TIMEOUT(!clientInvite.isEmpty(), 5000);
    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientUrl"))->setText(dialog.serverProcess()->localUrl());
    dialog.findChild<QLineEdit*>(QStringLiteral("collabClientInvite"))->setText(clientInvite);
    dialog.findChild<QPushButton*>(QStringLiteral("collabClientJoinBtn"))->click();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->pendingJoins().size() >= 1, 6000);
    for (const auto& j : dialog.hostClient()->pendingJoins())
        dialog.hostClient()->approveJoin(j.joinId, true);
    QTRY_VERIFY_WITH_TIMEOUT(dialog.observerClient()->isLive(), 6000);

    QString pendingInvite;
    dialog.hostClient()->createInvite(60, QStringLiteral("Guest-Observer"),
        [&](bool ok, const CollabInviteResult& inv, const QString&) { if (ok) pendingInvite = inv.inviteCode; });
    QTRY_VERIFY_WITH_TIMEOUT(!pendingInvite.isEmpty(), 5000);
    CollabClient pendingGuest;
    pendingGuest.requestJoin(dialog.serverProcess()->localUrl(), pendingInvite,
        QStringLiteral("Volos-C11"), QStringLiteral("volos"), CollabRole::Recover, 280);
    QTRY_VERIFY_WITH_TIMEOUT(pendingGuest.connectionState() == CollabConnectionState::WaitingApproval, 5000);
    dialog.hostClient()->refreshPendingJoins();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->pendingJoins().size() == 1, 5000);

    // 1) Co-located glint (athens only -> amber + negative recovery checks from other sites!)
    dialog.testFleet()->triggerSkyFlash(-26.0, 22.0, 10.3, QStringLiteral("athens"));
    QTest::qWait(3200);
    // 2) Faint flash (5.9 sigma -> only 250 mm scope triggers directly, 200/150 mm recover scopes post supporting_signal!)
    dialog.testFleet()->triggerSkyFlash(-11.5, -44.0, 5.9);
    QTest::qWait(4200);
    // 3) Bright multi-site flash (11.8 sigma -> emerald Confirmed 4 sites!)
    dialog.testFleet()->triggerSkyFlash(16.0, -21.0, 11.8);
    QTest::qWait(4200);

    const auto liveNodes = dialog.testFleet()->nodes();
    if (liveNodes.size() >= 3)
        dialog.testFleet()->setNodeNetworkPaused(liveNodes[2].nodeId, true);
    QTest::qWait(300);

    dialog.findChild<QPushButton*>(QStringLiteral("collabGenerateInviteBtn"))->click();
    QTest::qWait(400);

    auto snapTab = [&](int tabIndex, const QString& fileName) {
        tabs->setCurrentIndex(tabIndex);
        QTest::qWait(150);
        dialog.grab().save(QDir(outDir).filePath(fileName));
    };

    snapTab(0, QStringLiteral("gui_01_live_events_dark.png"));
    snapTab(1, QStringLiteral("gui_02_server_host.png"));
    snapTab(2, QStringLiteral("gui_03_client_observer.png"));
    snapTab(3, QStringLiteral("gui_04_test_lab.png"));

    applyUiTheme(UiTheme::NightRed);
    dialog.refreshTheme(UiTheme::NightRed);
    snapTab(0, QStringLiteral("gui_05_night_red.png"));

    pendingGuest.disconnectSession();
    dialog.shutdownAll();
#endif
}

QTEST_MAIN(CollabTests)
#include "collab_tests.moc"
