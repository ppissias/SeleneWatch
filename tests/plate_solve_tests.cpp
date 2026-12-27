#include "sky/plate_solve.h"
#include "ui/plate_solve_dialog.h"
#include "ui/plate_solve_settings_dialog.h"
#include "ui/horizon_dialog.h"
#include "ui/mainwindow.h"
#include "ui/preview_widget.h"
#include "ui/cameras/camera_panel.h"
#include "ui/widgets/theme.h"
#include "fake_zwo_api.h"

#include <QtCore/QFile>
#include <QtCore/QElapsedTimer>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtGui/QHelpEvent>
#include <QtGui/QFontDatabase>
#include <QtTest/QTest>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QAbstractSpinBox>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QToolTip>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>

#include <fitsio.h>
#include <cmath>

namespace
{
std::shared_ptr<Frame> testFrame(int width = 128)
{
    auto f = std::make_shared<Frame>();
    f->width = width;
    f->height = 96;
    f->data.resize(width * f->height, 10);
    f->data[0] = 220;
    return f;
}

bool save(QString path, QByteArray bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

// The test executable doubles as either solver, checking FITS with an
// independent reader, then returning controlled success and failure cases.
int fakeSolver(const QStringList& args)
{
    const bool watney = args[1] == "blind" || args[1] == "nearby";
    auto value = [&](QString key) { return args.value(args.indexOf(key) + 1); };
    const QString path = value(watney ? "--image" : "-f");
    if (watney ? !args.contains("--wcs") : !args.contains("-wcs")) return 2;
    fitsfile* input = nullptr;
    int status = 0;
    fits_open_file(&input, QFile::encodeName(path).constData(), READONLY, &status);
    if (status) return 3;
    long size[2]{};
    fits_get_img_size(input, 2, size, &status);
    unsigned short pixel = 0;
    fits_read_img(input, TUSHORT, 1 + (size[1]-1)*size[0], 1, nullptr, &pixel, nullptr, &status);
    fits_close_file(input, &status);
    if (status || !((pixel == 220 && size[1] == 96) || (pixel == 80 && size[1] == 64))) return 4;
    if (args.contains("-ra") && size[1] == 96 && (value("-ra").toDouble() != 0 || value("-spd").toDouble() != 70
        || value("-r") != "3" || value("-z") != "1")) return 5;
    if (size[0] == 130) QThread::sleep(5);
    const auto base = path.chopped(5);
    if (watney) save(value("--out"), R"({"success":true})");
    else save(base + ".ini", size[0] == 131 ? "PLTSOLVD=F" : "PLTSOLVD=T\r\nWARNING=Check focus");
    QByteArray header;
    for (QByteArray line : {"CTYPE1  = 'RA---TAN'", "CTYPE2  = 'DEC--TAN'", "EQUINOX = 2000",
        "CRPIX1  = 64.5", "CRPIX2  = 48.5", "CRVAL1  = 359.999", "CRVAL2  = -20",
        "CD1_1   = -0.001", "CD1_2   = 0", "CD2_1   = 0", "CD2_2   = 0.001", "END"})
        header += line.leftJustified(80);
    // The simulated camera follows the requested nearby centre exactly.
    // Independent rotation and sign tests use fixed ERFA fixtures instead.
    if (args.contains("-ra") && size[1] == 64)
    {
        auto card = [&](QByteArray key, double number) {
            header.replace(header.indexOf(key),80,(key + "= " + QByteArray::number(number,'f',8)).leftJustified(80));
        };
        card("CRPIX2  ",32.5);
        card("CRVAL1  ",value("-ra").toDouble()*15);
        card("CRVAL2  ",value("-spd").toDouble()-90);
    }
    if (size[0] == 129) header.replace("CD2_2", "WRONG");
    if (size[0] == 132) header.replace("0.001", "0e000");
    if (size[0] != 133 && !(size[0] == 135 && watney)) save(watney ? value("--wcs") : base + ".wcs", header);
    if ((size[0] == 135 && !watney) || (size[0] == 136 && watney)) return 1;
    return size[0] == 134 ? 1 : 0;
}
}

class PlateSolveTest : public QObject
{
    Q_OBJECT
private slots:
    void init() { QSettings().clear(); }

