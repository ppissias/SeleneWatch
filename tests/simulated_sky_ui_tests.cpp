// Feature-124: the simulated stars in the real window, with the panel of the simulated
// camera and Settings, Configure plate solving.
//
// SELENEWATCH_TEST_ASCOM_SIM=<ProgID> adds the whole way with an ASCOM telescope
// simulator. Its tracking must be on, and it must point above the horizon. The practice
// of the polar alignment gives the simulator an invented place, and puts its own back.

#include "simulation/star_direction.h"
#include "simulator_place.h"
#include "sky/moon_position.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/mainwindow.h"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtGui/QAction>
#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QToolButton>

#include <cmath>
#include <numbers>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace {

// Invented: a place in the Atlantic Ocean.
constexpr double kLatitude = 50, kLongitude = -30;

QString astap()
{
    const QString program = qEnvironmentVariable("ProgramFiles") + "/astap/astap_cli.exe";
    return QFileInfo(program).isFile() && QFileInfo(QFileInfo(program).path() + "/d50_0101.1476").isFile() ? program : QString();
}

// The threads of this program.
int threads()
{
    int count = 0;
#ifdef Q_OS_WIN
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 thread{};
    thread.dwSize = sizeof thread;
    for (BOOL more = Thread32First(all, &thread); more; more = Thread32Next(all, &thread)) count += thread.th32OwnerProcessID == GetCurrentProcessId();
    CloseHandle(all);
#endif
    return count;
}

// The window with the simulated camera, a picture of the stars and a mount: "simulated",
// or the ProgID of a mount simulator.
struct Dome
{
    explicit Dome(const QString& mount, double latitude = kLatitude, double longitude = kLongitude)
    {
        QSettings settings;
        settings.clear();
        settings.setValue("simulatedCamera/picture", int(SimulatedPicture::Stars));
        settings.setValue("simulatedCamera/aperture", 200);
        settings.setValue("simulatedCamera/focalLength", 400); // Enough stars for ASTAP on an ASI120MM.
        settings.setValue("guiding/mountKind", mount == "simulated" ? 0 : 1);
        settings.setValue("guiding/ascomDriver", mount == "simulated" ? QString() : mount);
        window = std::make_unique<MainWindow>(nullptr, output.path());
        window->setTestingTools(true);
        ObservingSite place;
        place.latitudeDeg = latitude;
        place.longitudeDeg = longitude;
        place.focalLengthMm = 400;
        window->applySite(place, false, {});
        choose("simulated");
        window->show();
        panel = window->findChild<SimulatedCameraPanel*>();
    }
    void choose(const QString& kind) const
    {
        auto* source = window->findChild<QComboBox*>("sourceComboBox");
        source->setCurrentIndex(source->findData(kind));
        emit source->activated(source->currentIndex());
    }
    // Sets the crooked axis and starts the preview.
    void look(double up, double east) const
    {
        panel->findChild<QDoubleSpinBox*>("simulatedAxisUp")->setValue(up);
        panel->findChild<QDoubleSpinBox*>("simulatedAxisEast")->setValue(east);
        window->findChild<QPushButton*>("startButton")->click();
        panel->requestExposure(1e6);
        QTest::qWait(1500);
    }
    [[nodiscard]] QToolButton* assistant() const { return window->findChild<QToolButton*>("toolPolarButton"); }
    [[nodiscard]] QString note() const { return panel->findChild<QLabel*>("simulatedMountNote")->text(); }

    QTemporaryDir output;
    std::unique_ptr<MainWindow> window;
    SimulatedCameraPanel* panel{nullptr};
};

// Where it is noon now: the practice must not care about the Sun.
double noon()
{
    return std::remainder(180 - QDateTime::currentDateTimeUtc().time().msecsSinceStartOfDay() / 240000.0, 360.0);
}

// An observer who practises: looks at the window that is open and does what it asks for,
// until the knobs are right or the run has ended.
class Observer : public QObject
{
public:
    // What to do instead at some moment; true when it was done.
    std::function<bool(QWidget* window)> trouble;
    QStringList story;      // What the windows said, for a failed test.
    QString measured;       // The correction of the first measurement, after a rough step of that of the next run.
    QString tripod;         // What the rough step asked for first.
    QString lastWords;      // The status of a run that ended.
    int knobTurns{0}, retries{0}, pauses{0};
    bool done{false}, fiveViews{false};

