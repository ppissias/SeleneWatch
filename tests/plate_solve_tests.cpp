#include "sky/plate_solve.h"
#include "ui/plate_solve_dialog.h"
#include "ui/mainwindow.h"
#include "ui/preview_widget.h"
#include "ui/cameras/camera_panel.h"
#include "fake_zwo_api.h"

#include <QtCore/QFile>
#include <QtCore/QElapsedTimer>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtGui/QFontDatabase>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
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
    if (args.contains("-ra") && (value("-ra").toDouble() != 0 || value("-spd").toDouble() != 70
        || value("-r") != "3" || value("-z") != "1")) return 5;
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
    if (size[0] == 130) QThread::sleep(5);
    const auto base = path.chopped(5);
    if (watney) save(value("--out"), R"({"success":true})");
    else save(base + ".ini", size[0] == 131 ? "PLTSOLVD=F" : "PLTSOLVD=T\r\nWARNING=Check focus");
    QByteArray header;
    for (QByteArray line : {"CTYPE1  = 'RA---TAN'", "CTYPE2  = 'DEC--TAN'", "EQUINOX = 2000",
        "CRPIX1  = 64.5", "CRPIX2  = 48.5", "CRVAL1  = 359.999", "CRVAL2  = -20",
        "CD1_1   = -0.001", "CD1_2   = 0", "CD2_1   = 0", "CD2_2   = 0.001", "END"})
        header += line.leftJustified(80);
    if (size[0] == 129) header.replace("CD2_2", "WRONG");
    if (size[0] == 132) header.replace("0.001", "0e000");
    if (size[0] != 133) save(watney ? value("--wcs") : base + ".wcs", header);
    return size[0] == 134 ? 1 : 0;
}
}

class PlateSolveTest : public QObject
{
    Q_OBJECT
private slots:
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
        PlateSolveDialog dialog({0.096, "Live camera", {0.01,0.001,0.04}, [] { return true; },
            [&](double seconds) { requests << seconds; }}, nullptr);
        dialog.findChild<QLineEdit*>("solverExecutable")->setText(QCoreApplication::applicationFilePath());
        auto* button = dialog.findChild<QPushButton*>("testSolve");
        dialog.findChild<QCheckBox*>("findStarExposure")->setChecked(true);
        dialog.show();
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
        QSettings().setValue("plateSolve/astap", QCoreApplication::applicationFilePath());
        QString result;
        bool started = false, trial = false;
        QTimer poll;
        QElapsedTimer elapsed;
        elapsed.start();
        connect(&poll, &QTimer::timeout, &window, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto* button = dialog->findChild<QPushButton*>("testSolve");
            if (!button || elapsed.elapsed() > 10000) { dialog->reject(); return; }
            if (!started)
            {
                started = true;
                dialog->findChild<QCheckBox*>("findStarExposure")->click();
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
        QVERIFY2(trial && result.contains("J2000") && result.contains("4 ms"), qPrintable(result));
        QCOMPARE(panel->profile().current.controls.at(ZwoControl::Exposure), 1000);
        QCOMPARE(panel->profile().current.controls.at(ZwoControl::Gain), 10);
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
        const auto result = solveStarField(f, options, {}, std::atomic_bool{false});
        QVERIFY2(result.solution, qPrintable(result.message));
        qInfo() << result.solution->raDeg << result.solution->decDeg << result.solution->arcsecPerPixel << result.field.peaks;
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
