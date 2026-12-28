// Feature-131: the list of preparations for a flash watch. First what it says about given
// facts, then in the real window with the simulated camera.

#include "display/local_lunar_solver.h"
#include "recording/ser_writer.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/detection_panel.h"
#include "ui/flash_ready_dialog.h"
#include "ui/lunar_atlas_client.h"
#include "ui/mainwindow.h"
#include "ui/preview_widget.h"

#include <QtCore/QDirIterator>
#include <QtCore/QElapsedTimer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUuid>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkProxy>
#include <QtNetwork/QTcpServer>
#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QToolButton>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <random>

using Mark = ReadyStep::Mark;
using Need = ReadyStep::Need;
using R = FlashReadiness;

namespace {

// Everything is done, with a camera in Preview.
FlashReadyFacts allDone()
{
    FlashReadyFacts f;
    f.site = f.running = f.preview = f.camera = f.stabilize = true;
    f.apertureMm = 80;
    f.focalLengthMm = 600;
    f.ground = 0.10;
    f.groundBrightest = 0.14;
    f.stabilization = StabilizationState::Locked;
    f.mount = f.calibrated = f.guiding = f.lockHolds = true;
    f.pointWidth = 2.4;
    f.pointWidthMeasured = true;
    f.ignoreAbove = 0.30;
    f.ignoreMargin = 8;
    f.sigma = 5;
    f.minPixels = 5;
    f.noiseMeasured = true;
    f.noise = 4.2;
    f.place = FlashReadyFacts::Place::Known;
    f.clockWarning = QString();
    f.recentDrops = 0;
    return f;
}

} // namespace

class FlashReadyTest : public QObject
{
    Q_OBJECT
private slots:
    void nothingIsDoneAtFirst();
    void everythingIsDone();
    void judgesEachStep_data();
    void judgesEachStep();
    void aGroupNeedsTheCoordinates();
    void theLightsMeanNothingForARecording();
    void leadsThroughTheWindow();
    void theCoordinatesReachTheReport();
    void afterACloudThereIsOneTry();
    void closingWaitsForTheLastPlace();
    void belongsToTheFlashesOnly();
};

void FlashReadyTest::nothingIsDoneAtFirst()
{
    const FlashReadiness r = judgeFlashReadiness({});
    QCOMPARE(r.done(), 0);
    QVERIFY(!r.ready());
    for (const ReadyStep& step : r.steps) QVERIFY(!step.title.isEmpty() && !step.text.isEmpty());
    QVERIFY(r.steps[R::Site].text.contains("latitude") && r.steps[R::Site].text.contains("focal length"));
    QCOMPARE(r.steps[R::Brightness].why, QString("Start Preview first."));
    QVERIFY(!r.clock.good && !r.frames.good);
}

void FlashReadyTest::everythingIsDone()
{
    const FlashReadiness r = judgeFlashReadiness(allDone());
    for (const ReadyStep& step : r.steps) QVERIFY2(step.mark == Mark::Done, qPrintable(step.title + ": " + step.text));
    QCOMPARE(r.done(), int(R::Count));
    QVERIFY(r.ready() && r.clock.good.value_or(false) && r.frames.good.value_or(false));
    // The optional ones are not missed.
    FlashReadyFacts f = allDone();
    f.mount = f.guiding = f.calibrated = false;
    f.pointWidth = 0;
    f.place = FlashReadyFacts::Place::Unknown;
    QVERIFY(judgeFlashReadiness(f).ready());
    QCOMPARE(judgeFlashReadiness(f).done(), R::Count - 3);
}

