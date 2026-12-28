#include "collab/collab_client.h"
#include "collab/collab_field.h"
#include "collab/collab_process.h"
#include "collab/collab_session_log.h"
#include "recording/nightly_report.h"
#include "recording/ser_writer.h"
#include "session/session.h"
#include "settings/watch_settings.h"
#include "tests/bad_line.h"
#include "tests/watch_together_opening.h"
#include "ui/collab_dialog.h"
#include "ui/mainwindow.h"
#include "ui/preview_widget.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUrl>
#include <QtCore/QUuid>
#include <QtGui/QAction>
#include <QtGui/QDesktopServices>
#include <QtTest/QSignalSpy>
#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QTableWidget>

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <utility>
#include <vector>

// Feature-95, fixes 1 to 3 and 6: one final report when a group watch ends, for
// every way it can end; a report that says what this station really saw; checks
// that belong to one event, group and monitoring run; and test flashes that stay here.
// The windows, the server and the partners are real; the clips are not.

namespace {

QString isoUtc(qint64 addMs = 0)
{
    return QDateTime::currentDateTimeUtc().addMSecs(addMs).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

// A clip folder as the writer leaves it. Returns its path.
QString makeClip(const QString& watchFolder, const QString& name)
{
    const QString folder = QDir(watchFolder).filePath(QStringLiteral("clips/") + name);
    return writeFile(folder + QStringLiteral("/event.ser"), "SER") && writeFile(folder + QStringLiteral("/flash-1.html"), "<html></html>")
        && writeFile(folder + QStringLiteral("/00_overview.png"), "PNG") ? folder : QString{};
}

// The cells of one line of a CSV file. A cell in quotes can hold commas.
QStringList csvCells(const QString& line)
{
    QStringList cells{QString{}};
    bool quoted = false;
    for (const QChar c : line)
    {
        if (c == QLatin1Char('"')) quoted = !quoted;
        else if (c == QLatin1Char(',') && !quoted) cells.append(QString{});
        else cells.last().append(c);
    }
    return cells;
}

// The row of my_evidence.csv of one event, by column name.
QMap<QString, QString> csvRow(const QString& csvPath, const QString& eventId)
{
    const QStringList lines = QString::fromUtf8(readFile(csvPath)).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.isEmpty()) return {};
    const QStringList names = csvCells(lines.first());
    for (const QString& line : lines.mid(1))
    {
        const QStringList cells = csvCells(line);
        if (cells.first() != eventId) continue;
        QMap<QString, QString> row;
        for (qsizetype i = 0; i < std::min(names.size(), cells.size()); ++i) row.insert(names[i], cells[i]);
        return row;
    }
    return {};
}

// The files that a page links to and that do not exist.
QStringList brokenFileLinks(const QString& htmlPath, int* found = nullptr)
{
    const QString html = QString::fromUtf8(readFile(htmlPath));
    static const QRegularExpression link(QStringLiteral("href=\"(file:[^\"]*)\""));
    QStringList broken;
    int count = 0;
    for (auto it = link.globalMatch(html); it.hasNext(); ++count)
    {
        const QString url = it.next().captured(1).replace(QStringLiteral("&#39;"), QStringLiteral("'"))
            .replace(QStringLiteral("&amp;"), QStringLiteral("&"));
        if (!QFileInfo::exists(QUrl(url).toLocalFile())) broken.append(url);
    }
    if (html.contains(QStringLiteral("href='file:"))) broken.append(QStringLiteral("a link in single quotes"));
    if (found) *found = count;
    return broken;
}

CollabCheck finishedCheck(const QString& eventId, const QString& result)
{
    CollabCheck check;
    check.eventId = eventId;
    check.result = result;
    check.checkedStartUtc = isoUtc(-1000);
    check.checkedEndUtc = isoUtc(1000);
    check.validFrames = 60;
    check.limitSigma = 4.0;
    check.peakSigma = 6.0;
    check.controlMaxSigma = 2.0;
    return check;
}

CollabReport flashReport(const QString& observationId, const QString& utc, double lat, double lon)
{
    CollabReport report;
    report.observationId = observationId;
    report.captureUtc = utc;
    report.latitudeDeg = lat;
    report.longitudeDeg = lon;
    report.positionErrorKm = 8.0;
    report.peakSigma = 10.8;
    return report;
}

#ifdef SELENEWATCH_SERVER_EXE

// A group hosted on another PC, as far as the station can tell.
struct RemoteGroup
{
    CollabServerProcess server;
    CollabClient host;

    bool open()
    {
        server.setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
        if (!server.start(QStringLiteral("127.0.0.1:0"), QStringLiteral(":memory:"), 5)) return false;
        if (!QTest::qWaitFor([&] { return !server.localUrl().isEmpty(); }, 8000)) return false;
        host.createGroup(server.localUrl(), QStringLiteral("Remote Watch"),
            QDateTime::currentDateTimeUtc().addSecs(3600).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ")));
        return QTest::qWaitFor([&] { return host.isLive(); }, 5000);
    }
    ~RemoteGroup()
    {
        host.disconnectSession();
        server.stop();
    }
};

QString inviteFor(CollabClient& host, const QString& name)
{
    QString code;
    host.createInvite(30, name, [&code](bool ok, const CollabInviteResult& invite, const QString&) {
        if (ok) code = invite.inviteCode;
    });
    return QTest::qWaitFor([&code] { return !code.isEmpty(); }, 5000) ? code : QString{};
}

bool approveJoins(CollabClient& host, const std::function<bool()>& joined)
{
    host.refreshPendingJoins();
    if (!QTest::qWaitFor([&host] { return !host.pendingJoins().isEmpty(); }, 6000)) return false;
    for (const auto& join : host.pendingJoins()) host.approveJoin(join.joinId, true);
    return QTest::qWaitFor(joined, 6000);
}

bool joinPartner(CollabClient& partner, CollabClient& host, const QString& url)
{
    partner.requestJoin(url, inviteFor(host, QStringLiteral("partner")), QStringLiteral("Partner"),
        QStringLiteral("patras"), CollabRole::Compare, 200);
    return approveJoins(host, [&partner] { return partner.isLive(); });
}

// This station: the group watch window, with the monitoring behind it replaced.
struct Station
{
    QTemporaryDir directory;
    QString root;
    QString watchFolder;
    uint64_t clips{0};    // How many clips have begun.
    QString pendingClip;  // What the session is still doing for one of them.
    double memorySeconds{10}; // How far back the kept frames reach.
    std::chrono::milliseconds faintSearchDelay{0}; // How long after a flash the faint search finds it.
    std::function<void()> lastFlash;
    QList<CollabRecoveryRequest> checks;
    QSet<QString> held; // Whose frames are kept.
    QStringList heldUntilTheEnd;
    std::optional<EventClip> promoted;
    bool monitoringEnded{false};
    std::unique_ptr<CollabDialog> dialog;

    explicit Station(const QString& folder = QStringLiteral("output"))
        : root(QDir(directory.path()).filePath(folder)), watchFolder(root + QStringLiteral("/events/moon/session-1"))
    {
        QDir().mkpath(watchFolder);
        ObservingSite site;
        site.observer = "Local";
        site.site = "athens";
        site.apertureMm = 200.0;
        dialog = std::make_unique<CollabDialog>(std::shared_ptr<LocalLunarSolver>{}, site, nullptr, root);
        dialog->serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
        dialog->setLocalContextProvider([this] {
            CollabLocalContext context;
            context.watchFolder = watchFolder;
            context.sourceName = QStringLiteral("Test source");
            return context;
        });
        CollabRecoveryBridge bridge;
        bridge.sendPendingFlash = [this] { if (lastFlash) std::exchange(lastFlash, {})(); };
        bridge.clipsBegun = [this] { return clips; };
        bridge.pendingClip = [this](uint64_t) { return pendingClip; };
        bridge.holdStatus = [this] {
            CollabHoldStoreStatus status;
            status.enabled = true;
            status.memorySeconds = memorySeconds;
            return status;
        };
        bridge.faintSearchDelay = [this] { return faintSearchDelay; };
        bridge.requestRecoveryCheck = [this](CollabRecoveryRequest request) { checks.append(request); return true; };
        bridge.promoteClip = [this](EventClip clip, std::optional<LockedLunarSolve>) {
            if (monitoringEnded) return false;
            promoted = std::move(clip);
            return true;
        };
        bridge.requestNoticeHold = [this](const QString& owner, auto, auto, double) { held.insert(owner); return true; };
        bridge.cancelNoticeHold = [this](const QString& owner) { held.remove(owner); };
        bridge.keepUntilWatchEnds = [this](const QString& owner) { heldUntilTheEnd.append(owner); return QStringLiteral("cache/hold-1"); };
        dialog->setRecoveryBridge(std::move(bridge));
    }
    [[nodiscard]] QPushButton* button(const char* name) const { return dialog->findChild<QPushButton*>(QLatin1String(name)); }

    void askToJoin(const QString& url, const QString& invite)
    {
        dialog->findChild<QLineEdit*>(QStringLiteral("collabClientUrl"))->setText(url);
        dialog->findChild<QLineEdit*>(QStringLiteral("collabClientInvite"))->setText(invite);
        button("collabClientJoinBtn")->click();
    }
    bool join(CollabClient& host, const QString& url)
    {
        askToJoin(url, inviteFor(host, QStringLiteral("local")));
        return approveJoins(host, [this] { return dialog->observerClient()->isLive() && dialog->acceptsNewDetections(); });
    }
    bool startHosting()
    {
        dialog->findChild<QSpinBox*>(QStringLiteral("collabHostPort"))->setValue(0);
        button("collabHostStartBtn")->click();
        return QTest::qWaitFor([this] { return dialog->hostClient()->isLive(); }, 10000);
    }
    void report(const QString& utc, double lat, double lon)
    {
        dialog->notifyImmediateFlashReport(utc, 33.0, 99.0, 3, lat, lon, 8.0, 11.4, FlashMoment{});
    }
    // The clip is solved and saved, as the session tells the window.
    void finishClip(uint64_t number, const QString& utc, double lat, double lon)
    {
        const QString folder = makeClip(watchFolder, QStringLiteral("clip-%1").arg(number));
        dialog->notifyLocalClipFinished(folder, utc, number);
        dialog->notifyLocalFlashClip(utc, 33.0, 99.0, 3, lat, lon, 8.0, 12.0, {number});
        dialog->notifyLocalClipSolved(number);
        pendingClip.clear();
    }
    [[nodiscard]] QString clientFile(const char* name) const { return dialog->clientSessionDir() + QLatin1Char('/') + QLatin1String(name); }
    [[nodiscard]] QStringList openReports() const { return {dialog->clientReportPath(), dialog->hostReportPath()}; }
};

#endif

} // namespace

// Takes the page that a button opens in place of the browser.
class OpenedPages : public QObject
{
    Q_OBJECT
public:
    OpenedPages() { QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "open"); }
    ~OpenedPages() override { QDesktopServices::unsetUrlHandler(QStringLiteral("file")); }
    QList<QUrl> urls;
public slots:
    void open(const QUrl& url) { urls.append(url); }
};

// Each test starts from empty settings of its own.
void clearSettings()
{
    QSettings saved;
    saved.clear();
    saved.sync();
}