    void practise(const Dome& dome, std::chrono::seconds limit)
    {
        limit_ = QDeadlineTimer(limit);
        connect(&look_, &QTimer::timeout, this, [this] { look(); });
        look_.start(100);
        dome.assistant()->click(); // Returns when the assistant is closed.
        look_.stop();
    }

private:
    void look()
    {
        QWidget* open = QApplication::activeModalWidget();
        if (!open || pending_) return;
        // Pictures of the windows, for the manual and for a look at them.
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !folder.isEmpty())
        {
            const auto* knobs = open->findChild<QLabel*>("polarKnobs");
            const bool tripodStep = knobs && open->windowTitle().contains("tripod");
            const auto* next = open->findChild<QPushButton*>("sequenceAction");
            const QString asks = next && next->text().startsWith("Approve slew") ? "-asks-" + next->text().right(1) : QString();
            const QString name = tripodStep ? open->findChild<QLabel*>("polarDone")->isVisible() ? "polar-tripod-done" : "polar-tripod"
                : !knobs ? open->findChild<QLabel*>("sequenceStatus") ? "polar-run" + asks : "polar-plan" : knobs->isVisible() && !knobs->text().contains("Both") ? "polar-knobs" : "polar-done";
            open->grab().save(folder + "/" + name + ".png");
        }
        if (limit_.hasExpired() && !leaving_) // What it was waiting for.
            for (const auto* label : open->findChildren<QLabel*>())
                if (label->isVisible()) say(label->objectName() + ": " + label->text());
        if (limit_.hasExpired() || leaving_) return leave(open);
        if (trouble && trouble(open)) return;
        const auto text = [&](const char* name) { const auto* label = open->findChild<QLabel*>(name); return label ? label->text() : QString(); };
        if (open->findChild<QLabel*>("polarKnobs")) return adjust(open, text("polarKnobs"), text("polarHistory"), text("polarCorrection"));
        if (open->findChild<QLabel*>("sequenceStatus")) return run(open, text("sequenceStatus"));
        // The planner.
        say(text("startPolarReason"));
        if (press(open, "connectPolarMount")) return;
        if (fiveViews) open->findChild<QCheckBox*>("polarExtraChecks")->setChecked(true);
        if (!prepared_) { prepared_ = press(open, "prepareSimulator"); return; }
        press(open, "startPolar");
    }
    void run(QWidget* open, const QString& status)
    {
        say(status);
        auto* action = open->findChild<QPushButton*>("sequenceAction");
        if (homeAgain_)
        {
            homeAgain_ = !press(open, "prepareSimulator");
            return;
        }
        for (const char* name : {"sequenceHomeConfirm", "sequenceConfirm"})
            if (auto* box = open->findChild<QCheckBox*>(name); box->isEnabled() && !box->isChecked()) return box->setChecked(true);
        if (action->isHidden()) // The run has ended.
        {
            lastWords = status;
            say(open->findChild<QPlainTextEdit*>("sequenceLog")->toPlainText()); // With the reason.
            leaving_ = true;
            return;
        }
        if (action->isEnabled() && action->text().contains("Retry"))
        {
            ++retries;
            open->findChild<QCheckBox*>("sequenceMiss")->setChecked(false);
        }
        press(open, "sequenceAction");
    }
    // Turns the knobs after each new solve, exactly as the window says.
    void adjust(QWidget* open, const QString& knobs, const QString& history, const QString& correction)
    {
        const bool rough = open->windowTitle().contains("tripod");
        if (open->findChild<QLabel*>("polarDone")->isVisible())
        {
            if (!rough) done = leaving_ = true;
            else homeAgain_ = press(open, "measureAgain"); // And then the fine step.
            return;
        }
        if (rough && tripod.isEmpty()) tripod = knobs;
        if (!rough && measured.isEmpty()) measured = correction;
        if (auto* feedback = open->findChild<QPushButton*>("measurePolar"); feedback->text() == "Resume feedback" && press(open, "measurePolar"))
        {
            ++pauses;
            return;
        }
        if (!open->findChild<QLabel*>("polarKnobs")->isVisible() || history == solved_) return;
        solved_ = history;
        say(knobs);
        // Nobody turns a tripod to a tenth of a degree.
        for (const auto& [words, knob, sign] : {std::tuple{"raise the axis ([\\d.]+)°", "knobAltitude", 1}, {"lower the axis ([\\d.]+)°", "knobAltitude", -1},
                {"tripod ([\\d.]+)° east", "knobAzimuth", 1}, {"tripod ([\\d.]+)° west", "knobAzimuth", -1}})
        {
            const auto asked = QRegularExpression(words, QRegularExpression::CaseInsensitiveOption).match(knobs);
            const int degrees = rough && asked.hasMatch() ? static_cast<int>(asked.captured(1).toDouble()) : 0;
            for (int i = 0; i < degrees; ++i) turn(open, knob, sign * 60);
        }
        for (const auto& [words, knob, sign] : {std::tuple{"Raise", "knobAltitude", 1}, {"Lower", "knobAltitude", -1}, {"Turn east", "knobAzimuth", 1}, {"Turn west", "knobAzimuth", -1}})
        {
            const auto asked = QRegularExpression(QString("%1 (\\d+)′").arg(words)).match(knobs);
            const int minutes = asked.hasMatch() ? asked.captured(1).toInt() : 0;
            for (int i = 0; i < minutes / 10; ++i) turn(open, knob, sign * 10);
            for (int i = 0; i < minutes % 10; ++i) turn(open, knob, sign);
        }
    }
    void turn(QWidget* open, const char* knob, int minutes)
    {
        open->findChild<QPushButton*>(QString("%1%2").arg(knob).arg(minutes))->click();
        ++knobTurns;
    }
    bool press(QWidget* open, const char* name)
    {
        QPointer button = open->findChild<QPushButton*>(name);
        if (!button || !button->isVisible() || !button->isEnabled()) return false;
        pending_ = true;
        QTimer::singleShot(0, this, [this, button] {
            pending_ = false; // The click may open the next window and return much later.
            if (button) button->click();
        });
        return true;
    }
    void leave(QWidget* open)
    {
        leaving_ = pending_ = true;
        QTimer::singleShot(0, this, [this, window = QPointer(qobject_cast<QDialog*>(open))] {
            pending_ = false;
            if (window) window->reject();
        });
    }
    void say(const QString& text)
    {
        if (!text.isEmpty() && (story.isEmpty() || story.last() != text)) story << text;
    }

    QTimer look_;
    QDeadlineTimer limit_;
    QString solved_;
    bool pending_{false}, leaving_{false}, prepared_{false}, homeAgain_{false};
};

} // namespace

