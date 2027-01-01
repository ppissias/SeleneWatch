// Feature-124: the simulated stars in the real window, with the panel of the simulated
// camera and Settings, Configure plate solving.
//
// SELENEWATCH_TEST_ASCOM_SIM=<ProgID> adds the whole way with an ASCOM telescope
// simulator. Its tracking must be on, and it must point above the horizon. The practice
// of the polar alignment gives the simulator an invented place, and puts its own back.

#include "simulation/star_direction.h"
#include "sky/star_catalogue.h"
#include "sky/star_lookup.h"
#include "sky/target_aim.h"
#include "simulator_place.h"
#include "sky/moon_position.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/mainwindow.h"
#include "ui/star_lookup_client.h"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtGui/QAction>
#include <QtGui/QFontDatabase>
#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDateTimeEdit>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QStatusBar>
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
    void goesToTheTarget_data();
    void goesToTheTarget();
    void recordsAnOccultation();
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
        const auto* moon = dome.window->findChild<QToolButton*>("toolGoToButton");
        QCOMPARE(moon->isEnabled(), kGoToEnabled);
        QCOMPARE(moon->toolTip().contains("still under test"), !kGoToEnabled);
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
    if (!kGoToEnabled) QSKIP("Go to… is switched off for real mounts");
    const Dome dome("ASCOM.GS.Sky.Telescope");
    dome.look(0, 0);
    QString title, status;
    bool started = true, stop = false, prepare = true;
    QTimer::singleShot(500, this, [&] {
        auto* open = QApplication::activeModalWidget();
        if (!open) return;
        title = open->findChild<QLabel*>("goToTitle")->text();
        status = open->findChild<QLabel*>("goToStatus")->text();
        started = open->findChild<QPushButton*>("goToAction")->isEnabled();
        stop = open->findChild<QPushButton*>("goToStop")->isEnabled();
        prepare = open->findChild<QPushButton*>("goToPrepare") != nullptr;
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !folder.isEmpty())
            open->grab().save(folder + "/goto-real-mount.png");
        open->close();
    });
    dome.window->findChild<QToolButton*>("toolGoToButton")->click();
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

void SimulatedSkyUiTest::goesToTheTarget_data()
{
    QTest::addColumn<int>("target");
    QTest::addColumn<int>("next"); // Afterwards from there, in the same window. -1: nothing.
    QTest::addColumn<double>("latitude");
    QTest::addColumn<double>("past"); // How far the target is past the meridian.
    QTest::addColumn<bool>("stop");
    const auto row = [](const char* name, SkyTarget target, int next, double latitude, double past, bool stop = false) {
        QTest::newRow(name) << static_cast<int>(target) << next << latitude << past << stop;
    };
    row("the Moon, north, in the west", SkyTarget::Moon, -1, 30, 35);
    row("the Moon, south, in the east", SkyTarget::Moon, -1, -30, -40);
    row("Saturn and then Neptune, north, in the east", SkyTarget::Saturn, static_cast<int>(SkyTarget::Neptune), 40, -40);
    row("Jupiter, south, in the west", SkyTarget::Jupiter, -1, -30, 35);
    row("STOP during the slew", SkyTarget::Uranus, -1, 30, 35, true);
}