void FlashReadyTest::judgesEachStep_data()
{
    using Change = std::function<void(FlashReadyFacts&)>;
    QTest::addColumn<Change>("change");
    QTest::addColumn<int>("step");
    QTest::addColumn<int>("mark");
    QTest::addColumn<QString>("says");
    const auto row = [](const char* name, R::Step step, Mark mark, const char* says, Change change) {
        QTest::newRow(name) << change << int(step) << int(mark) << QString(says);
    };
    row("no focal length", R::Site, Mark::Open, "Still missing: the focal length.", [](auto& f) { f.focalLengthMm = 0; });
    row("no place", R::Site, Mark::Open, "latitude and longitude", [](auto& f) { f.site = false; });
    row("the site is a reminder", R::Site, Mark::Done, "Still right tonight?", [](auto&) {});
    row("too dark", R::Brightness, Mark::Open, "Too dark", [](auto& f) { f.ground = 0.03; });
    row("too bright", R::Brightness, Mark::Open, "Too bright", [](auto& f) { f.ground = 0.22; });
    row("other exposure", R::Brightness, Mark::Again, "Measure again", [](auto& f) { f.groundOld = true; });
    row("not stabilized", R::Stabilization, Mark::Open, "Off", [](auto& f) { f.stabilize = false; });
    row("the Moon is lost", R::Stabilization, Mark::Open, "lost the Moon", [](auto& f) { f.stabilization = StabilizationState::LostFallback; });
    row("a short gap", R::Stabilization, Mark::Done, "holds", [](auto& f) { f.stabilization = StabilizationState::GraceHold; });
    row("no mount", R::Guiding, Mark::Open, "No mount", [](auto& f) { f.mount = f.guiding = f.calibrated = false; });
    row("not guiding yet", R::Guiding, Mark::Open, "not guiding yet", [](auto& f) { f.guiding = false; });
    row("guiding without a lock", R::Guiding, Mark::Open, "lost the Moon", [](auto& f) { f.lockHolds = false; });
    row("seeing typed", R::Seeing, Mark::Done, "you typed", [](auto& f) { f.pointWidthMeasured = false; });
    row("colour", R::Seeing, Mark::Open, "Only for mono", [](auto& f) { f.mono = false; });
    row("all is watched", R::NotWatched, Mark::Open, "Everything is watched", [](auto& f) { f.ignoreAbove = 0; });
    row("only a mask", R::NotWatched, Mark::Done, "2 drawn shapes", [](auto& f) { f.ignoreAbove = 0; f.maskShapes = 2; });
    row("the limit reaches the ground", R::NotWatched, Mark::Open, "part of the ground", [](auto& f) { f.groundBrightest = 0.31; });
    row("the mask covers the ground", R::NotWatched, Mark::Open, "part of the ground", [](auto& f) { f.maskShapes = 1; f.groundMasked = 0.4; });
    row("the ground is not known", R::NotWatched, Mark::Open, "after step 2", [](auto& f) { f.ground.reset(); });
    row("noise not measured", R::Noise, Mark::Open, "K 5.0 with 5 px", [](auto& f) { f.noiseMeasured = false; });
    row("noise under way", R::Noise, Mark::Working, "40%", [](auto& f) { f.measuringNoise = true; f.noiseProgress = 0.4; });
    row("noise with other settings", R::Noise, Mark::Again, "Measure again", [](auto& f) { f.noiseOld = true; });
    row("K in the noise", R::Noise, Mark::Open, "many false finds", [](auto& f) { f.sigma = 4.2; });
    row("another patch", R::Noise, Mark::Again, "minimum patch of 5 px", [](auto& f) { f.noise.reset(); });
    row("coordinates lost", R::Coordinates, Mark::Again, "Lost", [](auto& f) { f.place = FlashReadyFacts::Place::Lost; });
}

void FlashReadyTest::judgesEachStep()
{
    QFETCH(std::function<void(FlashReadyFacts&)>, change);
    QFETCH(int, step);
    QFETCH(int, mark);
    QFETCH(QString, says);
    FlashReadyFacts f = allDone();
    change(f);
    const FlashReadiness r = judgeFlashReadiness(f);
    QVERIFY2(r.steps[step].text.contains(says), qPrintable(r.steps[step].text));
    QCOMPARE(int(r.steps[step].mark), mark);
    // A change of one fact changes no other step, apart from those that look at the ground.
    for (int i = 0; i < R::Count; ++i)
        if (i != step && i != R::NotWatched && i != R::Coordinates && (i != R::Brightness || f.ground)) QVERIFY2(r.steps[i].mark == Mark::Done, qPrintable(r.steps[i].title));
}

