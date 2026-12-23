#include "collab/collab_station_activity.h"

#include <QtTest/QtTest>

// Feature-98: what the My Station tab shows. Each case plays the steps of a
// flash, as the window tells them, and reads the tasks, the history and the
// highlights. The clock is the test's own.

namespace {

constexpr qint64 kFlashMs = 1'750'000'000'000; // 15:06:40 UTC.
const QString kOwner = QStringLiteral("S2:obs-1");
const QString kPartner = QStringLiteral("Crete-150");

CollabCheck answer(const QString& result, const QString& reason = {})
{
    CollabCheck check;
    check.eventId = QStringLiteral("14");
    check.result = result;
    check.reason = reason;
    return check;
}

CollabReport reportOf(const QString& station, const QString& site)
{
    CollabReport report;
    report.stationId = station;
    report.nickname = station + QStringLiteral("-name");
    report.siteGroup = site;
    report.latitudeDeg = 16.0;
    report.longitudeDeg = -21.0;
    return report;
}

CollabCheck findOf(const QString& station, const QString& site, double sigma)
{
    CollabCheck check = answer(QStringLiteral("supporting_signal"));
    check.stationId = station;
    check.nickname = station + QStringLiteral("-name");
    check.siteGroup = site;
    check.peakSigma = sigma;
    return check;
}

CollabEvent eventOf(const QString& id, const QList<CollabReport>& reports, const QList<CollabCheck>& checks = {})
{
    CollabEvent event;
    event.eventId = id;
    event.reports = reports;
    for (const CollabCheck& check : checks) event.checks.insert(check.stationId, check);
    return event;
}

// An activity whose clock stands still until the test moves it.
struct Tab
{
    qint64 nowMs{kFlashMs};
    CollabStationActivity activity{[this] { return nowMs; }};

    // The present step of the only task shown.
    [[nodiscard]] QString step() const
    {
        const auto tasks = activity.tasks();
        return tasks.size() == 1 ? tasks.first().step : QStringLiteral("%1 tasks").arg(tasks.size());
    }
    [[nodiscard]] bool finished() const { return activity.tasks().size() == 1 && activity.tasks().first().finished; }
    // The results of the lines that a filter shows, the oldest first.
    [[nodiscard]] QStringList results(StationHistoryFilter filter) const
    {
        QStringList found;
        for (const StationHistoryLine& line : activity.history())
            if (line.matches(filter)) found.append(line.result);
        return found;
    }
};

} // namespace

class CollabStationTests : public QObject
{
    Q_OBJECT
private slots:
    void anOwnFlashFromTheNoticeToTheReport();
    void anOwnFlashWithLockedCoordinates();
    void aNoticeWithoutAPositionIsCancelled();
    void everyFlashOfAClipHasItsOwnRow();
    void aPartnersFlashIsFound();
    void theAnswerToAPartner_data();
    void theAnswerToAPartner();
    void aCheckCanEndInOtherWays();
    void aFlashThatCannotBeChecked();
    void whatIsNotSentIsAProblem();
    void whatWaitsForTheConnection();
    void theConnection();
    void theHighlights();
    void aFinishedRowStaysTenSeconds();
    void theEndOfTheWatch();
    void theHistoryKeepsItsLastLines();
};

void CollabStationTests::anOwnFlashFromTheNoticeToTheReport()
{
    Tab tab;
    tab.activity.ownFlashAnnounced("a", kFlashMs, 7);
    QCOMPARE(tab.activity.tasks().first().flash, QString("Your flash of 15:06:40"));
    QCOMPARE(tab.step(), QString("Sending the notice"));
    tab.activity.ownNoticeAccepted("a");
    QCOMPARE(tab.step(), QString("Saving the clip"));
    tab.activity.ownClipFinished(8, kFlashMs, true); // Another clip.
    QCOMPARE(tab.step(), QString("Saving the clip"));
    tab.activity.ownClipFinished(7, kFlashMs, true);
    QCOMPARE(tab.step(), QString("Finding the position"));
    tab.activity.ownReportMade("a", kFlashMs, 7);
    QCOMPARE(tab.step(), QString("Sending the report"));
    QVERIFY(!tab.finished());
    QCOMPARE(tab.activity.presentTask(), QString("Your flash of 15:06:40: Sending the report"));
    tab.activity.ownReportAccepted("a", "12");
    QCOMPARE(tab.step(), QString("Reported as EV-12, clip saved"));
    QVERIFY(tab.finished());
    QVERIFY(tab.activity.presentTask().isEmpty());
    QCOMPARE(tab.results(StationHistoryFilter::OwnFlashes), (QStringList{"Notice sent", "Reported as EV-12"}));
    QCOMPARE(tab.results(StationHistoryFilter::Clips), (QStringList{"Saved", "Saved"}));
    QVERIFY(tab.results(StationHistoryFilter::Problems).isEmpty());
}