class SimulatedSkyUiTest : public QObject
{
    Q_OBJECT
private slots:
    void thePictureIsKeptAndTheMoonsControlsRest();
    void saysWhyThereAreNoStars();
    void solvesWhereTheSimulatorPoints_data();
    void solvesWhereTheSimulatorPoints();
    void theAssistantOpensOnlyForPractice();
    void drawnStarsMoveNoRealMount();
    void practisesTheWholeAlignment_data();
    void practisesTheWholeAlignment();
    void clouds();
    void anotherExposureAndGain();
    void endsWhenSomethingGoesWrong_data();
    void endsWhenSomethingGoesWrong();
    void goesToTheMoon_data();
    void goesToTheMoon();
};

void SimulatedSkyUiTest::thePictureIsKeptAndTheMoonsControlsRest()
{
    const Dome dome("simulated");
    QVERIFY(dome.panel);
    auto* picture = dome.panel->findChild<QComboBox*>("simulatedPicture");
    QCOMPARE(picture->currentText(), QString("Stars"));
    QVERIFY(dome.panel->skySettings().picture == SimulatedPicture::Stars);
    const auto enabled = [&](const char* name) { return dome.panel->findChild<QWidget*>(name)->isEnabled(); };
    for (const char* moon : {"simulatedNow", "simulatedAge", "simulatedScattered", "simulatedDriftRa", "simulatedBacklash", "simulatedCentre"})
        QVERIFY2(!enabled(moon), moon);
    for (const char* both : {"simulatedAperture", "simulatedFocalLength", "simulatedAngle", "simulatedSeeing", "simulatedNoise"})
        QVERIFY2(enabled(both), both);
    QVERIFY(enabled("simulatedAxisUp") && enabled("simulatedAxisEast"));
    dome.panel->findChild<QDoubleSpinBox*>("simulatedAxisUp")->setValue(-45);
    dome.panel->findChild<QDoubleSpinBox*>("simulatedAxisEast")->setValue(120);
    QCOMPARE(dome.panel->skySettings().axis.upArcmin, -45.0);
    QCOMPARE(QSettings().value("simulatedCamera/axisEast").toInt(), 120);
    picture->setCurrentIndex(0);
    QVERIFY(!enabled("simulatedAxisUp") && !enabled("simulatedAxisEast"));
    QVERIFY(enabled("simulatedNow") && enabled("simulatedCentre"));
    QVERIFY(!enabled("simulatedAge")); // The phase of now.
    dome.panel->findChild<QCheckBox*>("simulatedNow")->setChecked(false);
    QVERIFY(enabled("simulatedAge"));
    QCOMPARE(QSettings().value("simulatedCamera/picture").toInt(), 0);
    picture->setCurrentIndex(1);
    QCOMPARE(QSettings().value("simulatedCamera/picture").toInt(), 1);
    QCOMPARE(QSettings().value("simulatedCamera/aperture").toInt(), 200);
}