void FlashReadyTest::aGroupNeedsTheCoordinates()
{
    FlashReadyFacts f = allDone();
    f.place = FlashReadyFacts::Place::Unknown;
    QVERIFY(judgeFlashReadiness(f).steps[R::Coordinates].need == Need::Optional);
    f.checksPartners = true;
    const FlashReadiness r = judgeFlashReadiness(f);
    QVERIFY(r.steps[R::Coordinates].need == Need::Needed && !r.ready());
    QVERIFY(r.steps[R::Coordinates].text.contains("the flashes of the others"));
    f.stabilization = StabilizationState::LostFallback;
    QVERIFY(judgeFlashReadiness(f).steps[R::Coordinates].why.contains("stabilization"));
}

void FlashReadyTest::theLightsMeanNothingForARecording()
{
    FlashReadyFacts f = allDone();
    f.clockWarning = "Clock: The PC clock is 300 ms behind the time server.";
    f.recentDrops = 12;
    FlashReadiness r = judgeFlashReadiness(f);
    QCOMPARE(r.clock.good, std::optional<bool>(false));
    QCOMPARE(r.frames.good, std::optional<bool>(false));
    QVERIFY(r.ready()); // They are lights, and no steps.
    f.camera = false;
    r = judgeFlashReadiness(f);
    QVERIFY(!r.clock.good && !r.frames.good);
}