void CollabStationTests::anOwnFlashWithLockedCoordinates()
{
    Tab tab;
    tab.activity.ownReportMade("a", kFlashMs, 7);
    QCOMPARE(tab.step(), QString("Sending the report"));
    tab.activity.ownReportAccepted("a", "12");
    QCOMPARE(tab.step(), QString("Reported as EV-12, saving the clip"));
    QVERIFY(!tab.finished());
    tab.activity.ownClipFinished(7, kFlashMs, false);
    QCOMPARE(tab.step(), QString("Reported as EV-12, clip not saved"));
    QVERIFY(tab.finished());
    QCOMPARE(tab.results(StationHistoryFilter::Problems), QStringList{"Not saved"});

    // The clip can be on the disk before the server has answered, or before the
    // report is made at all. A report typed in by hand has none.
    Tab early;
    early.activity.ownReportMade("a", kFlashMs, 7);
    early.activity.ownClipFinished(7, kFlashMs, true);
    QCOMPARE(early.step(), QString("Sending the report"));
    early.activity.ownReportAccepted("a", "12");
    QCOMPARE(early.step(), QString("Reported as EV-12, clip saved"));
    Tab late;
    late.activity.ownClipFinished(7, kFlashMs, true);
    late.activity.ownReportMade("a", kFlashMs, 7);
    late.activity.ownReportAccepted("a", "12");
    QCOMPARE(late.step(), QString("Reported as EV-12, clip saved"));
    Tab byHand;
    byHand.activity.ownReportMade("a", kFlashMs, 0);
    byHand.activity.ownReportAccepted("a", "12");
    QCOMPARE(byHand.step(), QString("Reported as EV-12"));
    QVERIFY(byHand.finished());
}

void CollabStationTests::aNoticeWithoutAPositionIsCancelled()
{
    Tab tab;
    tab.activity.ownFlashAnnounced("a", kFlashMs, 7);
    tab.activity.ownNoticeAccepted("a");
    tab.activity.ownClipFinished(7, kFlashMs, true);
    tab.activity.ownNoticeCancelled("a", "solve_unavailable");
    QCOMPARE(tab.step(), QString("Notice cancelled: no position was found"));
    QVERIFY(tab.finished());
}

void CollabStationTests::everyFlashOfAClipHasItsOwnRow()
{
    Tab tab;
    tab.activity.ownFlashAnnounced("a", kFlashMs, 7);
    tab.activity.ownFlashAnnounced("b", kFlashMs + 3000, 7);
    tab.activity.checkBegun(kOwner, "14", kPartner, kFlashMs + 1000);
    QCOMPARE(tab.activity.tasks().size(), 3);
    tab.activity.ownNoticeAccepted("a");
    tab.activity.ownNoticeAccepted("b");
    tab.activity.ownClipFinished(7, kFlashMs, true);
    tab.activity.ownReportMade("b", kFlashMs + 3000, 7);
    const auto tasks = tab.activity.tasks();
    QCOMPARE(tasks[0].step, QString("Finding the position"));
    QCOMPARE(tasks[1].step, QString("Sending the report"));
    QCOMPARE(tasks[2].step, QString("Waiting for our frames after the flash"));
    QCOMPARE(tab.activity.presentTask(), QString("Flash of Crete-150, 15:06:41: Waiting for our frames after the flash (and 2 more)"));
    QCOMPARE(tab.results(StationHistoryFilter::Clips).size(), 1);
}