    void preferences()
    {
        QTemporaryDir root;
        const auto exe = QCoreApplication::applicationFilePath();
        const auto astap = root.filePath("astap.exe"), watney = root.filePath("watney.exe");
        QVERIFY(QFile::copy(exe, astap));
        QVERIFY(QFile::copy(exe, watney));
        QVERIFY(save(root.filePath("d50_0101.1476"), "tile"));
        QVERIFY(save(root.filePath("watney-solve-config.yml"), "quadDbPath: './catalogue files' # local\n"));
        QVERIFY(QDir(root.path()).mkdir("catalogue files"));
        QVERIFY(save(root.filePath("catalogue files/test.qdbindex"), "index"));
        QVERIFY(save(root.filePath("catalogue files/test.qdb"), "tiles"));
        QSettings old;
        old.setValue("plateSolve/astap", astap);
        old.setValue("plateSolve/watney", watney);
        old.setValue("plateSolve/useWatney", true);
        const auto original = savedPlateSolveSettings();
        QVERIFY(original.useWatney && original.astap == astap && original.watney == watney);
        QVERIFY(original.fullResolutionForNarrow && !original.fallback && !original.automaticExposure);
        QCOMPARE(original.longestSeconds, 5);
        QCOMPARE(original.timeoutSeconds, 90);
        PlateSolveSettingsDialog dialog(nullptr);
        dialog.show();
        for (auto name : {"preferredSolver", "astapExecutable", "watneyExecutable", "solverFallback",
                          "narrowFullResolution", "automaticStarExposure", "longestTrial", "solveTimeout", "testPlateSolving"})
        {
            const auto* control = dialog.findChild<QWidget*>(name);
            QVERIFY2(control && !control->toolTip().isEmpty(), name);
            QCOMPARE(control->whatsThis(), control->toolTip());
        }
        QCOMPARE(dialog.findChild<QComboBox*>("preferredSolver")->currentIndex(), 1);
        QVERIFY(dialog.findChild<QLabel*>("astapStatus")->text().contains("D50"));
        QVERIFY(dialog.findChild<QLabel*>("watneyStatus")->text().contains("quad database files found"));
        dialog.findChild<QCheckBox*>("solverFallback")->setChecked(true);
        dialog.findChild<QCheckBox*>("narrowFullResolution")->setChecked(false);
        dialog.findChild<QCheckBox*>("automaticStarExposure")->setChecked(true);
        dialog.findChild<QDoubleSpinBox*>("longestTrial")->setValue(8.25);
        dialog.findChild<QSpinBox*>("solveTimeout")->setValue(42);
        dialog.findChild<QComboBox*>("preferredSolver")->setCurrentIndex(0);
        PlateSolveSettings draft;
        connect(&dialog, &PlateSolveSettingsDialog::testRequested, &dialog,
            [&](const PlateSolveSettings& settings) { draft = settings; });
        dialog.findChild<QPushButton*>("testPlateSolving")->click();
        QVERIFY(draft.fallback && !draft.useWatney && draft.automaticExposure && !draft.fullResolutionForNarrow);
        QCOMPARE(draft.longestSeconds, 8.25);
        QCOMPARE(draft.timeoutSeconds, 42);
        QCOMPARE(draft.astap, astap);
        QCOMPARE(draft.watney, watney);
        QVERIFY(savedPlateSolveSettings() == original);
        if (qEnvironmentVariableIsSet("SELENEWATCH_SETTINGS_SCREENSHOT"))
            dialog.grab().save(qEnvironmentVariable("SELENEWATCH_SETTINGS_SCREENSHOT"));
        dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
        QVERIFY(savedPlateSolveSettings() == draft);
        PlateSolveSettingsDialog reopened(nullptr);
        reopened.findChild<QLineEdit*>("astapExecutable")->clear();
        reopened.findChild<QLineEdit*>("watneyExecutable")->clear();
        reopened.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
        QVERIFY(savedPlateSolveSettings() == draft);
    }

