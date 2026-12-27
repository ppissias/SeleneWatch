// Feature-124: the simulated stars in the real window, with the panel of the simulated
// camera and Settings, Configure plate solving.
//
// SELENEWATCH_TEST_ASCOM_SIM=<ProgID> adds the whole way with an ASCOM telescope
// simulator. Its tracking must be on, and it must point above the horizon.

#include "mounts/ascom_mount.h"
#include "simulation/star_direction.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/mainwindow.h"

#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtTest/QtTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>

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
// or the ProgID of a telescope simulator.
struct Dome
{
    explicit Dome(const QString& mount, bool site = true)
    {
        QSettings settings;
        settings.clear();
        settings.setValue("simulatedCamera/picture", int(SimulatedPicture::Stars));
        settings.setValue("simulatedCamera/aperture", 200);
        settings.setValue("simulatedCamera/focalLength", 600);
        settings.setValue("guiding/mountKind", mount == "simulated" ? 0 : 1);
        settings.setValue("guiding/ascomDriver", mount == "simulated" ? QString() : mount);
        window = std::make_unique<MainWindow>(nullptr, output.path());
        window->setTestingTools(true);
        ObservingSite place;
        if (site)
        {
            place.latitudeDeg = kLatitude;
            place.longitudeDeg = kLongitude;
        }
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
    [[nodiscard]] QString note() const { return panel->findChild<QLabel*>("simulatedMountNote")->text(); }

    QTemporaryDir output;
    std::unique_ptr<MainWindow> window;
    SimulatedCameraPanel* panel{nullptr};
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
        QTRY_VERIFY2(dome.note().contains("choose under Guiding a telescope simulator"), qPrintable(dome.note()));
    }
    {
        const Dome dome("ASCOM.GS.Sky.Telescope");
        QTRY_VERIFY2(dome.note().contains("never reads a real mount"), qPrintable(dome.note()));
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
    QTRY_VERIFY2_WITH_TIMEOUT(dome.note().contains("shows the stars where"), qPrintable(dome.note()), 15000);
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
    QTimer::singleShot(30000, dome.window.get(), [&] { for (QWidget* open : QApplication::topLevelWidgets()) if (auto* dialog = qobject_cast<QDialog*>(open); dialog && dialog->isModal()) dialog->reject(); });
    for (QAction* action : dome.window->findChildren<QAction*>())
        if (action->text().startsWith("Configure plate solving")) { action->trigger(); break; }
    driver.stop();
    const auto numbers = QRegularExpression(R"(RA ([\d.]+)°\s+Dec ([\d.−-]+)°)").match(found);
    QVERIFY2(numbers.hasMatch(), qPrintable(found));

    AscomSimulatorPosition telescope(simulator.toStdString());
    const auto now = std::chrono::system_clock::now();
    const auto points = telescope.read();
    const MountStance stance{points.raDeg, points.decDeg, points.siderealDeg - greenwichSiderealDeg(now), points.beyondPole, {}};
    const auto pose = skyPose(stance, {up, east}, kLatitude, kLongitude, now);
    QVERIFY(pose);
    constexpr double degrees = std::numbers::pi / 180;
    const double dec = std::asin(pose->centre[2]) / degrees, ra = std::atan2(pose->centre[1], pose->centre[0]) / degrees;
    const double along = std::remainder(numbers.captured(1).toDouble() - ra, 360.0) * std::cos(dec * degrees) * 3600;
    const double north = (QString(numbers.captured(2)).replace("−", "-").toDouble() - dec) * 3600;
    qInfo("solved %.1f arcseconds east and %.1f north of where the telescope looks", along, north);
    QVERIFY(std::hypot(along, north) < 10);

    // Another source: the thread that asks the simulator ends.
    dome.window->findChild<QPushButton*>("stopButton")->click();
    QTRY_VERIFY(dome.window->findChild<QPushButton*>("startButton")->isEnabled());
    QTest::qWait(1500); // The threads of the preview end first.
    const int following = threads();
    dome.choose("synthetic");
    QTRY_VERIFY2_WITH_TIMEOUT(threads() < following, qPrintable(QString::number(following)), 1000);
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("Feature124-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    SimulatedSkyUiTest tests;
    const int result = QTest::qExec(&tests, argc, argv);
    QSettings saved;
    saved.clear();
    saved.sync();
    return result;
}
#include "simulated_sky_ui_tests.moc"