// What the report says, without a server.
class CollabReportTests : public QObject
{
    Q_OBJECT

private slots:
    void init() { clearSettings(); }
    void theImageTrackAnswersForTheTimeOfTheFlash();
    void theReportSaysWhatThisStationDid_data();
    void theReportSaysWhatThisStationDid();
    void aRecoveredClipBelongsToItsOwnEvent();
    void anEventIsPlacedWhenItsPositionBecomesKnown();
    void aWatchWithoutAFolderNeverTouchesTheLastReport();
    void aReportIsWrittenAgainWithTheGroupsSection();
};

#ifdef SELENEWATCH_SERVER_EXE

// Every way in which an observer's watch ends.
class ObserverWatchEndTests : public QObject
{
    Q_OBJECT

private slots:
    void init() { clearSettings(); }
    void theObserversWatchEndsOnce_data();
    void theObserversWatchEndsOnce();
    void theLogSaysWhatWasNotSent();
    void aReportWaitsForTheConnectionUntilTheWatchEnds();
    void aReportThatCannotBeSavedIsKept();
    void bothMonitoringRunsGetTheSection();
};

// The work that had begun before the end.
class LastWorkTests : public QObject
{
    Q_OBJECT

private slots:
    void init() { clearSettings(); }
    void aFlashJustBeforeTheEndIsInTheReport_data();
    void aFlashJustBeforeTheEndIsInTheReport();
    void theFaintSearchLooksAtTheLastFramesFirst_data();
    void theFaintSearchLooksAtTheLastFramesFirst();
    void aCheckAndItsClipAreWaitedFor();
};

// Fix 3: a check belongs to one event, one group and one monitoring run.
class PartnerCheckTests : public QObject
{
    Q_OBJECT

private slots:
    void init() { clearSettings(); }
    void anEventIsReportedOrCheckedOnce();
    void aCheckWaitsForAnOwnClip_data();
    void aCheckWaitsForAnOwnClip();
    void aLateResultIsDropped_data();
    void aLateResultIsDropped();
    void theFramesStayUntilTheClipIsSaved_data();
    void theFramesStayUntilTheClipIsSaved();
    void aRawColourCameraOnlyReports();
    void aMemoryTooShortForLateReportsIsSaid_data();
    void aMemoryTooShortForLateReportsIsSaid();
    void theTabShowsWhatIsDone();
    void whatIsReadyWithoutAConnectionIsSentLater();
    void aFlashMissedWithoutAConnectionIsChecked();
    void everyClipHasItsOwnNotice();
    void everyMomentOfAClipIsTold();
    void aFlashReportedAtOnceIsNotReportedAgain();
};

// Stopping Monitoring while a partner's flash is checked, and what the real
// window tells a group about its own flashes.
class WindowCheckTests : public QObject
{
    Q_OBJECT

private slots:
    void init() { clearSettings(); }
    void stopWaitsForACheck_data();
    void stopWaitsForACheck();
    void onlyTheRealFlashIsAnnounced();
    void aFlashOnlyOfTheFaintSearchIsAnnounced();
    void aFaintFindAtTheVeryEndIsNotAnnounced();
};

// Every way in which a hosted watch ends.
class HostWatchEndTests : public QObject
{
    Q_OBJECT

private slots:
    void init() { clearSettings(); }
    void theHostsWatchEndsOnce_data();
    void theHostsWatchEndsOnce();
    void anExportThatArrivesLateChangesNothing();
    void aHostWhoObservesSendsTheLastReportBeforeClosing();
    void linksWorkInAFolderWithAnApostrophe();
    void closingTheProgramFinishesTheWatch();
};

#endif

void CollabReportTests::theImageTrackAnswersForTheTimeOfTheFlash()
{
    CollabImageTrack track;
    QVERIFY(!track.at(0, 1000));
    for (int second = 0; second <= 10; ++second) track.add(1, 100000 + second * 1000, {second * 2.0, -second * 1.0});
    QCOMPARE(track.at(1, 104000), QPointF(8.0, -4.0));
    QCOMPARE(track.at(1, 104500), QPointF(9.0, -4.5));
    QVERIFY(!track.at(1, 99999));             // Before the image was held.
    QCOMPARE(track.at(1, 111000), QPointF(20.0, -10.0)); // The next sample has not come yet.
    QVERIFY(!track.at(1, 114000));            // The camera has stopped.
    track.add(1, 120000, {50.0, 50.0});
    QVERIFY(!track.at(1, 115000));            // Nothing was held in the gap.
    QVERIFY(track.at(1, 104000));
    QVERIFY(!track.at(2, 104000));
    // Stabilization was lost and found a new reference.
    track.add(2, 121000, {0.0, 0.0});
    QVERIFY(!track.at(1, 104000));
    QVERIFY(!track.at(2, 104000));
    QVERIFY(track.at(2, 121000));
}

void CollabReportTests::theReportSaysWhatThisStationDid_data()
{
    QTest::addColumn<QString>("result");
    QTest::addColumn<bool>("confirmed");
    QTest::addColumn<bool>("inField");
    QTest::addColumn<QString>("bucket");
    QTest::addColumn<QString>("field");
    const QString mine = QStringLiteral("confirmed_with_my_evidence");
    const QString inspect = QStringLiteral("in_my_fov_inspect_manually");
    const QString other = QStringLiteral("outside_fov_or_offline");
    const QString yes = QStringLiteral("yes"), no = QStringLiteral("no");
    QTest::newRow("found, confirmed") << "supporting_signal" << true << true << mine << yes;
    QTest::newRow("found, unconfirmed") << "supporting_signal" << false << true << mine << yes;
    QTest::newRow("not seen, confirmed") << "checked_negative" << true << true << inspect << yes;
    QTest::newRow("not seen, unconfirmed") << "checked_negative" << false << true << inspect << yes;
    QTest::newRow("unclear, confirmed") << "inconclusive" << true << true << inspect << yes;
    QTest::newRow("unclear, unconfirmed") << "inconclusive" << false << true << inspect << yes;
    QTest::newRow("could not check, outside") << "unable_to_check" << true << false << other << no;
    QTest::newRow("could not check, inside") << "unable_to_check" << false << true << inspect << yes;
    QTest::newRow("nothing, inside") << "none" << true << true << inspect << yes;
    QTest::newRow("nothing, outside") << "none" << true << false << other << no;
}

void CollabReportTests::theReportSaysWhatThisStationDid()
{
    QFETCH(QString, result);
    QFETCH(bool, confirmed);
    QFETCH(bool, inField);
    QFETCH(QString, bucket);
    QFETCH(QString, field);
    QTemporaryDir dir;
    CollabSessionLogger logger(CollabSessionLogger::Mode::Client);
    QVERIFY(logger.startSession(dir.filePath("watch"), {}));

    CollabWatchRecord watch;
    watch.stationId = QStringLiteral("me");
    CollabEvent event;
    event.eventId = QStringLiteral("7");
    event.reports.append(flashReport(QStringLiteral("a"), isoUtc(), 10.0, -10.0));
    event.reports.last().stationId = QStringLiteral("a");
    event.reports.last().siteGroup = QStringLiteral("patras");
    if (confirmed)
    {
        event.reports.append(flashReport(QStringLiteral("b"), isoUtc(), 10.0, -10.0));
        event.reports.last().stationId = QStringLiteral("b");
        event.reports.last().siteGroup = QStringLiteral("crete");
    }
    if (result != QStringLiteral("none"))
    {
        CollabCheck check = finishedCheck(event.eventId, result);
        logger.recordCheckResult(check);
        check.stationId = watch.stationId;
        check.siteGroup = QStringLiteral("athens");
        event.checks.insert(watch.stationId, check);
    }
    // A partner that looked without a clear result, and two that did not look.
    for (const char* station : {"c", "d", "e"})
    {
        CollabCheck check = finishedCheck(event.eventId, station[0] == 'c' ? QStringLiteral("inconclusive") : QStringLiteral("unable_to_check"));
        check.stationId = QLatin1String(station);
        event.checks.insert(check.stationId, check);
    }
    watch.snapshot.events.append(event);
    logger.syncEventsFromSnapshot(watch.snapshot, watch.stationId, [inField](const QString&, double, double) {
        return CollabFieldAnswer{true, inField, inField ? std::optional(QPointF(320, 240)) : std::nullopt};
    });
    QString error;
    QVERIFY2(!logger.writeClientReport(watch, nullptr, error).isEmpty(), qPrintable(error));
    const auto row = csvRow(dir.filePath("watch/my_evidence.csv"), event.eventId);
    QCOMPARE(row.value("bucket"), bucket);
    QCOMPARE(row.value("my_contribution"), result);
    QCOMPARE(row.value("in_my_fov"), field);
    QCOMPARE(row.value("inconclusive_checks"), QStringLiteral("1"));
    QCOMPARE(row.value("unable_checks"), QStringLiteral("2"));
    QCOMPARE(logger.fieldText(event.eventId), inField ? QStringLiteral("In my field (320, 240)") : QStringLiteral("Outside my field"));
}

void CollabReportTests::aRecoveredClipBelongsToItsOwnEvent()
{
    QTemporaryDir dir;
    const QString watchFolder = dir.filePath("events/moon/s");
    CollabSessionLogger logger(CollabSessionLogger::Mode::Client);
    QVERIFY(logger.startSession(dir.filePath("watch"), {}));
    const QString recovered = makeClip(watchFolder, QStringLiteral("recovered"));
    const QString own = makeClip(watchFolder, QStringLiteral("own"));

    // An own flash one second from the partner's faint one that a check found.
    logger.recordOutgoingReport(QStringLiteral("mine"), QStringLiteral("immediate_locked"), isoUtc(1000), true, 1.0, 1.0, 9.0, 7);
    logger.recordReportAck(QStringLiteral("mine"), QStringLiteral("1"), false, {});
    logger.recordCheckResult(finishedCheck(QStringLiteral("2"), QStringLiteral("supporting_signal")));
    logger.recordLocalClipSaved(recovered, isoUtc(), 0, QStringLiteral("2"));
    logger.recordLocalClipSaved(own, isoUtc(9000), 7); // Playback: dated when it was saved.
    // Another flash of the same second, which was not reported.
    logger.recordLocalClipSaved(makeClip(watchFolder, QStringLiteral("other")), isoUtc(1000), 8);

    CollabWatchRecord watch;
    for (const char* id : {"1", "2"})
    {
        CollabEvent event;
        event.eventId = QLatin1String(id);
        event.reports.append(flashReport(QLatin1String(id), isoUtc(), 1.0, 1.0));
        watch.snapshot.events.append(event);
    }
    QString error;
    QStringList folders;
    QVERIFY2(!logger.writeClientReport(watch, &folders, error).isEmpty(), qPrintable(error));
    const QString csv = dir.filePath("watch/my_evidence.csv");
    QCOMPARE(QFileInfo(csvRow(csv, "1").value("clip_folder")).fileName(), QStringLiteral("own"));
    QCOMPARE(QFileInfo(csvRow(csv, "2").value("clip_folder")).fileName(), QStringLiteral("recovered"));
    QCOMPARE(folders, QStringList{QDir::cleanPath(watchFolder)});
    const auto summary = QJsonDocument::fromJson(readFile(watchFolder + "/collab_summary.json")).object();
    QCOMPARE(summary.value("clips").toArray().size(), 2);
}