void SimulatedSkyUiTest::saysWhyThereAreNoStars()
{
    {
        const Dome dome("simulated");
        QTRY_VERIFY2(dome.note().contains("choose under Guiding a simulator of ASCOM or EQMOD"), qPrintable(dome.note()));
    }
    {
        const Dome dome("ASCOM.GS.Sky.Telescope");
        QTRY_VERIFY2(dome.note().contains("never reads a real mount"), qPrintable(dome.note()));
    }
    // The program of a simulator does not open by itself: that waits for Connect.
    for (const char* simulator : {"ASCOM.Simulator.Telescope", "EQMOD_SIM.Telescope"})
    {
        const Dome dome(simulator);
        QTRY_VERIFY2(dome.note().contains("Press Connect under Guiding, and it shows the stars where " + QString(simulator)), qPrintable(dome.note()));
        auto* picture = dome.panel->findChild<QComboBox*>("simulatedPicture");
        picture->setCurrentIndex(picture->findData(int(SimulatedPicture::Moon)));
        emit picture->activated(picture->currentIndex());
        QTRY_VERIFY2(dome.note().contains("Press Connect under Guiding, and it follows " + QString(simulator)), qPrintable(dome.note()));
        QVERIFY(dome.window->findChild<QPushButton*>("connectMountButton")->isEnabled());
    }
}

void SimulatedSkyUiTest::solvesWhereTheSimulatorPoints_data()
{
    QTest::addColumn<double>("up");
    QTest::addColumn<double>("east");
    QTest::newRow("straight") << 0.0 << 0.0;
    QTest::newRow("crooked") << 80.0 << -150.0;
}

void SimulatedSkyUiTest::solvesWhereTheSimulatorPoints()
{
    QFETCH(double, up);
    QFETCH(double, east);
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const Dome dome(simulator);
    QTRY_VERIFY2(dome.note().contains("Press Connect under Guiding"), qPrintable(dome.note()));
    dome.window->findChild<QPushButton*>("connectMountButton")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(dome.note().contains("The picture shows the stars where"), qPrintable(dome.note()), 15000);
    // A longitude that is not the simulator's own is said.
    QVERIFY2(dome.note().contains("differs from yours"), qPrintable(dome.note()));
    dome.panel->findChild<QDoubleSpinBox*>("simulatedAxisUp")->setValue(up);
    dome.panel->findChild<QDoubleSpinBox*>("simulatedAxisEast")->setValue(east);
    dome.window->findChild<QPushButton*>("startButton")->click();
    dome.panel->requestExposure(1e6);
    QTest::qWait(3500);

    QString found;
    QTimer driver;
    connect(&driver, &QTimer::timeout, &driver, [&] {
        auto* settings = dome.window->findChild<QPushButton*>("testPlateSolving");
        auto* solve = dome.window->findChild<QPushButton*>("testSolve");
        if (!solve)
        {
            if (settings) QTimer::singleShot(0, settings, &QPushButton::click);
            return;
        }
        // While it works, the same button cancels.
        auto* result = dome.window->findChild<QLabel*>("plateSolveResult");
        if (solve->text() == "Cancel") return;
        if (result->text().isEmpty())
        {
            QTimer::singleShot(0, solve, &QPushButton::click);
            return;
        }
        found = result->text();
        driver.stop();
        qobject_cast<QDialog*>(solve->window())->reject();
        QTimer::singleShot(0, qobject_cast<QDialog*>(settings->window()), &QDialog::reject);
    });
    driver.start(300);
    // The first solve reads the star files from the disk, which can take far longer than the 15 s of the next ones.
    QTimer::singleShot(90000, dome.window.get(), [&] { for (QWidget* open : QApplication::topLevelWidgets()) if (auto* dialog = qobject_cast<QDialog*>(open); dialog && dialog->isModal()) dialog->reject(); });
    for (QAction* action : dome.window->findChildren<QAction*>())
        if (action->text().startsWith("Configure plate solving")) { action->trigger(); break; }
    driver.stop();
    const auto numbers = QRegularExpression(R"(RA ([\d.]+)°\s+Dec ([\d.−-]+)°)").match(found);
    QVERIFY2(numbers.hasMatch(), qPrintable(found));

    AscomSimulator telescope(simulator.toStdString());
    const auto now = std::chrono::system_clock::now();
    const auto points = telescope.read();
    const MountStance stance{points.raDeg, points.decDeg, points.siderealDeg - greenwichSiderealDeg(now), points.beyondPole, {}};
    // The solved frame is some seconds old, and before a crooked mount the stars drift. So
    // the solved place must lie on the way of the last seconds, not where it looks now.
    constexpr double degrees = std::numbers::pi / 180;
    double along = 0, north = 0, ago = -1;
    for (double seconds = 0; seconds <= 30; seconds += 0.25)
    {
        const auto pose = skyPose(stance, {up, east}, kLatitude, kLongitude, now - std::chrono::milliseconds(static_cast<int>(1000 * seconds)));
        QVERIFY(pose);
        const double dec = std::asin(pose->centre[2]) / degrees, ra = std::atan2(pose->centre[1], pose->centre[0]) / degrees;
        const double x = std::remainder(numbers.captured(1).toDouble() - ra, 360.0) * std::cos(dec * degrees) * 3600;
        const double y = (QString(numbers.captured(2)).replace("−", "-").toDouble() - dec) * 3600;
        if (seconds == 0) qInfo("solved %.1f arcseconds east and %.1f north of where the telescope looks now", x, y);
        if (ago >= 0 && std::hypot(x, y) >= std::hypot(along, north)) continue;
        along = x;
        north = y;
        ago = seconds;
    }
    qInfo("%.1f east and %.1f north of where it looked %.1f s ago", along, north, ago);
    QVERIFY(std::hypot(along, north) < 2);

    // Disconnect, or another source: the thread that asks the simulator ends.
    dome.window->findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY(dome.window->findChild<QPushButton*>("startButton")->isEnabled());
    QTest::qWait(1500); // The threads of the preview end first.
    if (up != 0)
    {
        dome.window->findChild<QPushButton*>("disconnectMountButton")->click();
        QTRY_VERIFY2(dome.note().contains("Press Connect under Guiding"), qPrintable(dome.note()));
        return; // The mount's own threads end now too, so they are not counted.
    }
    const int following = threads();
    dome.choose("synthetic");
    QTRY_VERIFY2_WITH_TIMEOUT(threads() < following, qPrintable(QString::number(following)), 1000);
}

