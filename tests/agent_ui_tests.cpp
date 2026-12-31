// Feature-119: the observer's agent in the real window, asked through the real pipe as
// SeleneWatchCli does it, with the simulated camera of Feature-118.
//
// SELENEWATCH_AGENT_HOLD=<seconds> keeps a window open for an agent that works from the
// command line (the test holdsAWindowForAnAgent); see there for its other variables.

#include "mounts/ascom_mount.h"
#include "remote/agent_link.h"
#include "settings/watch_settings.h"
#include "ui/detection_panel.h"
#include "ui/live_agent.h"
#include "ui/live_trial.h"
#include "ui/mainwindow.h"
#include "ui/widgets/elided_label.h"

#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUuid>
#include <QtGui/QClipboard>
#include <QtGui/QFontDatabase>
#include <QtGui/QImage>
#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QToolButton>

#include <future>

namespace {

// Invented. None of it may appear in an answer, a prompt or a picture's file.
constexpr const char* kObserver = "Zacharias Quillfeather";
constexpr const char* kSite = "Mount Improbable";
constexpr double kLatitude = 41.23456, kLongitude = 12.98765;

// A window with the simulated camera, and an agent that asks it.
class Night
{
public:
    // mount: "simulated", "none", or the ProgID of an ASCOM simulator.
    explicit Night(double moonAge = 5, Watch watch = Watch::MoonFlashes, const QString& mount = "simulated")
    {
        QSettings settings;
        settings.clear();
        settings.setValue("simulatedCamera/age", moonAge);
        settings.setValue("simulatedCamera/aperture", 80);
        settings.setValue("simulatedCamera/focalLength", 600);
        settings.setValue("guiding/mountKind", mount == "simulated" ? 0 : 1);
        settings.setValue("guiding/ascomDriver", mount == "simulated" || mount == "none" ? QString() : mount);
        saveWatch(watch);
        window = std::make_unique<MainWindow>(nullptr, output.path());
        window->setTestingTools(true);
        ObservingSite site;
        site.observer = kObserver;
        site.site = kSite;
        site.latitudeDeg = kLatitude;
        site.longitudeDeg = kLongitude;
        site.apertureMm = 80;
        site.focalLengthMm = 600;
        window->applySite(site, false, {});
        auto* source = window->findChild<QComboBox*>("sourceComboBox");
        source->setCurrentIndex(source->findData("simulated"));
        emit source->activated(source->currentIndex());
        window->show();
    }

    void letIn()
    {
        window->findChild<QToolButton*>("askMyAgentButton")->click();
        auto* warning = window->findChild<QMessageBox*>("askMyAgentExperimental");
        QVERIFY(warning);
        warning->accept();
        auto* dialog = window->findChild<QDialog*>("agentDialog");
        QVERIFY(dialog && dialog->isVisible());
        dialog->findChild<QPushButton*>("agentSetupCopy")->click();
        prompt = QGuiApplication::clipboard()->text();
        code = window->findChild<LiveAgent*>()->code();
        QVERIFY(!code.isEmpty());
        QVERIFY(prompt.contains("--code " + code));
        everything << prompt;
    }

    // Asks as the command line program does, from another thread, while the window goes on.
    QJsonObject ask(const QString& words, int seconds = 100)
    {
        QString error;
        auto answer = std::async(std::launch::async, [&] { return askWindow(code, words.split(' ', Qt::SkipEmptyParts), seconds * 1000, error); });
        while (answer.wait_for(std::chrono::seconds(0)) != std::future_status::ready) QTest::qWait(5);
        const QJsonObject got = answer.get();
        lastError = error;
        everything << QString::fromUtf8(QJsonDocument(got).toJson());
        return got;
    }
    // An answer that must succeed, however long the command takes.
    QJsonObject good(const QString& words, int seconds = 100)
    {
        QJsonObject got = ask(words, seconds);
        while (got["stillRunning"].toBool()) got = ask("wait", seconds);
        if (!got["ok"].toBool())
            qWarning("%s: %s", qPrintable(words), QJsonDocument(got).toJson(QJsonDocument::Compact).constData());
        return got;
    }