void CollabReportTests::anEventIsPlacedWhenItsPositionBecomesKnown()
{
    QTemporaryDir dir;
    CollabSessionLogger logger(CollabSessionLogger::Mode::Client);
    QVERIFY(logger.startSession(dir.filePath("watch"), {}));
    CollabSnapshot snapshot;
    CollabEvent event;
    event.eventId = QStringLiteral("1");
    event.reports.append(flashReport(QStringLiteral("a"), isoUtc(), 10.0, -10.0));
    snapshot.events.append(event);

    CollabFieldAnswer answer;
    QString askedFor;
    const auto fieldOf = [&](const QString& utc, double, double) { askedFor = utc; return answer; };
    logger.syncEventsFromSnapshot(snapshot, QStringLiteral("me"), fieldOf);
    QCOMPARE(logger.fieldText(event.eventId), QStringLiteral("Unknown"));
    QCOMPARE(askedFor, event.reports.first().captureUtc);
    // The coordinates are locked later: the earlier flash is placed then.
    answer = {true, true, QPointF(12, 34)};
    logger.syncEventsFromSnapshot(snapshot, QStringLiteral("me"), fieldOf);
    QCOMPARE(logger.fieldText(event.eventId), QStringLiteral("In my field (12, 34)"));
    // The telescope moves on, which changes nothing for this flash.
    answer = {true, false, std::nullopt};
    logger.syncEventsFromSnapshot(snapshot, QStringLiteral("me"), fieldOf);
    QCOMPARE(logger.fieldText(event.eventId), QStringLiteral("In my field (12, 34)"));
}

void CollabReportTests::aWatchWithoutAFolderNeverTouchesTheLastReport()
{
    QTemporaryDir dir;
    CollabSessionLogger logger(CollabSessionLogger::Mode::Client);
    QVERIFY(logger.startSession(dir.filePath("first"), {}));
    QString error;
    const QString first = logger.writeClientReport({}, nullptr, error);
    QVERIFY(!first.isEmpty());
    const QByteArray before = readFile(first);
    QVERIFY(writeFile(dir.filePath("blocked"), "a file, so no folder can be made below it"));
    QVERIFY(!logger.startSession(dir.filePath("blocked/second"), {}));
    QVERIFY(logger.lastReportPath().isEmpty());
    QVERIFY(logger.writeClientReport({}, nullptr, error).isEmpty());
    QCOMPARE(readFile(first), before);
}

// A group watch ended after the monitoring run it was linked to.
void CollabReportTests::aReportIsWrittenAgainWithTheGroupsSection()
{
    QTemporaryDir dir;
    const QString folder = dir.filePath("events/moon/s");
    QVERIFY(writeFile(folder + "/session.txt", "mode=moon_flashes\nstarted_utc=2026-12-22T12:00:00Z\n"));
    QVERIFY(writeFile(folder + "/candidates.txt", "# none\n"));
    QString error;
    const QString page = writeNightlyReport(folder, error);
    QVERIFY2(!page.isEmpty(), qPrintable(error));
    QVERIFY(!readFile(page).contains("Collaborative Watch"));
    CollabSessionLogger logger(CollabSessionLogger::Mode::Client);
    QVERIFY(logger.startSession(dir.filePath("watch"), {}));
    CollabLocalContext context;
    context.watchFolder = folder;
    logger.updateLocalContext(context);
    QStringList folders;
    CollabWatchRecord watch;
    watch.snapshot.group.name = QStringLiteral("Test Watch");
    QVERIFY(!logger.writeClientReport(watch, &folders, error).isEmpty());
    QCOMPARE(folders, QStringList{QDir::cleanPath(folder)});

    QObject receiver;
    int ready = 0;
    Session::Notifications notices;
    notices.reportReady = [&ready](QString, QString) { ++ready; };
    Session session(&receiver, dir.path(), std::move(notices));
    session.rewriteReport(folder);
    QTRY_VERIFY_WITH_TIMEOUT(readFile(page).contains("Collaborative Watch"), 5000);
    QTest::qWait(50);
    QCOMPARE(ready, 0); // It is not the end of a monitoring run.
}

#ifdef SELENEWATCH_SERVER_EXE

void ObserverWatchEndTests::theObserversWatchEndsOnce_data()
{
    QTest::addColumn<QString>("how");
    for (const char* how : {"disconnect", "the host closes the group", "the host removes the station", "exit", "the host is gone"})
        QTest::newRow(how) << QString::fromLatin1(how);
}

// The group is closed, and a flash of its last moments is measured after that.
void ObserverWatchEndTests::theLogSaysWhatWasNotSent()
{
    RemoteGroup group;
    QVERIFY(group.open());
    Station station;
    QVERIFY(station.join(group.host, group.server.localUrl()));
    QSignalSpy ready(station.dialog.get(), &CollabDialog::watchReportReady);
    station.clips = 1;
    station.pendingClip = QStringLiteral("saving a flash clip");
    group.host.closeGroup([](bool, const QString&) {});
    QTRY_COMPARE_WITH_TIMEOUT(station.dialog->observerClient()->connectionState(), CollabConnectionState::Closed, 5000);
    station.finishClip(1, isoUtc(), 18.5, -24.0);
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 9000);

    const QByteArray log = readFile(station.clientFile("client_session.jsonl"));
    QCOMPARE(log.count("\"local_report_made\""), 1);
    QCOMPARE(log.count("\"local_message_not_sent\""), 1);
    QVERIFY(log.contains("the group is closed"));
    QVERIFY(!log.contains("local_report_acked"));
}

// The connection does not return before the watch is over.
void ObserverWatchEndTests::aReportWaitsForTheConnectionUntilTheWatchEnds()
{
    RemoteGroup group;
    QVERIFY(group.open());
    BadLine line;
    QVERIFY(line.open(group.server.localUrl()));
    Station station;
    CollabDialog& dialog = *station.dialog;
    dialog.setFinishLimit(std::chrono::milliseconds{1500});
    QVERIFY(station.join(group.host, line.url()));
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    QSignalSpy finishing(&dialog, &CollabDialog::finishingChanged);
    QVERIFY(line.setState(BadLine::State::Cut));
    QTRY_COMPARE_WITH_TIMEOUT(dialog.observerClient()->connectionState(), CollabConnectionState::Reconnecting, 5000);
    station.report(isoUtc(), 18.5, -24.0);

    station.button("collabClientDisconnectBtn")->click();
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 5000);
    QVERIFY(finishing.first().first().toString().contains(QStringLiteral("waiting for the connection to send")));
    const QByteArray log = readFile(station.clientFile("client_session.jsonl"));
    QCOMPARE(log.count("\"local_message_waits_for_connection\""), 1);
    QCOMPARE(log.count("\"local_message_not_sent\""), 1);
    QVERIFY(log.contains("the connection did not return before the watch ended"));
    QVERIFY(readFile(station.clientFile("client_report.html")).contains("That Did Not Reach the Group"));
}

void ObserverWatchEndTests::theObserversWatchEndsOnce()
{
    QFETCH(QString, how);
    RemoteGroup group;
    QVERIFY(group.open());
    Station station;
    CollabDialog& dialog = *station.dialog;
    dialog.setFinishLimit(std::chrono::milliseconds{4000});
    QVERIFY(!station.button("collabClientReportBtn")->isEnabled());
    QVERIFY(station.join(group.host, group.server.localUrl()));
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    QSignalSpy ended(&dialog, &CollabDialog::watchesEnded);

    // During the watch there is no report to open, and none is written.
    station.report(isoUtc(), 18.5, -24.0);
    QTRY_VERIFY_WITH_TIMEOUT(!dialog.observerClient()->snapshot().events.isEmpty(), 5000);
    const QString eventId = dialog.observerClient()->snapshot().events.first().eventId;
    QVERIFY(!station.button("collabClientReportBtn")->isEnabled());
    QVERIFY(!QFileInfo::exists(station.clientFile("client_report.html")));

    const bool gone = how == "the host is gone";
    if (gone) group.server.stop();
    if (how == "disconnect" || gone) station.button("collabClientDisconnectBtn")->click();
    else if (how == "exit") QVERIFY(dialog.endWatches());
    else if (how == "the host closes the group") group.host.closeGroup([](bool, const QString&) {});
    else group.host.revokeMember(dialog.observerClient()->stationId());

    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 9000);
    QCOMPARE(ready.first().at(0).toString(), station.clientFile("client_report.html"));
    QCOMPARE(ready.first().at(1).toBool(), false);
    QVERIFY(!dialog.acceptsNewDetections());
    if (how == "exit") QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 3000);
    if (how == "disconnect" || how == "exit" || gone)
        QCOMPARE(dialog.observerClient()->connectionState(), CollabConnectionState::Offline);

    const auto row = csvRow(station.clientFile("my_evidence.csv"), eventId);
    QCOMPARE(row.value("my_contribution"), QStringLiteral("reported"));

    // Opening the report opens it. It does not write it.
    QMap<QString, QByteArray> before;
    for (const char* name : {"client_report.html", "my_evidence.csv", "evidence_index.json", "client_session.jsonl"})
        before.insert(name, readFile(station.clientFile(name)));
    before.insert("summary", readFile(station.watchFolder + "/collab_summary.json"));
    QVERIFY(!before.value("summary").isEmpty());
    QTRY_VERIFY(station.button("collabClientReportBtn")->isEnabled());
    OpenedPages opened;
    station.button("collabClientReportBtn")->click();
    QCOMPARE(opened.urls, QList<QUrl>{QUrl::fromLocalFile(station.clientFile("client_report.html"))});
    QTest::qWait(300);
    for (const char* name : {"client_report.html", "my_evidence.csv", "evidence_index.json", "client_session.jsonl"})
        QCOMPARE(readFile(station.clientFile(name)), before.value(name));
    QCOMPARE(readFile(station.watchFolder + "/collab_summary.json"), before.value("summary"));
    QCOMPARE(ready.count(), 1);
}

// Feature-126: the search decides more than a second after a flash. A flash from
// before the end is still told to the group, one from after it is not.
void LastWorkTests::theFaintSearchLooksAtTheLastFramesFirst_data()
{
    QTest::addColumn<bool>("locked"); // Its position is known at once, or only after its clip.
    QTest::newRow("position known") << true;
    QTest::newRow("position after the clip") << false;
}

void LastWorkTests::theFaintSearchLooksAtTheLastFramesFirst()
{
    QFETCH(bool, locked);
    RemoteGroup group;
    QVERIFY(group.open());
    Station station;
    CollabDialog& dialog = *station.dialog;
    station.clips = 4;
    station.faintSearchDelay = std::chrono::milliseconds{2000};
    QVERIFY(station.join(group.host, group.server.localUrl()));
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);

    const QString utc = isoUtc();
    station.button("collabClientDisconnectBtn")->click();
    QTest::qWait(700);
    QCOMPARE(ready.count(), 0);
    // The clip of this flash did not exist yet when the watch ended.
    const FlashMoment before{5, 100}, after{6, 200};
    station.clips = 6;
    if (locked)
    {
        dialog.notifyImmediateFlashReport(utc, 33.0, 66.0, 2, 18.5, -24.0, 8.0, 9.4, before);
        dialog.notifyImmediateFlashReport(isoUtc(), 33.0, 66.0, 2, 40.0, 30.0, 8.0, 9.4, after);
        QVERIFY(dialog.reportedAtOnce(before));
        QVERIFY(!dialog.reportedAtOnce(after));
        // The clip has the same flash, and the group knows it.
        dialog.notifyLocalFlashClip(utc, 33.0, 66.0, 2, 18.5, -24.0, 8.0, 9.4, before);
    }
    else
    {
        dialog.notifyLocalFlashCandidate(utc, 33.0, before);
        dialog.notifyLocalFlashCandidate(isoUtc(), 33.0, after);
        station.pendingClip = QStringLiteral("saving a flash clip");
        QTest::qWait(1800);
        QCOMPARE(ready.count(), 0);
        QCOMPARE(dialog.observerClient()->localNoticesSent(), 1);
        const QString folder = makeClip(station.watchFolder, QStringLiteral("clip-5"));
        dialog.notifyLocalClipFinished(folder, utc, 5);
        dialog.notifyLocalFlashClip(utc, 33.0, 66.0, 2, 18.5, -24.0, 8.0, 9.4, before);
        dialog.notifyLocalFlashClip(isoUtc(), 33.0, 66.0, 2, 40.0, 30.0, 8.0, 9.4, after);
        dialog.notifyLocalClipSolved(5);
        station.pendingClip.clear();
    }
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 6000);
    QVERIFY(!readFile(station.clientFile("client_report.html")).contains("Not included"));
    group.host.refreshSnapshot([] {});
    QTRY_COMPARE_WITH_TIMEOUT(group.host.snapshot().events.size(), 1, 3000);
    QCOMPARE(group.host.snapshot().events.first().reports.size(), 1);
    const auto row = csvRow(station.clientFile("my_evidence.csv"), group.host.snapshot().events.first().eventId);
    QCOMPARE(row.value("my_contribution"), QStringLiteral("reported"));
}