void SimulatedSkyUiTest::theAssistantOpensOnlyForPractice()
{
    if (kPolarAlignmentEnabled) QSKIP("The assistant is switched on for everybody");
    for (const char* mount : {"simulated", "ASCOM.GS.Sky.Telescope", ""})
    {
        const Dome dome(mount);
        QVERIFY(!dome.assistant()->isEnabled());
        QVERIFY(!dome.window->findChild<QAction*>("polarAlignmentAction")->isEnabled());
        const auto* moon = dome.window->findChild<QToolButton*>("toolMoonButton");
        QCOMPARE(moon->isEnabled(), kMoonSlewEnabled);
        QCOMPARE(dome.window->findChild<QAction*>("goToMoonAction")->isEnabled(), kMoonSlewEnabled);
        QCOMPARE(moon->toolTip().contains("still under test"), !kMoonSlewEnabled);
        QVERIFY2(moon->toolTip().contains("To practise it"), qPrintable(moon->toolTip()));
        QCOMPARE(dome.assistant()->whatsThis(), dome.assistant()->toolTip());
        QVERIFY2(dome.assistant()->toolTip().contains("still under test") && dome.assistant()->toolTip().contains("To practise it"), qPrintable(dome.assistant()->toolTip()));
        dome.window->setTestingTools(false);
        QVERIFY(!dome.assistant()->isEnabled() && !dome.assistant()->toolTip().contains("practise"));
    }
}

// With a real driver chosen the window is the one for real mounts, and the drawn stars start nothing in it.
void SimulatedSkyUiTest::drawnStarsMoveNoRealMount()
{
    if (!kMoonSlewEnabled) QSKIP("Go to the Moon is switched off for real mounts");
    const Dome dome("ASCOM.GS.Sky.Telescope");
    dome.look(0, 0);
    QString title, status;
    bool started = true, stop = false, prepare = true;
    QTimer::singleShot(500, this, [&] {
        auto* open = QApplication::activeModalWidget();
        if (!open) return;
        title = open->findChild<QLabel*>("moonTitle")->text();
        status = open->findChild<QLabel*>("moonStatus")->text();
        started = open->findChild<QPushButton*>("moonAction")->isEnabled();
        stop = open->findChild<QPushButton*>("moonStop")->isEnabled();
        prepare = open->findChild<QPushButton*>("moonPrepare") != nullptr;
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !folder.isEmpty())
            open->grab().save(folder + "/moon-real-mount.png");
        open->close();
    });
    dome.window->findChild<QToolButton*>("toolMoonButton")->click();
    QCOMPARE(title, QString("The telescope will move by itself"));
    QVERIFY2(status.contains("Use live Preview"), qPrintable(status));
    QVERIFY(!started && stop && !prepare);
}

void SimulatedSkyUiTest::practisesTheWholeAlignment_data()
{
    QTest::addColumn<double>("latitude");
    QTest::addColumn<double>("up");
    QTest::addColumn<double>("east");
    QTest::addColumn<bool>("five");
    QTest::newRow("north, too high and too far east") << 50.0 << 35.0 << 50.0 << false;
    QTest::newRow("north, too low and too far west") << 50.0 << -42.0 << -28.0 << false;
    QTest::newRow("south, too high and too far west") << -35.0 << 26.0 << -61.0 << false;
    QTest::newRow("south, too low and too far east") << -35.0 << -33.0 << 47.0 << false;
    QTest::newRow("straight") << 50.0 << 0.0 << 0.0 << false;
    QTest::newRow("three degrees off, five views") << 50.0 << 100.0 << -150.0 << true;
    QTest::newRow("north, seven degrees off") << 50.0 << -300.0 << 450.0 << false;
    QTest::newRow("south, fifteen degrees off") << -35.0 << 520.0 << -850.0 << false;
}