    QTemporaryDir output;
    std::unique_ptr<MainWindow> window;
    QString code, prompt, lastError;
    QStringList everything;
};

} // namespace

// The tests of the agent's commands in the window.
class AgentUiTest : public QObject
{
    Q_OBJECT
private slots:
    void warnsFirstAndClosesAgain();
    void setsUpAndTriesAFlashWatch();
    void refusesWhatItMustNot();
    void stopsACalibrationAndClosesDuringATrial();
    void itsGuidingGoesOnInTheObserversWatch();
    void triesOneBurstOfATimelapse();
    void questionPromptNamesTheLastWatch();
    void aTrialCountsAFlashWhoseClipWasNotSaved();
    void aFlashThatTwoChecksSeeIsOne();
    void holdsAWindowForAnAgent();
};

void AgentUiTest::warnsFirstAndClosesAgain()
{
    Night night;
    auto* button = night.window->findChild<QToolButton*>("askMyAgentButton");
    button->click();
    auto* warning = night.window->findChild<QMessageBox*>("askMyAgentExperimental");
    QVERIFY(warning);
    QVERIFY(warning->text().contains("experimental"));
    warning->reject();
    QTest::qWait(10);
    QVERIFY(!night.window->findChild<QDialog*>("agentDialog"));

    night.letIn();
    if (QTest::currentTestFailed()) return;
    // The code is only in the copied text, not in the one on the screen.
    auto* shown = night.window->findChild<QPlainTextEdit*>("agentSetupText");
    QVERIFY(!shown->toPlainText().contains(night.code));
    auto* line = night.window->findChild<QWidget*>("agentLine");
    QVERIFY(line->isVisible());

    QString error;
    const QString right = night.code;
    night.code = QString(right.size(), 'x');
    QVERIFY(night.ask("status").isEmpty());
    QVERIFY(night.lastError.contains("Ask my agent"));
    night.code = right;
    QVERIFY(night.good("status")["ok"].toBool());
    QVERIFY(night.good("help")["commands"].toArray().size() > 10);

    night.window->findChild<QPushButton*>("agentLineStop")->click();
    QVERIFY(!line->isVisible());
    QVERIFY(night.ask("status").isEmpty());
    // The next prompt has a new code.
    night.window->findChild<QToolButton*>("askMyAgentButton")->click();
    night.window->findChild<QPushButton*>("agentSetupCopy")->click();
    QVERIFY(night.window->findChild<LiveAgent*>()->code() != right);
}