void LastWorkTests::aFlashJustBeforeTheEndIsInTheReport_data()
{
    QTest::addColumn<QString>("solve");
    for (const char* solve : {"fast", "slow", "longer than the limit", "finish now"})
        QTest::newRow(solve) << QString::fromLatin1(solve);
}

void LastWorkTests::aFlashJustBeforeTheEndIsInTheReport()
{
    QFETCH(QString, solve);
    RemoteGroup group;
    QVERIFY(group.open());
    Station station;
    CollabDialog& dialog = *station.dialog;
    station.clips = 4; // Clips of an earlier monitoring run.
    QVERIFY(station.join(group.host, group.server.localUrl()));
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    if (solve == "longer than the limit") dialog.setFinishLimit(std::chrono::milliseconds{1200});

    const QString utc = isoUtc();
    auto* disconnect = station.button("collabClientDisconnectBtn");
    if (solve == "fast")
    {
        // Measured with locked coordinates, and sent when the watch ends.
        station.lastFlash = [&] { station.report(utc, 18.5, -24.0); };
        disconnect->click();
    }
    else
    {
        station.clips = 5;
        station.pendingClip = QStringLiteral("saving a flash clip");
        disconnect->click();
        QCOMPARE(disconnect->text(), QStringLiteral("Finish Now"));
        QVERIFY(!station.button("collabClientJoinBtn")->isEnabled());
        QVERIFY(!dialog.acceptsNewDetections());
        QVERIFY(dialog.observerClient()->isLive());
        // Clips that do not belong to this watch: one from before it, and one
        // begun after its end.
        dialog.notifyLocalFlashClip(utc, 33, 99, 3, 1.0, 1.0, 8, 12, {4});
        dialog.notifyLocalFlashClip(utc, 33, 99, 3, 2.0, 2.0, 8, 12, {6});
        QTest::qWait(700);
        QCOMPARE(ready.count(), 0);
        if (solve == "slow") station.finishClip(5, utc, 18.5, -24.0);
        else if (solve == "finish now") disconnect->click();
    }
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 5000);
    QCOMPARE(dialog.observerClient()->connectionState(), CollabConnectionState::Offline);
    QCOMPARE(disconnect->text(), QStringLiteral("Disconnect"));

    const QByteArray html = readFile(station.clientFile("client_report.html"));
    const bool complete = solve == "fast" || solve == "slow";
    QCOMPARE(html.contains("Not included: saving a flash clip"), !complete);
    QTest::qWait(200);
    group.host.refreshSnapshot([] {});
    QTRY_COMPARE_WITH_TIMEOUT(group.host.snapshot().events.size(), complete ? 1 : 0, 3000);
    const auto row = csvRow(station.clientFile("my_evidence.csv"),
        complete ? group.host.snapshot().events.first().eventId : QString{});
    QCOMPARE(row.value("my_contribution"), complete ? QStringLiteral("reported") : QString{});
    if (solve == "slow") QCOMPARE(QFileInfo(row.value("clip_folder")).fileName(), QStringLiteral("clip-5"));

    // The clip is ready after all: the saved report stays as it is.
    if (!complete)
    {
        station.finishClip(5, utc, 18.5, -24.0);
        QTest::qWait(400);
        QCOMPARE(readFile(station.clientFile("client_report.html")), html);
    }
}

void LastWorkTests::aCheckAndItsClipAreWaitedFor()
{
    RemoteGroup group;
    QVERIFY(group.open());
    CollabClient partner;
    QVERIFY(joinPartner(partner, group.host, group.server.localUrl()));
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.join(group.host, group.server.localUrl()));
    dialog.setRecoveryReadiness(true, true);
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    QTest::qWait(300);
    const QString utc = isoUtc(-3000);
    partner.postReport(flashReport(QStringLiteral("p-1"), utc, 10.0, -10.0));
    QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 1, 12000);

    station.button("collabClientDisconnectBtn")->click();
    QTest::qWait(700);
    QCOMPARE(ready.count(), 0);
    CollabRecoveryOutcome outcome;
    outcome.checkId = station.checks.first().checkId;
    outcome.eventId = station.checks.first().eventId;
    outcome.result = QStringLiteral("supporting_signal");
    outcome.peakSigma = 6.0;
    outcome.limitSigma = 4.0;
    outcome.controlMaxSigma = 2.0;
    outcome.clipWanted = true;
    outcome.promotedClip = EventClip{};
    dialog.onRecoveryCheckFinished(outcome);
    QVERIFY(station.promoted.has_value());
    QTest::qWait(700);
    QCOMPARE(ready.count(), 0);
    dialog.notifyLocalClipFinished(makeClip(station.watchFolder, QStringLiteral("recovered")), utc, 0, outcome.eventId);
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 5000);
    const auto row = csvRow(station.clientFile("my_evidence.csv"), outcome.eventId);
    QCOMPARE(row.value("bucket"), QStringLiteral("confirmed_with_my_evidence"));
    QCOMPARE(row.value("my_contribution"), QStringLiteral("supporting_signal"));
    QCOMPARE(QFileInfo(row.value("clip_folder")).fileName(), QStringLiteral("recovered"));
    QTRY_VERIFY_WITH_TIMEOUT(!group.host.snapshot().events.first().checks.isEmpty(), 3000);
    partner.disconnectSession();
}

// A partner and this station in one group, both ready.
struct SharedWatch
{
    RemoteGroup group;
    CollabClient partner;
    Station station;

    bool open()
    {
        if (!group.open() || !joinPartner(partner, group.host, group.server.localUrl())
            || !station.join(group.host, group.server.localUrl())) return false;
        station.dialog->setRecoveryReadiness(true, true);
        return station.dialog->observerClient()->role() == CollabRole::Recover;
    }
    ~SharedWatch() { partner.disconnectSession(); }

    // The flash is old enough for the check to begin at once.
    void partnerReports(const char* id, const QString& utc, double lat = 10.0, double lon = -10.0)
    {
        partner.postReport(flashReport(QLatin1String(id), utc, lat, lon));
    }
    CollabRecoveryOutcome found(const CollabRecoveryRequest& request) const
    {
        CollabRecoveryOutcome outcome;
        outcome.checkId = request.checkId;
        outcome.eventId = request.eventId;
        outcome.result = QStringLiteral("supporting_signal");
        outcome.peakSigma = 6.0;
        outcome.clipWanted = true;
        outcome.promotedClip = EventClip{};
        return outcome;
    }
    bool dropped(const char* reason) const
    {
        const QByteArray log = readFile(station.clientFile("client_session.jsonl"));
        return log.contains("local_check_dropped") && log.contains(reason);
    }
    // What the server has of this station's checks.
    int checksSent()
    {
        group.host.refreshSnapshot([] {});
        QTest::qWait(400);
        int count = 0;
        for (const auto& event : group.host.snapshot().events) count += static_cast<int>(event.checks.size());
        return count;
    }
};

void PartnerCheckTests::anEventIsReportedOrCheckedOnce()
{
    SharedWatch watch;
    QVERIFY(watch.open());
    // Both saw the flash. The partner's report is here first, and ours is
    // answered during the three seconds in which the check waits for frames.
    const QString utc = isoUtc();
    watch.partnerReports("p-1", utc);
    auto* client = watch.station.dialog->observerClient();
    QTRY_COMPARE_WITH_TIMEOUT(client->snapshot().events.size(), 1, 5000);
    watch.station.report(utc, 10.0, -10.0);
    QTRY_VERIFY_WITH_TIMEOUT(watch.dropped("own_report"), 5000);
    QTest::qWait(3200);
    QCOMPARE(watch.station.checks.size(), 0);
    QCOMPARE(watch.checksSent(), 0);
}

void PartnerCheckTests::aCheckWaitsForAnOwnClip_data()
{
    QTest::addColumn<bool>("solved");
    QTest::newRow("the clip is solved") << true;
    QTest::newRow("the clip cannot be solved") << false;
}

void PartnerCheckTests::aCheckWaitsForAnOwnClip()
{
    QFETCH(bool, solved);
    SharedWatch watch;
    QVERIFY(watch.open());
    Station& station = watch.station;
    const QString utc = isoUtc(-5000);
    // Detected before the lock, so the clip is still being solved.
    station.clips = 1;
    station.dialog->notifyLocalFlashCandidate(utc, 33.0, {1});
    watch.partnerReports("p-1", utc);
    QTRY_VERIFY_WITH_TIMEOUT(!station.dialog->observerClient()->snapshot().events.isEmpty(), 5000);
    QTest::qWait(600);
    QCOMPARE(station.checks.size(), 0);
    QCOMPARE(station.held.size(), 1); // The frames are kept while it waits.

    if (solved)
    {
        station.finishClip(1, utc, 10.0, -10.0);
        QTRY_VERIFY_WITH_TIMEOUT(watch.dropped("own_report"), 5000);
        QCOMPARE(station.checks.size(), 0);
        QCOMPARE(station.held.size(), 0);
    }
    else
    {
        station.dialog->notifyLocalClipSolved(1);
        QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 1, 2000);
    }
}

void PartnerCheckTests::aLateResultIsDropped_data()
{
    QTest::addColumn<QString>("how");
    for (const char* how : {"Monitoring ended", "the clip has no watch", "another group", "an own report"})
        QTest::newRow(how) << QString::fromLatin1(how);
}