void CollabStationTests::aPartnersFlashIsFound()
{
    Tab tab;
    tab.activity.partnerFlashAnnounced(kOwner, kPartner, kFlashMs);
    QCOMPARE(tab.activity.tasks().first().flash, QString("Flash of Crete-150, 15:06:40"));
    QCOMPARE(tab.step(), QString("Keeping our frames, waiting for its position"));
    tab.activity.checkBegun(kOwner, "14", kPartner, kFlashMs);
    QCOMPARE(tab.step(), QString("Waiting for our frames after the flash"));
    tab.activity.checkWaitsForOwnReport("14");
    QCOMPARE(tab.step(), QString("Waiting for our own report of this moment"));
    tab.activity.checkSearches("14");
    QCOMPARE(tab.step(), QString("Searching our frames"));
    CollabCheck found = answer("supporting_signal");
    found.peakSigma = 5.9;
    found.limitSigma = 4.0;
    tab.activity.checkFinished(found, true);
    QCOMPARE(tab.step(), QString("Sending the result: Found"));
    tab.activity.checkAccepted("14");
    QCOMPARE(tab.step(), QString("Found, saving the clip"));
    tab.activity.recoveredClipFinished("14", true);
    QCOMPARE(tab.step(), QString("Found, clip saved"));
    QVERIFY(tab.finished());
    QCOMPARE(tab.results(StationHistoryFilter::Checks), QStringList{QString::fromUtf8("Found · strongest spot 5.9σ (limit 4.0σ)")});
    QCOMPARE(tab.activity.history().first().what, QString("EV-14, flash of Crete-150"));

    // The clip can be saved before the server has answered.
    Tab early;
    early.activity.checkBegun(kOwner, "14", kPartner, kFlashMs);
    early.activity.checkFinished(found, true);
    early.activity.recoveredClipFinished("14", true);
    QCOMPARE(early.step(), QString("Sending the result: Found"));
    early.activity.checkAccepted("14");
    QCOMPARE(early.step(), QString("Found, clip saved"));
}

void CollabStationTests::theAnswerToAPartner_data()
{
    QTest::addColumn<QString>("result");
    QTest::addColumn<QString>("reason");
    QTest::addColumn<QString>("shown");
    QTest::newRow("possible") << "inconclusive" << "possible_flash" << "Possible (inconclusive)";
    QTest::newRow("not seen") << "checked_negative" << "" << "Not seen";
    QTest::newRow("outside") << "unable_to_check" << "outside_fov" << "Could not check: the place is outside this station's image";
    QTest::newRow("a reason without words of its own") << "unable_to_check" << "not_enough_memory" << "Could not check: not enough memory";
}

void CollabStationTests::theAnswerToAPartner()
{
    QFETCH(QString, result);
    QFETCH(QString, reason);
    QFETCH(QString, shown);
    Tab tab;
    tab.activity.checkBegun(kOwner, "14", kPartner, kFlashMs);
    tab.activity.checkFinished(answer(result, reason), false);
    QCOMPARE(tab.step(), "Sending the result: " + shown);
    tab.activity.checkAccepted("14");
    QCOMPARE(tab.step(), shown);
    QVERIFY(tab.finished());
    QVERIFY(tab.results(StationHistoryFilter::Problems).isEmpty());
}

void CollabStationTests::aCheckCanEndInOtherWays()
{
    Tab tab;
    tab.activity.partnerFlashAnnounced(kOwner, kPartner, kFlashMs);
    tab.activity.partnerFlashEnded(kOwner, "Notice cancelled by the partner");
    QCOMPARE(tab.step(), QString("Notice cancelled by the partner"));
    QVERIFY(tab.finished());

    // Reporting the flash itself is no problem. Losing the frames is.
    Tab own;
    own.activity.checkBegun(kOwner, "14", kPartner, kFlashMs);
    own.activity.checkDropped("14", "own_report");
    QCOMPARE(own.step(), QString("Not checked: this station reported the flash itself"));
    QVERIFY(own.results(StationHistoryFilter::Problems).isEmpty());
    Tab lost;
    lost.activity.checkBegun(kOwner, "14", kPartner, kFlashMs);
    lost.activity.checkDropped("14", "frames_no_longer_kept");
    QCOMPARE(lost.step(), QString("Not checked: the frames are no longer kept"));
    QCOMPARE(lost.results(StationHistoryFilter::Problems).size(), 1);
}