void AgentUiTest::setsUpAndTriesAFlashWatch()
{
    Night night;
    night.letIn();
    if (QTest::currentTestFailed()) return;
    QVERIFY(!night.ask("look")["ok"].toBool()); // No picture yet.
    QVERIFY(night.good("preview")["ok"].toBool());
    const QJsonObject status = night.good("status");
    QCOMPARE(status["state"].toString(), QString("preview"));
    QCOMPARE(status["watch"].toString(), QString("moon_flashes"));
    QVERIFY(status["changesAllowed"].toBool());
    QVERIFY(status["frame"].toObject()["testSource"].toBool());

    // A smaller frame keeps this test quick. Its middle is dark ground at this age.
    QVERIFY(night.good("camera --roi 480,240,640,480 --exposure-ms 2 --gain 0")["ok"].toBool());
    const QJsonObject aimed = night.good("camera --aim 200,160,160,160");
    QVERIFY2(aimed["reached"].toBool(), QJsonDocument(aimed).toJson().constData());
    const double median = aimed["measured"].toObject()["medianPercent"].toDouble();
    QVERIFY2(median >= 5 && median <= 15, qPrintable(QString::number(median)));

    const QJsonObject looked = night.good("look --mean 4 --show excluded,lock");
    const QImage picture(looked["picture"].toString());
    QVERIFY(picture.width() > 640 && picture.height() > 480);
    QVERIFY(looked["picture"].toString().contains("/agent/pictures/"));
    if (const QString keep = qEnvironmentVariable("SELENEWATCH_AGENT_PICTURES"); !keep.isEmpty()) picture.save(keep + "/look.png");

    const QJsonObject detect = night.good("detect sigma=6.5 minPixels=5 stabilizeDetection=on ignoreMarginPixels=30");
    QCOMPARE(detect["detection"].toObject()["sigma"].toDouble(), 6.5);
    QCOMPARE(savedDetectionSettings(Watch::MoonFlashes).sigma, 6.5); // Kept for the next night.
    QCOMPARE(night.good("mask add 0,0,40,30")["maskShapes"].toInt(), 1);
    QCOMPARE(night.good("mask undo")["maskShapes"].toInt(), 0);
    const QJsonObject noise = night.good("noise");
    QVERIFY(noise["justAboveTheNoise"].toObject()["sigma"].toDouble() > 2);

    const QJsonObject trial = night.good("trial --seconds 24 --test-flashes 5");
    QVERIFY(trial["ok"].toBool());
    const QJsonObject flashes = trial["testFlashes"].toObject();
    QCOMPARE(flashes["drawn"].toInt(), 5);
    // The crescent's edge in the picture gives the stabilization something to hold. On bare ground it can
    // take hold in the middle, and while the detector then learns again, no flash is found.
    QVERIFY2(trial["secondsWithoutStabilization"].toDouble() < 1, QJsonDocument(trial).toJson().constData());
    // The two brightest, 22 and 33 times the noise, are far above every setting used here.
    for (const QJsonValue& flash : flashes["each"].toArray())
        if (flash["timesNoise"].toDouble() > 20)
            QVERIFY2(!flash["foundBy"].toArray().isEmpty(), QJsonDocument(trial).toJson().constData());
    QVERIFY(trial["folder"].toString().contains("/agent/trials/"));
    QVERIFY(QFile::exists(trial["report"].toString()));
    // How many are lost depends on what else the computer does. The agent must be told.
    QVERIFY(trial.contains("framesLost"));
    qInfo("%.0f of %.0f frames lost", trial["framesLost"].toDouble(), trial["framesReceived"].toDouble());
    // Nothing of the trial is among the observer's watches, and no watch was started.
    QVERIFY(!QDir(night.output.path() + "/events/moon").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());
    const QJsonObject after = night.good("status");
    QCOMPARE(after["state"].toString(), QString("preview"));
    QVERIFY(after["changes"].toArray().size() >= 4);
    QVERIFY(night.window->findChild<QTableWidget*>("agentChanges")->rowCount() >= 4);

    // The next watch of the observer goes to its usual place.
    night.window->findChild<QPushButton*>("monitoringButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(QDir(night.output.path() + "/events/moon").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1, 8000);
    QTRY_COMPARE_WITH_TIMEOUT(night.good("status")["state"].toString(), QString("monitoring"), 8000);
    QVERIFY(night.ask("detect sigma=9")["problem"].toString().contains("watch is running"));
    QVERIFY(night.ask("trial")["problem"].toString().contains("watch is running"));
    QVERIFY(night.good("measure --area 200,160,160,160")["ok"].toBool());
    QCOMPARE(savedDetectionSettings(Watch::MoonFlashes).sigma, 6.5);

    // Nothing private in the prompt or in any answer.
    const QString all = night.everything.join('\n');
    for (const char* secret : {kObserver, "Quillfeather", kSite, "41.23", "12.98"}) QVERIFY2(!all.contains(secret), secret);
}

void AgentUiTest::refusesWhatItMustNot()
{
    Night night;
    night.letIn();
    if (QTest::currentTestFailed()) return;
    QVERIFY(night.good("preview")["ok"].toBool());
    const DetectionSettings before = savedDetectionSettings(Watch::MoonFlashes);
    const auto problem = [&](const QString& words) {
        const QJsonObject got = night.ask(words);
        return got["ok"].toBool() ? "answered: " + words : got["problem"].toString();
    };
    QVERIFY(problem("start").contains("Unknown command"));
    QVERIFY(problem("camera --exposure-ms 99999999").contains("between"));
    QVERIFY(problem("camera --shutter 3").contains("Unknown option"));
    QVERIFY(problem("detect sigma=-1").contains("sigma"));
    QVERIFY(problem("detect darkening=on").contains("NAME=VALUE"));
    QVERIFY(problem("detect sigma=5 colour=red").contains("colour"));
    QVERIFY(problem("lock 5000,5000,64,64").contains("not inside"));
    QVERIFY(problem("mask add 1,2 3,4").contains("Not added"));
    QVERIFY(problem("guide calibrate").contains("mount"));
    QVERIFY(problem("trial --seconds 9999").contains("between"));
    QVERIFY(problem("trial --test-flashes 5").contains("dark ground"));
    QVERIFY(problem("timelapse intervalSeconds=30").contains("Time-lapse"));
    QVERIFY(problem("wait").contains("Nothing"));
    QVERIFY(savedDetectionSettings(Watch::MoonFlashes) == before);
    QCOMPARE(night.good("status")["changes"].toArray().size(), 0);

    // With no brightness left out, the burnt-out crescent is searched, but no flash could be seen there.
    QVERIFY(night.good("camera --exposure-ms 30 --gain 75")["ok"].toBool());
    QVERIFY(night.good("detect ignoreAboveShare=0")["ok"].toBool());
    const QString burnt = problem("trial --seconds 20 --test-flashes 3 --test-area 1100,400,150,200");
    QVERIFY2(burnt.contains("100% is burnt out"), qPrintable(burnt));
    QVERIFY(!night.window->findChild<LiveAgent*>()->trialRunning());

    // Stop agent ends what is under way, with a reason.
    auto asked = std::async(std::launch::async, [code = night.code] {
        QString error;
        const QJsonObject got = askWindow(code, {"trial", "--seconds", "60"}, 60000, error);
        return got.isEmpty() ? error : got["problem"].toString();
    });
    QTRY_VERIFY_WITH_TIMEOUT(night.window->findChild<LiveAgent*>()->trialRunning(), 5000);
    QTest::qWait(1500);
    night.window->findChild<QPushButton*>("agentLineStop")->click();
    while (asked.wait_for(std::chrono::seconds(0)) != std::future_status::ready) QTest::qWait(10);
    const QString why = asked.get();
    QVERIFY2(why.contains("Stop agent"), qPrintable(why));
    QVERIFY(!night.window->findChild<LiveAgent*>()->trialRunning());
    QTRY_VERIFY_WITH_TIMEOUT(night.window->findChild<QLabel*>("captureModeLabel")->text().contains("PREVIEW", Qt::CaseInsensitive), 15000);
}

void AgentUiTest::stopsACalibrationAndClosesDuringATrial()
{
    auto night = std::make_unique<Night>(8);
    night->letIn();
    if (QTest::currentTestFailed()) return;
    const auto inBackground = [&](QStringList words) {
        return std::async(std::launch::async, [code = night->code, words] {
            QString error;
            const QJsonObject got = askWindow(code, words, 60000, error);
            return got.isEmpty() ? error : got["problem"].toString();
        });
    };
    const auto finished = [](std::future<QString>& asked) {
        while (asked.wait_for(std::chrono::seconds(0)) != std::future_status::ready) QTest::qWait(10);
        return asked.get();
    };
    QVERIFY(night->good("preview")["ok"].toBool());
    QVERIFY(night->good("camera --roi 320,240,640,480 --exposure-ms 4 --gain 0")["ok"].toBool());
    const QJsonArray box = night->good("lock suggest")["best"].toArray().first().toObject()["box"].toArray();
    QVERIFY(night->good(QString("lock %1,%2,%3,%4").arg(box[0].toInt()).arg(box[1].toInt()).arg(box[2].toInt()).arg(box[3].toInt()))["ok"].toBool());
    QVERIFY(night->good("guide connect")["ok"].toBool());
    // The status bar shows "| calibrating" behind the lock for as long as the mount is moved.
    const auto calibrating = [&] { return static_cast<ElidedLabel*>(night->window->findChild<QLabel*>("lockReadout"))->text().contains("calibrating"); };
    auto calibration = inBackground({"guide", "calibrate"});
    QTRY_VERIFY_WITH_TIMEOUT(calibrating(), 5000);
    night->window->findChild<QPushButton*>("agentLineStop")->click();
    QVERIFY(finished(calibration).contains("Stop agent"));
    QTRY_VERIFY_WITH_TIMEOUT(!calibrating(), 5000);

    // The program closes in the middle of a trial.
    night->window->findChild<QToolButton*>("askMyAgentButton")->click();
    night->window->findChild<QPushButton*>("agentSetupCopy")->click();
    night->code = night->window->findChild<LiveAgent*>()->code();
    auto trial = inBackground({"trial", "--seconds", "60"});
    QTRY_VERIFY_WITH_TIMEOUT(night->window->findChild<LiveAgent*>()->trialRunning(), 5000);
    QTest::qWait(1500);
    night->window.reset();
    const QString why = finished(trial);
    QVERIFY2(!why.isEmpty(), "The agent was not told that the trial ended.");
}

// Every start turns guiding off. Only what the agent turned on goes on, and the observer's word counts more.
void AgentUiTest::itsGuidingGoesOnInTheObserversWatch()
{
    Night night(8, Watch::MoonFlashes, "simulated");
    night.letIn();
    if (QTest::currentTestFailed()) return;
    QVERIFY(night.prompt.contains("Guiding that you turned on goes on when I start"));
    QVERIFY(night.good("preview")["ok"].toBool());
    QVERIFY(night.good("camera --roi 320,240,640,480 --exposure-ms 4 --gain 0")["ok"].toBool());
    QVERIFY(night.good("guide connect")["ok"].toBool());
    // The calibration needs no lock before it, and a new lock does not end it.
    QVERIFY(night.good("guide calibrate")["ok"].toBool());
    QVERIFY(night.good("status")["lock"].toObject()["automatic"].toBool());
    QVERIFY(night.good("lock auto")["ok"].toBool());
    QVERIFY(night.good("guide on")["ok"].toBool());
    const auto* agent = night.window->findChild<LiveAgent*>();
    QVERIFY(agent->guides());
    // The way in may be closed before the watch. The guiding stays the agent's.
    night.window->findChild<QPushButton*>("agentLineStop")->click();
    QVERIFY(agent->guides());

    auto* monitoring = night.window->findChild<QPushButton*>("monitoringButton");
    auto* guide = night.window->findChild<QPushButton*>("guideButton");
    const auto guiding = [&] { return guide->text().contains("Stop"); };
    const auto preview = [&] { return monitoring->isEnabled() && monitoring->text().contains("Start"); };
    // The guide_start lines in guiding.txt of the newest watch.
    const auto starts = [&] {
        const QDir watches(night.output.path() + "/events/moon");
        const QStringList folders = watches.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        QFile file(folders.isEmpty() ? QString() : watches.filePath(folders.last() + "/guiding.txt"));
        return file.open(QIODevice::ReadOnly) ? file.readAll().count(" guide_start ") : 0;
    };
    // The first start with a mount asks what it does at the end.
    QTimer::singleShot(300, night.window.get(), [&] {
        if (auto* question = night.window->findChild<QMessageBox*>("mountAtEndQuestion"))
            for (QAbstractButton* button : question->buttons())
                if (button->text().contains("Keep")) button->click();
    });
    monitoring->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitoring->text().contains("Stop"), 10000);
    QTRY_COMPARE_WITH_TIMEOUT(starts(), 1, 30000);
    QTest::qWait(6000);
    QVERIFY(guiding());
    QCOMPARE(starts(), 1);

    // The observer stops it, and nothing turns it on again.
    guide->click();
    QTRY_VERIFY_WITH_TIMEOUT(!guiding(), 5000);
    QTest::qWait(4000);
    QVERIFY(!guiding());
    QVERIFY(!agent->guides());

    // Guiding that the observer turned on goes off at the next start, as always.
    monitoring->click();
    QTRY_VERIFY_WITH_TIMEOUT(preview(), 30000);
    QTRY_VERIFY_WITH_TIMEOUT(guide->isEnabled(), 10000);
    guide->click();
    QTRY_VERIFY_WITH_TIMEOUT(guiding(), 5000);
    QTest::qWait(1000);
    QVERIFY(guiding());
    monitoring->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitoring->text().contains("Stop"), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(!guiding(), 5000);
    QTest::qWait(5000);
    QVERIFY(!guiding());
    QCOMPARE(starts(), 0);
}