void PartnerCheckTests::aLateResultIsDropped()
{
    QFETCH(QString, how);
    SharedWatch watch;
    QVERIFY(watch.open());
    Station& station = watch.station;
    const QString utc = isoUtc(-5000);
    watch.partnerReports("p-1", utc);
    QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 1, 5000);
    const CollabRecoveryOutcome late = watch.found(station.checks.first());

    if (how == "another group")
    {
        // Every group numbers its events from the same number.
        station.dialog->finishWatchesNow();
        station.button("collabClientDisconnectBtn")->click();
        station.button("collabClientDisconnectBtn")->click();
        QTRY_COMPARE_WITH_TIMEOUT(station.dialog->observerClient()->connectionState(), CollabConnectionState::Offline, 5000);
        RemoteGroup second;
        CollabClient partner;
        QVERIFY(second.open());
        QVERIFY(joinPartner(partner, second.host, second.server.localUrl()));
        QVERIFY(station.join(second.host, second.server.localUrl()));
        station.dialog->setRecoveryReadiness(true, true);
        partner.postReport(flashReport(QStringLiteral("q-1"), isoUtc(-5000), 40.0, 40.0));
        QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 2, 5000);
        QCOMPARE(station.checks.last().eventId, late.eventId);
        station.dialog->onRecoveryCheckFinished(late);
        QVERIFY(!station.promoted);
        second.host.refreshSnapshot([] {});
        QTest::qWait(500);
        QVERIFY(second.host.snapshot().events.first().checks.isEmpty());
        // The check of this group still counts.
        station.dialog->onRecoveryCheckFinished(watch.found(station.checks.last()));
        QVERIFY(station.promoted.has_value());
        QTRY_VERIFY_WITH_TIMEOUT(!second.host.snapshot().events.first().checks.isEmpty(), 5000);
        partner.disconnectSession();
        return;
    }
    if (how == "Monitoring ended") station.dialog->setRecoveryReadiness(false, true);
    if (how == "the clip has no watch") station.monitoringEnded = true;
    if (how == "an own report")
    {
        station.report(utc, 10.0, -10.0);
        QTRY_VERIFY_WITH_TIMEOUT(watch.group.host.snapshot().events.first().reports.size() == 2, 5000);
        QTest::qWait(300);
    }
    station.dialog->onRecoveryCheckFinished(late);
    QVERIFY(!station.promoted);
    QVERIFY(watch.dropped(how == "an own report" ? "own_report" : "monitoring_ended"));
    QCOMPARE(watch.checksSent(), 0);
}

void PartnerCheckTests::theFramesStayUntilTheClipIsSaved_data()
{
    QTest::addColumn<QString>("result");
    QTest::addColumn<QString>("clip"); // What becomes of it.
    QTest::newRow("nothing found") << "checked_negative" << "none";
    QTest::newRow("a flash, saved") << "supporting_signal" << "saved";
    QTest::newRow("a possible flash, saved") << "inconclusive" << "saved";
    QTest::newRow("a flash, not saved") << "supporting_signal" << "not saved";
    QTest::newRow("a flash, not loaded") << "supporting_signal" << "not loaded";
}

void PartnerCheckTests::theFramesStayUntilTheClipIsSaved()
{
    QFETCH(QString, result);
    QFETCH(QString, clip);
    SharedWatch watch;
    QVERIFY(watch.open());
    Station& station = watch.station;
    const QString utc = isoUtc();
    watch.partnerReports("p-1", utc);
    // At once, three seconds before the search.
    QTRY_COMPARE_WITH_TIMEOUT(station.held.size(), 1, 2500);
    QCOMPARE(station.checks.size(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 1, 5000);
    const QString frames = *station.held.cbegin();
    QCOMPARE(station.checks.first().frameOwner, frames);

    CollabRecoveryOutcome outcome = watch.found(station.checks.first());
    outcome.result = result;
    outcome.clipWanted = clip != "none";
    if (clip == "none" || clip == "not loaded") outcome.promotedClip.reset();
    station.dialog->onRecoveryCheckFinished(outcome);
    QCOMPARE(station.promoted.has_value(), clip == "saved" || clip == "not saved");
    QCOMPARE(station.held.contains(frames), clip != "none");
    if (clip == "saved" || clip == "not saved")
    {
        const QString folder = clip == "saved" ? makeClip(station.watchFolder, QStringLiteral("recovered")) : QString{};
        station.dialog->notifyLocalClipFinished(folder, utc, 0, outcome.eventId);
        QCOMPARE(station.held.contains(frames), clip == "not saved");
    }
    const bool lost = clip == "not saved" || clip == "not loaded";
    QCOMPARE(station.heldUntilTheEnd, lost ? QStringList{frames} : QStringList{});
    QCOMPARE(readFile(station.clientFile("client_session.jsonl")).contains("recovered_clip_not_saved"), lost);
    // The partners hear the result in any case, and only a clear one confirms.
    QCOMPARE(watch.checksSent(), 1);
    const CollabEvent event = watch.group.host.snapshot().events.first();
    QCOMPARE(event.checks.first().result, result);
}

// Feature-98: the My Station tab, with a real server and partner. Every step
// of the tasks has its own test in collab_station_tests.
void PartnerCheckTests::theTabShowsWhatIsDone()
{
    SharedWatch watch;
    QVERIFY(watch.open());
    Station& station = watch.station;
    CollabDialog& dialog = *station.dialog;
    auto* tasks = dialog.findChild<QTableWidget*>(QStringLiteral("collabTasks"));
    auto* highlights = dialog.findChild<QListWidget*>(QStringLiteral("collabHighlights"));
    auto* history = dialog.findChild<QTableWidget*>(QStringLiteral("collabHistory"));
    auto* filter = dialog.findChild<QComboBox*>(QStringLiteral("collabHistoryFilter"));
    auto* underMap = dialog.findChild<QLabel*>(QStringLiteral("collabPresentTask"));
    QVERIFY(tasks && highlights && history && filter && underMap);
    const auto step = [&](int row) { return row < tasks->rowCount() ? tasks->item(row, 1)->text() : QString{}; };
    // The rows of one category, the newest first.
    const auto shown = [&](const char* category) {
        filter->setCurrentText(QLatin1String(category));
        QStringList rows;
        for (int row = 0; row < history->rowCount(); ++row)
            rows.append(history->item(row, 2)->text() + QStringLiteral(" | ") + history->item(row, 3)->text());
        return rows;
    };
    QTRY_COMPARE_WITH_TIMEOUT(underMap->text(), QStringLiteral("Ready to check partners' flashes"), 2000);
    QCOMPARE(highlights->item(0)->text(), QStringLiteral("None yet"));

    // A partner's faint flash, found in our frames.
    const QString utc = isoUtc();
    watch.partner.postNotice(QStringLiteral("p-1"), utc, 33.0, 50.0);
    QTRY_COMPARE_WITH_TIMEOUT(step(0), QStringLiteral("Keeping our frames, waiting for its position"), 5000);
    QVERIFY(underMap->text().startsWith(QStringLiteral("Flash of Partner, ")));
    watch.partnerReports("p-1", utc);
    QTRY_COMPARE_WITH_TIMEOUT(step(0), QStringLiteral("Waiting for our frames after the flash"), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(step(0), QStringLiteral("Searching our frames"), 5000);
    CollabRecoveryOutcome found = watch.found(station.checks.first());
    found.checkedStartUtc = isoUtc(-2000); // Without a search there is no strength either.
    found.checkedEndUtc = isoUtc();
    dialog.onRecoveryCheckFinished(found);
    QTRY_COMPARE_WITH_TIMEOUT(step(0), QStringLiteral("Found, saving the clip"), 5000);
    dialog.notifyLocalClipFinished(makeClip(station.watchFolder, QStringLiteral("recovered")), utc, 0, found.eventId);
    QTRY_COMPARE_WITH_TIMEOUT(step(0), QStringLiteral("Found, clip saved"), 2000);
    QCOMPARE(tasks->rowCount(), 1);
    const QString find = QStringLiteral("EV-%1 · you found the faint flash of Partner · 6.0σ · clip saved").arg(found.eventId);
    QTRY_COMPARE_WITH_TIMEOUT(highlights->item(0)->text(), find, 5000);
    QCOMPARE(dialog.findChild<QLabel*>(QStringLiteral("collabFaintFinds"))->text(), QStringLiteral("Faint finds: 1"));

    // Our own flash, which the partner reports too.
    const QString second = isoUtc();
    station.clips = 1;
    dialog.notifyLocalFlashCandidate(second, 33.0, {1});
    QTRY_COMPARE_WITH_TIMEOUT(step(1), QStringLiteral("Saving the clip"), 5000);
    station.finishClip(1, second, 40.0, 30.0);
    QTRY_VERIFY_WITH_TIMEOUT(step(1).startsWith(QStringLiteral("Reported as EV-")) && step(1).endsWith(QStringLiteral(", clip saved")), 5000);
    watch.partnerReports("p-2", second, 40.0, 30.0);
    QTRY_VERIFY_WITH_TIMEOUT(highlights->item(0)->text().contains(QStringLiteral("confirmed by 2 sites · 40.0°N, 30.0°E · you reported it")), 5000);
    QCOMPARE(highlights->count(), 2);

    QTRY_COMPARE_WITH_TIMEOUT(shown("Highlights").size(), 2, 2000);
    QCOMPARE(shown("Checks").size(), 1);
    QVERIFY2(shown("Checks").first().contains(QStringLiteral("flash of Partner | Found")), qPrintable(shown("Checks").first()));
    QCOMPARE(shown("My flashes").size(), 2);
    QCOMPARE(shown("Clips").size(), 2);
    QCOMPARE(shown("Problems").size(), 0);
    // Our own messages come back from the server. They are not listed twice.
    const QStringList group = shown("Group");
    QCOMPARE(group.filter(QStringLiteral("Reported EV-")).size(), 2);
    QCOMPARE(group.filter(QStringLiteral("Announced a flash")).size(), 1);

    // A click shows the flash in Live Events and on the map.
    emit highlights->itemClicked(highlights->item(1));
    auto* events = dialog.findChild<QTableWidget*>(QStringLiteral("collabEventsTable"));
    QCOMPARE(events->item(events->selectionModel()->selectedRows().first().row(), 0)->data(Qt::UserRole).toString(), found.eventId);

    // What was seen stays until the next group.
    station.button("collabClientDisconnectBtn")->click();
    QTRY_COMPARE_WITH_TIMEOUT(dialog.observerClient()->connectionState(), CollabConnectionState::Offline, 10000);
    QTest::qWait(600);
    QCOMPARE(highlights->item(1)->text(), find);
    RemoteGroup next;
    QVERIFY(next.open());
    QVERIFY(station.join(next.host, next.server.localUrl()));
    QTRY_COMPARE_WITH_TIMEOUT(highlights->item(0)->text(), QStringLiteral("None yet"), 2000);
    QCOMPARE(highlights->count(), 1);
    QCOMPARE(shown("Checks").size() + shown("Clips").size(), 0);
}

// The line to the server is cut for a moment while a check and an own flash finish.
void PartnerCheckTests::whatIsReadyWithoutAConnectionIsSentLater()
{
    RemoteGroup group;
    QVERIFY(group.open());
    BadLine line;
    QVERIFY(line.open(group.server.localUrl()));
    CollabClient partner;
    QVERIFY(joinPartner(partner, group.host, group.server.localUrl()));
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.join(group.host, line.url()));
    dialog.setRecoveryReadiness(true, true);
    partner.postReport(flashReport(QStringLiteral("p-1"), isoUtc(-3000), 10.0, -10.0));
    QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 1, 8000);

    QVERIFY(line.setState(BadLine::State::Cut));
    QTRY_COMPARE_WITH_TIMEOUT(dialog.observerClient()->connectionState(), CollabConnectionState::Reconnecting, 5000);
    CollabRecoveryOutcome outcome;
    outcome.checkId = station.checks.first().checkId;
    outcome.eventId = station.checks.first().eventId;
    outcome.result = QStringLiteral("checked_negative");
    dialog.onRecoveryCheckFinished(outcome);
    station.report(isoUtc(), 40.0, 30.0);
    auto* tasks = dialog.findChild<QTableWidget*>(QStringLiteral("collabTasks"));
    const auto step = [&](int row) { return row < tasks->rowCount() ? tasks->item(row, 1)->text() : QString{}; };
    QTRY_COMPARE_WITH_TIMEOUT(step(0), QStringLiteral("Not seen, waiting for the connection"), 2000);
    QTRY_COMPARE_WITH_TIMEOUT(step(1), QStringLiteral("Report waits for the connection"), 2000);
    QCOMPARE(group.host.snapshot().events.size(), 1);

    QVERIFY(line.setState(BadLine::State::Good));
    QTRY_COMPARE_WITH_TIMEOUT(group.host.snapshot().events.size(), 2, 12000);
    QTRY_COMPARE_WITH_TIMEOUT(group.host.snapshot().events.first().checks.size(), 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(step(1).startsWith(QStringLiteral("Reported as EV-")), 3000);
    // The server has the result a moment before its answer reaches the station.
    QTRY_COMPARE_WITH_TIMEOUT(step(0), QStringLiteral("Not seen"), 3000);
    const QByteArray log = readFile(station.clientFile("client_session.jsonl"));
    QCOMPARE(log.count("\"local_message_waits_for_connection\""), 2);
    QCOMPARE(log.count("\"local_message_not_sent\""), 0);
    QCOMPARE(log.count("\"local_report_acked\""), 1);
    QCOMPARE(log.count("\"local_check_sent\""), 1);
    partner.disconnectSession();
}

// Two partners' flashes while the line is cut: one is reported in that time, the other only announced.
void PartnerCheckTests::aFlashMissedWithoutAConnectionIsChecked()
{
    RemoteGroup group;
    QVERIFY(group.open());
    BadLine line;
    QVERIFY(line.open(group.server.localUrl()));
    CollabClient partner;
    QVERIFY(joinPartner(partner, group.host, group.server.localUrl()));
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.join(group.host, line.url()));
    dialog.setRecoveryReadiness(true, true);
    partner.postReport(flashReport(QStringLiteral("before"), isoUtc(-9000), 10.0, -10.0));
    QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 1, 8000);

    QVERIFY(line.setState(BadLine::State::Cut));
    QTRY_COMPARE_WITH_TIMEOUT(dialog.observerClient()->connectionState(), CollabConnectionState::Reconnecting, 5000);
    partner.postReport(flashReport(QStringLiteral("p-1"), isoUtc(-4000), 40.0, 30.0));
    const QString announced = isoUtc();
    partner.postNotice(QStringLiteral("p-2"), announced, 33.0, 50.0);
    QTRY_COMPARE_WITH_TIMEOUT(group.host.snapshot().events.size(), 2, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(partner.localNoticesSent(), 1, 5000);
    QCOMPARE(station.checks.size(), 1);

    QVERIFY(line.setState(BadLine::State::Good));
    QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 2, 12000);
    QCOMPARE(station.checks.last().observationId, QStringLiteral("p-1"));
    QVERIFY(station.held.contains(partner.stationId() + QStringLiteral(":p-2"))); // Its frames, until the position is known.
    partner.postReport(flashReport(QStringLiteral("p-2"), announced, -20.0, 10.0));
    QTRY_COMPARE_WITH_TIMEOUT(station.checks.size(), 3, 8000);
    QCOMPARE(station.checks.last().observationId, QStringLiteral("p-2"));
    partner.disconnectSession();
}