// Features 129 and 143, as an observer does it: prepare the simulator at pole home, choose,
// solve, read the warning and approve. The mount stands more than a degree crooked. The
// Sync and the corrections come by themselves, and at the end the solver finds the stars
// around the target.
void SimulatedSkyUiTest::goesToTheTarget()
{
    QFETCH(int, target);
    QFETCH(int, next);
    QFETCH(double, latitude);
    QFETCH(double, past);
    QFETCH(bool, stop);
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const SimulatorPlace putBack(simulator);
    const auto now = std::chrono::system_clock::now();
    const double ra = targetPlace(static_cast<SkyTarget>(target), {latitude, 0, true}, now).j2000.raDeg;
    const double longitude = std::remainder(ra + past - greenwichSiderealDeg(now), 360.0);
    const Dome dome(simulator, latitude, longitude);
    dome.look(55, -70);
    auto* tool = dome.window->findChild<QToolButton*>("toolGoToButton");
    QTRY_VERIFY(tool->isEnabled());
    dome.window->findChild<QPushButton*>("connectMountButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(dome.window->findChild<QPushButton*>("disconnectMountButton")->isEnabled(), 10000);

    // As a mount that was just switched on. The window has to notice when it tracks.
    AscomMount(simulator.toStdString()).stopTracking();
    QTest::qWait(1500);

    QStringList story, syncs, ends; // What the window said.
    QDeadlineTimer limit(std::chrono::seconds(150)), prepared;
    bool ready = false, stopped = false, asked = false;
    int approvals = 0;
    QTimer observer;
    connect(&observer, &QTimer::timeout, this, [&] {
        auto* open = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!open) return;
        const auto text = [&](const char* name) { return open->findChild<QLabel*>(name)->text(); };
        const auto say = [&](const QString& line) { if (story.isEmpty() || story.last() != line) story << line; };
        say(text("goToBanner") + " | " + text("goToStatus") + " | " + text("goToSync") + " | " + text("goToSide"));
        if (const QString folder = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !folder.isEmpty())
            open->grab().save(folder + QString("/goto-%1-").arg(approvals) + text("goToBanner").left(18).remove(',').simplified().replace(' ', '-') + ".png");
        auto* action = open->findChild<QPushButton*>("goToAction");
        auto* confirm = open->findChild<QCheckBox*>("goToConfirm");
        auto* halt = open->findChild<QPushButton*>("goToStop");
        auto* choice = open->findChild<QComboBox*>("goToTarget");
        if (!halt->isEnabled() || !halt->isVisible()) limit = QDeadlineTimer(0); // It must be there the whole time.
        if (limit.hasExpired()) return open->reject();
        if (!ready)
        {
            open->findChild<QPushButton*>("goToPrepare")->click();
            choice->setCurrentIndex(choice->findData(target));
            prepared.setRemainingTime(6000); // It can seem to be home before it starts to move.
            ready = true;
            return;
        }
        if (!prepared.hasExpired()) return;
        const QString banner = text("goToBanner");
        // One that was only just started is asked again.
        if (!approvals && text("goToStatus").startsWith("Start sidereal tracking")) ready = false;
        if (stop && banner == "The telescope moves" && !stopped && text("goToMount").contains("moving"))
        {
            stopped = true;
            return halt->click();
        }
        if (stopped && banner == "The telescope stands still") return open->reject();
        if (banner.startsWith("The telescope looks at") && !asked)
        {
            ends << banner;
            if (next < 0 || ends.size() > 1) return open->reject();
            choice->setCurrentIndex(choice->findData(next));
        }
        if (!action->isEnabled())
        {
            if (confirm->isEnabled() && !confirm->isChecked())
            {
                syncs << text("goToSync");
                confirm->setChecked(true);
            }
            return;
        }
        if (action->text().startsWith("Go to")) ++approvals;
        asked = true;
        action->click();
        asked = false;
    });
    observer.start(100);
    tool->click(); // Returns when the window is closed.
    observer.stop();
    qInfo().noquote() << approvals << "approvals. Sync:" << syncs.join(" / ") << "\n" << story.join("\n");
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
    QStringList wanted{"The telescope looks at " + targetName(static_cast<SkyTarget>(target))};
    if (next >= 0) wanted << "The telescope looks at " + targetName(static_cast<SkyTarget>(next));
    QCOMPARE(ends, wanted);
    QCOMPARE(approvals, static_cast<int>(wanted.size())); // The corrections did not ask.
    QVERIFY2(syncs.first().startsWith("After the first slew"), qPrintable(syncs.join("\n")));
}