void AgentUiTest::triesOneBurstOfATimelapse()
{
    Night night(9);
    night.window->findChild<QToolButton*>("workspaceTimelapseButton")->click();
    night.letIn();
    if (QTest::currentTestFailed()) return;
    QVERIFY(night.prompt.contains("time-lapse of the Moon"));
    QVERIFY(night.prompt.contains("the serial number of my camera: do not repeat them"));
    QVERIFY(night.good("preview")["ok"].toBool());
    QVERIFY(night.good("camera --roi 320,240,640,480")["ok"].toBool());
    QVERIFY(night.good("camera --aim 0,0,640,480")["reached"].toBool());
    const QJsonObject set = night.good("timelapse intervalSeconds=30 burstSeconds=3 keepPercent=40");
    QCOMPARE(set["timelapse"].toObject()["burstSeconds"].toDouble(), 3.0);
    // Feature-141: two exposures, for a planet only and with room in the interval.
    QVERIFY(night.ask("timelapse longExposureMs=300")["problem"].toString().contains("for a planet only"));
    QVERIFY(night.ask("timelapse preset=planet burstSeconds=3 longExposureMs=300 longBurstSeconds=30")["problem"].toString().contains("at least 36.8"));
    const QJsonObject two = night.good("timelapse preset=planet intervalSeconds=40 longExposureMs=300 longBurstSeconds=30")["timelapse"].toObject();
    QCOMPARE(two["longExposureMs"].toDouble(), 300.0);
    QCOMPARE(two["longBurstSeconds"].toDouble(), 30.0);
    QVERIFY(night.good("timelapse preset=moon intervalSeconds=30 burstSeconds=3 keepPercent=40")["ok"].toBool());
    const QJsonObject trial = night.good("trial");
    QVERIFY(trial["ok"].toBool());
    QCOMPARE(trial["stacks"].toInt(), 1);
    QVERIFY2(trial["framesStacked"].toInt() > 5, QJsonDocument(trial).toJson().constData());
    QVERIFY(QFile::exists(trial["picture"].toString()));
    QVERIFY(trial["folder"].toString().contains("/agent/trials/"));
    QVERIFY(!QDir(night.output.path() + "/timelapses").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());
}