void PartnerCheckTests::aRawColourCameraOnlyReports()
{
    SharedWatch watch;
    QVERIFY(watch.open());
    Station& station = watch.station;
    station.dialog->setRecoveryReadiness(true, true, true);
    const auto labels = station.dialog->findChildren<QLabel*>();
    QVERIFY(std::any_of(labels.begin(), labels.end(), [](const QLabel* label) {
        return label->text().contains(QStringLiteral("not available for raw colour cameras")); }));
    watch.partnerReports("p-1", isoUtc(-5000));
    QTRY_COMPARE_WITH_TIMEOUT(station.dialog->observerClient()->snapshot().events.size(), 1, 5000);
    QTest::qWait(600);
    QCOMPARE(station.checks.size(), 0);
    QVERIFY(station.held.isEmpty());
    station.report(isoUtc(-9000), 40.0, 40.0);
    QTRY_COMPARE_WITH_TIMEOUT(watch.partner.snapshot().events.size(), 2, 5000);
}

// Feature-126: the faint search of a partner tells of a flash about 2 s after it.
void PartnerCheckTests::aMemoryTooShortForLateReportsIsSaid_data()
{
    QTest::addColumn<double>("seconds");
    QTest::addColumn<QString>("says");
    QTest::newRow("enough") << 10.0 << QStringLiteral("memory holds the last 10.0 s ·");
    QTest::newRow("too short") << 3.6 << QStringLiteral("memory holds the last 3.6 s, too short for some flashes of partners (5 s are needed)");
}

void PartnerCheckTests::aMemoryTooShortForLateReportsIsSaid()
{
    QFETCH(double, seconds);
    QFETCH(QString, says);
    SharedWatch watch;
    watch.station.memorySeconds = seconds;
    QVERIFY(watch.open());
    const auto* status = watch.station.dialog->findChild<QLabel*>(QStringLiteral("collabClientRecoveryStatus"));
    QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains(says), qPrintable(status->text()), 3000);
}

void PartnerCheckTests::everyClipHasItsOwnNotice()
{
    SharedWatch watch;
    QVERIFY(watch.open());
    CollabDialog& dialog = *watch.station.dialog;
    QSignalSpy announced(&watch.partner, &CollabClient::remoteNoticeReceived);
    QSignalSpy cancelled(&watch.partner, &CollabClient::remoteNoticeCancelled);
    watch.station.clips = 4;
    // Two spots in one moment of clip 1, and three clips before the first of them is solved.
    // All well under 9 seconds old: an older flash is not announced.
    dialog.notifyLocalFlashCandidate(isoUtc(-7000), 33.0, {1});
    dialog.notifyLocalFlashCandidate(isoUtc(-6900), 33.0, {1});
    const QString second = isoUtc(-6000);
    dialog.notifyLocalFlashCandidate(second, 33.0, {2});
    dialog.notifyLocalFlashCandidate(isoUtc(-3000), 33.0, {3});
    QTRY_COMPARE_WITH_TIMEOUT(announced.count(), 3, 5000);
    // The notices go out side by side, so they can arrive in another order.
    std::map<QString, QString> byTime;
    for (const auto& call : announced)
        byTime.emplace(call.at(0).value<CollabNotice>().captureUtc, call.at(0).value<CollabNotice>().observationId);
    const auto id = [&byTime](int i) { return std::next(byTime.begin(), i)->second; };

    // Clip 3 cannot be solved, clip 2 is solved, and clip 1 is not saved.
    dialog.notifyLocalClipSolved(3);
    QTRY_COMPARE_WITH_TIMEOUT(cancelled.count(), 1, 5000);
    QCOMPARE(cancelled.last().at(1).toString(), id(2));
    watch.station.finishClip(2, second, 10.0, -10.0);
    QTRY_COMPARE_WITH_TIMEOUT(watch.partner.snapshot().events.size(), 1, 5000);
    QCOMPARE(watch.partner.snapshot().events.first().reports.first().observationId, id(1));
    QCOMPARE(cancelled.count(), 1);
    dialog.notifyLocalClipFinished({}, isoUtc(-7000), 1);
    QTRY_COMPARE_WITH_TIMEOUT(cancelled.count(), 2, 5000);
    QCOMPARE(cancelled.last().at(1).toString(), id(0));
}

void PartnerCheckTests::everyMomentOfAClipIsTold()
{
    SharedWatch watch;
    QVERIFY(watch.open());
    CollabDialog& dialog = *watch.station.dialog;
    QSignalSpy announced(&watch.partner, &CollabClient::remoteNoticeReceived);
    QSignalSpy cancelled(&watch.partner, &CollabClient::remoteNoticeCancelled);
    watch.station.clips = 1;
    // One clip: a spot beside the Moon, a flash with a weaker spot 200 ms
    // before it, and a flash that was reported at once after a lock.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto at = [now](qint64 ms) {
        return QDateTime::fromMSecsSinceEpoch(now + ms, QTimeZone::UTC).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
    };
    dialog.notifyLocalFlashCandidate(at(-7000), 33.0, {1, 100});
    dialog.notifyLocalFlashCandidate(at(-5000), 33.0, {1, 160});
    QTRY_COMPARE_WITH_TIMEOUT(announced.count(), 2, 5000);
    dialog.notifyImmediateFlashReport(at(-3000), 33.0, 99.0, 3, 40.0, 40.0, 8.0, 11.4, {1, 220});

    dialog.notifyLocalFlashClip(at(-4800), 33.0, 99.0, 3, 10.0, -10.0, 8.0, 12.0, {1, 160}, 200);
    dialog.notifyLocalFlashClip(at(-3000), 33.0, 99.0, 3, 40.0, 40.0, 8.0, 12.0, {1, 220});
    dialog.notifyLocalClipSolved(1);
    QTRY_COMPARE_WITH_TIMEOUT(watch.partner.snapshot().events.size(), 2, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(cancelled.count(), 1, 5000);
    QTest::qWait(300);
    QStringList times;
    for (const auto& event : watch.partner.snapshot().events)
    {
        QCOMPARE(event.reports.size(), 1);
        times << event.reports.first().captureUtc;
        QVERIFY(event.reports.first().observationId != cancelled.first().at(1).toString());
    }
    times.sort();
    QCOMPARE(times, (QStringList{at(-4800), at(-3000)}));
    QCOMPARE(cancelled.count(), 1);
}

void PartnerCheckTests::aFlashReportedAtOnceIsNotReportedAgain()
{
    SharedWatch watch;
    QVERIFY(watch.open());
    Station& station = watch.station;
    station.clips = 2;
    const QString utc = isoUtc(-3000);
    station.dialog->notifyImmediateFlashReport(utc, 33.0, 99.0, 3, 10.0, -10.0, 8.0, 11.4, {1});
    station.finishClip(1, utc, 10.0, -10.0);
    // Detected before the lock, and written with it.
    station.finishClip(2, isoUtc(-500), 40.0, 40.0);
    QTRY_COMPARE_WITH_TIMEOUT(watch.partner.snapshot().events.size(), 2, 5000);
    QTest::qWait(500);
    for (const auto& event : watch.partner.snapshot().events) QCOMPARE(event.reports.size(), 1);
}

// Draws a grey field with noise. The flash is a spot of three frames.
struct DrawnFlash
{
    double height{150}, fwhm{3.7};
    int width{160}, tall{120}; // Of the picture.
};
bool drawRecording(const QString& path, int frames, int flashFrame, int frameMs, const DrawnFlash& drawn)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite)) return false;
    std::mt19937 random(95);
    std::normal_distribution<double> noise(0, 1.5);
    Frame frame;
    frame.width = drawn.width;
    frame.height = drawn.tall;
    frame.data.resize(static_cast<size_t>(drawn.width) * drawn.tall);
    frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1700000000};
    QString error;
    SerWriter writer(file);
    for (int i = 0; i < frames; ++i)
    {
        const bool flash = i >= flashFrame && i < flashFrame + 3;
        for (int y = 0; y < drawn.tall; ++y)
            for (int x = 0; x < drawn.width; ++x)
            {
                double value = 60 + noise(random);
                if (flash) value += drawn.height * std::exp(-2.7726 * ((x - 40) * (x - 40) + (y - 40) * (y - 40)) / (drawn.fwhm * drawn.fwhm));
                frame.data[static_cast<size_t>(y) * drawn.width + x] = static_cast<uint8_t>(std::clamp(std::round(value), 0.0, 255.0));
            }
        if (i == 0 && !writer.start(frame, "TEST: drawn flash", error)) return false;
        if (!writer.append(frame, error)) return false;
        frame.timestamp += std::chrono::milliseconds{frameMs};
        ++frame.frameIndex;
    }
    return writer.finish(error);
}