void CollabStationTests::aFlashThatCannotBeChecked()
{
    Tab tab;
    tab.activity.partnerFlashAnnounced(kOwner, kPartner, kFlashMs);
    tab.activity.checkNotBegun(kOwner, "14", kPartner, "lunar coordinates are not locked");
    QCOMPARE(tab.step(), QString("Not checked: lunar coordinates are not locked"));
    // The same event, reported by a second partner.
    tab.activity.checkNotBegun("S3:obs-1", "14", "Volos-200", "lunar coordinates are not locked");
    QCOMPARE(tab.results(StationHistoryFilter::Checks).size(), 1);
}

void CollabStationTests::whatIsNotSentIsAProblem()
{
    Tab tab;
    tab.activity.ownFlashAnnounced("a", kFlashMs, 7);
    tab.activity.messageNotSent("notice", "a", "Host unreachable");
    QCOMPARE(tab.step(), QString("Saving the clip")); // The report follows all the same.
    tab.activity.ownClipFinished(7, kFlashMs, true);
    tab.activity.ownReportMade("a", kFlashMs, 7);
    tab.activity.messageNotSent("report", "a", "the group is closed");
    QCOMPARE(tab.step(), QString("Not sent: the group is closed, clip saved"));
    QVERIFY(tab.finished());
    QCOMPARE(tab.results(StationHistoryFilter::Problems), (QStringList{"Not sent: Host unreachable", "Not sent: the group is closed"}));

    Tab check;
    check.activity.checkBegun(kOwner, "14", kPartner, kFlashMs);
    check.activity.checkFinished(answer("checked_negative"), false);
    check.activity.messageNotSent("check", "14", "Host unreachable");
    QCOMPARE(check.step(), QString("Not seen, but not sent"));
    QCOMPARE(check.results(StationHistoryFilter::Checks), (QStringList{"Not seen", "Not sent: Host unreachable"}));
}

// Feature-98: what is ready without a connection is sent when it returns.
void CollabStationTests::whatWaitsForTheConnection()
{
    Tab tab;
    tab.activity.ownReportMade("a", kFlashMs, 7);
    tab.activity.messageKept("report", "a");
    QCOMPARE(tab.step(), QString("Report waits for the connection"));
    tab.activity.ownClipFinished(7, kFlashMs, true);
    QCOMPARE(tab.step(), QString("Report waits for the connection"));
    tab.activity.messageKept("report", "a"); // The connection was back for a moment.
    tab.activity.ownReportAccepted("a", "15");
    QCOMPARE(tab.step(), QString("Reported as EV-15, clip saved"));
    QCOMPARE(tab.results(StationHistoryFilter::OwnFlashes), (QStringList{"Waits for the connection", "Reported as EV-15"}));

    Tab check;
    check.activity.checkBegun(kOwner, "14", kPartner, kFlashMs);
    check.activity.checkFinished(answer("checked_negative"), false);
    check.activity.messageKept("check", "14");
    QCOMPARE(check.step(), QString("Not seen, waiting for the connection"));
    check.activity.checkAccepted("14");
    QCOMPARE(check.step(), QString("Not seen"));
    QVERIFY(check.finished());
    QCOMPARE(check.results(StationHistoryFilter::Checks), (QStringList{"Not seen", "Waits for the connection"}));
    QCOMPARE(check.results(StationHistoryFilter::Problems).size(), 0);
}

void CollabStationTests::theConnection()
{
    Tab tab;
    tab.activity.connectionChanged(CollabConnectionState::Connecting);
    tab.activity.connectionChanged(CollabConnectionState::Live);
    tab.activity.connectionChanged(CollabConnectionState::Live);
    tab.activity.connectionChanged(CollabConnectionState::Reconnecting);
    tab.activity.connectionChanged(CollabConnectionState::Reconnecting);
    tab.activity.connectionChanged(CollabConnectionState::Live);
    QCOMPARE(tab.results(StationHistoryFilter::Group).size(), 3);
    QCOMPARE(tab.results(StationHistoryFilter::Problems), QStringList{"Trying again"});
}