    void fallback()
    {
        std::atomic_bool cancel = false;
        SolveOptions options{StarSolver::Astap, QCoreApplication::applicationFilePath()};
        QVERIFY(!solveStarField(testFrame(131), options, {}, cancel).solution);
        options.fallbackExecutable = options.executable;
        auto result = solveStarField(testFrame(131), options, {}, cancel);
        QVERIFY2(result.solution, qPrintable(result.message));
        QVERIFY(result.message.contains("ASTAP failed") && result.message.contains("Watney solved"));
        result = solveStarField(testFrame(), options, {}, cancel);
        QVERIFY(result.solution && !result.message.contains("Watney"));
        result = solveStarField(testFrame(135), options, {}, cancel);
        QVERIFY(!result.solution && result.message.contains("Missing or inconsistent WCS"));
        options.heightDeg = 0.096;
        result = solveStarField(testFrame(131), options, {}, cancel);
        QVERIFY(!result.solution && result.message.contains("Watney skipped"));
        options.solver = StarSolver::Watney;
        options.heightDeg = 0;
        result = solveStarField(testFrame(136), options, {}, cancel);
        QVERIFY(result.solution && result.message.contains("Watney failed") && result.message.contains("ASTAP solved"));
        options.executable.clear();
        result = solveStarField(testFrame(), options, {}, cancel);
        QVERIFY(result.solution && result.message.contains("Watney skipped"));
        cancel = true;
        result = solveStarField(testFrame(), options, {}, cancel);
        QVERIFY(!result.solution && result.message == "Cancelled.");
    }

    void exposure()
    {
        auto f = testFrame();
        QCOMPARE(measureStarField(*f).peaks, 0);
        for (int y = 5; y < 90; y += 14)
            for (int x = 5; x < 120; x += 16)
            {
                const int p = y * f->width + x;
                f->data[p] = 145;
                for (int offset : {-128,-1,1,128}) f->data[p + offset] = 45;
            }
        const auto field = measureStarField(*f);
        QCOMPARE(field.peaks, 56);
        ExposureTrial trial{0.1,0.01,0.3};
        QVERIFY(!nextStarExposure(field, trial));
        QCOMPARE(nextStarExposure({}, trial).value_or(0), 0.3);
        QCOMPARE(nextStarExposure({3,0.7,0}, trial).value_or(0), 0.1/3);
        trial.direction = 1;
        QVERIFY(!nextStarExposure({0,0.01,0.6}, trial));
        trial.changes = 6;
        QVERIFY(!nextStarExposure({}, trial));
        QVERIFY(!nextStarExposure({}, {}));
    }

    void protocols()
    {
        SolveOptions options{StarSolver::Astap, QCoreApplication::applicationFilePath(), 0.096};
        std::atomic_bool cancel = false;
        for (auto solver : {StarSolver::Astap, StarSolver::Watney})
        {
            options.solver = solver;
            options.heightDeg = solver == StarSolver::Astap ? 0.096 : 0;
            auto f = testFrame();
            const auto before = f->data;
            const auto result = solveStarField(f, options, {}, cancel);
            QVERIFY2(result.solution, qPrintable(result.message));
            QVERIFY(before == f->data);
            QCOMPARE(result.solution->decDeg, -20.0);
            QVERIFY(std::abs(result.solution->raDeg - 359.999) < 1e-8);
            QCOMPARE(result.solution->arcsecPerPixel, 3.6);
            QVERIFY(!result.solution->mirrored);
            if (solver == StarSolver::Astap) QVERIFY(result.message.contains("Check focus"));
        }
        options.solver = StarSolver::Astap;
        options.centre = StarPosition{0, -20};
        options.fullResolution = true;
        QVERIFY(solveStarField(testFrame(), options, {}, cancel).solution);
        options.centre.reset();
        for (int width : {129,131,132,133,134})
            QVERIFY(!solveStarField(testFrame(width), options, {}, cancel).solution);
        options.heightDeg = 4;
        QVERIFY(!solveStarField(testFrame(), options, {}, cancel).solution);
        options.timeoutMs = 200;
        QVERIFY(solveStarField(testFrame(130), options, {}, cancel).message.contains("timed out"));
        cancel = true;
        QVERIFY(solveStarField(testFrame(), options, {}, cancel).message.contains("Cancelled"));
    }