// Everything that an observer does, in the real windows: prepare the simulator, plan,
// three slews and solves, and the knobs until the assistant is satisfied. With a mount
// more than 5 degrees off first two slews and the whole tripod.
void SimulatedSkyUiTest::practisesTheWholeAlignment()
{
    QFETCH(double, latitude);
    QFETCH(double, up);
    QFETCH(double, east);
    QFETCH(bool, five);
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const SimulatorPlace putBack(simulator);
    const Dome dome(simulator, latitude, noon());
    dome.look(up, east);
    QTRY_VERIFY(dome.assistant()->isEnabled());
    Observer observer;
    observer.fiveViews = five;
    AxisError start{up, east};
    const double total = std::hypot(up, east * std::cos(latitude * std::numbers::pi / 180)) / 60;
    observer.trouble = [&](QWidget* open) {
        if (open->windowTitle().contains("tripod")) start = dome.panel->skySettings().axis; // What it leaves for the knobs.
        return false;
    };
    observer.practise(dome, std::chrono::seconds(total > 5 ? 160 : 120));
    const AxisError left = dome.panel->skySettings().axis;
    qInfo().noquote() << "left" << left.upArcmin << left.eastArcmin << "after" << observer.knobTurns << "turns," << observer.retries << "retries," << observer.pauses << "pauses\n" << observer.tripod << "\n" << observer.measured;
    QVERIFY2(observer.done, qPrintable(observer.story.join("\n")));
    const auto found = [&](const char* axis) { return QRegularExpression(QString("%1\\s+Start ([+-]?\\d+)′").arg(axis)).match(observer.measured).captured(1).toDouble(); };
    QVERIFY(std::abs(found("Altitude \\(\\+ up\\)") + start.upArcmin) <= 1);
    QVERIFY(std::abs(found("Azimuth \\(\\+ east\\)") + start.eastArcmin) <= 1);
    QCOMPARE(!observer.tripod.isEmpty(), total > 5);
    if (total > 5)
    {
        const auto asked = QRegularExpression("tripod ([\\d.]+)° (east|west) and (raise|lower) the axis ([\\d.]+)°").match(observer.tripod);
        QVERIFY2(asked.hasMatch(), qPrintable(observer.tripod));
        QCOMPARE(asked.captured(2) == "west", east > 0);
        QCOMPARE(asked.captured(3) == "lower", up > 0);
        QVERIFY(std::abs(asked.captured(1).toDouble() - std::abs(east) / 60) < 0.5);
        QVERIFY(std::abs(asked.captured(4).toDouble() - std::abs(up) / 60) < 0.5);
        QVERIFY(std::hypot(start.upArcmin, start.eastArcmin) < 120);
    }
    QCOMPARE(observer.retries + observer.pauses, 0);
    QVERIFY(std::hypot(left.upArcmin, left.eastArcmin * std::cos(latitude * std::numbers::pi / 180)) < 2);
}

// Hidden stars fail one solve of the run and one of the adjustment. Both go on afterwards.
void SimulatedSkyUiTest::clouds()
{
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const SimulatorPlace putBack(simulator);
    const Dome dome(simulator, kLatitude, noon());
    dome.look(12, -9);
    QTRY_VERIFY(dome.assistant()->isEnabled());
    Observer observer;
    bool first = false, second = false, over = false;
    observer.trouble = [&](QWidget* open) {
        if (auto* box = open->findChild<QCheckBox*>("sequenceMiss"); box && !first)
        {
            box->setChecked(true);
            first = true;
        }
        auto* box = open->findChild<QCheckBox*>("simulatedClouds");
        if (!box || over) return false;
        if (!second) box->setChecked(second = true);
        if (open->findChild<QPushButton*>("measurePolar")->text() != "Resume feedback") return true;
        box->setChecked(false);
        over = true;
        return false;
    };
    observer.practise(dome, std::chrono::seconds(75));
    QVERIFY2(observer.done, qPrintable(observer.story.join("\n")));
    QCOMPARE(observer.retries, 1);
    QCOMPARE(observer.pauses, 1);
    QVERIFY(over);
}