// Feature-144, as an observer does it, with a sky watch chosen: the star, Go to…, its name in
// the picture, a guide star, the calibration, the guiding and the recording. Only the answer
// of the star catalogues is given here. It takes about five minutes.
void SimulatedSkyUiTest::recordsAnOccultation()
{
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty() || astap().isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM, and install ASTAP with D50");
    const SimulatorPlace putBack(simulator);
    constexpr double latitude = 40;
    // A star of about magnitude 10 that stands alone, an hour and a half before the meridian.
    const StarPosition middle{100, 25};
    const auto around = StarCatalogue(QFileInfo(astap()).path().toStdWString()).around(vectorTo(middle), 0.3);
    std::optional<StarPosition> place;
    KnownStar star;
    for (const CatalogueStar& c : around)
    {
        const StarPosition at = placeOf(c.direction);
        if (c.magnitude < 9.5 || c.magnitude > 10.5 || arcsecBetween(at, middle) > 1000) continue;
        if (std::ranges::any_of(around, [&](const CatalogueStar& o) { return &o != &c && o.magnitude < c.magnitude + 4 && arcsecBetween(placeOf(o.direction), at) < 40; })) continue;
        star.name = "Practice star";
        star.raDeg = at.raDeg;
        star.decDeg = at.decDeg;
        star.year = 2025;
        star.magnitude = c.magnitude;
        place = at;
        break;
    }
    QVERIFY(place);
    const double longitude = std::remainder(place->raDeg - 22 - greenwichSiderealDeg(std::chrono::system_clock::now()), 360.0);
    const Dome dome(simulator, latitude, longitude);
    dome.look(20, -15);
    auto* watches = dome.window->findChild<QComboBox*>("targetChoice");
    watches->setCurrentIndex(watches->findData(static_cast<int>(Watch::Sky)));
    emit watches->activated(watches->currentIndex());
    auto* guidingTool = dome.window->findChild<QToolButton*>("toolGuidingButton");
    QTRY_VERIFY(!guidingTool->isEnabled());

    dome.window->findChild<QToolButton*>("toolOccultationButton")->click();
    auto* dialog = dome.window->findChild<QDialog*>("occultationDialog");
    QVERIFY(dialog && dialog->isVisible());
    QTRY_VERIFY(guidingTool->isEnabled()); // For the guide star.
    dome.window->findChild<QPushButton*>("connectMountButton")->click();
    QTRY_VERIFY_WITH_TIMEOUT(dome.window->findChild<QPushButton*>("disconnectMountButton")->isEnabled(), 10000);
    const auto text = [&](const char* step) { return dialog->findChild<QLabel*>(QString("occultationText%1").arg(step))->text(); };
    const auto button = [&](const char* step) { return dialog->findChild<QPushButton*>(QString("occultationButton%1").arg(step)); };
    dialog->findChild<QLineEdit*>("occultationStar")->setText("Practice star");
    emit dome.window->findChild<StarLookupClient*>()->found(star, {});
    auto* time = dialog->findChild<QDateTimeEdit*>("occultationTime");
    time->setDateTime(QDateTime::currentDateTimeUtc().addSecs(3600));
    QTRY_VERIFY2(text("Star").contains("Practice star"), qPrintable(text("Star")));

    // Go to…, with the star already chosen in it.
    QStringList story;
    QDeadlineTimer limit(std::chrono::seconds(170)), prepared;
    bool ready = false, busy = false, arrived = false, offered = false;
    QTimer observer;
    connect(&observer, &QTimer::timeout, this, [&] {
        auto* open = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!open || busy) return;
        if (!open->findChild<QLabel*>("goToBanner")) { story << open->windowTitle(); return open->reject(); }
        const QString banner = open->findChild<QLabel*>("goToBanner")->text(), status = open->findChild<QLabel*>("goToStatus")->text();
        if (const QString line = banner + " | " + status; story.isEmpty() || story.last() != line) story << line;
        if (limit.hasExpired()) return open->reject();
        if (!ready)
        {
            const auto* choice = open->findChild<QComboBox*>("goToTarget");
            offered = choice->currentText().contains("Practice star");
            open->findChild<QPushButton*>("goToPrepare")->click();
            prepared.setRemainingTime(6000);
            ready = true;
            return;
        }
        if (!prepared.hasExpired()) return;
        if (banner.startsWith("The telescope looks at")) { arrived = true; return open->reject(); }
        if (status.startsWith("Start sidereal tracking")) ready = false;
        auto* action = open->findChild<QPushButton*>("goToAction");
        auto* confirm = open->findChild<QCheckBox*>("goToConfirm");
        if (!action->isEnabled()) { if (confirm->isEnabled()) confirm->setChecked(true); return; }
        busy = true;
        action->click();
        busy = false;
    });
    observer.start(100);
    auto* goTo = dialog->findChild<QPushButton*>("occultationGoTo");
    QTRY_VERIFY2_WITH_TIMEOUT(goTo->isEnabled(), qPrintable(goTo->toolTip()), 10000);
    goTo->click(); // Returns when that window is closed.
    observer.stop();
    qInfo().noquote() << story.join("\n");
    QVERIFY2(arrived && offered, qPrintable(story.join("\n")));
    // The picture that was solved last gives the name.
    QTRY_VERIFY2_WITH_TIMEOUT(text("Find").startsWith("Found"), qPrintable(text("Find")), 15000);
    // The exposure that solved the stars is too long for this one, and the window says so.
    QTRY_VERIFY2_WITH_TIMEOUT(text("Exposure").startsWith("Overexposed"), qPrintable(text("Exposure")), 15000);
    double exposure = 1e6;
    while (exposure > 1e4 && !QTest::qWaitFor([&] { return text("Exposure").contains("stood out in all"); }, exposure > 5e5 ? 0 : 8000))
    {
        exposure /= 2;
        dome.panel->requestExposure(exposure);
    }
    qInfo("%.0f ms: %s", exposure / 1000, qPrintable(text("Exposure")));
    QTRY_VERIFY2_WITH_TIMEOUT(text("Exposure").contains("stood out in all"), qPrintable(text("Exposure")), 10000);

    // The guide star, and the guiding on it.
    QTRY_COMPARE(button("Guiding")->text(), QString("Take a guide star"));
    button("Guiding")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(text("Guiding").contains("press Calibrate"), qPrintable(text("Guiding")), 15000);
    auto* calibrate = dome.window->findChild<QPushButton*>("calibrateButton");
    QTRY_VERIFY(calibrate->isEnabled());
    calibrate->click();
    QTRY_VERIFY2_WITH_TIMEOUT(text("Guiding").startsWith("Calibrating"), qPrintable(text("Guiding")), 10000);
    QTRY_VERIFY2_WITH_TIMEOUT(!text("Guiding").startsWith("Calibrating"), qPrintable(text("Guiding")), 200000);
    QVERIFY2(text("Guiding").contains("press Start guiding"), qPrintable(text("Guiding") + dome.window->statusBar()->currentMessage()));
    dome.window->findChild<QPushButton*>("guideButton")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(text("Guiding").startsWith("On. "), qPrintable(text("Guiding")), 10000);

    // The recording, with an event soon.
    dialog->findChild<QSpinBox*>("occultationBefore")->setValue(12);
    dialog->findChild<QSpinBox*>("occultationAfter")->setValue(12);
    time->setDateTime(QDateTime::currentDateTimeUtc().addSecs(25));
    QTRY_VERIFY(button("Record")->isEnabled());
    button("Record")->click();
    QTRY_VERIFY2(text("Record").startsWith("Switched on"), qPrintable(text("Record")));
    // Nothing may take its place now, and no window that could hold it up opens.
    auto* record = dome.window->findChild<QPushButton*>("recordButton");
    QTRY_VERIFY(!record->isEnabled() && !goTo->isEnabled() && !button("Find")->isEnabled());
    QVERIFY2(record->toolTip().contains("Occultation") && button("Find")->toolTip().contains("cancel it first"), qPrintable(record->toolTip() + button("Find")->toolTip()));
    const QString pictures = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES");
    if (!pictures.isEmpty())
    {
        QTest::qWait(3000); // The clock is compared.
        dialog->grab().save(pictures + "/occultation-waiting.png");
    }
    dialog->close(); // It goes on without its window.
    QTest::qWait(1200);
    QVERIFY(guidingTool->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(dialog->isVisible(), 80000); // It opens again with the result.
    qInfo().noquote() << text("Record") << "\n" << text("Guiding");
    QTRY_VERIFY(record->isEnabled());
    QCOMPARE(goTo->toolTip(), QString("Stop guiding first.")); // No longer because of the recording.
    QVERIFY2(text("Record").contains("The whole time"), qPrintable(text("Record")));
    QString notes;
    for (QDirIterator it(dome.output.path(), {"occultation.txt"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) notes = it.next();
    QVERIFY(!notes.isEmpty());
    const QDir folder = QFileInfo(notes).dir();
    for (const char* name : {"recording.ser", "star.png", "star_marked.png", "guiding.txt"}) QVERIFY2(folder.exists(name), name);
    QFile file(notes);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString written = QString::fromUtf8(file.readAll());
    qInfo().noquote() << written;
    QVERIFY(written.contains("coverage: the whole time") && written.contains("mark: identified"));
    QVERIFY(!written.contains("ntp=off")); // A server was asked, whether it answered or not.
    if (!pictures.isEmpty())
    {
        dialog->grab().save(pictures + "/occultation-done.png");
        dome.window->grab().save(pictures + "/occultation-main.png");
    }
    dialog->close();
    QTRY_VERIFY(!guidingTool->isEnabled()); // A sky watch again.
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("Feature124-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    // The offscreen platform has no fonts of its own for the pictures.
    if (qEnvironmentVariableIsSet("SELENEWATCH_SIMULATED_PICTURES"))
    {
        for (const char* file : {"segoeui.ttf", "segoeuib.ttf", "seguisym.ttf"}) QFontDatabase::addApplicationFont(QString("C:/Windows/Fonts/") + file);
        QApplication::setFont(QFont("Segoe UI", 9));
    }
    SimulatedSkyUiTest tests;
    const int result = QTest::qExec(&tests, argc, argv);
    QSettings saved;
    saved.clear();
    saved.sync();
    return result;
}
#include "simulated_sky_ui_tests.moc"