    void testDialogHelpAndLayout()
    {
        PlateSolveSettings settings;
        settings.astap = QCoreApplication::applicationFilePath();
        settings.automaticExposure = true;
        PlateSolveDialog dialog({0.096, "Live camera", {0.01, 0.001, 0.04}, [] { return true; },
            [](double) {}}, settings, nullptr);
        dialog.show();
        QApplication::processEvents();
        auto* advanced = dialog.findChild<QToolButton*>("testAdvanced");
        QVERIFY(advanced && !advanced->toolTip().isEmpty());
        advanced->click();
        QApplication::processEvents();
        QVERIFY(advanced->isChecked());
        if (qEnvironmentVariableIsSet("SELENEWATCH_SOLVE_ADVANCED_SCREENSHOT"))
            dialog.grab().save(qEnvironmentVariable("SELENEWATCH_SOLVE_ADVANCED_SCREENSHOT"));
        QVERIFY(dialog.width() >= dialog.minimumSizeHint().width());
        for (QWidget* widget : dialog.findChildren<QWidget*>())
        {
            if (!widget->isVisible() || widget->objectName().startsWith("qt_")) continue;
            const bool control = qobject_cast<QAbstractButton*>(widget) || qobject_cast<QAbstractSpinBox*>(widget);
            if (!control) continue;
            const QString name = widget->objectName();
            QVERIFY2(!widget->toolTip().isEmpty() && widget->whatsThis() == widget->toolTip(), qPrintable(name));
            QVERIFY2(widget->width() >= widget->minimumSizeHint().width(), qPrintable(name));
            const QPoint right = widget->mapTo(&dialog, QPoint(widget->width() - 1, 0));
            QVERIFY2(right.x() < dialog.width(), qPrintable(name));
        }
        auto hasHelp = [&](const QString& prefix) {
            for (QLabel* label : dialog.findChildren<QLabel*>())
                if (label->isVisible() && label->text().startsWith(prefix) && label->text().contains("ⓘ")) return true;
            return false;
        };
        QVERIFY(hasHelp("Field height"));
        QVERIFY(hasHelp("Longest trial"));
        QVERIFY(hasHelp("RA (J2000)"));
        QVERIFY(hasHelp("Dec (J2000)"));
        QVERIFY(dialog.findChild<QCheckBox*>("testNearbySearch")->toolTip().contains("3°"));
        QVERIFY(dialog.findChild<QDoubleSpinBox*>("testRaDegrees")->toolTip().contains("15"));
        QVERIFY(dialog.findChild<QDoubleSpinBox*>("testDecDegrees")->toolTip().contains("north"));
        QVERIFY(dialog.findChild<QCheckBox*>("findStarExposure")->toolTip().contains("restored"));
        QVERIFY(dialog.findChild<QDoubleSpinBox*>("testLongestTrial")->toolTip().contains("Longest exposure"));
        dialog.reject();
    }

    void automaticRestores_data()
    {
        QTest::addColumn<bool>("cancel");
        QTest::newRow("solve") << false;
        QTest::newRow("cancel") << true;
    }