// A busy disk refuses a clip. The flash was found all the same, so an agent must not lower K for it.
void AgentUiTest::aTrialCountsAFlashWhoseClipWasNotSaved()
{
    QTemporaryDir folder;
    QVERIFY(QDir(folder.path()).mkpath("clips"));
    QFile journal(folder.filePath("candidates.txt"));
    QVERIFY(journal.open(QIODevice::WriteOnly));
    const QByteArray trigger = "trigger_frame_index=791 bright_pixel_count=13 peak_sigma=14.87 peak=(565,595) kind=automatic contains_test_signal=yes record_id=a";
    journal.write("2026-12-27T07:17:58.580Z candidate_pending " + trigger + "\n");
    journal.write("2026-12-27T07:17:58.580Z " + trigger + " not_saved=writer busy\n");
    journal.write("2026-12-27T07:18:03.100Z trigger_frame_index=940 bright_pixel_count=9 peak_sigma=6.1 peak=(100,90) kind=automatic record_id=b not_saved=writer busy\n");
    journal.close();
    const QJsonObject trial = readTrial(folder.path(), {{QPoint(566, 594), 15}, {QPoint(300, 300), 7}});
    QCOMPARE(trial["clips"].toInt(), 0);
    QCOMPARE(trial["triggersWithoutAClip"].toInt(), 2);
    QCOMPARE(trial["triggersNotFromTestFlashes"].toInt(), 1);
    QCOMPARE(trial["testFlashes"].toObject()["found"].toInt(), 1);
    const QJsonObject first = trial["triggers"].toArray().first().toObject();
    QCOMPARE(first["clipNotSaved"].toString(), QString("writer busy"));
    QVERIFY(first["testFlash"].toBool());
    QVERIFY(!first.contains("picture"));
}