// Exposure and gain are changed before a slew, and while an image beside the knobs is
// taken. The main window is locked, the camera takes both, and nothing is interrupted.
void SimulatedSkyUiTest::anotherExposureAndGain()
{
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const SimulatorPlace putBack(simulator);
    const Dome dome(simulator, kLatitude, noon());
    dome.look(14, 11);
    QTRY_VERIFY(dome.assistant()->isEnabled());
    const double gainBefore = dome.panel->controls()->controlValue(1).value();
    Observer observer;
    int changes = 0;
    QStringList readings;
    const auto readBack = [&] { return dome.panel->findChild<QLabel*>("simulatedCameraReadback")->text(); };
    observer.trouble = [&](QWidget* open) {
        auto* exposure = open->findChild<QDoubleSpinBox*>("polarExposure");
        auto* gain = open->findChild<QDoubleSpinBox*>("polarGain");
        const auto* action = open->findChild<QPushButton*>("sequenceAction");
        if (changes == 0 && action && action->isEnabled() && action->text().endsWith("view 2"))
        {
            exposure->setValue(1500);
            gain->setValue(gainBefore + 20);
            ++changes;
        }
        const auto* banner = open->findChild<QLabel*>("polarBanner");
        if (changes == 1 && banner && (banner->text().contains("fresh image") || banner->text().contains("Plate solving")))
        {
            readings << readBack();
            exposure->setValue(800);
            gain->setValue(gainBefore + 40);
            ++changes;
        }
        return false;
    };
    observer.practise(dome, std::chrono::seconds(75));
    QVERIFY2(observer.done, qPrintable(observer.story.join("\n")));
    QCOMPARE(changes, 2);
    QCOMPARE(observer.retries + observer.pauses, 0);
    readings << readBack();
    const auto confirmed = [&](int reading, int ms, double gain) {
        return readings[reading].contains(QString("Exposure: %1 ms").arg(ms)) && readings[reading].contains(QString("Gain: %1").arg(gain));
    };
    QVERIFY2(confirmed(0, 1500, gainBefore + 20) && confirmed(1, 800, gainBefore + 40), qPrintable(readings.join("\n")));
    QCOMPARE(dome.panel->controls()->controlValue(0), std::optional(0.8e6));
    QCOMPARE(dome.panel->controls()->controlValue(1), std::optional(gainBefore + 40));
}

void SimulatedSkyUiTest::endsWhenSomethingGoesWrong_data()
{
    QTest::addColumn<QString>("words");
    QTest::addColumn<double>("up");
    QTest::addColumn<double>("east");
    QTest::newRow("STOP during a slew") << "Sequence stopped" << 12.0 << -9.0;
    QTest::newRow("the simulator is disconnected during a slew") << "onnect" << 12.0 << -9.0;
    QTest::newRow("another picture during a slew") << "The simulation needs" << 12.0 << -9.0;
    QTest::newRow("eighteen degrees off") << "The assistant helps up to 15°" << 700.0 << 1500.0;
}

void SimulatedSkyUiTest::endsWhenSomethingGoesWrong()
{
    QFETCH(QString, words);
    QFETCH(double, up);
    QFETCH(double, east);
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const SimulatorPlace putBack(simulator);
    const Dome dome(simulator, kLatitude, noon());
    dome.look(up, east);
    QTRY_VERIFY(dome.assistant()->isEnabled());
    Observer observer;
    bool happened = false;
    observer.trouble = [&](QWidget* open) {
        const auto* status = open->findChild<QLabel*>("sequenceStatus");
        if (happened || !status || !status->text().contains("Moving to the field")) return false;
        happened = true;
        const QString what = QTest::currentDataTag();
        if (what.startsWith("eighteen")) return false;
        if (what.startsWith("STOP")) open->findChild<QPushButton*>("sequenceStop")->click();
        else if (what.startsWith("another")) dome.panel->findChild<QComboBox*>("simulatedPicture")->setCurrentIndex(0);
        else dome.window->findChild<QPushButton*>("disconnectMountButton")->click();
        return true;
    };
    observer.practise(dome, std::chrono::seconds(60));
    qInfo().noquote() << observer.lastWords;
    QVERIFY(happened && !observer.done);
    QVERIFY2(observer.story.join("\n").contains(words), qPrintable(observer.story.join("\n")));
    // The simulator stands still.
    AscomSimulator telescope(simulator.toStdString());
    const auto then = telescope.read();
    QTest::qWait(1000);
    const auto now = telescope.read();
    QVERIFY(std::hypot(std::remainder(now.raDeg - then.raDeg, 360.0) * std::cos(now.decDeg * std::numbers::pi / 180), now.decDeg - then.decDeg) < 0.01);
}

void SimulatedSkyUiTest::goesToTheMoon_data()
{
    QTest::addColumn<double>("latitude");
    QTest::addColumn<double>("past"); // How far the Moon has passed the meridian, in degrees.
    QTest::addColumn<bool>("stop");
    QTest::newRow("north, the Moon in the south-west") << 30.0 << 35.0 << false;
    QTest::newRow("south, the Moon in the east") << -25.0 << -40.0 << false;
    QTest::newRow("STOP during the slew") << 30.0 << 35.0 << true;
}