void CollabStationTests::theHighlights()
{
    Tab tab;
    const QList<CollabEvent> events{
        eventOf("9", {reportOf("S2", "crete")}),
        eventOf("12", {reportOf("S1", "athens"), reportOf("S2", "crete"), reportOf("S3", "volos")}, {findOf("S4", "patras", 5.1)}),
        eventOf("14", {reportOf("S2", "crete")}, {findOf("S1", "athens", 5.9), findOf("S3", "volos", 4.8)}),
        eventOf("15", {reportOf("S1", "athens")}, {findOf("S4", "patras", 5.2)}),
        eventOf("16", {reportOf("S2", "crete")}, {findOf("S3", "volos", 4.4)}),
        // The station that reports a flash later has not found it for another one.
        eventOf("17", {reportOf("S2", "crete"), reportOf("S5", "crete")}, {findOf("S5", "crete", 4.4)})};
    tab.activity.recoveredClipFinished("14", true);
    tab.activity.eventsChanged(events, "S1");

    const auto text = [](const StationHighlight& h) { return QStringList{"EV-" + h.eventId, h.headline, h.details}.join(" | "); };
    const auto found = tab.activity.highlights();
    QCOMPARE(found.size(), 4);
    QCOMPARE(text(found[0]), QString::fromUtf8("EV-16 | S3-name found the flash of S2-name | 4.4σ"));
    QCOMPARE(text(found[1]), QString::fromUtf8("EV-15 | S4-name found your flash | 5.2σ"));
    QCOMPARE(text(found[2]), QString::fromUtf8("EV-14 | you found the faint flash of S2-name | 5.9σ · clip saved · also found by S3-name"));
    QCOMPARE(text(found[3]), QString::fromUtf8("EV-12 | confirmed by 3 sites | 16.0°N, 21.0°W · you reported it · also found by S4-name"));
    QVERIFY(found[3].confirmed && !found[0].confirmed);

    // Each is told once, and again when it becomes more.
    QCOMPARE(tab.results(StationHistoryFilter::Highlights).size(), 4);
    tab.activity.eventsChanged(events, "S1");
    QCOMPARE(tab.results(StationHistoryFilter::Highlights).size(), 4);
    QList<CollabEvent> more = events;
    more[3].reports.append(reportOf("S2", "crete"));
    tab.activity.eventsChanged(more, "S1");
    QCOMPARE(tab.activity.history().last().what, QString("EV-15 confirmed by 2 sites"));
    more[3].reports.append(reportOf("S3", "volos"));
    tab.activity.eventsChanged(more, "S1");
    QCOMPARE(tab.results(StationHistoryFilter::Highlights).size(), 5);
    QCOMPARE(tab.activity.highlights()[1].headline, QString("confirmed by 3 sites"));
    // They stay when the station has left, and not in the next group.
    tab.activity.eventsChanged({}, {});
    QCOMPARE(tab.activity.highlights().size(), 4);
    tab.activity.clear();
    QVERIFY(tab.activity.highlights().isEmpty() && tab.activity.history().isEmpty());
}

void CollabStationTests::aFinishedRowStaysTenSeconds()
{
    Tab tab;
    tab.activity.ownFlashAnnounced("a", kFlashMs, 7);
    tab.nowMs += 60000;
    QCOMPARE(tab.activity.tasks().size(), 1); // As long as it takes.
    QCOMPARE(tab.activity.tasks().first().sinceMs, kFlashMs);
    tab.activity.ownNoticeCancelled("a", "clip_not_saved");
    tab.nowMs += 9999;
    QCOMPARE(tab.activity.tasks().size(), 1);
    tab.nowMs += 1;
    QCOMPARE(tab.activity.tasks().size(), 0);
}

void CollabStationTests::theEndOfTheWatch()
{
    Tab tab;
    tab.activity.ownReportMade("a", kFlashMs, 7);
    tab.activity.watchEnded();
    QCOMPARE(tab.step(), QString("Not finished when the watch ended"));
    QVERIFY(tab.finished());
    tab.activity.ownReportAccepted("a", "12"); // Too late.
    QCOMPARE(tab.results(StationHistoryFilter::OwnFlashes), QStringList{"Not finished when the watch ended"});
}

void CollabStationTests::theHistoryKeepsItsLastLines()
{
    Tab tab;
    for (int i = 0; i < 2500; ++i)
        tab.activity.groupActivity({"S2", kPartner, QString::number(i)});
    QCOMPARE(tab.activity.history().size(), 2000);
    QCOMPARE(tab.activity.history().first().what, QString("500"));
    QCOMPARE(tab.activity.linesAdded(), 2500);
}

QTEST_GUILESS_MAIN(CollabStationTests)
#include "collab_station_tests.moc"