    void automaticRestores()
    {
        QFETCH(bool, cancel);
        QList<double> requests;
        PlateSolveSettings settings;
        settings.astap = QCoreApplication::applicationFilePath();
        PlateSolveDialog dialog({0.096, "Live camera", {0.01,0.001,0.04}, [] { return true; },
            [&](double seconds) { requests << seconds; }}, settings, nullptr);
        auto* button = dialog.findChild<QPushButton*>("testSolve");
        dialog.findChild<QCheckBox*>("findStarExposure")->setChecked(true);
        dialog.show();
        QVERIFY(dialog.findChild<QCheckBox*>("testFullResolution")->isChecked());
        auto* advanced = dialog.findChild<QToolButton*>();
        QVERIFY(advanced && !advanced->isChecked());
        advanced->click();
        QVERIFY(advanced->isChecked());
        advanced->click();
        button->click();
        dialog.preview(testFrame(), false);
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(requests[0], 0.04);
        if (cancel) dialog.reject();
        dialog.readback(0.04);
        if (!cancel)
        {
            dialog.preview(testFrame(), true);
            QCOMPARE(requests.size(), 1);
            dialog.preview(testFrame(), false);
        }
        QTRY_COMPARE(requests.size(), 2);
        QCOMPARE(requests[1], 0.01);
        dialog.readback(0.01);
        QCOMPARE(button->text(), "Test solve");
        auto text = dialog.findChild<QLabel*>("plateSolveResult")->text();
        QVERIFY2(text.contains(cancel ? "Cancelled" : "J2000"), qPrintable(text));
        if (qEnvironmentVariableIsSet("SELENEWATCH_SOLVE_SCREENSHOT") && !cancel)
            dialog.grab().save(qEnvironmentVariable("SELENEWATCH_SOLVE_SCREENSHOT"));
    }

    void cameraPreview()
    {
        QTemporaryDir root;
        auto api = std::make_shared<FakeZwoApi>();
        api->light = [](double exposure, double) { return exposure < 4000 ? 8.0 : 80.0; };
        MainWindow window(nullptr, root.path(), api);
        window.show();
        auto* source = window.findChild<QComboBox*>("sourceComboBox");
        source->setCurrentIndex(source->findData("zwo"));
        auto* panel = window.findChild<CameraPanel*>();
        window.findChild<QPushButton*>("startButton")->click();
        auto* preview = window.findChild<PreviewWidget*>();
        QTRY_VERIFY(!preview->imageRect().isEmpty());
        const auto before = savedPlateSolveSettings();
        QString result;
        bool opened = false, started = false, trial = false;
        QTimer poll;
        QElapsedTimer elapsed;
        elapsed.start();
        connect(&poll, &QTimer::timeout, &window, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            if (auto* configure = qobject_cast<PlateSolveSettingsDialog*>(dialog))
            {
                if (opened) { configure->reject(); return; }
                opened = true;
                configure->findChild<QLineEdit*>("astapExecutable")->setText(QCoreApplication::applicationFilePath());
                configure->findChild<QCheckBox*>("automaticStarExposure")->setChecked(true);
                QTimer::singleShot(0, configure->findChild<QPushButton*>("testPlateSolving"), &QPushButton::click);
                return;
            }
            auto* button = dialog->findChild<QPushButton*>("testSolve");
            if (!button || elapsed.elapsed() > 10000) { dialog->reject(); return; }
            if (!started)
            {
                started = true;
                button->click();
                return;
            }
            trial |= panel->profile().current.controls.at(ZwoControl::Exposure) == 4000;
            if (button->text() == "Test solve")
            {
                result = dialog->findChild<QLabel*>("plateSolveResult")->text();
                dialog->reject();
            }
        });
        poll.start(40);
        window.findChild<QAction*>("plateSolveAction")->trigger();
        poll.stop();
        QVERIFY(savedPlateSolveSettings() == before);
        QVERIFY2(trial && result.contains("J2000") && result.contains("4 ms"), qPrintable(result));
        QCOMPARE(panel->profile().current.controls.at(ZwoControl::Exposure), 1000);
        QCOMPARE(panel->profile().current.controls.at(ZwoControl::Gain), 10);
        window.findChild<QPushButton*>("stopButton")->click();
    }