// An agent may mask a place that triggers again and again, so one flash there must not count twice.
void AgentUiTest::aFlashThatTwoChecksSeeIsOne()
{
    QTemporaryDir folder;
    QVERIFY(QDir(folder.path()).mkpath("faint"));
    QFile journal(folder.filePath("candidates.txt")), faint(folder.filePath("faint/faint.txt"));
    QVERIFY(journal.open(QIODevice::WriteOnly) && faint.open(QIODevice::WriteOnly));
    const auto trigger = [&](int frame, const char* place) {
        journal.write(QString("2026-12-27T07:18:03.100Z trigger_frame_index=%1 bright_pixel_count=9 peak_sigma=7.1 peak=(%2) kind=automatic "
            "record_id=r%1 not_saved=writer busy\n").arg(frame).arg(place).toLatin1());
    };
    const auto find = [&](int id, int frame, int x, int y) {
        faint.write(QString("2026-12-27T07:18:03.100Z possible id=%1 frame=%2 x=%3 y=%4 score=9.0 width_px=5.0\n").arg(id).arg(frame).arg(x).arg(y).toLatin1());
    };
    trigger(940, "100,90");
    find(1, 941, 101, 91);  // The same flash.
    trigger(500, "300,200");
    find(2, 540, 301, 200); // A second one there, more than a second later.
    journal.close();
    faint.close();
    const QJsonObject trial = readTrial(folder.path(), {});
    QCOMPARE(trial["triggersNotFromTestFlashes"].toInt(), 2);
    QCOMPARE(trial["faintFinds"].toArray().size(), 2);
    const QJsonArray places = trial["placesWithMoreThanOne"].toArray();
    QCOMPARE(places.size(), 1);
    QCOMPARE(places[0]["x"].toInt(), 300);
    QCOMPARE(places[0]["times"].toInt(), 2);
}