// The real window, as an observer of a group on another PC.
struct ObservingWindow
{
    QTemporaryDir directory;
    RemoteGroup group;
    CollabClient partner;
    std::unique_ptr<MainWindow> window;
    CollabDialog* dialog{nullptr};

    template <typename T> T* child(const char* name) const { return window->findChild<T*>(QLatin1String(name)); }
    bool open(int frames, int flashFrame, int frameMs, const DrawnFlash& drawn = {})
    {
        const QString recording = directory.filePath(QStringLiteral("flash.ser"));
        if (!drawRecording(recording, frames, flashFrame, frameMs, drawn)) return false;
        window = std::make_unique<MainWindow>(nullptr, directory.filePath(QStringLiteral("out")));
        window->setTestingTools(true);
        window->show();
        window->selectRecording(recording);
        if (!QTest::qWaitFor([&] { return child<QLabel>("fileLabel")->text().contains(QStringLiteral(" frames, ")); }, 5000)) return false;
        if (!group.open() || !joinPartner(partner, group.host, group.server.localUrl())) return false;
        openWatchTogether(*window);
        dialog = window->findChild<CollabDialog*>();
        dialog->findChild<QLineEdit*>(QStringLiteral("collabClientUrl"))->setText(group.server.localUrl());
        dialog->findChild<QLineEdit*>(QStringLiteral("collabClientInvite"))->setText(inviteFor(group.host, QStringLiteral("local")));
        dialog->findChild<QPushButton*>(QStringLiteral("collabClientJoinBtn"))->click();
        if (!approveJoins(group.host, [this] { return dialog->acceptsNewDetections() && dialog->observerClient()->isLive(); })) return false;
        child<QPushButton>("startButton")->click();
        if (!QTest::qWaitFor([&] { return child<QPushButton>("monitoringButton")->isEnabled(); }, 5000)) return false;
        child<QPushButton>("monitoringButton")->click();
        return QTest::qWaitFor([&] { return monitoring(); }, 5000);
    }
    [[nodiscard]] bool monitoring() const { return child<QPushButton>("monitoringButton")->text().startsWith(QStringLiteral("Stop")); }
    ~ObservingWindow() { partner.disconnectSession(); }
};

void WindowCheckTests::stopWaitsForACheck_data()
{
    QTest::addColumn<QString>("how");
    for (const char* how : {"the check finishes", "Stop now", "the position does not come"})
        QTest::newRow(how) << QString::fromLatin1(how);
}

void WindowCheckTests::stopWaitsForACheck()
{
    QFETCH(QString, how);
    ObservingWindow observer;
    QVERIFY(observer.open(200, 5000, 500));
    CollabDialog& dialog = *observer.dialog;
    // The search itself is replaced, so that the test decides when it ends.
    QList<CollabRecoveryRequest> checks;
    CollabRecoveryBridge bridge;
    QString kept;
    bridge.requestNoticeHold = [&kept](const QString& owner, auto, auto, double) { kept = owner; return true; };
    bridge.requestRecoveryCheck = [&checks](CollabRecoveryRequest request) { checks.append(request); return true; };
    dialog.setRecoveryBridge(std::move(bridge));

    // A flash without a position yet. The drawn field cannot be locked, and the
    // window says so with every frame, so the notice must arrive between two frames.
    const QString utc = isoUtc(-3000);
    QSignalSpy announced(dialog.observerClient(), &CollabClient::remoteNoticeReceived);
    QString id;
    for (int attempt = 1; attempt <= 10 && kept.isEmpty(); ++attempt)
    {
        id = QStringLiteral("p-%1").arg(attempt);
        dialog.setRecoveryReadiness(true, true);
        observer.partner.postNotice(id, utc, 33.0, 50.0, 120);
        QTRY_COMPARE_WITH_TIMEOUT(announced.count(), attempt, 5000);
    }
    QVERIFY(kept.endsWith(id));
    if (how == "the position does not come") dialog.setFinishLimit(std::chrono::milliseconds{1500});
    observer.child<QPushButton>("monitoringButton")->click();
    auto* progress = observer.child<QProgressDialog>("partnerCheckProgress");
    QVERIFY(progress && progress->isVisible());
    QVERIFY(progress->labelText().startsWith(QStringLiteral("Finishing a partner's check")));
    QTest::qWait(500);
    QVERIFY(observer.monitoring());

    if (how == "the check finishes")
    {
        observer.partner.postReport(flashReport(id, utc, 10.0, -10.0));
        QTRY_COMPARE_WITH_TIMEOUT(checks.size(), 1, 5000);
        QTest::qWait(300);
        QVERIFY(observer.monitoring());
        CollabRecoveryOutcome outcome;
        outcome.checkId = checks.first().checkId;
        outcome.eventId = checks.first().eventId;
        outcome.result = QStringLiteral("checked_negative");
        dialog.onRecoveryCheckFinished(outcome);
    }
    else if (how == "Stop now") progress->findChild<QPushButton*>()->click();
    QTRY_VERIFY_WITH_TIMEOUT(!observer.monitoring(), 3000);
    QVERIFY(!progress->isVisible());
    if (how == "the check finishes")
        QTRY_VERIFY_WITH_TIMEOUT(!observer.group.host.snapshot().events.first().checks.isEmpty(), 5000);
    // A progress dialog shows itself four seconds after it was made, unless
    // it was reset.
    QTest::qWait(4200);
    QVERIFY(!progress->isVisible());
}

void WindowCheckTests::onlyTheRealFlashIsAnnounced()
{
    // Without a lock a detection sends a notice. The detector needs up to
    // fifteen seconds before its first one.
    ObservingWindow observer;
    QVERIFY(observer.open(800, 660, 33));
    QSignalSpy announced(&observer.partner, &CollabClient::remoteNoticeReceived);
    QTest::qWait(16000);
    auto* preview = observer.window->findChild<PreviewWidget*>(QStringLiteral("previewWidget"));
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->rect().center());
    observer.child<QDoubleSpinBox>("blipAmplitudeSpinBox")->setValue(150);
    observer.child<QPushButton>("injectBlipButton")->click();
    const auto clips = [&observer] {
        int count = 0;
        for (QDirIterator it(observer.directory.path(), {QStringLiteral("event.txt")}, QDir::Files, QDirIterator::Subdirectories); it.hasNext(); it.next())
            ++count;
        return count;
    };
    // The test flash was detected and has a clip, and the group heard nothing.
    QTRY_COMPARE_WITH_TIMEOUT(clips(), 1, 5000);
    QCOMPARE(announced.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(announced.count(), 1, 8000);
    QTRY_COMPARE_WITH_TIMEOUT(clips(), 2, 6000);
    QCOMPARE(announced.count(), 1);
}

// Feature-126: a flash that the detection misses and the faint search finds is
// told to the group like any other, and a test flash found that way is not.
void WindowCheckTests::aFlashOnlyOfTheFaintSearchIsAnnounced()
{
    auto detection = savedDetectionSettings(Watch::MoonFlashes);
    detection.sigma = 25; // The flash is 9 times the noise.
    saveDetectionSettings(Watch::MoonFlashes, detection);
    saveFaintSearch(true);
    ObservingWindow observer;
    QVERIFY(observer.open(650, 430, 33, {13.5, 5.5, 320, 240}));
    QSignalSpy announced(&observer.partner, &CollabClient::remoteNoticeReceived);
    QSignalSpy cancelled(&observer.partner, &CollabClient::remoteNoticeCancelled);
    const auto finds = [&observer] {
        QByteArray list;
        for (QDirIterator it(observer.directory.path(), {QStringLiteral("faint.txt")}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
            list += readFile(it.next());
        return list;
    };
    QTest::qWait(3000); // The search learns the picture.
    auto* preview = observer.window->findChild<PreviewWidget*>(QStringLiteral("previewWidget"));
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->rect().center());
    observer.child<QDoubleSpinBox>("blipFwhmSpinBox")->setValue(5.5);
    observer.child<QDoubleSpinBox>("blipAmplitudeSpinBox")->setValue(14);
    observer.child<QPushButton>("injectBlipButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(finds().count(" possible id="), 1, 5000);
    QTest::qWait(500);
    QCOMPARE(announced.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(announced.count(), 1, 15000);
    QCOMPARE(finds().count(" possible id="), 2);
    const auto notice = announced.at(0).at(0).value<CollabNotice>();
    const qint64 late = QDateTime::currentMSecsSinceEpoch() - QDateTime::fromString(notice.captureUtc, Qt::ISODateWithMs).toMSecsSinceEpoch();
    QVERIFY2(late > 1000 && late < 4000, qPrintable(QStringLiteral("The flash was %1 ms ago").arg(late)));
    // The drawn field cannot be solved, so the group is told that no position follows.
    QTRY_COMPARE_WITH_TIMEOUT(cancelled.count(), 1, 20000);
    QTRY_COMPARE_WITH_TIMEOUT(finds().count("result=own"), 2, 5000);
    QCOMPARE(announced.count(), 1);
}

// It has a clip, but nobody can say yet whether its light stays.
void WindowCheckTests::aFaintFindAtTheVeryEndIsNotAnnounced()
{
    auto detection = savedDetectionSettings(Watch::MoonFlashes);
    detection.sigma = 25;
    saveDetectionSettings(Watch::MoonFlashes, detection);
    saveFaintSearch(true);
    ObservingWindow observer;
    QVERIFY(observer.open(215, 200, 33, {13.5, 5.5, 320, 240})); // The recording ends after the flash.
    QSignalSpy announced(&observer.partner, &CollabClient::remoteNoticeReceived);
    const auto list = [&observer] {
        QDirIterator it(observer.directory.path(), {QStringLiteral("faint.txt")}, QDir::Files, QDirIterator::Subdirectories);
        return it.hasNext() ? readFile(it.next()) : QByteArray();
    };
    QTRY_VERIFY_WITH_TIMEOUT(list().contains("result=own"), 20000);
    QVERIFY2(list().contains(" ended_after="), list().constData());
    QTest::qWait(3000);
    QCOMPARE(announced.count(), 0);
}

void HostWatchEndTests::theHostsWatchEndsOnce_data()
{
    QTest::addColumn<QString>("how");
    for (const char* how : {"close group", "stop server", "exit", "the server stops by itself"})
        QTest::newRow(how) << QString::fromLatin1(how);
}

void HostWatchEndTests::theHostsWatchEndsOnce()
{
    QFETCH(QString, how);
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.startHosting());
    CollabClient partner;
    QVERIFY(joinPartner(partner, *dialog.hostClient(), dialog.serverProcess()->localUrl()));
    partner.postReport(flashReport(QStringLiteral("p-1"), isoUtc(), 10.0, -10.0));
    QTRY_COMPARE_WITH_TIMEOUT(dialog.hostClient()->snapshot().events.size(), 1, 5000);
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    QSignalSpy ended(&dialog, &CollabDialog::watchesEnded);
    const QString page = dialog.hostSessionDir() + QStringLiteral("/group_report.html");
    QVERIFY(!station.button("collabHostReportBtn")->isEnabled());
    QVERIFY(!QFileInfo::exists(page));

    const bool closes = how != "the server stops by itself";
    if (how == "close group") station.button("collabHostCloseGroupBtn")->click();
    else if (how == "stop server") station.button("collabHostStopBtn")->click();
    else if (how == "exit") QVERIFY(dialog.endWatches());
    else emit dialog.serverProcess()->stopped(1);

    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 6000);
    QCOMPARE(ready.first().at(0).toString(), page);
    QCOMPARE(ready.first().at(1).toBool(), true);
    const QByteArray html = readFile(page);
    QVERIFY(html.contains("Partner"));
    QCOMPARE(html.contains("the server stopped before the group was closed"), !closes);
    QVERIFY(html.contains("EV-1"));
    // The partner is told, before the server stops.
    if (closes) QTRY_COMPARE_WITH_TIMEOUT(partner.connectionState(), CollabConnectionState::Closed, 3000);
    if (how == "close group")
    {
        QTest::qWait(2500);
        QVERIFY(dialog.serverProcess()->isRunning());
        station.button("collabHostStopBtn")->click();
    }
    if (closes) QTRY_VERIFY_WITH_TIMEOUT(!dialog.serverProcess()->isRunning(), 6000);
    if (how == "exit") QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 3000);
    QCOMPARE(ready.count(), 1);
    QCOMPARE(readFile(page), html);
    QVERIFY(station.button("collabHostReportBtn")->isEnabled());
    OpenedPages opened;
    station.button("collabHostReportBtn")->click();
    QCOMPARE(opened.urls, QList<QUrl>{QUrl::fromLocalFile(page)});
    QCOMPARE(readFile(page), html);
}