    void polarLiveOnly()
    {
        PlateSolveSettings settings;
        settings.astap = QCoreApplication::applicationFilePath();
        for (int kind = 0; kind < 5; ++kind)
        {
            PolarCapture capture;
            PlateSolveDialog dialog({0.096,"Live camera",{0.001},[] { return true; },{},&capture},settings,nullptr);
            QTimer::singleShot(10,&dialog,[&] {
                auto f = testFrame();
                f->timestamp = std::chrono::system_clock::now();
                f->steadyTimestamp = std::chrono::steady_clock::now();
                f->replayed = kind == 0;
                f->testSource = kind == 1;
                capture.simulated = kind == 4; // Practice takes only drawn stars.
                f->timestampKnown = kind != 2;
                f->fallbackTiming = kind == 3;
                dialog.preview(f,false);
            });
            QCOMPARE(dialog.exec(),int(QDialog::Rejected));
            QVERIFY(!capture.sample && capture.message.contains("live camera"));
        }
    }

    // The assistant reads the live Preview and the solver from the main
    // window. Without a mount in Guiding nothing can start.
    void polarAssistantWithPreview()
    {
        QTemporaryDir root;
        auto api = std::make_shared<FakeZwoApi>();
        // Model the live SDK flags for this isolated Preview only. The
        // preceding test explicitly checks rejection of flagged TEST frames.
        api->camera.testSource = false;
        api->light = [](double exposure,double) { return exposure < 4000 ? 8.0 : 80.0; };
        QSettings setup;
        setup.setValue("site/latitude",40);
        const auto utc = QDateTime::currentDateTimeUtc().time();
        setup.setValue("site/longitude",std::remainder(-utc.msecsSinceStartOfDay()/240000.,360.));
        setup.setValue("site/focalLength",214.8);
        PlateSolveSettings settings;
        settings.astap = QCoreApplication::applicationFilePath();
        settings.automaticExposure = true;
        QVERIFY(savePlateSolveSettings(settings));
        MainWindow window(nullptr,root.path(),api);
        window.show();
        auto* source = window.findChild<QComboBox*>("sourceComboBox");
        source->setCurrentIndex(source->findData("zwo"));
        window.findChild<QPushButton*>("startButton")->click();
        auto* preview = window.findChild<PreviewWidget*>();
        QTRY_VERIFY(!preview->imageRect().isEmpty());
        bool opened = false, equipment = false, blocked = false;
        QString reason;
        QTimer poll;
        connect(&poll,&QTimer::timeout,&window,[&] {
            auto* planner = qobject_cast<HorizonDialog*>(QApplication::activeModalWidget());
            if (!planner) return;
            auto* solver = planner->findChild<QLabel*>("polarSolverStatus");
            equipment = solver && solver->text().contains("ASTAP") && solver->text().contains("Untested") &&
                planner->findChild<QLabel*>("polarMountStatus")->text().contains("Not connected") &&
                planner->findChild<QLabel*>("polarPreviewStatus")->text().contains("Live Preview");
            auto* start = planner->findChild<QPushButton*>("startPolar");
            reason = planner->findChild<QLabel*>("startPolarReason")->text();
            blocked = start && !start->isEnabled() && !reason.isEmpty();
            opened = true;
            planner->reject();
        });
        poll.start(40);
        auto* button = window.findChild<QToolButton*>("toolPolarButton");
        QVERIFY(button && button->isVisible() && !button->icon().isNull());
        if (!kPolarAlignmentEnabled)
        {
            auto* action = window.findChild<QAction*>("polarAlignmentAction");
            QVERIFY(action && !action->isEnabled() && action->toolTip().contains("still under test"));
            QVERIFY(!button->isEnabled() && button->toolTip().contains("still under test"));
            // It must also look switched off, unlike the tool beside it.
            const auto fill = [](QToolButton* b) { return b->grab().toImage().pixelColor(5, b->height() / 2); };
            const UiTheme before = currentUiTheme();
            for (const UiTheme theme : {UiTheme::System, UiTheme::NightRed, UiTheme::Dark})
            {
                applyUiTheme(theme);
                QVERIFY(fill(button) != fill(window.findChild<QToolButton*>("toolDisplayButton")));
            }
            applyUiTheme(before);
            const QPoint centre = button->rect().center();
            QHelpEvent help(QEvent::ToolTip, centre, button->mapToGlobal(centre));
            QApplication::sendEvent(button, &help);
            QVERIFY2(QToolTip::text().contains("still under test"), qPrintable(QToolTip::text()));
            QToolTip::hideText();
            button->click();
            action->trigger();
            QTest::qWait(100);
            QVERIFY(!opened);
            poll.stop();
            window.findChild<QPushButton*>("stopButton")->click();
            return;
        }
        button->click();
        poll.stop();
        QVERIFY(opened && equipment);
        QVERIFY2(blocked,qPrintable(reason));
        window.findChild<QPushButton*>("stopButton")->click();
    }