// Feature-129, as an observer does it: prepare the simulator at pole home, solve, read the
// warning, approve, and once more beside the Moon. The mount stands more than a degree
// crooked. At the end the solver itself finds the stars around the place of the Moon.
void SimulatedSkyUiTest::goesToTheMoon()
{
    QFETCH(double, latitude);
    QFETCH(double, past);
    QFETCH(bool, stop);
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const SimulatorPlace putBack(simulator);
    const auto now = std::chrono::system_clock::now();
    const double longitude = std::remainder(topocentricMoon(geocentricMoon(now), latitude, 0).rightAscensionDeg + past - greenwichSiderealDeg(now), 360.0);
    const Dome dome(simulator, latitude, longitude);
    dome.look(55, -70);
    auto* tool = dome.window->findChild<QToolButton*>("toolMoonButton");
    QTRY_VERIFY(tool->isEnabled());
    dome.window->findChild<QPushButton*>("connectMountButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(dome.window->findChild<QPushButton*>("disconnectMountButton")->isEnabled(), 10000);

    QStringList story, before; // What the window said, and how far the Moon was before each slew.
    QDeadlineTimer limit(std::chrono::seconds(150)), prepared;
    bool ready = false, stopped = false, warned = false, there = false;
    int slews = 0;
    QTimer observer;
    connect(&observer, &QTimer::timeout, this, [&] {
        auto* open = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!open) return;
        const auto text = [&](const char* name) { return open->findChild<QLabel*>(name)->text(); };
        const auto say = [&](const QString& line) { if (story.isEmpty() || story.last() != line) story << line; };
        say(text("moonBanner") + " | " + text("moonStatus") + " | " + text("moonSide"));
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !folder.isEmpty())
            open->grab().save(folder + QString("/moon-%1-").arg(slews) + text("moonBanner").left(18).remove(',').simplified().replace(' ', '-') + ".png");
        auto* action = open->findChild<QPushButton*>("moonAction");
        auto* confirm = open->findChild<QCheckBox*>("moonConfirm");
        auto* halt = open->findChild<QPushButton*>("moonStop");
        if (!halt->isEnabled() || !halt->isVisible()) limit = QDeadlineTimer(0); // It must be there the whole time.
        if (limit.hasExpired()) return open->reject();
        if (!ready)
        {
            open->findChild<QPushButton*>("moonPrepare")->click();
            prepared.setRemainingTime(6000); // It can seem to be home before it starts to move.
            ready = true;
            return;
        }
        if (!prepared.hasExpired()) return;
        const QString banner = text("moonBanner");
        if (stop && banner == "The telescope moves" && !stopped && text("moonMount").contains("moving"))
        {
            stopped = true;
            return halt->click();
        }
        if (stopped && banner == "The telescope stands still") return open->reject();
        there = banner == "The telescope looks at the Moon";
        if (there) return open->reject();
        if (!action->isEnabled())
        {
            if (confirm->isEnabled() && !confirm->isChecked())
            {
                before << text("moonStatus");
                warned = warned || text("moonSide").contains("other side of the pier");
                confirm->setChecked(true);
            }
            return;
        }
        if (action->text() == "Slew to the Moon") ++slews;
        action->click();
    });
    observer.start(100);
    tool->click(); // Returns when the window is closed.
    observer.stop();
    qInfo().noquote() << slews << "slews." << before.join(" ") << (warned ? "Another side of the pier." : "");
    QVERIFY2(!limit.hasExpired(), qPrintable(story.join("\n")));
    if (stop)
    {
        QVERIFY2(stopped && story.last().contains("Standstill confirmed"), qPrintable(story.join("\n")));
        AscomSimulator telescope(simulator.toStdString());
        const auto then = telescope.read();
        QTest::qWait(1000);
        const auto later = telescope.read();
        QVERIFY(std::hypot(std::remainder(later.raDeg - then.raDeg, 360.0) * std::cos(later.decDeg * std::numbers::pi / 180), later.decDeg - then.decDeg) < 0.01);
        return;
    }
    QVERIFY2(there, qPrintable(story.join("\n")));
    QVERIFY(slews == 2 || slews == 3);
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("Feature124-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    // The offscreen platform would take another font than Windows for the pictures.
    if (qEnvironmentVariableIsSet("SELENEWATCH_SIMULATED_PICTURES")) QApplication::setFont(QFont("Segoe UI", 9));
    SimulatedSkyUiTest tests;
    const int result = QTest::qExec(&tests, argc, argv);
    QSettings saved;
    saved.clear();
    saved.sync();
    return result;
}
#include "simulated_sky_ui_tests.moc"