// As an observer uses it, with the Moon of the simulated camera.
void FlashReadyTest::leadsThroughTheWindow()
{
    QSettings settings;
    settings.clear();
    settings.setValue("simulatedCamera/age", 5);
    settings.setValue("simulatedCamera/aperture", 80);
    settings.setValue("simulatedCamera/focalLength", 600);
    settings.setValue("guiding/mountKind", 0);
    QTemporaryDir output;
    MainWindow window(nullptr, output.path());
    window.setTestingTools(true);
    auto* source = window.findChild<QComboBox*>("sourceComboBox");
    source->setCurrentIndex(source->findData("simulated"));
    emit source->activated(source->currentIndex());
    window.show();
    auto* button = window.findChild<QPushButton*>("getReadyButton");
    QVERIFY(button && button->isVisible());
    QTRY_VERIFY2(button->text().startsWith("Get ready · "), qPrintable(button->text()));
    button->click();
    auto* list = window.findChild<QDialog*>("flashReadyDialog");
    QVERIFY(list && list->isVisible() && !list->isModal());
    const auto label = [&](const char* name) { return list->findChild<QLabel*>(name)->text(); };
    const auto press = [&](const char* name) { return list->findChild<QPushButton*>(name); };
    const auto picture = [&](const char* name) {
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_READY_PICTURES"); !folder.isEmpty())
            list->grab().save(folder + "/" + name + ".png");
    };

    // 1. The place.
    QVERIFY2(label("readySiteText").contains("latitude"), qPrintable(label("readySiteText")));
    QVERIFY(!press("readyBrightnessButton")->isEnabled() && !press("readyNoiseButton")->isEnabled());
    ObservingSite place;
    place.latitudeDeg = 41.2;
    place.longitudeDeg = 12.9;
    place.apertureMm = 80;
    place.focalLengthMm = 600;
    window.applySite(place, false, {});
    QTRY_COMPARE(label("readySiteMark"), QString("✓"));
    QVERIFY(!label("readySiteText").contains("41") && !label("readySiteText").contains("12.9"));
    picture("start");

    // 2. The ground. At this age the middle of the picture is dark.
    window.findChild<QPushButton*>("startButton")->click();
    QTRY_VERIFY(press("readyBrightnessButton")->isEnabled());
    auto* camera = window.findChild<SimulatedCameraPanel*>();
    const auto expose = [&](double ms) { camera->controls()->setControlValue(0, 1000 * ms); };
    expose(40);
    press("readyBrightnessButton")->click();
    QVERIFY(window.findChild<QDialog*>("measureWindow")->isVisible());
    QVERIFY(window.findChild<QToolButton*>("measureDraw")->isChecked());
    auto* preview = window.findChild<PreviewWidget*>();
    emit preview->regionSelected(QRect(680, 400, 160, 160));
    QTRY_COMPARE_WITH_TIMEOUT(label("readyBrightnessMark"), QString("✓"), 10000);

    // 3. The stabilization, 4. guiding.
    if (press("readyStabilizationButton")->isVisible()) press("readyStabilizationButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(label("readyStabilizationMark"), QString("✓"), 15000);
    QCOMPARE(label("readyGuidingNeed"), QString("optional"));
    press("readyGuidingButton")->click();
    QVERIFY(window.findChild<QDockWidget*>("guidingDock")->isVisible());

    // 6. What is left out can be shown and hidden.
    QTRY_VERIFY(press("readyNotWatchedButton")->isEnabled());
    press("readyNotWatchedButton")->click();
    QTRY_COMPARE(press("readyNotWatchedButton")->text(), QString("Hide it"));
    press("readyNotWatchedButton")->click();
    QTRY_COMPARE(press("readyNotWatchedButton")->text(), QString("Show it"));

    // 7. The noise, and 8. the coordinates.
    press("readyNoiseButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(press("readyNoiseButton")->text(), QString("Stop"), 5000);
    picture("measuring");
    QTRY_VERIFY2_WITH_TIMEOUT(label("readyNoiseText").startsWith("The noise reaches"), qPrintable(label("readyNoiseText")), 60000);
    QTRY_VERIFY(press("readyCoordinatesButton")->isEnabled());
    press("readyCoordinatesButton")->click();
    QTRY_COMPARE(label("readyCoordinatesMark"), QString("…"));
    QTRY_VERIFY2(label("readySummary").startsWith("Everything recommended is done"), qPrintable(label("readySummary")));
    picture("done"); // The match itself is not waited for: this Moon has not the phase of today.

    // Another exposure: what was measured no longer fits. Measure shows the ground of now by itself.
    window.findChild<QDialog*>("measureWindow")->close();
    const QString before = button->text();
    expose(20);
    QTRY_COMPARE_WITH_TIMEOUT(label("readyNoiseMark"), QString("↻"), 10000);
    QTRY_COMPARE(label("readyBrightnessMark"), QString("↻"));
    qInfo() << before << "then" << button->text();
}

// Start monitoring opens a camera again. The coordinates that were found in Preview are then
// found again without a click. They stand in the page of each flash and in the report, also
// for a flash whose clip was still open when the observer stopped.
void FlashReadyTest::theCoordinatesReachTheReport()
{
    QSettings settings;
    settings.clear();
    settings.setValue("simulatedCamera/age", 3.1);
    settings.setValue("simulatedCamera/aperture", 80);
    settings.setValue("simulatedCamera/focalLength", 380); // The whole Moon is in the picture.
    settings.setValue("guiding/mountKind", 0);
    QTemporaryDir output;
    MainWindow window(nullptr, output.path());
    window.setTestingTools(true);
    ObservingSite place;
    place.latitudeDeg = 41.2;
    place.longitudeDeg = 12.9;
    place.apertureMm = 80;
    place.focalLengthMm = 380;
    window.applySite(place, false, {});
    auto* source = window.findChild<QComboBox*>("sourceComboBox");
    source->setCurrentIndex(source->findData("simulated"));
    emit source->activated(source->currentIndex());
    window.show();
    window.findChild<SimulatedCameraPanel*>()->controls()->setControlValue(0, 40000);
    window.findChild<QPushButton*>("startButton")->click();

    auto* determine = window.findChild<QPushButton*>("determineLunarCoordsButton");
    const auto status = [&] { return window.findChild<QLabel*>("lunarCoordsStatusLabel")->text(); };
    QTRY_VERIFY2_WITH_TIMEOUT(determine->isEnabled(), qPrintable(status()), 15000);
    QElapsedTimer timer;
    timer.start();
    determine->click();
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith("Locked ("), qPrintable(status()), 25000);
    qInfo() << "found after" << timer.restart() << "ms:" << status();

    window.findChild<QDoubleSpinBox*>("historySeconds")->setValue(1);
    window.findChild<QDoubleSpinBox*>("postSeconds")->setValue(3);
    window.findChild<QPushButton*>("monitoringButton")->click();
    QVERIFY2(status().startsWith("The stabilization began anew."), qPrintable(status()));
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith("Locked ("), qPrintable(status()), 25000);
    qInfo() << "there again after" << timer.elapsed() << "ms:" << status();

    // One flash with a complete clip, and one whose clip is open at the end.
    const auto pages = [&] {
        QStringList found;
        for (QDirIterator it(output.path(), {"flash-1.html"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) found << it.next();
        found.sort();
        return found;
    };
    const auto read = [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };
    window.findChild<QDoubleSpinBox*>("blipAmplitudeSpinBox")->setValue(5000);
    auto* preview = window.findChild<PreviewWidget*>();
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center()); // Dark ground at this age.
    auto* flash = window.findChild<QPushButton*>("injectBlipButton");
    QTRY_VERIFY(flash->isEnabled());
    flash->click();
    QTRY_COMPARE_WITH_TIMEOUT(pages().size(), 1, 15000);
    QTRY_VERIFY(flash->isEnabled());
    flash->click();
    QTest::qWait(1000);
    window.findChild<QPushButton*>("stopButton")->click();
    QTRY_COMPARE_WITH_TIMEOUT(pages().size(), 2, 15000);
    const auto report = [&] {
        QDirIterator it(output.path(), {"report.html"}, QDir::Files, QDirIterator::Subdirectories);
        return it.hasNext() ? it.next() : QString();
    };
    QTRY_VERIFY_WITH_TIMEOUT(!report().isEmpty(), 15000);

    QList<QPointF> places;
    for (const QString& page : pages())
    {
        const QString html = read(page);
        QVERIFY2(html.contains("\"path\":\"local-locked\""), qPrintable(html.section("local_solve_status", 1).left(200)));
        QVERIFY(html.contains("[\"Copernicus\",") && !html.contains("@@"));
        const QString metadata = read(QFileInfo(page).dir().filePath("event.txt"));
        const auto saved = QRegularExpression("lunar_solve: locked lat=(\\S+) lon=(\\S+)").match(metadata);
        QVERIFY2(saved.hasMatch(), qPrintable(metadata));
        places.append({saved.captured(1).toDouble(), saved.captured(2).toDouble()});
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_READY_PICTURES"); !folder.isEmpty()) QFile::copy(page, folder + "/flash-1.html");
    }
    // "at 2.73° N, 6.86° E, 41 km from Triesnecker" on both cards, and in the details of each flash.
    const QRegularExpression onTheCard(R"(at (\d+\.\d\d)° ([NS]), (\d+\.\d\d)° ([EW]), \d+ km from [A-Z])");
    const QString cards = read(report());
    QVERIFY2(cards.count(onTheCard) >= 2, qPrintable(cards.section("class='evline'", 1).left(400)));
    for (auto it = onTheCard.globalMatch(cards); it.hasNext();)
    {
        const auto card = it.next();
        const QPointF shown(card.captured(1).toDouble() * (card.captured(2) == "N" ? 1 : -1), card.captured(3).toDouble() * (card.captured(4) == "E" ? 1 : -1));
        QVERIFY2(std::ranges::any_of(places, [&](const QPointF& place) { return std::hypot(place.x() - shown.x(), place.y() - shown.y()) < 0.1; }),
            qPrintable(card.captured()));
        qInfo() << card.captured();
    }
    int details = 0;
    for (QDirIterator it(QFileInfo(report()).dir().filePath("events"), {"event-*.html"}, QDir::Files); it.hasNext();)
        details += read(it.next()).count(QRegularExpression("Lunar position</span><span class='v'>\\d+\\.\\d\\d° [NS].* with the coordinates found before the flash"));
    QVERIFY2(details >= 2, qPrintable(QString::number(details)));
    if (const QString folder = qEnvironmentVariable("SELENEWATCH_READY_PICTURES"); !folder.isEmpty())
        QVERIFY(QFile::copy(report(), folder + "/report.html") || QFile::exists(folder + "/report.html"));
}

// Feature-137: a cloud breaks the stabilization. The coordinates are looked for once more by
// themselves. When that finds nothing or is interrupted, nothing more happens until a click.
void FlashReadyTest::afterACloudThereIsOneTry()
{
    QSettings settings;
    settings.clear();
    settings.setValue("simulatedCamera/age", 3.1);
    settings.setValue("simulatedCamera/aperture", 80);
    settings.setValue("simulatedCamera/focalLength", 380);
    settings.setValue("guiding/mountKind", 0);
    QTemporaryDir output;
    MainWindow window(nullptr, output.path());
    window.setTestingTools(true);
    ObservingSite place;
    place.latitudeDeg = 41.2;
    place.longitudeDeg = 12.9;
    place.apertureMm = 80;
    place.focalLengthMm = 380;
    window.applySite(place, false, {});
    // Nothing goes to the website: its way leads to this PC, where nobody answers.
    QTcpServer nobody;
    QVERIFY(nobody.listen(QHostAddress::LocalHost));
    auto* website = window.findChild<LunarAtlasClient*>("flashesLunarClient");
    auto* network = website ? website->findChild<QNetworkAccessManager*>() : nullptr;
    QVERIFY(network);
    network->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", nobody.serverPort()));
    int asked = 0;
    connect(website, &LunarAtlasClient::solveStatusChanged, this, [&](const QString& text) { asked += text.startsWith("Querying"); });

    auto* source = window.findChild<QComboBox*>("sourceComboBox");
    source->setCurrentIndex(source->findData("simulated"));
    emit source->activated(source->currentIndex());
    window.show();
    auto* camera = window.findChild<SimulatedCameraPanel*>()->controls();
    camera->setControlValue(0, 40000);
    window.findChild<QPushButton*>("startButton")->click();

    auto* determine = window.findChild<QPushButton*>("determineLunarCoordsButton");
    auto* solver = window.findChild<QComboBox*>("flashesLunarSolverCombo");
    const auto status = [&] { return window.findChild<QLabel*>("lunarCoordsStatusLabel")->text(); };
    const auto cloud = [&](bool there) { camera->setControlValue(0, there ? 40 : 40000); };
    const QString waiting = "The stabilization began anew.";
    const auto choose = [&](LunarAtlasSolverMode mode) { solver->setCurrentIndex(solver->findData(static_cast<int>(mode))); };
    QTRY_VERIFY2_WITH_TIMEOUT(determine->isEnabled(), qPrintable(status()), 15000);
    determine->click();
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith("Locked ("), qPrintable(status()), 25000);

    // Found again with the maps in the program.
    cloud(true);
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith(waiting), qPrintable(status()), 15000);
    QTest::qWait(500);
    QVERIFY2(status().startsWith(waiting), qPrintable(status())); // It waits for the Moon.
    cloud(false);
    QElapsedTimer timer;
    timer.start();
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith("Locked ("), qPrintable(status()), 40000);
    qInfo() << "found again after" << timer.elapsed() << "ms";
    QCOMPARE(asked, 0);

    // With the solver that the observer chose. Another cloud interrupts the one try.
    choose(LunarAtlasSolverMode::SkySolverOnline);
    cloud(true);
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith(waiting), qPrintable(status()), 15000);
    cloud(false);
    QTRY_COMPARE_WITH_TIMEOUT(asked, 1, 25000);
    cloud(true);
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith("Lost"), qPrintable(status()), 15000);
    cloud(false);
    QTRY_VERIFY2_WITH_TIMEOUT(determine->isEnabled(), qPrintable(status()), 25000);
    QTest::qWait(1500);
    QVERIFY2(status().startsWith("Lost earlier"), qPrintable(status()));

    // The try finds nothing. Neither now nor after another cloud does anything more happen.
    choose(LunarAtlasSolverMode::LocalOffline);
    determine->click();
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith("Locked ("), qPrintable(status()), 25000);
    nobody.close(); // Now the way is closed, which is known at once.
    choose(LunarAtlasSolverMode::SkySolverOnline);
    cloud(true);
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith(waiting), qPrintable(status()), 15000);
    cloud(false);
    QTRY_VERIFY2_WITH_TIMEOUT(status().startsWith("Not solved: "), qPrintable(status()), 40000);
    QCOMPARE(asked, 2);
    cloud(true);
    QTRY_VERIFY_WITH_TIMEOUT(!determine->isEnabled(), 15000);
    cloud(false);
    QTRY_VERIFY_WITH_TIMEOUT(determine->isEnabled(), 25000);
    QTest::qWait(1500);
    QVERIFY2(status().startsWith("Not solved: "), qPrintable(status()));
    QCOMPARE(asked, 2);
}