void HostWatchEndTests::anExportThatArrivesLateChangesNothing()
{
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.startHosting());
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    // Finish Now, in the moment after the server was asked to close the group.
    connect(&dialog, &CollabDialog::finishingChanged, this, [&dialog] { dialog.finishWatchesNow(); });
    station.button("collabHostCloseGroupBtn")->click();
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 5000);
    const QByteArray html = readFile(dialog.hostReportPath());
    QVERIFY(html.contains("Not included: loading the server&#39;s timeline of the events")
        || html.contains("Not included: loading the server's timeline of the events"));
    // The server answers now.
    QTRY_VERIFY_WITH_TIMEOUT(dialog.hostClient()->snapshot().group.closed, 5000);
    QTest::qWait(500);
    QCOMPARE(readFile(dialog.hostReportPath()), html);
    QCOMPARE(ready.count(), 1);
}

void HostWatchEndTests::aHostWhoObservesSendsTheLastReportBeforeClosing()
{
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.startHosting());
    QVERIFY(station.join(*dialog.hostClient(), dialog.serverProcess()->localUrl()));
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    station.clips = 1;
    station.pendingClip = QStringLiteral("saving a flash clip");
    station.button("collabHostStopBtn")->click();
    QTest::qWait(700);
    QVERIFY(!dialog.hostClient()->snapshot().group.closed);
    station.finishClip(1, isoUtc(), 18.5, -24.0);
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 8000);
    QCOMPARE(ready.at(0).at(1).toBool(), false);
    QCOMPARE(ready.at(1).at(1).toBool(), true);
    for (const QString& page : station.openReports())
    {
        QVERIFY2(readFile(page).contains("EV-1"), qPrintable(page));
        QVERIFY2(!readFile(page).contains("Not included"), qPrintable(page));
    }
    QTRY_VERIFY_WITH_TIMEOUT(!dialog.serverProcess()->isRunning(), 6000);
    QCOMPARE(ready.count(), 2);
}

void ObserverWatchEndTests::aReportThatCannotBeSavedIsKept()
{
    RemoteGroup group;
    QVERIFY(group.open());
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.join(group.host, group.server.localUrl()));
    station.report(isoUtc(), 18.5, -24.0);
    QTRY_VERIFY_WITH_TIMEOUT(!dialog.observerClient()->snapshot().events.isEmpty(), 5000);
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    // A folder with the report's name stands in for a disk that refuses it.
    QVERIFY(QDir().mkpath(station.clientFile("client_report.html")));
    station.button("collabClientDisconnectBtn")->click();
    auto* button = station.button("collabClientReportBtn");
    QTRY_COMPARE_WITH_TIMEOUT(button->text(), QStringLiteral("Save Report"), 6000);
    QVERIFY(button->isEnabled());
    QCOMPARE(ready.count(), 0);
    QVERIFY(dialog.clientReportPath().isEmpty());

    // It is asked about before another watch replaces it, and kept.
    int asked = 0;
    QTimer::singleShot(200, &dialog, [&asked] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) return;
        ++asked;
        box->defaultButton()->click();
    });
    station.askToJoin(group.server.localUrl(), QStringLiteral("any"));
    QCOMPARE(asked, 1);
    QCOMPARE(dialog.observerClient()->connectionState(), CollabConnectionState::Offline);

    QVERIFY(QDir().rmdir(station.clientFile("client_report.html")));
    button->click();
    QCOMPARE(ready.count(), 1);
    QCOMPARE(button->text(), QStringLiteral("Open Report"));
    QVERIFY(readFile(station.clientFile("client_report.html")).contains("EV-1"));
    QVERIFY(dialog.settleUnsavedReports());
}

void ObserverWatchEndTests::bothMonitoringRunsGetTheSection()
{
    RemoteGroup group;
    QVERIFY(group.open());
    Station station;
    CollabDialog& dialog = *station.dialog;
    QVERIFY(station.join(group.host, group.server.localUrl()));
    const QString first = station.watchFolder;
    station.report(isoUtc(), 18.5, -24.0);
    station.watchFolder = station.root + QStringLiteral("/events/moon/session-2");
    QVERIFY(QDir().mkpath(station.watchFolder));
    dialog.setRecoveryReadiness(true, true); // Monitoring was started again.
    station.watchFolder.clear();
    dialog.setRecoveryReadiness(false, false);
    QSignalSpy updated(&dialog, &CollabDialog::watchCollabSummaryUpdated);
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    station.button("collabClientDisconnectBtn")->click();
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 6000);
    QStringList folders;
    for (const auto& call : updated) folders.append(call.at(0).toString());
    folders.sort();
    const QString second = station.root + QStringLiteral("/events/moon/session-2");
    QCOMPARE(folders, (QStringList{QDir::cleanPath(first), QDir::cleanPath(second)}));
    for (const QString& folder : folders) QVERIFY(QFileInfo::exists(folder + "/collab_summary.json"));
}

void HostWatchEndTests::linksWorkInAFolderWithAnApostrophe()
{
    Station station(QStringLiteral("O'Brien & sons"));
    CollabDialog& dialog = *station.dialog;
    QVERIFY(writeFile(station.watchFolder + "/session.txt", "mode=moon_flashes\nstarted_utc=2026-12-22T12:00:00Z\n"));
    QVERIFY(writeFile(station.watchFolder + "/candidates.txt", "# none\n"));
    QVERIFY(station.startHosting());
    QVERIFY(station.join(*dialog.hostClient(), dialog.serverProcess()->localUrl()));
    station.clips = 1;
    station.finishClip(1, isoUtc(), 18.5, -24.0);
    QTRY_VERIFY_WITH_TIMEOUT(!dialog.observerClient()->snapshot().events.isEmpty(), 5000);
    QSignalSpy ready(&dialog, &CollabDialog::watchReportReady);
    station.button("collabHostStopBtn")->click();
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 8000);
    QString error;
    const QString nightly = writeNightlyReport(station.watchFolder, error);
    QVERIFY2(!nightly.isEmpty(), qPrintable(error));
    int inClient = 0, inHost = 0, inNightly = 0;
    QCOMPARE(brokenFileLinks(dialog.clientReportPath(), &inClient), QStringList{});
    QCOMPARE(brokenFileLinks(dialog.hostReportPath(), &inHost), QStringList{});
    QCOMPARE(brokenFileLinks(nightly, &inNightly), QStringList{});
    QVERIFY(inClient >= 5);
    QVERIFY(inHost >= 1);
    QVERIFY(inNightly >= 2);
    QTRY_VERIFY_WITH_TIMEOUT(!dialog.serverProcess()->isRunning(), 6000);
}

void HostWatchEndTests::closingTheProgramFinishesTheWatch()
{
    QTemporaryDir dir;
    CollabClient partner;
    {
        MainWindow window(nullptr, dir.path());
        window.show();
        openWatchTogether(window);
        auto* dialog = window.findChild<CollabDialog*>();
        QVERIFY(dialog);
        dialog->serverProcess()->setExecutableOverride(QStringLiteral(SELENEWATCH_SERVER_EXE));
        dialog->findChild<QSpinBox*>(QStringLiteral("collabHostPort"))->setValue(0);
        dialog->findChild<QPushButton*>(QStringLiteral("collabHostStartBtn"))->click();
        QTRY_VERIFY_WITH_TIMEOUT(dialog->hostClient()->isLive(), 10000);
        QVERIFY(joinPartner(partner, *dialog->hostClient(), dialog->serverProcess()->localUrl()));

        // Feature-117: in a group the window comes back at once, without the warning.
        dialog->close();
        QVERIFY(!dialog->isVisible());
        window.findChild<QAction*>(QStringLiteral("collabAction"))->trigger();
        QVERIFY(dialog->isVisible());
        QVERIFY(!window.findChild<QMessageBox*>(QStringLiteral("watchTogetherExperimental")));

        window.close();
        QVERIFY(window.isVisible());
        auto* progress = window.findChild<QProgressDialog*>(QStringLiteral("closingCollabProgress"));
        QVERIFY(progress && progress->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 8000);
        QCOMPARE(partner.connectionState(), CollabConnectionState::Closed);
        QVERIFY(!dialog->serverProcess()->isRunning());
        QVERIFY(QFileInfo::exists(dialog->hostReportPath()));
        QVERIFY(!window.findChild<QPushButton*>(QStringLiteral("openGroupReport"))->isHidden());
        QVERIFY(window.findChild<QPushButton*>(QStringLiteral("openCollabReport"))->isHidden());
    }
    partner.disconnectSession();
}

#endif

// The first argument can name one part, so that ctest runs the parts side by
// side. Without it, all run.
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("CollabEnd-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    CollabReportTests report;
    std::vector<std::pair<QByteArray, QObject*>> parts{{"report", &report}};
#ifdef SELENEWATCH_SERVER_EXE
    ObserverWatchEndTests observer;
    LastWorkTests lastWork;
    HostWatchEndTests host;
    PartnerCheckTests checks;
    WindowCheckTests window;
    parts.insert(parts.end(), {{"observer", &observer}, {"last_work", &lastWork}, {"host", &host}, {"checks", &checks}, {"window", &window}});
#endif
    QStringList arguments = app.arguments();
    const QByteArray wanted = arguments.value(1).toLatin1();
    const bool one = std::ranges::any_of(parts, [&wanted](const auto& part) { return part.first == wanted; });
    if (one) arguments.removeAt(1);
    int result = 0;
    for (const auto& [name, tests] : parts)
        if (!one || name == wanted) result += QTest::qExec(tests, arguments);
    clearSettings();
    return result;
}
#include "collab_watch_end_tests.moc"