    void externalSolver()
    {
        const auto source = qgetenv("SELENEWATCH_SOLVE_FITS");
        if (source.isEmpty()) QSKIP("Optional local monochrome star field");
        fitsfile* input = nullptr;
        int status = 0;
        fits_open_file(&input, source.constData(), READONLY, &status);
        QCOMPARE(status, 0);
        long size[2]{};
        fits_get_img_size(input, 2, size, &status);
        auto f = std::make_shared<Frame>();
        f->width = size[0];
        f->height = size[1];
        f->format = PixelFormat::Mono16;
        f->significantBits = 16;
        f->data.resize(frameBytes(f->width, f->height, f->format));
        for (int y = 0; y < f->height; ++y)
            fits_read_img(input, TUSHORT, 1 + (f->height-1-y)*f->width, f->width, nullptr,
                f->data.data() + 2*y*f->width, nullptr, &status);
        fits_close_file(input, &status);
        QCOMPARE(status, 0);
        SolveOptions options{qEnvironmentVariableIsSet("SELENEWATCH_SOLVE_WATNEY") ? StarSolver::Watney : StarSolver::Astap,
            qEnvironmentVariable("SELENEWATCH_SOLVE_EXE"), qgetenv("SELENEWATCH_SOLVE_HEIGHT").toDouble()};
        if (qEnvironmentVariableIsSet("SELENEWATCH_SOLVE_RA"))
            options.centre = StarPosition{qgetenv("SELENEWATCH_SOLVE_RA").toDouble(), qgetenv("SELENEWATCH_SOLVE_DEC").toDouble()};
        options.fullResolution = qEnvironmentVariableIsSet("SELENEWATCH_SOLVE_FULL");
        if (qEnvironmentVariableIsSet("SELENEWATCH_SOLVE_FALLBACK"))
            options.fallbackExecutable = qEnvironmentVariable("SELENEWATCH_SOLVE_FALLBACK");
        const auto result = solveStarField(f, options, {}, std::atomic_bool{false});
        QVERIFY2(result.solution, qPrintable(result.message));
        qInfo() << result.solution->raDeg << result.solution->decDeg << result.solution->arcsecPerPixel
                << result.field.peaks << result.message;
    }
};

int main(int argc, char** argv)
{
    if (argc > 1 && (QByteArray(argv[1]) == "blind" || QByteArray(argv[1]) == "nearby" || QByteArray(argv[1]) == "-f"))
    {
        QCoreApplication app(argc, argv);
        return fakeSolver(app.arguments());
    }
    QApplication app(argc, argv);
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisym.ttf");
    const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    if (font >= 0) app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).front(), 9));
    QTemporaryDir root;
    if (!root.isValid()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root.path());
    app.setOrganizationName("SeleneWatchTests");
    app.setApplicationName("PlateSolveTest");
    PlateSolveTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "plate_solve_tests.moc"