// Feature-137: a flash just before Stop. The window says that it is closing until the place of
// the flash is found, and the report has it.
void FlashReadyTest::closingWaitsForTheLastPlace()
{
    QSettings().clear();
    QTemporaryDir output;
    // A full Moon as dark as the earthlit ground, so that flashes are looked for.
    auto solver = std::make_shared<LocalLunarSolver>();
    if (!solver->loadMaps(defaultLunarMapDirectory())) QSKIP("The lunar maps are missing.");
    const auto start = std::chrono::sys_days{std::chrono::year{2018} / 7 / 27} + std::chrono::hours{20};
    QImage moon;
    QVERIFY(moon.loadFromData(QByteArray::fromBase64(solver->renderSyntheticMoonJpeg(computeLunarEphemeris(start), 220, 640, 640, false, 15, 1)), "JPEG"));
    moon = moon.convertToFormat(QImage::Format_Grayscale8);
    const QString path = output.filePath("moon.ser");
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        SerWriter writer(file);
        QString error;
        std::mt19937 random(7);
        std::normal_distribution<double> noise(0, 1.5);
        for (int i = 0; i < 180; ++i)
        {
            Frame frame;
            frame.width = moon.width();
            frame.height = moon.height();
            frame.format = PixelFormat::Mono8;
            frame.significantBits = 8;
            frame.frameIndex = i;
            frame.timestamp = start + std::chrono::milliseconds(i * 50);
            for (int y = 0; y < frame.height; ++y)
                for (int x = 0; x < frame.width; ++x)
                    frame.data.push_back(static_cast<uint8_t>(std::clamp(5 + 0.22 * moon.constScanLine(y)[x] + noise(random), 0.0, 255.0)));
            if (i == 0) QVERIFY2(writer.start(frame, "TestCam", error, false), qPrintable(error));
            QVERIFY2(writer.append(frame, error), qPrintable(error));
        }
        QVERIFY2(writer.finish(error), qPrintable(error));
    }

    MainWindow window(nullptr, output.path());
    window.setTestingTools(true);
    window.show();
    window.selectRecording(path);
    window.findChild<QDoubleSpinBox*>("historySeconds")->setValue(1);
    window.findChild<QDoubleSpinBox*>("postSeconds")->setValue(1);
    auto* begin = window.findChild<QPushButton*>("startButton");
    auto* monitoring = window.findChild<QPushButton*>("monitoringButton");
    QTRY_VERIFY_WITH_TIMEOUT(begin->isEnabled(), 10000);
    QCOMPARE(begin->text(), QString("Start preview"));
    begin->click();
    QTRY_VERIFY_WITH_TIMEOUT(monitoring->isEnabled(), 10000);
    monitoring->click();
    QTRY_COMPARE_WITH_TIMEOUT(monitoring->text(), QString("Stop monitoring"), 5000);
    window.findChild<QDoubleSpinBox*>("blipAmplitudeSpinBox")->setValue(120);
    auto* preview = window.findChild<PreviewWidget*>();
    QTRY_VERIFY(!preview->imageRect().isEmpty());
    QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, preview->imageRect().center() + QPoint(20, 30));
    auto* flash = window.findChild<QPushButton*>("injectBlipButton");
    QTRY_VERIFY(flash->isEnabled());
    QTest::qWait(3000); // The detector learns.
    flash->click();
    QTest::qWait(500);

    window.findChild<QPushButton*>("stopButton")->click();
    QElapsedTimer timer;
    timer.start();
    QCOMPARE(begin->text(), QString("Closing…"));
    QVERIFY(!begin->isEnabled());
    const auto report = [&] {
        QDirIterator it(output.path(), {"report.html"}, QDir::Files, QDirIterator::Subdirectories);
        return it.hasNext() ? it.next() : QString();
    };
    bool shown = false;
    QString said;
    while (report().isEmpty() && timer.elapsed() < 60000)
    {
        QTest::qWait(20);
        QVERIFY(!begin->isEnabled() || !report().isEmpty());
        auto* closing = window.findChild<QDialog*>("closingSession");
        if (!closing || !closing->isVisible()) continue;
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_READY_PICTURES"); !shown && !folder.isEmpty())
        {
            closing->grab().save(folder + "/closing.png");
            window.grab().save(folder + "/closing-main.png");
        }
        shown = true;
        QVERIFY(!closing->isModal());
        said = closing->findChild<QLabel*>()->text();
    }
    qInfo() << "report after" << timer.elapsed() << "ms, said:" << said;
    QVERIFY(!report().isEmpty());
    QVERIFY(shown || timer.elapsed() < 1500);
    if (shown) QVERIFY2(said.contains("Still closing."), qPrintable(said));
    QTRY_COMPARE(begin->text(), QString("Start preview"));
    QVERIFY(begin->isEnabled());
    if (shown) QVERIFY(!window.findChild<QDialog*>("closingSession")->isVisible());

    int places = 0;
    for (QDirIterator it(QFileInfo(report()).dir().filePath("events"), {"event-*.html"}, QDir::Files); it.hasNext();)
    {
        QFile page(it.next());
        QVERIFY(page.open(QIODevice::ReadOnly));
        const QString html = QString::fromUtf8(page.readAll());
        QVERIFY2(!html.contains("queued in background"), qPrintable(page.fileName()));
        places += html.count(QRegularExpression("Lunar position</span><span class='v'>\\d+\\.\\d\\d° [NS]"));
    }
    QCOMPARE(places, 1);
}

void FlashReadyTest::belongsToTheFlashesOnly()
{
    QSettings().clear();
    QTemporaryDir output;
    MainWindow window(nullptr, output.path());
    window.show();
    auto* button = window.findChild<QPushButton*>("getReadyButton");
    button->click();
    auto* list = window.findChild<QDialog*>("flashReadyDialog");
    QVERIFY(list->isVisible());
    window.findChild<QToolButton*>("workspaceShadowsButton")->click();
    QVERIFY(!button->isVisible());
    QTRY_VERIFY(!list->isVisible());
    window.findChild<QToolButton*>("workspaceFlashesButton")->click();
    QVERIFY(button->isVisible());
}

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("Feature131-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    // The offscreen platform would take another font than Windows for the pictures.
    if (qEnvironmentVariableIsSet("SELENEWATCH_READY_PICTURES")) QApplication::setFont(QFont("Segoe UI", 9));
    FlashReadyTest tests;
    const int result = QTest::qExec(&tests, argc, argv);
    QSettings saved;
    saved.clear();
    saved.sync();
    return result;
}

#include "flash_ready_tests.moc"