void AgentUiTest::questionPromptNamesTheLastWatch()
{
    Night night;
    const QString older = night.output.path() + "/events/moon/session-20261213-162140-411";
    const QString newer = night.output.path() + "/events/moon/session-20261216-160350-191";
    for (const QString& folder : {older, newer})
    {
        QVERIFY(QDir().mkpath(folder + "/clips/one"));
        QFile report(folder + "/report.html");
        QVERIFY(report.open(QIODevice::WriteOnly));
        QFile journal(folder + "/candidates.txt");
        QVERIFY(journal.open(QIODevice::WriteOnly));
        journal.write(QByteArray("2026-12-16T18:03:50.192Z monitoring_stop observer=\"") + kObserver + "\"\n");
    }
    const QString text = night.window->findChild<LiveAgent*>()->questionPrompt();
    QVERIFY(text.contains("session-20261216-160350-191"));
    QVERIFY(!text.contains("session-20261213"));
    QVERIFY2(text.contains("16 December 2026, 16:03 UTC, 120 minutes long, with 1 clip"), qPrintable(text));
    QVERIFY(!text.contains(kObserver) && !text.contains(kSite) && !text.contains("41.23"));
    QVERIFY(!text.contains(LiveAgent::kCodePlace + QString(" ")));
}

// Opens the window for SELENEWATCH_AGENT_HOLD seconds and writes the copied prompt to
// SELENEWATCH_AGENT_PROMPT. SELENEWATCH_AGENT_AGE is the Moon's age in days,
// SELENEWATCH_AGENT_WATCH flashes, shadows or timelapse, SELENEWATCH_AGENT_MOUNT none,
// simulated or the ProgID of an ASCOM simulator, SELENEWATCH_AGENT_OUTPUT a folder to keep.
// The start is a bad one: a wrong exposure and a sigma far too high.
void AgentUiTest::holdsAWindowForAnAgent()
{
    const int seconds = qEnvironmentVariableIntValue("SELENEWATCH_AGENT_HOLD");
    if (seconds <= 0) QSKIP("SELENEWATCH_AGENT_HOLD is not set");
    const QString kind = qEnvironmentVariable("SELENEWATCH_AGENT_WATCH", "flashes");
    const QString mount = qEnvironmentVariable("SELENEWATCH_AGENT_MOUNT", "none");
    QVERIFY(mount == "none" || mount == "simulated" || isAscomSimulator(mount.toStdString()));
    Night night(qEnvironmentVariable("SELENEWATCH_AGENT_AGE", "5").toDouble(), kind == "flashes" ? Watch::MoonFlashes : Watch::MoonShadows, mount);
    const QString output = qEnvironmentVariable("SELENEWATCH_AGENT_OUTPUT");
    if (!output.isEmpty())
    {
        QString error;
        QVERIFY2(night.window->applyOutputFolder(output, error), qPrintable(error));
    }
    if (kind == "timelapse") night.window->findChild<QToolButton*>("workspaceTimelapseButton")->click();
    DetectionSettings bad = savedDetectionSettings(savedWatch());
    bad.sigma = 25;
    bad.stabilizeDetection = false;
    auto* panel = night.window->findChild<DetectionPanel*>();
    panel->setSettings(bad);
    emit panel->settingsChanged();
    night.letIn();
    if (QTest::currentTestFailed()) return;
    night.window->resize(1500, 900);
    QVERIFY(night.good("preview")["ok"].toBool());
    QVERIFY(night.good("camera --exposure-ms 4 --gain 20")["ok"].toBool());
    QFile prompt(qEnvironmentVariable("SELENEWATCH_AGENT_PROMPT"));
    QVERIFY(prompt.open(QIODevice::WriteOnly));
    prompt.write(night.prompt.toUtf8());
    prompt.close();
    const QString picture = qEnvironmentVariable("SELENEWATCH_AGENT_WINDOW");
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < seconds * 1000LL && night.window->isVisible())
    {
        QTest::qWait(1000);
        // A picture of the window every ten seconds, to see what the observer sees.
        if (picture.isEmpty() || clock.elapsed() / 1000 % 10 != 0) continue;
        night.window->grab().save(picture);
        night.window->findChild<QDialog*>("agentDialog")->grab().save(QString(picture).replace(".png", "-agent.png"));
    }
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("Feature119-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisym.ttf");
    if (font >= 0) app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).front(), 9));
    AgentUiTest tests;
    const int result = QTest::qExec(&tests, argc, argv);
    QSettings saved;
    saved.clear();
    saved.sync();
    return result;
}
#include "agent_ui_tests.moc"
